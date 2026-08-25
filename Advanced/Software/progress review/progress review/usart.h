/*
 * usart.h
 *
 * Created: 12/08/2026 12:32:52 pm
 * Author: fbrad
 *
 * Description:
 * Contains the function declarations for USART communication.
 */

#ifndef USART_H_
#define USART_H_

#include <stdint.h>


/* Initialise USART communication with the specified baud rate */
void usart_int(uint16_t ubrr);

/* Transmit a single character through USART */
void usart_transmit_byte(char character);

/* Transmit a string of characters through USART */
void usart_transmit_array(char* msg);

/* Transmit RMS voltage measurement */
void usart_transmit_voltage_rms(float RMSVoltage);

/* Transmit peak current measurement */
void usart_transmit_peak_current(float PeakCurrent);

/* Transmit power measurement */
void usart_transmit_power(float Power);


#endif /* USART_H_ */