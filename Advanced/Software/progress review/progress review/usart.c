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

void usart_transmit_byte(char character){
	while (!(UCSR0A & (1 << UDRE0))) 
	{
	}
	UDR0 = character;
}

void usart_transmit_array(char* msg){
	//Loop through each byte in the array
	for (uint8_t i = 0; i < strlen(msg); i++){
		usart_transmit_byte(msg[i]); //Transmit each byte using uart_transmit_byte(char byte)
	}
}
void usart_transmit_voltage_rms(float RMSVoltage){
	usart_transmit_array("RMS Voltage is: ");

	uint16_t value = (uint16_t)(RMSVoltage * 10.0f + 0.5f);

	uint8_t tens = value / 100;
	uint8_t ones = (value / 10) % 10;
	uint8_t decimal = value % 10;

	usart_transmit_byte('0' + tens);
	usart_transmit_byte('0' + ones);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + decimal);
	usart_transmit_array("\r\n");

}

void usart_transmit_peak_current(float PeakCurrent){
	usart_transmit_array("Peak Current is: ");

	uint16_t current = (uint16_t)(PeakCurrent + 0.5f);

	uint8_t hundreds = current / 100;
	uint8_t tens = (current / 10) % 10;
	uint8_t ones = current % 10;

	usart_transmit_byte('0' + hundreds);
	usart_transmit_byte('0' + tens);
	usart_transmit_byte('0' + ones);
	usart_transmit_array("\r\n");

}

void usart_transmit_power(float Power){
	usart_transmit_array("Power is: ");

	uint16_t value = (uint16_t)(Power * 100.0f + 0.5f);

	uint8_t ones = value / 100;
	uint8_t decimal1 = (value / 10) % 10;
	uint8_t decimal2 = value % 10;

	usart_transmit_byte('0' + ones);
	usart_transmit_byte('.');
	usart_transmit_byte('0' + decimal1);
	usart_transmit_byte('0' + decimal2);
	usart_transmit_array("\r\n");

}
