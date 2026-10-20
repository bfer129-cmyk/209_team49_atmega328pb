#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>

#include "usart.h"
#include "adc.h"
#include "config.h"

static int32_t A_V;
static int32_t A_I;

#if (1 << SAMPLES_SHIFT) != SAMPLES_PER_CHANNEL
#error "SAMPLES_SHIFT must be log2(SAMPLES_PER_CHANNEL)"
#endif

// Manual DC trims in 1/16 counts (constant-folded by the compiler)
#define V_DC_TRIM_XN \
	((int32_t)(V_DC_TRIM * SAMPLES_PER_CHANNEL + ((V_DC_TRIM >= 0) ? 0.5f : -0.5f)))
#define I_DC_TRIM_XN \
	((int32_t)(I_DC_TRIM * SAMPLES_PER_CHANNEL + ((I_DC_TRIM >= 0) ? 0.5f : -0.5f)))

// Reading offsets in the display units (cV, mA)
#define OFFSET_V_CV \
	((int32_t)(OFFSET_V * 100.0f + ((OFFSET_V >= 0) ? 0.5f : -0.5f)))
#define OFFSET_I_MA \
	((int32_t)(OFFSET_I + ((OFFSET_I >= 0) ? 0.5f : -0.5f)))

#if VSENSE_R4_TO_GND
// Shunt correction c in cV per mA (ohm x mA = mV; / 10 = cV)
#define V_CORR_CV_PER_MA (VSENSE_CORR_OHMS * CAL_C / 10.0f)
#endif

// Raw sample totals over the averaging window, for the "DC" report line
static int32_t v_raw_total = 0;
static int32_t i_raw_total = 0;

static int64_t v_sq_sum = 0;
static int64_t i_sq_sum = 0;
static int64_t p_sum = 0;

// Quadrature sum: v[k] x i[k + N/4]. The N samples span exactly one cycle,
// so i[k + N/4] is the current a quarter cycle (90 deg) later. For
// i = I cos(wt - theta): mean(v[k] x i[k + N/4]) = Vrms Irms sin(theta) = Q,
// with its sign (+ = current lags). Used for lead/lag and phase correction.
static int64_t q_sum = 0;

#if (SAMPLES_PER_CHANNEL % 4) != 0
#error "SAMPLES_PER_CHANNEL must be a multiple of 4 (quarter-cycle shift for Q)"
#endif

#define QUARTER_SHIFT (SAMPLES_PER_CHANNEL / 4)

// Phase correction (config.h PHASE_CORR_DEG), worked out once at start-up
static float phase_cos = 1.0f;
static float phase_sin = 0.0f;

#define RAD_TO_DEG 57.2957795f

// Round a float to the nearest integer (avoids relying on lroundf)
static int32_t round_f(float x)
{
	return (int32_t)((x >= 0.0f) ? (x + 0.5f) : (x - 0.5f));
}

static int32_t phase_sum_millideg = 0;

static uint16_t v_peak_max = 0;
static uint16_t i_peak_max = 0;

static uint16_t cycle_count = 0;

static uint32_t freq_counts_sum = 0;

static uint64_t energy_uWh = 0;

PowerData power_data;

volatile uint8_t power_result_ready = 0;

volatile char tx_buffer[TX_BUFFER_SIZE];

volatile uint8_t tx_head = 0;
volatile uint8_t tx_tail = 0;

static volatile uint8_t usart_is_paused = 0;


//---- Calculate measurement constants ----
// (The DC level is subtracted per cycle in process_adc_samples, so only
// the gains are worked out here.)
void compute_constants(void)
{
	float voltage_divider_inverse =
	(Ra + Rb) /
	Rb;

	float voltage_opamp_inverse =
	RV_IN /
	RV_FB;

	float factor_V =
	(ADC_REF / ADC_MAX) *
	voltage_divider_inverse *
	voltage_opamp_inverse *
	CAL_V *
	100.0f;

	A_V =
	(int32_t)(
	factor_V *
	A_SCALE +
	0.5f
	);

	float current_opamp_inverse =
	RI_IN /
	RI_FB;

	float factor_I =
	(ADC_REF / ADC_MAX) *
	current_opamp_inverse *
	(1.0f / Rs) *
	CAL_I *
	1000.0f;

	A_I =
	(int32_t)(
	factor_I *
	A_SCALE +
	0.5f
	);

	// Rotation that undoes the V/I channel misalignment
	phase_cos =
	cosf(PHASE_CORR_DEG / RAD_TO_DEG);

	phase_sin =
	sinf(PHASE_CORR_DEG / RAD_TO_DEG);
}


//---- Initialize UART ----
void usart_int(void)
{
	UBRR0H = 0;

	UBRR0L =
	BAUD_PRESCALE;

	UCSR0B =
	(1 << TXEN0);

	UCSR0C =
	(1 << UCSZ01) |
	(1 << UCSZ00);

	tx_head = 0;

	tx_tail = 0;

	usart_is_paused = 0;
}


//---- Pause UART ----
void usart_pause(void)
{
	usart_is_paused = 1;

	UCSR0B &=
	~(1 << UDRIE0);
}


//---- Resume UART ----
void usart_resume(void)
{
	usart_is_paused = 0;

	if (tx_head != tx_tail)
	{
		UCSR0B |=
		(1 << UDRIE0);
	}
}


//---- Queue UART byte ----
void usart_transmit_byte(char character)
{
	uint8_t next =
	(uint8_t)(
	(tx_head + 1) %
	TX_BUFFER_SIZE
	);

	while (next == tx_tail)
	{
	}

	tx_buffer[tx_head] =
	character;

	tx_head =
	next;

	if (!usart_is_paused)
	{
		UCSR0B |=
		(1 << UDRIE0);
	}
}


//---- Queue UART string ----
void usart_transmit_array(char *msg)
{
	while (*msg)
	{
		usart_transmit_byte(
		*msg
		);

		msg++;
	}
}


//---- Transmit queued UART byte ----
ISR(USART0_UDRE_vect)
{
	if (tx_head == tx_tail)
	{
		UCSR0B &=
		~(1 << UDRIE0);
	}
	else
	{
		UDR0 =
		tx_buffer[tx_tail];

		tx_tail =
		(uint8_t)(
		(tx_tail + 1) %
		TX_BUFFER_SIZE
		);
	}
}


//---- Calculate 32 bit square root ----
static uint16_t isqrt32(uint32_t n)
{
	if (n == 0)
	{
		return 0;
	}

	uint32_t x =
	n;

	uint32_t y =
	(x + 1) /
	2;

	while (y < x)
	{
		x =
		y;

		y =
		(x + n / x) /
		2;
	}

	return
	(uint16_t)x;
}


//---- Find interpolated rising zero crossing ----
// zero_xn = the channel's DC level x SAMPLES_PER_CHANNEL (so a level of
// 512.4 counts isn't rounded to 512).
static int32_t find_zero_crossing_milli(
volatile uint16_t *samples,
int32_t zero_xn
)
{
	int32_t first;
	int32_t second;
	uint8_t index = 0xFF;

	for (
	uint8_t i = 0;
	i < (SAMPLES_PER_CHANNEL - 1);
	i++
	)
	{
		first =
		((int32_t)samples[i] << SAMPLES_SHIFT) -
		zero_xn;

		second =
		((int32_t)samples[i + 1] << SAMPLES_SHIFT) -
		zero_xn;

		if (
		(first <= 0) &&
		(second > 0)
		)
		{
			index = i;
			break;
		}
	}

	if (index == 0xFF)
	{
		// Crossing between the last sample and the first one
		first =
		((int32_t)samples[SAMPLES_PER_CHANNEL - 1] << SAMPLES_SHIFT) -
		zero_xn;

		second =
		((int32_t)samples[0] << SAMPLES_SHIFT) -
		zero_xn;

		if (
		(first <= 0) &&
		(second > 0)
		)
		{
			index = SAMPLES_PER_CHANNEL - 1;
		}
		else
		{
			return -1;
		}
	}

	uint32_t below =
	(uint32_t)(-first);

	uint32_t above =
	(uint32_t)second;

	uint32_t fraction_milli =
	(below * 1000UL) /
	(below + above);

	return
	(int32_t)(
	(uint32_t)index *
	1000UL +
	fraction_milli
	);
}


//---- Calculate phase from voltage and current ----
static int32_t calculate_phase_millideg(
int32_t v_zero_xn,
int32_t i_zero_xn
)
{
	int32_t vzc_milli =
	find_zero_crossing_milli(
	v_samples,
	v_zero_xn
	);

	int32_t izc_milli =
	find_zero_crossing_milli(
	i_samples,
	i_zero_xn
	);

	if (
	(vzc_milli < 0) ||
	(izc_milli < 0)
	)
	{
		return 0;
	}

	int32_t difference_milli =
	izc_milli -
	vzc_milli;

	int32_t cycle_milli =
	(int32_t)
	SAMPLES_PER_CHANNEL *
	1000L;

	if (
	difference_milli >
	(cycle_milli / 2)
	)
	{
		difference_milli -=
		cycle_milli;
	}
	else if (
	difference_milli <
	-(cycle_milli / 2)
	)
	{
		difference_milli +=
		cycle_milli;
	}

	int32_t phase_millideg =
	(
	difference_milli *
	360L
	)
	/
	SAMPLES_PER_CHANNEL;

	if (phase_millideg < 0)
	{
		phase_millideg =
		-phase_millideg;
	}

	if (phase_millideg > 90000L)
	{
		phase_millideg =
		180000L -
		phase_millideg;
	}

	return
	phase_millideg;
}


//---- Process ADC samples ----
void process_adc_samples(void)
{
	uint16_t v_peak_cycle = 0;

	uint16_t i_peak_cycle = 0;

	// Per-block sums fit in int32 (2180 cV squared x 16 = 7.6e7),
	// which avoids slow 64-bit multiplies on every sample.
	int32_t v_sq_block = 0;

	int32_t i_sq_block = 0;

	int32_t p_block = 0;

	int32_t q_block = 0;

	// Converted samples of this cycle (real signs), for the Q sum
	int16_t v_conv[SAMPLES_PER_CHANNEL];

	int16_t i_conv[SAMPLES_PER_CHANNEL];

	// Raw totals of this cycle: 16 samples span exactly one mains cycle,
	// so total / 16 is the channel's real DC level.
	int32_t v_raw_sum = 0;

	int32_t i_raw_sum = 0;

	for (
	uint8_t i = 0;
	i < SAMPLES_PER_CHANNEL;
	i++
	)
	{
		v_raw_sum +=
		v_samples[i];

		i_raw_sum +=
		i_samples[i];
	}

	v_raw_total +=
	v_raw_sum;

	i_raw_total +=
	i_raw_sum;

	// The DC level ("zero") of each channel, x SAMPLES_PER_CHANNEL
#if DC_REMOVE_AUTO
	int32_t v_zero_xn =
	v_raw_sum;

	int32_t i_zero_xn =
	i_raw_sum;
#else
	int32_t v_zero_xn =
	((int32_t)bias_raw << SAMPLES_SHIFT) +
	V_DC_TRIM_XN;

	int32_t i_zero_xn =
	((int32_t)bias_raw << SAMPLES_SHIFT) +
	I_DC_TRIM_XN;
#endif

	// Zero level in the same fixed-point scale as sample x A
	// (one 64-bit multiply per cycle, not per sample)
	int32_t v_offset =
	(int32_t)(
	((int64_t)v_zero_xn * A_V) >>
	SAMPLES_SHIFT
	);

	int32_t i_offset =
	(int32_t)(
	((int64_t)i_zero_xn * A_I) >>
	SAMPLES_SHIFT
	);

	for (
	uint8_t i = 0;
	i < SAMPLES_PER_CHANNEL;
	i++
	)
	{
		int16_t v_cV =
		(int16_t)(
		(
		(int32_t)v_samples[i] *
		A_V -
		v_offset
		)
		>> A_SHIFT
		);

		int16_t i_mA =
		(int16_t)(
		(
		(int32_t)i_samples[i] *
		A_I -
		i_offset
		)
		>> A_SHIFT
		);

		// Channel signs (config.h V_INVERTED / I_INVERTED): 0 on the THT
		// board. Set one to 1 only if that amp inverts its signal.
#if V_INVERTED
		v_cV =
		-v_cV;
#endif

#if I_INVERTED
		i_mA =
		-i_mA;
#endif

		v_conv[i] =
		v_cV;

		i_conv[i] =
		i_mA;

		uint16_t av =
		(v_cV >= 0)
		?
		(uint16_t)v_cV
		:
		(uint16_t)(-v_cV);

		uint16_t ai =
		(i_mA >= 0)
		?
		(uint16_t)i_mA
		:
		(uint16_t)(-i_mA);

		if (av > v_peak_cycle)
		{
			v_peak_cycle =
			av;
		}

		if (ai > i_peak_cycle)
		{
			i_peak_cycle =
			ai;
		}

		v_sq_block +=
		(int32_t)v_cV *
		v_cV;

		i_sq_block +=
		(int32_t)i_mA *
		i_mA;

		p_block +=
		(int32_t)v_cV *
		i_mA;
	}

	// Q: each V sample times the I sample a quarter cycle later. The 16
	// samples cover exactly one cycle, so the index wraps around.
	for (
	uint8_t k = 0;
	k < SAMPLES_PER_CHANNEL;
	k++
	)
	{
		q_block +=
		(int32_t)v_conv[k] *
		i_conv[(k + QUARTER_SHIFT) % SAMPLES_PER_CHANNEL];
	}

	v_sq_sum +=
	v_sq_block;

	i_sq_sum +=
	i_sq_block;

	p_sum +=
	p_block;

	q_sum +=
	q_block;

	if (v_peak_cycle > v_peak_max)
	{
		v_peak_max =
		v_peak_cycle;
	}

	if (i_peak_cycle > i_peak_max)
	{
		i_peak_max =
		i_peak_cycle;
	}

	phase_sum_millideg +=
	calculate_phase_millideg(
	v_zero_xn,
	i_zero_xn
	);

	cycle_count++;
}


//---- Average and store measurements ----
void average_and_store(void)
{
	if (cycle_count < CYCLES_TO_AVERAGE)
	{
		return;
	}

	uint32_t n =
	(uint32_t)
	SAMPLES_PER_CHANNEL *
	(uint32_t)
	CYCLES_TO_AVERAGE;

	// Mean squares (cV^2, mA^2) and mean P, Q (cV x mA = 10 uW) of the
	// samples as measured. V_m is the voltage channel before the shunt
	// correction (equal to V_load when R4 is on Isensp).
	float v_ms =
	(float)v_sq_sum /
	(float)n;

	float i_ms =
	(float)i_sq_sum /
	(float)n;

	float p_m =
	(float)p_sum /
	(float)n;

	float q_m =
	(float)q_sum /
	(float)n;

	// Phase BEFORE correction: on a plain resistor this is the channel
	// misalignment, i.e. the value for PHASE_CORR_DEG
	power_data.phase_raw_cdeg =
	(int16_t)round_f(
	atan2f(q_m, p_m) *
	RAD_TO_DEG *
	100.0f
	);

	// Undo the misalignment: rotate (P, Q) back by PHASE_CORR_DEG
	float p_c =
	p_m * phase_cos +
	q_m * phase_sin;

	float q_c =
	q_m * phase_cos -
	p_m * phase_sin;

#if VSENSE_R4_TO_GND
	// R4 on GND: the amp subtracts the full shunt voltage, V_m = V_load - c i.
	// The correction is linear, so it is applied to the (aligned) sums:
	//   mean(V_load^2) = mean(V_m^2) + 2c mean(V_m i) + c^2 mean(i^2)
	//   P = P_m + c Irms^2,  Q unchanged (c x i is in phase with i)
	// Doing it AFTER the phase rotation keeps it exact when the channels
	// are misaligned. c in cV per mA = ohms / 10.
	{
		const float c =
		V_CORR_CV_PER_MA;

		v_ms +=
		2.0f * c * p_c +
		c * c * i_ms;

		if (v_ms < 0.0f)
		{
			v_ms = 0.0f;
		}

		p_c +=
		c * i_ms;
	}
#endif

	// P should never be negative on a passive load. With R4 on GND a
	// negative P means the shunt correction is too small (raise CAL_C);
	// otherwise the current sense is wired the other way round.
	power_data.p_negative =
	(p_c < 0.0f);

	if (p_c < 0.0f)
	{
		p_c = -p_c;

		q_c = -q_c;
	}

	// Reading offsets (config.h OFFSET_V / OFFSET_I), never below 0
	uint16_t v_rms_meas =
	isqrt32(
	(uint32_t)(v_ms + 0.5f)
	);

	uint16_t i_rms_meas =
	isqrt32(
	(uint32_t)(i_ms + 0.5f)
	);

	int32_t v_rms_adj =
	(int32_t)v_rms_meas +
	OFFSET_V_CV;

	int32_t i_rms_adj =
	(int32_t)i_rms_meas +
	OFFSET_I_MA;

	if (v_rms_adj < 0)
	{
		v_rms_adj = 0;
	}

	if (i_rms_adj < 0)
	{
		i_rms_adj = 0;
	}

	uint16_t v_rms_cV =
	(uint16_t)v_rms_adj;

	uint16_t i_rms_mA =
	(uint16_t)i_rms_adj;

	// DC level of each channel relative to the Offset rail reading, in
	// 1/10 counts, for the "DC" report line (what V_DC_TRIM / I_DC_TRIM
	// should be set to)
	power_data.dc_v_tenths =
	(int16_t)(
	(
	(v_raw_total - (int32_t)bias_raw * (int32_t)n) * 10L +
	((v_raw_total >= (int32_t)bias_raw * (int32_t)n) ? (int32_t)(n / 2) : -(int32_t)(n / 2))
	) /
	(int32_t)n
	);

	power_data.dc_i_tenths =
	(int16_t)(
	(
	(i_raw_total - (int32_t)bias_raw * (int32_t)n) * 10L +
	((i_raw_total >= (int32_t)bias_raw * (int32_t)n) ? (int32_t)(n / 2) : -(int32_t)(n / 2))
	) /
	(int32_t)n
	);

	v_raw_total = 0;

	i_raw_total = 0;

	// Scale P and Q by the same factors the offsets gave V and I, so that
	// PF and phase stay as measured
	if (
	((OFFSET_V_CV != 0) || (OFFSET_I_MA != 0)) &&
	(v_rms_meas > 0) &&
	(i_rms_meas > 0)
	)
	{
		float k =
		((float)v_rms_cV * (float)i_rms_mA) /
		((float)v_rms_meas * (float)i_rms_meas);

		p_c *= k;

		q_c *= k;
	}

	uint32_t p_raw =
	(uint32_t)(p_c + 0.5f);

	uint32_t s_raw =
	(uint32_t)v_rms_cV *
	(uint32_t)i_rms_mA;

	uint16_t p_cW =
	(uint16_t)(
	(p_raw + 500UL) /
	1000UL
	);

	uint16_t s_cW =
	(uint16_t)(
	(s_raw + 500UL) /
	1000UL
	);

	uint32_t pf_micro = 0;

	if (s_raw > 0)
	{
		pf_micro =
		(uint32_t)(
		(
		(uint64_t)p_raw *
		1000000ULL
		)
		/
		s_raw
		);
	}

	if (pf_micro > 1000000UL)
	{
		pf_micro =
		1000000UL;
	}

	uint16_t pf_milli =
	(uint16_t)(
	(pf_micro + 500UL) /
	1000UL
	);

	if (pf_milli > 1000)
	{
		pf_milli =
		1000;
	}

	// Q from the quadrature sum: magnitude in cW, sign = lead / lag
	uint16_t q_cW =
	(uint16_t)(
	(fabsf(q_c) + 500.0f) /
	1000.0f
	);

	// Phase after correction, signed (+ = current lags)
	int32_t theta_millideg =
	(int32_t)round_f(
	atan2f(q_c, p_c) *
	RAD_TO_DEG *
	1000.0f
	);

	// Zero-crossing phase (unsigned, before correction), for comparison
	power_data.zc_theta_millideg =
	phase_sum_millideg /
	(int32_t)cycle_count;


	if (freq_ready)
	{
		freq_counts_sum = 0;

		for (
		uint16_t i = 0;
		i < CYCLES_TO_AVERAGE;
		i++
		)
		{
			freq_counts_sum +=
			freq_counts[i];
		}

		if (freq_counts_sum > 0)
		{
			power_data.average_freq =
			(uint16_t)(
			(uint32_t)
			CYCLES_TO_AVERAGE *
			timer0_freq *
			10UL /
			freq_counts_sum
			);

			// Match the sample period to the measured frequency so the
			// 16 samples span exactly one cycle (Timer1 ticks = 0.5 us).
			// 500 Hz -> 250 ticks; 490-510 Hz -> 255-245 ticks.
			uint32_t ticks =
			(
			(uint32_t)F_CPU *
			10UL /
			power_data.average_freq +
			SAMPLES_PER_CHANNEL / 2
			) /
			SAMPLES_PER_CHANNEL;

			if (ticks < SAMPLE_TICKS_MIN)
			{
				ticks = SAMPLE_TICKS_MIN;
			}

			if (ticks > SAMPLE_TICKS_MAX)
			{
				ticks = SAMPLE_TICKS_MAX;
			}

			ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
			{
				ocr1a_next =
				(uint16_t)(ticks - 1);
			}
		}

		freq_ready = 0;

		timer0_start();
	}

	// Real mains cycles since the last update (counted in the ZC ISR).
	// Blocks don't always take 3 cycles: processing and UART can
	// make the main loop skip zero crossings.
	uint16_t elapsed_cycles;

	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		elapsed_cycles =
		zc_energy_cycles;

		zc_energy_cycles = 0;
	}

	if (power_data.average_freq > 0)
	{
		// average_freq is in 0.1 Hz: one cycle = 10000 / f ms
		uint32_t elapsed_ms =
		(
		(uint32_t)elapsed_cycles *
		10000UL
		)
		/
		power_data.average_freq;

		energy_uWh +=
		(
		(uint64_t)p_cW *
		elapsed_ms
		)
		/
		360ULL;

		power_data.energy_mWh =
		(uint32_t)(
		energy_uWh /
		1000ULL
		);
	}

	power_data.voltage_rms_cV =
	v_rms_cV;

#if VPEAK_FROM_RMS || VSENSE_R4_TO_GND
	// (With R4 on GND the raw sample peaks are of V_m, not V_load, so the
	// peak always comes from Vrms.)
	power_data.voltage_peak_cV =
	(uint16_t)(
	((uint32_t)v_rms_cV * 1414UL + 500UL) /
	1000UL
	);
#else
	power_data.voltage_peak_cV =
	v_peak_max;
#endif

	power_data.current_rms_mA =
	i_rms_mA;

#if IPEAK_FROM_RMS
	power_data.current_peak_mA =
	(uint16_t)(
	(
	(uint32_t)i_rms_mA *
	1414UL +
	500UL
	) /
	1000UL
	);
#else
	power_data.current_peak_mA =
	i_peak_max;
#endif

	power_data.real_power_cW =
	p_cW;

	power_data.apparent_power_cW =
	s_cW;

	power_data.reactive_power_cW =
	q_cW;

	power_data.power_factor_milli =
	pf_milli;

	power_data.theta_millideg =
	theta_millideg;

	v_sq_sum = 0;

	i_sq_sum = 0;

	p_sum = 0;

	q_sum = 0;

	phase_sum_millideg = 0;

	v_peak_max = 0;

	i_peak_max = 0;

	cycle_count = 0;

	power_result_ready = 1;
}


//---- Process completed sample buffers ----
void main_processing(void)
{
	if (samples_ready)
	{
		if (OUTPUT_SAMPLES)
		{
			usart_transmit_samples();
		}
		process_adc_samples();

		samples_ready = 0;

		average_and_store();
	}
}


//---- Transmit a plain count as label: n ----
static void usart_transmit_count(
uint16_t value,
char *label
)
{
	char buffer[8];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	value,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	"\r\n"
	);
}


//---- Transmit signed tenths as +x.x ----
static void usart_transmit_tenths(int16_t tenths)
{
	char buffer[8];

	uint16_t magnitude;

	if (tenths < 0)
	{
		usart_transmit_array("-");

		magnitude = (uint16_t)(-tenths);
	}
	else
	{
		usart_transmit_array("+");

		magnitude = (uint16_t)tenths;
	}

	utoa(magnitude / 10, buffer, 10);
	usart_transmit_array(buffer);

	usart_transmit_array(".");

	utoa(magnitude % 10, buffer, 10);
	usart_transmit_array(buffer);
}


//---- Transmit signed hundredths as -x.xx ----
static void usart_transmit_centi(int32_t centi)
{
	char buffer[12];

	uint32_t magnitude;

	if (centi < 0)
	{
		usart_transmit_byte('-');

		magnitude = (uint32_t)(-centi);
	}
	else
	{
		magnitude = (uint32_t)centi;
	}

	ultoa(magnitude / 100UL, buffer, 10);
	usart_transmit_array(buffer);

	usart_transmit_byte('.');

	uint8_t frac = (uint8_t)(magnitude % 100UL);

	if (frac < 10)
	{
		usart_transmit_byte('0');
	}

	utoa(frac, buffer, 10);
	usart_transmit_array(buffer);
}


//---- Transmit complete power report ----
void send_power_data_simple(void)
{
	usart_transmit_voltage(
	power_data.voltage_rms_cV,
	"rV"
	);

	usart_transmit_voltage(
	power_data.voltage_peak_cV,
	"pV"
	);

	usart_transmit_current(
	power_data.current_rms_mA,
	"rC"
	);

	usart_transmit_current(
	power_data.current_peak_mA,
	"pC"
	);

	usart_transmit_power_unit(
	power_data.real_power_cW,
	"W",
	"rP"
	);

	usart_transmit_power_unit(
	power_data.apparent_power_cW,
	"VA",
	"aP"
	);

	usart_transmit_power_unit(
	power_data.reactive_power_cW,
	"VAR",
	"qP"
	);

	usart_transmit_pf(
	power_data.power_factor_milli,
	"PF"
	);

	usart_transmit_theta(
	power_data.theta_millideg,
	"th"
	);

	usart_transmit_frequency(
	power_data.average_freq,
	"fq"
	);

	usart_transmit_energy(
	power_data.energy_mWh,
	"En"
	);

	// V/I pairs thrown away since the last report because a sample was
	// missed. Should be 0; if not, check the build is optimised (-Os/-O1).
	uint16_t dropped;

	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		dropped =
		pairs_dropped;

		pairs_dropped = 0;
	}

	usart_transmit_count(
	dropped,
	"dp"
	);

	// Real DC level of each channel vs the Offset rail reading, in counts.
	// With DC_REMOVE_AUTO 0, set V_DC_TRIM / I_DC_TRIM to these values.
	usart_transmit_array("DC vs Offset (counts): V ");
	usart_transmit_tenths(power_data.dc_v_tenths);
	usart_transmit_array("  I ");
	usart_transmit_tenths(power_data.dc_i_tenths);
#if DC_REMOVE_AUTO
	usart_transmit_array("  (auto: removed)\r\n");
#else
	usart_transmit_array("  (trims in use: V ");
	usart_transmit_tenths((int16_t)((V_DC_TRIM_XN * 10L + ((V_DC_TRIM_XN >= 0) ? 8 : -8)) / SAMPLES_PER_CHANNEL));
	usart_transmit_array(" I ");
	usart_transmit_tenths((int16_t)((I_DC_TRIM_XN * 10L + ((I_DC_TRIM_XN >= 0) ? 8 : -8)) / SAMPLES_PER_CHANNEL));
	usart_transmit_array(")\r\n");
#endif

	// Phase calibration line. "ph raw" = V/I phase BEFORE correction
	// (signed, + = current lags). On a plain resistor, copy it into
	// PHASE_CORR_DEG. "zc" = the zero-crossing phase (unsigned) as a cross
	// check; "corr" = the correction in use.
	usart_transmit_array("ph raw: ");
	usart_transmit_centi(power_data.phase_raw_cdeg);
	usart_transmit_array("deg  zc: ");
	usart_transmit_centi(power_data.zc_theta_millideg / 10L);
	usart_transmit_array("deg  corr: ");
	usart_transmit_centi((int32_t)round_f(PHASE_CORR_DEG * 100.0f));
	usart_transmit_array("deg\r\n");

	if (power_data.p_negative)
	{
		usart_transmit_array(
#if VSENSE_R4_TO_GND
		"P < 0 (shown as positive): raise CAL_C (shunt correction too small)\r\n"
#else
		"P < 0 (shown as positive): check V_INVERTED / I_INVERTED\r\n"
#endif
		);
	}

	usart_transmit_array(
	"\r\n"
	);
}


//---- Transmit voltage as xx.xxV ----
void usart_transmit_voltage(
uint16_t voltage_cV,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	voltage_cV / 100,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_byte(
	'.'
	);

	uint16_t decimal =
	voltage_cV %
	100;

	if (decimal < 10)
	{
		usart_transmit_byte(
		'0'
		);
	}

	utoa(
	decimal,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	"V\r\n"
	);
}


//---- Transmit current as xxxmA ----
void usart_transmit_current(
uint16_t current_mA,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	current_mA,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	"mA\r\n"
	);
}


//---- Transmit power as xx.xx ----
void usart_transmit_power_unit(
uint16_t power_cW,
char *unit,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	power_cW / 100,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_byte(
	'.'
	);

	uint16_t decimal =
	power_cW %
	100;

	if (decimal < 10)
	{
		usart_transmit_byte(
		'0'
		);
	}

	utoa(
	decimal,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	unit
	);

	usart_transmit_array(
	"\r\n"
	);
}


//---- Transmit frequency as xxx.xHz ----
void usart_transmit_frequency(
uint16_t freq_tenthz,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	freq_tenthz / 10,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_byte(
	'.'
	);

	usart_transmit_byte(
	'0' +
	(freq_tenthz % 10)
	);

	usart_transmit_array(
	"Hz\r\n"
	);
}


//---- Transmit power factor as x.xxx ----
void usart_transmit_pf(
uint16_t pf_milli,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	utoa(
	pf_milli / 1000,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_byte(
	'.'
	);

	uint16_t decimal =
	pf_milli %
	1000;

	if (decimal < 100)
	{
		usart_transmit_byte(
		'0'
		);
	}

	if (decimal < 10)
	{
		usart_transmit_byte(
		'0'
		);
	}

	utoa(
	decimal,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	"\r\n"
	);
}


//---- Transmit phase as lag ----
void usart_transmit_theta(
int32_t theta_millideg,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	// + = current lags, - = current leads
	uint8_t lead =
	(theta_millideg < 0);

	uint32_t magnitude =
	(uint32_t)(
	lead ?
	-theta_millideg :
	theta_millideg
	);

	ultoa(
	magnitude / 1000UL,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_byte(
	'.'
	);

	uint16_t decimal =
	(uint16_t)(
	magnitude %
	1000UL
	);

	if (decimal < 100)
	{
		usart_transmit_byte(
		'0'
		);
	}

	if (decimal < 10)
	{
		usart_transmit_byte(
		'0'
		);
	}

	utoa(
	decimal,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	lead ?
	"deg lead\r\n" :
	"deg lag\r\n"
	);
}


//---- Transmit energy as xxxmWh ----
void usart_transmit_energy(
uint32_t energy_mWh,
char *label
)
{
	char buffer[16];

	usart_transmit_array(
	label
	);

	usart_transmit_array(
	": "
	);

	ultoa(
	energy_mWh,
	buffer,
	10
	);

	usart_transmit_array(
	buffer
	);

	usart_transmit_array(
	"mWh\r\n"
	);
}

//---- Transmit ADC samples ----
void usart_transmit_samples(void)
{

	char buffer[8];


	usart_transmit_array(
	"V_samples:\r\n"
	);


	for (
	uint8_t i = 0;
	i < SAMPLES_PER_CHANNEL;
	i++
	)
	{
		utoa(
		v_samples[i],
		buffer,
		10
		);

		usart_transmit_array(
		buffer
		);


		if (
		i <
		(SAMPLES_PER_CHANNEL - 1)
		)
		{
			usart_transmit_array(
			","
			);
		}
	}


	usart_transmit_array(
	"\r\n"
	);


	usart_transmit_array(
	"I_samples:\r\n"
	);


	for (
	uint8_t i = 0;
	i < SAMPLES_PER_CHANNEL;
	i++
	)
	{
		utoa(
		i_samples[i],
		buffer,
		10
		);

		usart_transmit_array(
		buffer
		);


		if (
		i <
		(SAMPLES_PER_CHANNEL - 1)
		)
		{
			usart_transmit_array(
			","
			);
		}
	}


	usart_transmit_array(
	"\r\n\r\n"
	);


}
