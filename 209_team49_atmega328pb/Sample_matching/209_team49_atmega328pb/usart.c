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

static int32_t V_OFFSET;

#if VSENSE_R4_TO_GND
// c / 10 in Q10: v_cV += i_mA x c[ohm] / 10  (mA x ohm = mV, /10 = cV)
#define V_CORR_K ((int32_t)(VSENSE_CORR_OHMS * CAL_C * 102.4f + 0.5f))
#endif
static int32_t I_OFFSET;

static int64_t v_sq_sum = 0;
static int64_t i_sq_sum = 0;
static int64_t p_sum = 0;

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
void compute_constants(void)
{
	float V_DC_BIAS =
	((float)bias_raw * ADC_REF) /
	ADC_MAX;

	float voltage_divider_inverse =
	(Ra + Rb) /
	Rb;

	float voltage_opamp_inverse =
	RV_IN /
	RV_FB;

	// CAL_V scales both the gain and the DC offset, so the DC still cancels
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

	float v_off =
	V_DC_BIAS *
	voltage_divider_inverse *
	voltage_opamp_inverse *
	CAL_V *
	100.0f;

	V_OFFSET =
	(int32_t)(
	v_off *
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

	float i_off =
	V_DC_BIAS *
	current_opamp_inverse *
	(1.0f / Rs) *
	CAL_I *
	1000.0f;

	I_OFFSET =
	(int32_t)(
	i_off *
	A_SCALE +
	0.5f
	);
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
static int32_t find_zero_crossing_milli(
volatile uint16_t *samples
)
{
	for (
	uint8_t i = 0;
	i < (SAMPLES_PER_CHANNEL - 1);
	i++
	)
	{
		int16_t first =
		(int16_t)samples[i] -
		(int16_t)bias_raw;

		int16_t second =
		(int16_t)samples[i + 1] -
		(int16_t)bias_raw;

		if (
		(first <= 0) &&
		(second > 0)
		)
		{
			uint16_t below =
			(uint16_t)(-first);

			uint16_t above =
			(uint16_t)second;

			uint32_t fraction_milli =
			(
			(uint32_t)below *
			1000UL
			)
			/
			(
			(uint32_t)below +
			(uint32_t)above
			);

			return
			(int32_t)(
			(uint32_t)i *
			1000UL +
			fraction_milli
			);
		}
	}

	int16_t last =
	(int16_t)samples[SAMPLES_PER_CHANNEL - 1] -
	(int16_t)bias_raw;

	int16_t first =
	(int16_t)samples[0] -
	(int16_t)bias_raw;

	if (
	(last <= 0) &&
	(first > 0)
	)
	{
		uint16_t below =
		(uint16_t)(-last);

		uint16_t above =
		(uint16_t)first;

		uint32_t fraction_milli =
		(
		(uint32_t)below *
		1000UL
		)
		/
		(
		(uint32_t)below +
		(uint32_t)above
		);

		return
		(int32_t)(
		(uint32_t)
		(SAMPLES_PER_CHANNEL - 1) *
		1000UL +
		fraction_milli
		);
	}

	return -1;
}


//---- Calculate phase from voltage and current ----
static int32_t calculate_phase_millideg(void)
{
	int32_t vzc_milli =
	find_zero_crossing_milli(
	v_samples
	);

	int32_t izc_milli =
	find_zero_crossing_milli(
	i_samples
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
		V_OFFSET
		)
		>> A_SHIFT
		);

		int16_t i_mA =
		(int16_t)(
		(
		(int32_t)i_samples[i] *
		A_I -
		I_OFFSET
		)
		>> A_SHIFT
		);

		#if VSENSE_R4_TO_GND
		// Original wiring: the amp subtracts the full shunt voltage, so
		// v_cV here is Vin - 21.6 x V_shunt. Add back the over-subtracted
		// part: V_load = V_m + c x i. i_samples[i] is at the same point of
		// the (next) cycle, the same pairing the power sum already uses.
		v_cV +=
		(int16_t)(
		((int32_t)i_mA * V_CORR_K) >>
		10
		);
		#endif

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

	v_sq_sum +=
	v_sq_block;

	i_sq_sum +=
	i_sq_block;

	p_sum +=
	p_block;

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
	calculate_phase_millideg();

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

	uint32_t v_mean_sq =
	(uint32_t)(
	v_sq_sum /
	(int64_t)n
	);

	uint32_t i_mean_sq =
	(uint32_t)(
	i_sq_sum /
	(int64_t)n
	);

	uint16_t v_rms_cV =
	isqrt32(
	v_mean_sq
	);

	uint16_t i_rms_raw_mA =
	isqrt32(
	i_mean_sq
	);

	// Two-point current calibration: CAL_I sets the gain (in A_I), and
	// CAL_I_OFFSET_mA adds a fixed offset. The offset ramps in from 0 mA to
	// CAL_I_OFFSET_FULL_mA, so a disconnected load still reads ~0 mA.
	uint16_t i_rms_mA =
	i_rms_raw_mA;

	if (i_rms_raw_mA > 0)
	{
		uint16_t ramp =
		(i_rms_raw_mA < CAL_I_OFFSET_FULL_mA)
		?
		i_rms_raw_mA
		:
		CAL_I_OFFSET_FULL_mA;

		i_rms_mA =
		(uint16_t)(
		i_rms_raw_mA +
		(
		(uint32_t)CAL_I_OFFSET_mA_X10 *
		ramp /
		CAL_I_OFFSET_FULL_mA +
		5UL
		) /
		10UL
		);
	}

	int64_t p_mean =
	p_sum /
	(int64_t)n;

	uint32_t p_raw;

	// P should never be negative on a passive load. With R4 on GND a
	// negative P means the shunt correction is too small (raise CAL_C);
	// otherwise the current sense is wired the other way round.
	power_data.p_negative =
	(p_mean < 0);

	if (p_mean < 0)
	{
		p_raw =
		(uint32_t)(
		-p_mean
		);
	}
	else
	{
		p_raw =
		(uint32_t)p_mean;
	}

	// Scale P by the same current correction so PF stays unchanged
	if (i_rms_raw_mA > 0)
	{
		p_raw =
		(uint32_t)(
		(
		(uint64_t)p_raw *
		i_rms_mA
		) /
		i_rms_raw_mA
		);
	}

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

	// Q = sqrt(S^2 - P^2) in cW: fits in uint32, much faster than 64-bit
	uint16_t q_cW = 0;

	if (s_cW > p_cW)
	{
		q_cW =
		isqrt32(
		(uint32_t)s_cW * s_cW -
		(uint32_t)p_cW * p_cW
		);
	}

	int32_t theta_millideg =
	phase_sum_millideg /
	(int32_t)cycle_count;

	#if VSENSE_R4_TO_GND
	// The raw V samples cross zero at V_m, not V_load, so the zero-crossing
	// phase is off. Use PF instead (magnitude only).
	theta_millideg =
	(int32_t)(
	acosf(pf_milli / 1000.0f) *
	57295.78f +
	0.5f
	);
	#endif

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

	// Real mains cycles since the last update (counted in INT0).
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

	#if VPEAK_FROM_RMS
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
	(uint16_t)(
	i_rms_raw_mA
	?
	(uint32_t)i_peak_max *
	i_rms_mA /
	i_rms_raw_mA
	:
	i_peak_max
	);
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

	if (power_data.p_negative)
	{
		#if VSENSE_R4_TO_GND
		usart_transmit_array(
		"P < 0 (shown as positive): shunt correction too small, raise CAL_C\r\n"
		);
		#else
		usart_transmit_array(
		"P < 0 (shown as positive): current sense polarity reversed\r\n"
		);
		#endif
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

	uint32_t magnitude =
	(uint32_t)theta_millideg;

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