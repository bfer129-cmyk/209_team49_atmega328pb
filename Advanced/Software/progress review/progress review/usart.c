/*
 * usart.c
 *
 * Created: 12/08/2026 12:32:52 pm
 *  Author: fbrad
 */ 

#include <avr/io.h>
#include "usart.h"

void usart_int(uint16_t ubrr){
	UBRR0H = (uint8_t)(ubrr>>8);
	UBRR0L = (uint8_t)(ubrr);
	UCSR0B = (1 << TXEN0);
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}

void usart_transmit(char character){
	while (!(UCSR0A & (1 << UDRE0))) 
	{
	}
	UDR0 = character;
}
