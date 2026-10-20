/*
 * display.c
 *
 * Created: 1/10/2026 10:13:53 pm
 * Author: fbrad
 */
 
#include <avr/io.h>
#include <avr/interrupt.h>
 
#include "display.h"
#include "config.h"
#include "usart.h"
 
// Display dimming: each digit is lit for 1 slot, then the display stays
// dark for (DISPLAY_DIM_DIV - 1) slots. Display current is roughly
// 1 / DISPLAY_DIM_DIV of full brightness.
//   1 = full brightness (old behaviour)
//   2 = ~50 %   3 = ~33 %   4 = ~25 %
// Timer2 runs at 2 MHz / 8 / 78 = ~3205 slots per second, so each digit
// refreshes at 3205 / (4 x DIV): ~267 Hz at DIV 3, ~200 Hz at DIV 4.
// Keep it at 4 or below, or the display starts to flicker.
#ifndef DISPLAY_DIM_DIV
#define DISPLAY_DIM_DIV 3
#endif
 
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
 
 
//---- Pause display ----
void display_pause(void)
{
	TIMSK2 &=
		~(1 << OCIE2A);
 
	PORTD |=
		digit_masks[0] |
		digit_masks[1] |
		digit_masks[2] |
		digit_masks[3];
}
 
 
//---- Resume display ----
void display_resume(void)
{
	TIFR2 =
		(1 << OCF2A);
 
	TIMSK2 |=
		(1 << OCIE2A);
}
 
 
//---- Initialize display ----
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
 
 
//---- Shift segment byte ----
static void shift_byte(uint8_t pattern)
{
	// Test the top bit and shift the byte: (1 << bit) with a variable
	// bit compiles to a slow shift loop on AVR.
	for (
		uint8_t i = 0;
		i < 8;
		i++
	)
	{
		if (pattern & 0x80)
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
 
		pattern <<= 1;
	}
 
	PORTC |=
		(1 << SH_ST_PIN);
 
	PORTC &=
		~(1 << SH_ST_PIN);
}
 
 
//---- Set display as xxxx ----
void display_set_number(
	uint16_t value,
	uint8_t decimals
)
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
 
	// Blank leading zeros left of the units digit (fewer lit segments,
	// less current). The units digit always stays lit, so 0.50 shows
	// as "0.50", and 250 mA shows as " 250".
	uint8_t units =
		3 - decimals;
 
	if (d0 == 0 && units > 0)
	{
		p0 =
			0x00;
 
		if (d1 == 0 && units > 1)
		{
			p1 =
				0x00;
 
			if (d2 == 0 && units > 2)
			{
				p2 =
					0x00;
			}
		}
	}
 
	if (decimals == 1)
	{
		p2 |=
			0x80;
	}
	else if (decimals == 2)
	{
		p1 |=
			0x80;
	}
	else if (decimals == 3)
	{
		p0 |=
			0x80;
	}
 
	uint8_t timer2_was_enabled =
		TIMSK2 &
		(1 << OCIE2A);
 
	TIMSK2 &=
		~(1 << OCIE2A);
 
	display_patterns[0] =
		p0;
 
	display_patterns[1] =
		p1;
 
	display_patterns[2] =
		p2;
 
	display_patterns[3] =
		p3;
 
	if (timer2_was_enabled)
	{
		TIMSK2 |=
			(1 << OCIE2A);
	}
}
 
 
//---- Initialize display timer ----
void display_timer2_init(void)
{
	TCCR2A =
		(1 << WGM21);
 
	// clk/8 (was clk/64): 2 MHz / 8 / (77 + 1) = ~3205 slots per second.
	// The faster rate leaves room for the dark slots without flicker.
	TCCR2B =
		(1 << CS21);
 
	OCR2A =
		77;
 
	TCNT2 =
		0;
 
	TIFR2 =
		(1 << OCF2A);
 
	TIMSK2 |=
		(1 << OCIE2A);
}
 
 
//---- Multiplex display digit ----
// ISR_NOBLOCK re-enables interrupts straight away, so INT0 (the
// capture trigger) and the sampling ISRs can interrupt the display
// instead of waiting for it. At 500 Hz, 1 degree is only 5.6 us.
ISR(TIMER2_COMPA_vect, ISR_NOBLOCK)
{
	static uint8_t slot = 0;
 
	// All digits off first (dark slot, and no ghosting on a digit change)
	PORTD |=
		digit_masks[0] |
		digit_masks[1] |
		digit_masks[2] |
		digit_masks[3];
 
	if (slot == 0)
	{
		shift_byte(
			display_patterns[digit_index]
		);
 
		PORTD &=
			~digit_masks[digit_index];
 
		digit_index++;
 
		if (digit_index >= 4)
		{
			digit_index = 0;
		}
	}
 
	slot++;
 
	if (slot >= DISPLAY_DIM_DIV)
	{
		slot = 0;
	}
}
 
 
 
 
 
//---- Show next value: Vrms, I peak, P (spec) ----
void display_next_value(void)
{
	static uint8_t display_mode = 0;
 
 
	switch (display_mode)
	{
		case 0:
 
			// Vrms as xx.xx V
			display_set_number(
				power_data.voltage_rms_cV,
				2
			);
 
			break;
 
		case 1:
 
			// Spec asks for current in mA peak, not rms
			display_set_number(
				power_data.current_peak_mA,
				0
			);
 
			break;
 
		case 2:
 
			// Real power as xx.xx W
			display_set_number(
				power_data.real_power_cW,
				2
			);
 
			break;
	}
 
	display_mode++;
 
	if (display_mode >= 3)
	{
		display_mode = 0;
	}
}
 