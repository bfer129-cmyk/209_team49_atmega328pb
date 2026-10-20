/*
 * usart.h
 *
 * Created: 9/09/2026 2:47:57 pm
 * Author: fbrad
 */

#ifndef USART_H_
#define USART_H_

#include <avr/io.h>
#include <stdint.h>

#include "config.h"

typedef struct PowerData
{
	uint16_t voltage_rms_cV;
	uint16_t voltage_peak_cV;

	uint16_t current_rms_mA;
	uint16_t current_peak_mA;

	uint16_t real_power_cW;
	uint16_t apparent_power_cW;
	uint16_t reactive_power_cW;

	uint16_t power_factor_milli;

	int32_t theta_millideg;        // after correction, + = current lags

	int32_t zc_theta_millideg;     // zero-crossing phase (unsigned, raw)

	int16_t phase_raw_cdeg;        // P/Q phase before correction, 1/100 deg

	uint16_t average_freq;

	uint32_t energy_mWh;

	uint8_t p_negative;   // 1 if the averaged P came out negative

	// Real DC level of each channel minus the 2.5VB reading, 1/10 counts
	int16_t dc_v_tenths;
	int16_t dc_i_tenths;

} PowerData;

extern PowerData power_data;

extern volatile uint8_t power_result_ready;

void compute_constants(void);

void usart_int(void);

void usart_pause(void);

void usart_resume(void);

void usart_transmit_byte(char character);

void usart_transmit_array(char *msg);

void usart_transmit_voltage(
	uint16_t voltage_cV,
	char *label
);

void usart_transmit_current(
	uint16_t current_mA,
	char *label
);

void usart_transmit_power_unit(
	uint16_t power_cW,
	char *unit,
	char *label
);

void usart_transmit_frequency(
	uint16_t freq_tenthz,
	char *label
);

void usart_transmit_pf(
	uint16_t pf_milli,
	char *label
);

void usart_transmit_theta(
	int32_t theta_millideg,
	char *label
);

void usart_transmit_energy(
	uint32_t energy_mWh,
	char *label
);

void main_processing(void);

void process_adc_samples(void);

void average_and_store(void);

void send_power_data_simple(void);

void usart_transmit_samples(void);

#endif