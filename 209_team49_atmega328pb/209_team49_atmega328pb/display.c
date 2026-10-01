/*
 * display.c
 *
 * Created: 1/10/2026 10:13:53 pm
 *  Author: fbrad
 */ 

#include <avr/io.h>
#include <avr/interrupt.h>
#include "display.h"
#include "config.h"
#include "adc.h"
#include "usart.h"

volatile uint8_t display_show_dashes = 0;

// 7-segment patterns 0-9 (dp g f e d c b a)
static const uint8_t seg_pattern[10] = {
	0x3F, 0x06, 0x5B, 0x4F, 0x66,
	0x6D, 0x7D, 0x07, 0x7F, 0x6F
};

// Current number being displayed (0-9999)
volatile uint16_t display_value = 0;
volatile uint8_t  display_dp_mask = 0;

// Multiplexing state
static volatile uint8_t digit_index = 0;

// Digit select masks
static const uint8_t digit_masks[4] = {
	(1 << DS1_PIN),
	(1 << DS2_PIN),
	(1 << DS3_PIN),
	(1 << DS4_PIN)
};

// ===== INITIALIZATION =====
void display_init(void) {
	// Control pins as output
	DDRC |= (1 << SH_CP_PIN) | (1 << SH_DS_PIN) | (1 << SH_ST_PIN);
	
	// Digit select pins as output
	DDRD |= digit_masks[0] | digit_masks[1] | digit_masks[2] | digit_masks[3];
	
	// All digits off (high = off)
	PORTD |= digit_masks[0] | digit_masks[1] | digit_masks[2] | digit_masks[3];
	
	// Idle clock and latch low
	PORTC &= ~((1 << SH_CP_PIN) | (1 << SH_ST_PIN));
}

// ===== SHIFT OUT ONE BYTE =====
static void shift_byte(uint8_t pattern) {
	for (int8_t bit = 7; bit >= 0; bit--) {
		if (pattern & (1 << bit))
		PORTC |=  (1 << SH_DS_PIN);
		else
		PORTC &= ~(1 << SH_DS_PIN);
		
		// Pulse clock
		PORTC |=  (1 << SH_CP_PIN);
		PORTC &= ~(1 << SH_CP_PIN);
	}
	
	// Latch
	PORTC |=  (1 << SH_ST_PIN);
	PORTC &= ~(1 << SH_ST_PIN);
}

// ===== SET DISPLAYED NUMBER =====
void display_set_number(uint16_t value, uint8_t decimals) {
	display_value = value;
	display_show_dashes = 0;    // ? clears the dash flag
	
	// Compute DP mask
	display_dp_mask = 0;
	if (decimals >= 1) display_dp_mask |= (1 << (3 - decimals));
}

// ===== TIMER2 INITIALIZATION =====
void display_timer2_init(void) {
	// CTC mode
	TCCR2A = (1 << WGM21);
	TCCR2B = 0;
	
	// Prescaler 64: Timer2 clock = 2 MHz / 64 = 31,250 Hz
	TCCR2B |= (1 << CS22);
	
	// OCR2A for 200 Hz: 31,250 / 200 ? 1 = 155
	OCR2A = 155;
	
	// Enable compare match A
	TIMSK2 = (1 << OCIE2A);
	TCNT2 = 0;
}

// ===== TIMER2 ISR: MULTIPLEX DIGITS =====
ISR(TIMER2_COMPA_vect) {
	PORTD |= digit_masks[0] | digit_masks[1] | digit_masks[2] | digit_masks[3];
	
	uint8_t pattern;
	
	if (display_show_dashes) {
		pattern = 0x40;   // segment g only = dash
		} else {
		uint16_t v = display_value;
		uint8_t digit = 0;
		
		switch (digit_index) {
			case 0: digit = (v / 1000) % 10; break;
			case 1: digit = (v / 100)  % 10; break;
			case 2: digit = (v / 10)   % 10; break;
			case 3: digit =  v         % 10; break;
		}
		
		pattern = seg_pattern[digit];
		
		if (display_dp_mask & (1 << digit_index)) {
			pattern |= 0x80;
		}
	}
	
	shift_byte(pattern);
	PORTD &= ~digit_masks[digit_index];
	
	digit_index++;
	if (digit_index > 3) digit_index = 0;
}

// ===== SHOW NEXT VALUE =====
void display_next_value(void) {
	static uint8_t display_mode = 0;
	
	switch (display_mode) {
		case 0:
		display_set_number(power_data.voltage_rms_cV, 2);
		break;
		case 1:
		display_set_number(power_data.current_rms_mA, 0);
		break;
		case 2:
		display_set_number(power_data.real_power_cW, 2);
		break;
		case 3:
		display_set_number(power_data.theta_millideg / 10, 2);
		break;
	}
	
	display_mode = (display_mode + 1) % 4;
}