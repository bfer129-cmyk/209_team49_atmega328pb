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
void usart_transmit(char character);

#endif /* USART_H_ */