/*
 * usart.c
 *
 * Created: 12/08/2026 12:32:52 pm
 * Author: fbrad
 *
 * Description:
 * Contains functions for initialising USART communication and
 * transmitting characters, strings, and measurement values.
 */

#include <avr/io.h>
#include "usart.h"


/*
 * Initialise USART communication.
 *
 * Sets the baud rate, enables the transmitter, and configures
 * the USART for 8-bit data transmission.
 */
void usart_int(uint16_t ubrr)
{
	/* Set the USART baud rate register */
	UBRR0H = (uint8_t)(ubrr >> 8);
	UBRR0L = (uint8_t)(ubrr);

	/* Enable USART transmitter */
	UCSR0B = (1 << TXEN0);

	/* Configure USART for 8-bit data */
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}


/*
 * Transmit a single character through USART.
 *
 * Waits until the transmit buffer is empty before
 * sending the character.
 */
void usart_transmit_byte(char character)
{
	/* Wait until the transmit buffer is ready */
	while (!(UCSR0A & (1 << UDRE0)))
	{
	}

	/* Send the character */
	UDR0 = character;
}


/*
 * Transmit a string of characters through USART.
 *
 * Each character in the string is transmitted individually.
 */
void usart_transmit_array(char* msg)
{
	/* Loop through each character in the string */
	for (uint8_t i = 0; i < strlen(msg); i++)
	{
		/* Transmit the current character */
		usart_transmit_byte(msg[i]);
	}
}


/*
 * Transmit the RMS voltage measurement.
 *
 * The voltage is multiplied by 10 to preserve one decimal place,
 * then separated into individual digits for transmission.
 */
void usart_transmit_voltage_rms(float RMSVoltage)
{
	usart_transmit_array("RMS Voltage is: ");

	/* Convert voltage to an integer representing tenths */
	uint16_t value = (uint16_t)(RMSVoltage * 10.0f + 0.5f);

	/* Extract each digit from the value */
	uint8_t tens = value / 100;
	uint8_t ones = (value / 10) % 10;
	uint8_t decimal = value % 10;

	/* Convert each digit to its ASCII character and transmit it */
	usart_transmit_byte('0' + tens);
	usart_transmit_byte('0' + ones);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + decimal);

	/* Move to a new line */
	usart_transmit_array("\r\n");
}


/*
 * Transmit the peak current measurement.
 *
 * The value is rounded to the nearest whole number and
 * separated into hundreds, tens, and ones digits.
 */
void usart_transmit_peak_current(float PeakCurrent)
{
	usart_transmit_array("Peak Current is: ");

	/* Round the current value and convert it to an integer */
	uint16_t current = (uint16_t)(PeakCurrent + 0.5f);

	/* Extract each digit from the value */
	uint8_t hundreds = current / 100;
	uint8_t tens = (current / 10) % 10;
	uint8_t ones = current % 10;

	/* Convert each digit to its ASCII character and transmit it */
	usart_transmit_byte('0' + hundreds);
	usart_transmit_byte('0' + tens);
	usart_transmit_byte('0' + ones);

	/* Move to a new line */
	usart_transmit_array("\r\n");
}


/*
 * Transmit the power measurement.
 *
 * The power value is multiplied by 100 to preserve two decimal
 * places, then separated into individual digits for transmission.
 */
void usart_transmit_power(float Power)
{
	usart_transmit_array("Power is: ");

	/* Convert power to an integer representing hundredths */
	uint16_t value = (uint16_t)(Power * 100.0f + 0.5f);

	/* Extract the whole-number and decimal digits */
	uint8_t ones = value / 100;
	uint8_t decimal1 = (value / 10) % 10;
	uint8_t decimal2 = value % 10;

	/* Convert each digit to its ASCII character and transmit it */
	usart_transmit_byte('0' + ones);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + decimal1);
	usart_transmit_byte('0' + decimal2);

	/* Move to a new line */
	usart_transmit_array("\r\n");
}