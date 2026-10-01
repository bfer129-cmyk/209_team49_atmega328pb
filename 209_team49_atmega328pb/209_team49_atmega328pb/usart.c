/*
 * usart.c
 *
 * Integer-math power processing with runtime-computed constants.
 *
 * Units:
 *   Voltage: cV   (centivolts,  1 cV = 0.01 V)
 *   Current: mA   (milliamps,   1 mA = 0.001 A)
 *   Power:   cW   (centiwatts,  1 cW = 0.01 W)
 */

#include <avr/io.h>
#include <math.h>
#include "usart.h"
#include "adc.h"
#include "config.h"
#include "display.h"


// ===== RUNTIME-COMPUTED CONSTANTS =====
static int32_t A_V;
static int32_t A_I;
static int32_t V_OFFSET;
static int32_t I_OFFSET;

// ===== ACCUMULATORS =====
static int32_t  v_sq_sum    = 0;
static int32_t  i_sq_sum    = 0;
static int32_t  p_sum       = 0;
static uint16_t v_peak_max  = 0;
static uint16_t i_peak_max  = 0;
static uint16_t cycle_count = 0;
static uint32_t freq_counts_sum = 0;

// ===== POWER DATA =====
PowerData power_data;
volatile uint8_t power_result_ready = 0;

// ===== TX RING BUFFER =====
volatile char    tx_buffer[TX_BUFFER_SIZE];
volatile uint8_t tx_head = 0;
volatile uint8_t tx_tail = 0;

// ===== COMPUTE CONSTANTS =====
void compute_constants(void) {
    float V_DC_BIAS = ((float)bias_raw * ADC_REF) / ADC_MAX;

    // -- Voltage --
    float factor_V = (ADC_REF / ADC_MAX) * ((Ra + Rb) / Rb) * 100.0f;
    A_V = (int32_t)(factor_V * A_SCALE + 0.5f);

    float v_off = ((Ra + Rb) / Rb) * 100.0f * V_DC_BIAS;
    V_OFFSET = (int32_t)(v_off * A_SCALE + 0.5f);

    // -- Current --
    float factor_I = (ADC_REF / ADC_MAX) * (R1 / (R2 * Rs)) * 1000.0f;
    A_I = (int32_t)(factor_I * A_SCALE + 0.5f);

    float i_off = (R1 / (R2 * Rs)) * 1000.0f * V_DC_BIAS;
    I_OFFSET = (int32_t)(i_off * A_SCALE + 0.5f);
}

// ===== USART =====
void usart_int(void) {
	uint16_t ubrr = (uint16_t)BAUD_PRESCALE;
	UBRR0H = (uint8_t)(ubrr >> 8);
	UBRR0L = (uint8_t)(ubrr);
	UCSR0B = (1 << TXEN0);        // TX enable; UDRIE off for now
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
	tx_head = 0;
	tx_tail = 0;
}

void usart_transmit_byte(char character) {
	uint8_t next = (tx_head + 1) % TX_BUFFER_SIZE;

	// Wait if buffer is full
	while (next == tx_tail) {}

	tx_buffer[tx_head] = character;
	tx_head = next;

	// Enable UDRE interrupt to start feeding the UART
	UCSR0B |= (1 << UDRIE0);
}

void usart_transmit_array(char* msg) {
    for (uint8_t i = 0; i < strlen(msg); i++) {
        usart_transmit_byte(msg[i]);
    }
}

ISR(USART0_UDRE_vect) {
	if (tx_head == tx_tail) {
		UCSR0B &= ~(1 << UDRIE0);
		} else {
		UDR0 = tx_buffer[tx_tail];
		tx_tail = (tx_tail + 1) % TX_BUFFER_SIZE;
	}
}
// ===== INTEGER SQUARE ROOT =====
static uint16_t isqrt32(uint32_t n) {
    if (n == 0) return 0;
    uint32_t x = n;
    uint32_t y = (x + 1) / 2;
    while (y < x) {
        x = y;
        y = (x + n / x) / 2;
    }
    return (uint16_t)x;
}

// ===== CONVERT + ACCUMULATE =====
void process_adc_samples(void) {
    uint16_t v_peak_cycle = 0;
    uint16_t i_peak_cycle = 0;

    for (uint8_t i = 0; i < SAMPLES_PER_CHANNEL; i++) {
        int16_t v_cV = (int16_t)(((int32_t)v_samples[i] * A_V - V_OFFSET) >> A_SHIFT);
        int16_t i_mA = (int16_t)(((int32_t)i_samples[i] * A_I - I_OFFSET) >> A_SHIFT);

        uint16_t av = (v_cV >= 0) ? (uint16_t)v_cV : (uint16_t)(-v_cV);
        uint16_t ai = (i_mA >= 0) ? (uint16_t)i_mA : (uint16_t)(-i_mA);
        if (av > v_peak_cycle) v_peak_cycle = av;
        if (ai > i_peak_cycle) i_peak_cycle = ai;

        v_sq_sum += (int32_t)v_cV * v_cV;
        i_sq_sum += (int32_t)i_mA * i_mA;
        p_sum    += (int32_t)v_cV * i_mA;
    }

    if (v_peak_cycle > v_peak_max) v_peak_max = v_peak_cycle;
    if (i_peak_cycle > i_peak_max) i_peak_max = i_peak_cycle;

    cycle_count++;
}

// ===== AVERAGE AND STORE =====
void average_and_store(void) {
	if (cycle_count < CYCLES_TO_AVERAGE) return;

	uint16_t n = (uint16_t)(SAMPLES_PER_CHANNEL * CYCLES_TO_AVERAGE);

	uint16_t v_rms_cV = isqrt32((uint32_t)v_sq_sum / n);
	uint16_t i_rms_mA = isqrt32((uint32_t)i_sq_sum / n);

	// Round to nearest cW
	uint16_t p_cW = (uint16_t)((((uint32_t)p_sum / n) + 500) / 1000);
	uint16_t s_cW = (uint16_t)((((uint32_t)v_rms_cV * i_rms_mA) + 500) / 1000);

	// PF
	uint16_t pf_milli = 0;
	if (s_cW > 0) pf_milli = (uint16_t)(((uint32_t)p_cW * 1000) / s_cW);
	if (pf_milli > 1000) pf_milli = 1000;

	// Q
	uint32_t s2 = (uint32_t)s_cW * s_cW;
	uint32_t p2 = (uint32_t)p_cW * p_cW;
	uint16_t q_cW = 0;
	if (s2 > p2) q_cW = isqrt32(s2 - p2);

	// ?
	uint16_t theta_millideg = 0;
	if (pf_milli > 0 && pf_milli <= 1000) {
		float pf = (float)pf_milli / 1000.0f;
		float theta = acos(pf) * (180.0f / M_PI) * 1000.0f;
		theta_millideg = (uint16_t)theta;
	}

	// Frequency
	if (freq_ready) {
		freq_counts_sum = 0;
		for (uint8_t i = 0; i < CYCLES_TO_AVERAGE; i++) {
			freq_counts_sum += freq_counts[i];
		}
		if (freq_counts_sum > 0) {
			power_data.average_freq = (uint16_t)
			((uint32_t)CYCLES_TO_AVERAGE * timer0_freq * 10 / freq_counts_sum);
		}
		freq_ready = 0;
		timer0_start();
	}

	// Store
	power_data.voltage_rms_cV    = v_rms_cV;
	power_data.voltage_peak_cV   = v_peak_max;
	power_data.current_rms_mA    = i_rms_mA;
	power_data.current_peak_mA   = i_peak_max;
	power_data.real_power_cW     = p_cW;
	power_data.apparent_power_cW = s_cW;
	power_data.reactive_power_cW = q_cW;
	power_data.power_factor_milli = pf_milli;
	power_data.theta_millideg    = theta_millideg;

	v_sq_sum = 0;
	i_sq_sum = 0;
	p_sum = 0;
	v_peak_max = 0;
	i_peak_max = 0;
	cycle_count = 0;

	power_result_ready = 1;
}

// ===== MAIN PROCESSING =====
void main_processing(void) {
    if (samples_ready) {
        process_adc_samples();
        samples_ready = 0;
        average_and_store();
    }
}

// ===== SEND POWER DATA =====
void send_power_data_simple(void) {
	usart_transmit_voltage(power_data.voltage_rms_cV,  "rV");
	usart_transmit_voltage(power_data.voltage_peak_cV, "pV");
	usart_transmit_current(power_data.current_rms_mA,  "rC");
	usart_transmit_current(power_data.current_peak_mA, "pC");
	usart_transmit_power_unit(power_data.real_power_cW,     "W",   "rP");
	usart_transmit_power_unit(power_data.apparent_power_cW, "VA",  "aP");
	usart_transmit_power_unit(power_data.reactive_power_cW, "VAR", "qP");
	usart_transmit_pf(power_data.power_factor_milli, "PF");
	usart_transmit_theta(power_data.theta_millideg, "th");
	usart_transmit_frequency(power_data.average_freq, "fq");
	usart_transmit_array("\r\n");
}

// ===== TRANSMIT: XX.XXV =====
void usart_transmit_voltage(uint16_t voltage_cV, char* label) {
    usart_transmit_array(label);
    usart_transmit_array(": ");

    uint16_t tens = (voltage_cV / 1000) % 10;
    if (tens != 0) usart_transmit_byte('0' + tens);

    usart_transmit_byte('0' + (voltage_cV / 100) % 10);
    usart_transmit_byte('.');
    usart_transmit_byte('0' + (voltage_cV / 10) % 10);
    usart_transmit_byte('0' + voltage_cV % 10);
    usart_transmit_byte('V');
    usart_transmit_array("\r\n");
}

// ===== TRANSMIT: XXXmA or X,XXXmA =====
void usart_transmit_current(uint16_t current_mA, char* label) {
    usart_transmit_array(label);
    usart_transmit_array(": ");

    if (current_mA >= 1000) {
        usart_transmit_byte('0' + (current_mA / 1000) % 10);
        usart_transmit_byte(',');
    }

    usart_transmit_byte('0' + (current_mA / 100) % 10);
    usart_transmit_byte('0' + (current_mA / 10) % 10);
    usart_transmit_byte('0' + current_mA % 10);
    usart_transmit_array("mA\r\n");
}

// ===== TRANSMIT: XX.XXW =====
void usart_transmit_power_unit(uint16_t power_cW, char* unit, char* label) {
    usart_transmit_array(label);
    usart_transmit_array(": ");

    uint16_t tens = (power_cW / 1000) % 10;
    if (tens != 0) usart_transmit_byte('0' + tens);
    usart_transmit_byte('0' + (power_cW / 100) % 10);
    usart_transmit_byte('.');
    usart_transmit_byte('0' + (power_cW / 10) % 10);
    usart_transmit_byte('0' + power_cW % 10);
    usart_transmit_array(unit);
    usart_transmit_array("\r\n");
}

// ===== TRANSMIT: XXX.XHz =====
void usart_transmit_frequency(uint16_t freq_tenthz, char* label) {
	usart_transmit_array(label);
	usart_transmit_array(": ");

	usart_transmit_byte('0' + (freq_tenthz / 1000) % 10);
	usart_transmit_byte('0' + (freq_tenthz / 100) % 10);
	usart_transmit_byte('0' + (freq_tenthz / 10) % 10);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + freq_tenthz % 10);
	usart_transmit_array("Hz\r\n");
}

void usart_transmit_pf(uint16_t pf_milli, char* label) {
	usart_transmit_array(label);
	usart_transmit_array(": ");

	usart_transmit_byte('0' + (pf_milli / 1000) % 10);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + (pf_milli / 100) % 10);
	usart_transmit_byte('0' + (pf_milli / 10) % 10);
	usart_transmit_byte('0' + pf_milli % 10);
	usart_transmit_array("\r\n");
}


void usart_transmit_theta(uint16_t theta_millideg, char* label) {
	usart_transmit_array(label);
	usart_transmit_array(": ");

	usart_transmit_byte('0' + (theta_millideg / 10000) % 10);
	usart_transmit_byte('0' + (theta_millideg / 1000) % 10);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + (theta_millideg / 100) % 10);
	usart_transmit_byte('0' + (theta_millideg / 10) % 10);
	usart_transmit_array("deg\r\n");
}

