/*
 * main.c
 *
 * Created: 12/08/2026 12:32:52 pm
 *  Author: fbrad
 */ 

#include <avr/io.h>
#include <util/delay.h>
#include "usart.h"

#define delay500 _delay_ms(500)
#define F_CPU 2000000UL     
#define baud_rate 9600
#define BAUD_PRESCALE (((F_CPU / (baud_rate * 16UL))) - 1)
#define prime_ceiling 300

int main(void)
{
	uint16_t ubrr_rate = (uint16_t)BAUD_PRESCALE;
	usart_int(ubrr_rate);
	
	uint16_t number[prime_ceiling+1];
	for (uint16_t i = 0; i <= 300; i++) {
		number[i] = i;
	}
	number[1] = 0;
	
	for (uint16_t x = 2; x < prime_ceiling; x++) {
		if (number[x] == 0) {
			continue;
		}
		for (uint16_t y = x + 1; y < prime_ceiling; y++) {
			if (number[y] != 0 && number[y] % x == 0) {
				number[y] = 0;
			}
		}
	}
	
	uint16_t count = 0;
	for (uint16_t i = 0; i < 300; i++) {
		if (number[i] != 0) {
			count++;
		}
	}
	
	uint16_t prime_set[62];
	uint8_t n = 0;
	for (uint16_t i = 0; i < prime_ceiling; i++) {
		if (number[i] != 0) {
			prime_set[n] = number[i];
			n++;
		}
	}
	
	while (1)
	{
		for (uint16_t i = 0; i < count; i++)
		{
			uint8_t hundreths = (uint8_t)(prime_set[i]/100);
			usart_transmit(hundreths + '0');
			
			uint8_t tenths = (uint8_t)((prime_set[i] - hundreths*100)/10);
			usart_transmit(tenths + '0');
			
			uint8_t ones = (uint8_t)(prime_set[i] - hundreths*100 - tenths*10);
			usart_transmit(ones + '0');
			
			usart_transmit(',');
			usart_transmit(' ');
			delay500;
		}
	}
}
