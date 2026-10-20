/*
 * display.c
 *
 * Created: 1/10/2026 10:13:53 pm
 * Author: fbrad
 *
 * 4-digit multiplexed display through a 74HC595. Timer2 refreshes one
 * digit every 2.5 ms (100 Hz frame rate).
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "config.h"
#include "display.h"

#define SEG_BLANK 0x00
#define SEG_DP 0x80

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

#define ALL_DIGITS \
	((1 << DS1_PIN) | (1 << DS2_PIN) | (1 << DS3_PIN) | (1 << DS4_PIN))


//---- Initialize display ----
void display_init(void)
{
	DDRC |= (1 << SH_CP_PIN) | (1 << SH_DS_PIN) | (1 << SH_ST_PIN);

	DDRD |= ALL_DIGITS;

	// Digits off (active low)
	PORTD |= ALL_DIGITS;

	PORTC &= ~((1 << SH_CP_PIN) | (1 << SH_ST_PIN));
}


//---- Shift segment byte into the 595 and latch ----
static void shift_byte(uint8_t pattern)
{
	for (uint8_t i = 0; i < 8; i++)
	{
		if (pattern & 0x80)
		{
			PORTC |= (1 << SH_DS_PIN);
		}
		else
		{
			PORTC &= ~(1 << SH_DS_PIN);
		}

		PORTC |= (1 << SH_CP_PIN);
		PORTC &= ~(1 << SH_CP_PIN);

		pattern <<= 1;
	}

	PORTC |= (1 << SH_ST_PIN);
	PORTC &= ~(1 << SH_ST_PIN);
}


//---- Set display as xxxx with a decimal point ----
void display_set_number(uint16_t value, uint8_t decimals)
{
	if (value > 9999)
	{
		value = 9999;
	}

	uint8_t d[4];

	d[0] = (uint8_t)((value / 1000) % 10);
	d[1] = (uint8_t)((value / 100) % 10);
	d[2] = (uint8_t)((value / 10) % 10);
	d[3] = (uint8_t)(value % 10);

	uint8_t p[4];

	for (uint8_t k = 0; k < 4; k++)
	{
		p[k] = seg_pattern[d[k]];
	}

	// Blank leading zeros, but keep the digit before the decimal point
	uint8_t first_kept = (decimals < 3) ? (uint8_t)(3 - decimals) : 0;

	for (uint8_t k = 0; (k < first_kept) && (d[k] == 0); k++)
	{
		p[k] = SEG_BLANK;
	}

	if ((decimals >= 1) && (decimals <= 3))
	{
		p[3 - decimals] |= SEG_DP;
	}

	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		for (uint8_t k = 0; k < 4; k++)
		{
			display_patterns[k] = p[k];
		}
	}
}


//---- Initialize display timer: 2 MHz / 64 / 78 = 400 Hz ----
void display_timer2_init(void)
{
	TCCR2A = (1 << WGM21);
	TCCR2B = (1 << CS22);
	OCR2A = 77;
	TCNT2 = 0;
	TIFR2 = (1 << OCF2A);
	TIMSK2 |= (1 << OCIE2A);
}


//---- Multiplex display digit ----
// ISR_NOBLOCK: interrupts are re-enabled at once, so the ADC ISR never
// waits behind the display and changes channel in time.
ISR(TIMER2_COMPA_vect, ISR_NOBLOCK)
{
	PORTD |= ALL_DIGITS;

	shift_byte(display_patterns[digit_index]);

	PORTD &= ~digit_masks[digit_index];

	digit_index = (uint8_t)((digit_index + 1) & 0x03);
}


//---- Show next value: Vrms, I peak, P ----
void display_next_value(const PowerResult *r)
{
	static uint8_t mode = 0;

	switch (mode)
	{
		case 0:
			// Vrms as xx.xx V
			display_set_number((uint16_t)(r->v_rms * 100.0f + 0.5f), 2);
			break;

		case 1:
			// I peak in mA
			display_set_number((uint16_t)(r->i_peak * 1000.0f + 0.5f), 0);
			break;

		default:
			// P as x.xxx W (7.5 W max fits in 4 digits)
			display_set_number((uint16_t)(r->p * 1000.0f + 0.5f), 3);
			break;
	}

	mode = (uint8_t)((mode + 1) % 3);
}
