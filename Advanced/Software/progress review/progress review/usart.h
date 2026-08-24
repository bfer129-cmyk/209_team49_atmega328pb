/*
 * usart.h
 *
 * Created: 12/08/2026 12:32:52 pm
 *  Author: fbrad
 */ 

#ifndef USART_H_
#define USART_H_

#include <stdint.h>

// Function prototypes (declarations)
void usart_int(uint16_t ubrr);
void usart_transmit_byte(char character);
void usart_transmit_array(char* msg);
void usart_transmit_voltage_rms(float RMSVoltage);
void usart_transmit_peak_current(float PeakCurrent);
void usart_transmit_power(float Power);

#endif /* USART_H_ */