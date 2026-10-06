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
#include "usart.h"

volatile uint8_t display_show_dashes = 0;

static volatile uint8_t digit_index = 0;

static volatile uint8_t display_patterns[4] =
{
	0x3F,
	0x3F,
	0x3F,
	0x3F
};

static const uint8_t seg_pattern[10] =
{
	0x3F,
	0x06,
	0x5B,
	0x4F,
	0x66,
	0x6D,
	0x7D,
	0x07,
	0x7F,
	0x6F
};

static const uint8_t digit_masks[4] =
{
	(1 << DS1_PIN),
	(1 << DS2_PIN),
	(1 << DS3_PIN),
	(1 << DS4_PIN)
};

void display_pause(void)
{
	// Disable display multiplex ISR
	TIMSK2 &= ~(1 << OCIE2A);

	// Turn ALL digits off
	PORTD |=
	digit_masks[0] |
	digit_masks[1] |
	digit_masks[2] |
	digit_masks[3];
}


void display_resume(void)
{
	// Clear any pending Timer2 compare flag
	TIFR2 = (1 << OCF2A);

	// Resume display multiplexing
	TIMSK2 |= (1 << OCIE2A);
}

// ===== DISPLAY INITIALIZATION =====
// Sets all display control pins as outputs and initially disables every digit.
void display_init(void)
{
	DDRC |=
	(1 << SH_CP_PIN) |
	(1 << SH_DS_PIN) |
	(1 << SH_ST_PIN);


	DDRD |=
	digit_masks[0] |
	digit_masks[1] |
	digit_masks[2] |
	digit_masks[3];


	PORTD |=
	digit_masks[0] |
	digit_masks[1] |
	digit_masks[2] |
	digit_masks[3];


	PORTC &= ~(
	(1 << SH_CP_PIN) |
	(1 << SH_ST_PIN)
	);
}


// ===== SHIFT BYTE =====
// Sends one precomputed segment pattern to the display shift register.
static void shift_byte(uint8_t pattern)
{
	for (
	int8_t bit = 7;
	bit >= 0;
	bit--
	)
	{
		if (pattern & (1 << bit))
		{
			PORTC |=
			(1 << SH_DS_PIN);
		}
		else
		{
			PORTC &=
			~(1 << SH_DS_PIN);
		}


		PORTC |=
		(1 << SH_CP_PIN);


		PORTC &=
		~(1 << SH_CP_PIN);
	}


	PORTC |=
	(1 << SH_ST_PIN);


	PORTC &=
	~(1 << SH_ST_PIN);
}


// ===== DISPLAY NUMBER =====
// Precomputes all digit and decimal-point patterns outside the Timer2 ISR.
void display_set_number(uint16_t value, uint8_t decimals)
{
	uint8_t d0 =
	(value / 1000) %
	10;


	uint8_t d1 =
	(value / 100) %
	10;


	uint8_t d2 =
	(value / 10) %
	10;


	uint8_t d3 =
	value %
	10;


	uint8_t p0 =
	seg_pattern[d0];


	uint8_t p1 =
	seg_pattern[d1];


	uint8_t p2 =
	seg_pattern[d2];


	uint8_t p3 =
	seg_pattern[d3];


	if (decimals == 1)
	{
		p2 |= 0x80;
	}
	else if (decimals == 2)
	{
		p1 |= 0x80;
	}
	else if (decimals == 3)
	{
		p0 |= 0x80;
	}


	uint8_t timer2_was_enabled =
	TIMSK2 &
	(1 << OCIE2A);


	TIMSK2 &=
	~(1 << OCIE2A);


	display_patterns[0] = p0;

	display_patterns[1] = p1;

	display_patterns[2] = p2;

	display_patterns[3] = p3;


	if (timer2_was_enabled)
	{
		TIMSK2 |=
		(1 << OCIE2A);
	}


	display_show_dashes = 0;
}


// ===== DISPLAY TIMER INITIALIZATION =====
// Runs the multiplex interrupt at approximately 200 Hz.
void display_timer2_init(void)
{
	TCCR2A =
	(1 << WGM21);


	TCCR2B = 0;


	TCCR2B |=
	(1 << CS22);


	OCR2A = 155;


	TCNT2 = 0;


	TIFR2 =
	(1 << OCF2A);


	TIMSK2 |=
	(1 << OCIE2A);
}


// ===== DISPLAY MULTIPLEX INTERRUPT =====
// Refreshes one digit using its already prepared segment pattern.
ISR(TIMER2_COMPA_vect)
{
	PORTD |=
	digit_masks[0] |
	digit_masks[1] |
	digit_masks[2] |
	digit_masks[3];


	uint8_t pattern;


	if (display_show_dashes)
	{
		pattern = 0x40;
	}
	else
	{
		pattern =
		display_patterns[digit_index];
	}


	shift_byte(pattern);


	PORTD &=
	~digit_masks[digit_index];


	digit_index++;


	if (digit_index >= 4)
	{
		digit_index = 0;
	}
}


// ===== NEXT DISPLAY VALUE =====
// Selects the next measurement to show on the four-digit display.
void display_next_value(void)
{
	static uint8_t display_mode = 0;


	switch (display_mode)
	{
		case 0:

		display_set_number(
		power_data.voltage_rms_cV,
		2
		);

		break;


		case 1:

		display_set_number(
		power_data.current_rms_mA,
		0
		);

		break;


		case 2:

		display_set_number(
		power_data.real_power_cW,
		2
		);

		break;


		case 3:

		display_set_number(
		(uint16_t)(
		power_data.theta_millideg /
		10UL
		),
		2
		);

		break;
	}


	display_mode++;


	if (display_mode >= 4)
	{
		display_mode = 0;
	}
}