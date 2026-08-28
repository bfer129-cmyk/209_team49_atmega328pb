 /*
 * main.c
 *
 * Created: 12/08/2026 12:32:52 pm
 * Author: fbrad
 *
 * Description:
 * Initialises USART communication and periodically transmits
 * RMS voltage, peak current, and power measurements.
 */

/* Microcontroller clock frequency */
#define F_CPU 2000000UL

#include <avr/io.h>
#include <util/delay.h>
#include "usart.h"

/* Delay time used between measurement transmissions */
#define DELAY_1S _delay_ms(1000)

/* USART communication settings */
#define BAUD_RATE 9600
#define BAUD_PRESCALE (((F_CPU / (BAUD_RATE * 16UL))) - 1)

/* Measurement values to be transmitted */
#define RMSVoltage   14.5
#define PeakCurrent  125
#define Power        1.60


int main(void)
{
	/* Calculate the USART baud rate register value */
	uint16_t ubrr_rate = (uint16_t)BAUD_PRESCALE;

	/* Initialise USART communication */
	usart_int(ubrr_rate);
	
	/* Continuously transmit the measurement values */
	while (1)
	{
		/* Transmit RMS voltage measurement */
		usart_transmit_voltage_rms(RMSVoltage);

		/* Transmit peak current measurement */
		usart_transmit_peak_current(PeakCurrent);

		/* Transmit power measurement */
		usart_transmit_power(Power);

		/* Start a new line after each set of measurements */
		usart_transmit_array("\r\n");

		/* Wait one second before the next transmission */
		DELAY_1S;
	}
}