/*/*
 * usart.h
 *
 * Created: 9/09/2026 2:47:57 pm
 *  Author: fbrad
 */

#ifndef USART_H
#define USART_H

#include <avr/io.h>
#include <stdint.h>
#include <string.h>

#include "config.h"

typedef struct
{
	uint16_t voltage_rms_cV;
	uint16_t voltage_peak_cV;

	uint16_t current_rms_mA;
	uint16_t current_peak_mA;

	uint16_t real_power_cW;
	uint16_t apparent_power_cW;
	uint16_t reactive_power_cW;

	uint16_t power_factor_milli;

	uint32_t theta_millideg;

	uint16_t average_freq;

} PowerData;

extern PowerData power_data;
extern volatile uint8_t power_result_ready;


// ===== CONSTANT CALCULATION =====
// Calculates fixed-point voltage/current conversion constants from the measured bias.
void compute_constants(void);


// ===== USART INITIALIZATION =====
// Configures the UART and clears its transmit ring buffer.
void usart_int(void);


// ===== UART PAUSE =====
// Temporarily disables the UART transmit interrupt during precise sampling.
void usart_pause(void);


// ===== UART RESUME =====
// Restarts buffered UART transmission after precise sampling finishes.
void usart_resume(void);


// ===== BYTE TRANSMISSION =====
// Places one character into the UART transmit ring buffer.
void usart_transmit_byte(char character);


// ===== STRING TRANSMISSION =====
// Queues a null-terminated string for UART transmission.
void usart_transmit_array(char *msg);


// ===== VOLTAGE TRANSMISSION =====
// Sends a voltage value formatted in volts.
void usart_transmit_voltage(uint16_t voltage_cV, char *label);


// ===== CURRENT TRANSMISSION =====
// Sends a current value formatted in milliamps.
void usart_transmit_current(uint16_t current_mA, char *label);


// ===== POWER TRANSMISSION =====
// Sends real, apparent, or reactive power with the selected unit.
void usart_transmit_power_unit(uint16_t power_cW, char *unit, char *label);


// ===== FREQUENCY TRANSMISSION =====
// Sends frequency using 0.1 Hz internal units.
void usart_transmit_frequency(uint16_t freq_tenthz, char *label);


// ===== POWER FACTOR TRANSMISSION =====
// Sends power factor with three displayed decimal places.
void usart_transmit_pf(uint16_t pf_milli, char *label);


// ===== PHASE TRANSMISSION =====
// Sends the phase angle stored in millidegrees.
void usart_transmit_theta(uint32_t theta_millideg, char *label);


// ===== MAIN PROCESSING =====
// Processes a completed voltage/current sample pair when available.
void main_processing(void);


// ===== SAMPLE PROCESSING =====
// Converts ADC buffers into voltage/current values and accumulates power data.
void process_adc_samples(void);


// ===== RESULT AVERAGING =====
// Produces RMS, power, PF, phase, and frequency after enough captures.
void average_and_store(void);


// ===== RESULT TRANSMISSION =====
// Sends the complete calculated measurement set over UART.
void send_power_data_simple(void);

#endif