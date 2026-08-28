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
#define delay1s _delay_ms(1000)
#define F_CPU 2000000UL     
#define baud_rate 9600
#define BAUD_PRESCALE (((F_CPU / (baud_rate * 16UL))) - 1)
#define   RMSVoltage     14.5
#define   PeakCurrent    125
#define   Power          1.60

int main(void)
{
	uint16_t ubrr_rate = (uint16_t)BAUD_PRESCALE;
	usart_int(ubrr_rate);
	
	while (1)
	{
		usart_transmit_voltage_rms(RMSVoltage);
		usart_transmit_peak_current(PeakCurrent);
		usart_transmit_power(Power);
		usart_transmit_array("\r\n");
		delay1s;
	}
}
