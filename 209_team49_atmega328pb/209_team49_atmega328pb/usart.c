#include <avr/io.h>
#include <avr/interrupt.h>
#include <math.h>
#include <string.h>

#include "usart.h"
#include "adc.h"
#include "config.h"

static int32_t A_V;
static int32_t A_I;
static int32_t V_OFFSET;
static int32_t I_OFFSET;


static int64_t v_sq_sum = 0;
static int64_t i_sq_sum = 0;
static int64_t p_sum = 0;

static uint16_t v_peak_max = 0;
static uint16_t i_peak_max = 0;

static uint16_t cycle_count = 0;

static uint32_t freq_counts_sum = 0;

PowerData power_data;

volatile uint8_t power_result_ready = 0;

volatile char tx_buffer[TX_BUFFER_SIZE];

volatile uint8_t tx_head = 0;
volatile uint8_t tx_tail = 0;

static volatile uint8_t usart_is_paused = 0;


void compute_constants(void)
{
	float V_DC_BIAS =
	((float)bias_raw * ADC_REF) /
	ADC_MAX;


	// =====================================================
	// VOLTAGE
	// =====================================================

	// Input voltage divider inverse:
	//
	// Vin = Vsense * (Ra + Rb) / Rb
	//
	float voltage_divider_inverse =
	(Ra + Rb) / Rb;


	// U3B amplifies the AC voltage by:
	//
	// Gain = RV_FB / RV_IN
	//
	// Therefore firmware must divide by this gain:
	//
	float voltage_opamp_inverse =
	RV_IN / RV_FB;


	float factor_V =
	(ADC_REF / ADC_MAX) *
	voltage_divider_inverse *
	voltage_opamp_inverse *
	100.0f;


	A_V =
	(int32_t)(
	factor_V *
	A_SCALE +
	0.5f
	);


	// ADC bias converted through the SAME scaling.
	float v_off =
	V_DC_BIAS *
	voltage_divider_inverse *
	voltage_opamp_inverse *
	100.0f;


	V_OFFSET =
	(int32_t)(
	v_off *
	A_SCALE +
	0.5f
	);



	// =====================================================
	// CURRENT
	// =====================================================

	// U3A gain:
	//
	// Gain = RI_FB / RI_IN
	//
	// Vshunt = Vmeas * RI_IN / RI_FB
	//
	// I = Vshunt / Rs
	//
	float current_opamp_inverse =
	RI_IN / RI_FB;


	float factor_I =
	(ADC_REF / ADC_MAX) *
	current_opamp_inverse *
	(1.0f / Rs) *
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
	1000.0f;


	I_OFFSET =
	(int32_t)(
	i_off *
	A_SCALE +
	0.5f
	);
}

// ===== USART INITIALIZATION =====
// Sets 9600 baud 8N1 transmission and clears the software buffer.
void usart_int(void)
{
	uint16_t ubrr =
	(uint16_t)BAUD_PRESCALE;


	UBRR0H =
	(uint8_t)(ubrr >> 8);


	UBRR0L =
	(uint8_t)ubrr;


	UCSR0B =
	(1 << TXEN0);


	UCSR0C =
	(1 << UCSZ01) |
	(1 << UCSZ00);


	tx_head = 0;

	tx_tail = 0;

	usart_is_paused = 0;
}


// ===== UART PAUSE =====
// Prevents UART transmit interrupts from delaying waveform sampling.
void usart_pause(void)
{
	usart_is_paused = 1;

	UCSR0B &= ~(1 << UDRIE0);
}


// ===== UART RESUME =====
// Restarts the UART interrupt if buffered characters are waiting.
void usart_resume(void)
{
	usart_is_paused = 0;


	if (tx_head != tx_tail)
	{
		UCSR0B |= (1 << UDRIE0);
	}
}


// ===== BYTE TRANSMISSION =====
// Adds one character to the circular UART transmit buffer.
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


	tx_head = next;


	if (!usart_is_paused)
	{
		UCSR0B |= (1 << UDRIE0);
	}
}


// ===== STRING TRANSMISSION =====
// Queues every character in the supplied string for UART transmission.
void usart_transmit_array(char *msg)
{
	for (
	uint8_t i = 0;
	i < strlen(msg);
	i++
	)
	{
		usart_transmit_byte(msg[i]);
	}
}


// ===== UART DATA REGISTER INTERRUPT =====
// Moves the next queued character into the USART hardware register.
ISR(USART0_UDRE_vect)
{
	if (tx_head == tx_tail)
	{
		UCSR0B &= ~(1 << UDRIE0);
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


// ===== 32 BIT INTEGER SQUARE ROOT =====
// Calculates the integer square root of a 32-bit unsigned value.
static uint16_t isqrt32(uint32_t n)
{
	if (n == 0)
	{
		return 0;
	}


	uint32_t x = n;

	uint32_t y =
	(x + 1) / 2;


	while (y < x)
	{
		x = y;

		y =
		(x + n / x) /
		2;
	}


	return (uint16_t)x;
}


// ===== 64 BIT INTEGER SQUARE ROOT =====
// Calculates the integer square root required for high-precision reactive power.
static uint32_t isqrt64(uint64_t n)
{
	if (n == 0)
	{
		return 0;
	}


	uint64_t x = n;

	uint64_t y =
	(x + 1) / 2;


	while (y < x)
	{
		x = y;

		y =
		(x + n / x) /
		2;
	}


	return (uint32_t)x;
}


// ===== SAMPLE PROCESSING =====
// Converts each ADC pair into physical units and accumulates RMS/power terms.
void process_adc_samples(void)
{
	uint16_t v_peak_cycle = 0;
	uint16_t i_peak_cycle = 0;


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
			v_peak_cycle = av;
		}


		if (ai > i_peak_cycle)
		{
			i_peak_cycle = ai;
		}


		v_sq_sum +=
		(int32_t)v_cV *
		v_cV;


		i_sq_sum +=
		(int32_t)i_mA *
		i_mA;


		p_sum +=
		(int32_t)v_cV *
		i_mA;
	}


	if (v_peak_cycle > v_peak_max)
	{
		v_peak_max = v_peak_cycle;
	}


	if (i_peak_cycle > i_peak_max)
	{
		i_peak_max = i_peak_cycle;
	}


	cycle_count++;
}


// ===== RESULT AVERAGING =====
// Calculates final RMS, P, S, Q, PF, phase, and frequency values.
// ===== RESULT AVERAGING =====
// Calculates final RMS, P, S, Q, PF, phase, and frequency values.
void average_and_store(void)
{
	if (cycle_count < CYCLES_TO_AVERAGE)
	{
		return;
	}


	uint16_t n =
	(uint16_t)(
	SAMPLES_PER_CHANNEL *
	CYCLES_TO_AVERAGE
	);


	// IMPORTANT:
	// Divide the 64-bit accumulated sums FIRST,
	// then convert the averaged result to uint32_t.
	uint32_t v_mean_sq =
	(uint32_t)(v_sq_sum / n);

	uint32_t i_mean_sq =
	(uint32_t)(i_sq_sum / n);


	uint16_t v_rms_cV =
	isqrt32(v_mean_sq);


	uint16_t i_rms_mA =
	isqrt32(i_mean_sq);


	// Keep power signed until after averaging.
	int64_t p_mean =
	p_sum / n;


	uint32_t p_raw;

	if (p_mean < 0)
	{
		p_raw =
		(uint32_t)(-p_mean);
	}
	else
	{
		p_raw =
		(uint32_t)p_mean;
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


	// ===== POWER FACTOR =====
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
		pf_micro = 1000000UL;
	}


	uint16_t pf_milli =
	(uint16_t)(
	(pf_micro + 500UL) /
	1000UL
	);


	if (pf_milli > 1000)
	{
		pf_milli = 1000;
	}


	// ===== REACTIVE POWER =====
	uint32_t q_raw = 0;


	if (s_raw > p_raw)
	{
		uint64_t s2_raw =
		(uint64_t)s_raw *
		(uint64_t)s_raw;


		uint64_t p2_raw =
		(uint64_t)p_raw *
		(uint64_t)p_raw;


		q_raw =
		isqrt64(
		s2_raw -
		p2_raw
		);
	}


	uint16_t q_cW =
	(uint16_t)(
	(q_raw + 500UL) /
	1000UL
	);


	// ===== PHASE ANGLE =====
	uint32_t theta_millideg = 0;


	if (pf_micro <= 1000000UL)
	{
		float pf =
		(float)pf_micro /
		1000000.0f;


		float theta =
		acosf(pf) *
		(180.0f / M_PI) *
		1000.0f;


		theta_millideg =
		(uint32_t)(
		theta + 0.5f
		);


		if (theta_millideg > PHASE_OFFSET_MDEG)
		{
			theta_millideg -= PHASE_OFFSET_MDEG;
		}
		else
		{
			theta_millideg = 0;
		}
	}


	// ===== FREQUENCY =====
	if (freq_ready)
	{
		freq_counts_sum = 0;


		for (
		uint8_t i = 0;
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
		}


		freq_ready = 0;

		timer0_start();
	}


	// ===== STORE RESULTS =====
	power_data.voltage_rms_cV =
	v_rms_cV;


	power_data.voltage_peak_cV =
	v_peak_max;


	power_data.current_rms_mA =
	i_rms_mA;


	power_data.current_peak_mA =
	i_peak_max;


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


	// ===== RESET ACCUMULATORS =====
	v_sq_sum = 0;

	i_sq_sum = 0;

	p_sum = 0;

	v_peak_max = 0;

	i_peak_max = 0;

	cycle_count = 0;


	power_result_ready = 1;
}

// ===== MAIN PROCESSING =====
// Processes newly captured ADC buffers and updates accumulated results.
void main_processing(void)
{
	if (samples_ready)
	{
		process_adc_samples();

		samples_ready = 0;

		average_and_store();
	}
}


// ===== RESULT TRANSMISSION =====
// Queues the full power measurement report for UART output.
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


	usart_transmit_array("\r\n");
}


// ===== VOLTAGE TRANSMISSION =====
// Formats a centivolt value as a decimal voltage string.
void usart_transmit_voltage(uint16_t voltage_cV, char *label)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	uint16_t tens =
	(voltage_cV / 1000) %
	10;


	if (tens != 0)
	{
		usart_transmit_byte(
		'0' + tens
		);
	}


	usart_transmit_byte(
	'0' +
	(voltage_cV / 100) %
	10
	);


	usart_transmit_byte('.');


	usart_transmit_byte(
	'0' +
	(voltage_cV / 10) %
	10
	);


	usart_transmit_byte(
	'0' +
	voltage_cV %
	10
	);


	usart_transmit_byte('V');


	usart_transmit_array("\r\n");
}


// ===== CURRENT TRANSMISSION =====
// Formats a milliamp value for UART display.
void usart_transmit_current(uint16_t current_mA, char *label)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	if (current_mA >= 1000)
	{
		usart_transmit_byte(
		'0' +
		(current_mA / 1000) %
		10
		);


		usart_transmit_byte(',');
	}


	usart_transmit_byte(
	'0' +
	(current_mA / 100) %
	10
	);


	usart_transmit_byte(
	'0' +
	(current_mA / 10) %
	10
	);


	usart_transmit_byte(
	'0' +
	current_mA %
	10
	);


	usart_transmit_array("mA\r\n");
}


// ===== POWER TRANSMISSION =====
// Formats centiwatts using the requested W, VA, or VAR unit.
void usart_transmit_power_unit(
uint16_t power_cW,
char *unit,
char *label
)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	uint16_t tens =
	(power_cW / 1000) %
	10;


	if (tens != 0)
	{
		usart_transmit_byte(
		'0' + tens
		);
	}


	usart_transmit_byte(
	'0' +
	(power_cW / 100) %
	10
	);


	usart_transmit_byte('.');


	usart_transmit_byte(
	'0' +
	(power_cW / 10) %
	10
	);


	usart_transmit_byte(
	'0' +
	power_cW %
	10
	);


	usart_transmit_array(unit);

	usart_transmit_array("\r\n");
}


// ===== FREQUENCY TRANSMISSION =====
// Formats frequency stored in tenths of a hertz.
void usart_transmit_frequency(uint16_t freq_tenthz, char *label)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	usart_transmit_byte(
	'0' +
	(freq_tenthz / 1000) %
	10
	);


	usart_transmit_byte(
	'0' +
	(freq_tenthz / 100) %
	10
	);


	usart_transmit_byte(
	'0' +
	(freq_tenthz / 10) %
	10
	);


	usart_transmit_byte('.');


	usart_transmit_byte(
	'0' +
	freq_tenthz %
	10
	);


	usart_transmit_array("Hz\r\n");
}


// ===== POWER FACTOR TRANSMISSION =====
// Formats the stored three-decimal power factor.
void usart_transmit_pf(uint16_t pf_milli, char *label)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	usart_transmit_byte(
	'0' +
	(pf_milli / 1000) %
	10
	);


	usart_transmit_byte('.');


	usart_transmit_byte(
	'0' +
	(pf_milli / 100) %
	10
	);


	usart_transmit_byte(
	'0' +
	(pf_milli / 10) %
	10
	);


	usart_transmit_byte(
	'0' +
	pf_milli %
	10
	);


	usart_transmit_array("\r\n");
}


// ===== PHASE TRANSMISSION =====
// Formats the 32-bit millidegree phase value with two decimal places.
void usart_transmit_theta(uint32_t theta_millideg, char *label)
{
	usart_transmit_array(label);

	usart_transmit_array(": ");


	usart_transmit_byte(
	'0' +
	(theta_millideg / 10000UL) %
	10
	);


	usart_transmit_byte(
	'0' +
	(theta_millideg / 1000UL) %
	10
	);


	usart_transmit_byte('.');


	usart_transmit_byte(
	'0' +
	(theta_millideg / 100UL) %
	10
	);


	usart_transmit_byte(
	'0' +
	(theta_millideg / 10UL) %
	10
	);


	usart_transmit_array("deg\r\n");
}