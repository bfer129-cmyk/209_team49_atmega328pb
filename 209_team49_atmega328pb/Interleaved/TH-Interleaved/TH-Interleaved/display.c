/*
 * display.c  -  THT board
 *
 * 4-digit multiplexed display through a 74HC595: segment data PC4, shift
 * clock PC3, latch PC5; digit lines DS1-DS4 on PD4-PD7 (low = digit on).
 * Timer2 steps one digit every 2.5 ms (100 Hz frame rate).
 *
 * Shows three digits plus a unit letter, scrolling every second:
 *   13.4U  (Vrms)    0.94A  (I peak)    1.00W  (real power)
 * Three significant digits with the decimal point moved as needed
 * (x.xx, xx.x, xxx).
 *
 * Shows "----" until the first measurement, and again if no new value
 * has been shown for 3 s (so stale numbers never look valid).
 *
 * Brightness: Timer2 runs in fast PWM mode (TOP = OCR2A). Compare A starts
 * each digit slot; Compare B switches the digit off early (dimming).
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "display.h"
#include "config.h"

#define SEG_DP 0x80
#define SEG_DASH 0x40   // middle segment (g)

#define ALL_DIGITS \
	((1 << DS1_PIN) | (1 << DS2_PIN) | (1 << DS3_PIN) | (1 << DS4_PIN))

// Timer2: 2 MHz / 64 / 78 = 400 Hz digit rate
#define SLOT_TICKS 78U

// No new value for 3 s (1200 slots of 2.5 ms) -> "----"
#define DISPLAY_STALE_TICKS 1200U

static volatile uint8_t digit_index = 0;

static volatile uint8_t display_patterns[4] =
{
	SEG_DASH,
	SEG_DASH,
	SEG_DASH,
	SEG_DASH
};

static volatile uint16_t ticks_since_update = 0;

// 1 = Compare B switches the digit off early (brightness < 100 %)
static volatile uint8_t dimming = 0;

// 1 = brightness 0: digits stay off
static volatile uint8_t blanked = 0;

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
		~((1 << OCIE2A) | (1 << OCIE2B));

	PORTD |=
		ALL_DIGITS;
}


//---- Resume display ----
void display_resume(void)
{
	TIFR2 =
		(1 << OCF2A) |
		(1 << OCF2B);

	TIMSK2 |=
		(1 << OCIE2A);

	if (dimming)
	{
		TIMSK2 |=
			(1 << OCIE2B);
	}
}


//---- Initialize display ----
void display_init(void)
{
	DDRC |=
		(1 << SH_CP_PIN) |
		(1 << SH_DS_PIN) |
		(1 << SH_ST_PIN);

	DDRD |=
		ALL_DIGITS;

	PORTD |=
		ALL_DIGITS;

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


//---- Copy four patterns to the display (and reset the stale timer) ----
static void set_patterns(
	uint8_t p0,
	uint8_t p1,
	uint8_t p2,
	uint8_t p3
)
{
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		display_patterns[0] = p0;
		display_patterns[1] = p1;
		display_patterns[2] = p2;
		display_patterns[3] = p3;

		ticks_since_update = 0;
	}
}


//---- Set display as xxxx ----
void display_set_number(
	uint16_t value,
	uint8_t decimals
)
{
	if (value > 9999)
	{
		value = 9999;
	}

	uint8_t p0 = seg_pattern[(value / 1000) % 10];
	uint8_t p1 = seg_pattern[(value / 100) % 10];
	uint8_t p2 = seg_pattern[(value / 10) % 10];
	uint8_t p3 = seg_pattern[value % 10];

	if (decimals == 1)
	{
		p2 |= SEG_DP;
	}
	else if (decimals == 2)
	{
		p1 |= SEG_DP;
	}
	else if (decimals == 3)
	{
		p0 |= SEG_DP;
	}

	set_patterns(p0, p1, p2, p3);
}


//---- Three digits + unit letter: value is in hundredths ----
// 0.94 -> "0.94A", 13.40 -> "13.4U", 1.00 -> "1.00W", 123.4 -> "123U"
void display_value_unit(
	uint16_t hundredths,
	uint8_t unit_segments
)
{
	uint16_t v;

	// Digit that gets the decimal point: 0 = x.xx, 1 = xx.x, 2 = none
	uint8_t dp_digit;

	if (hundredths < 1000)
	{
		v = hundredths;
		dp_digit = 0;
	}
	else
	{
		v = (uint16_t)((hundredths + 5U) / 10U);
		dp_digit = 1;

		if (v >= 1000)
		{
			v = (uint16_t)((hundredths + 50U) / 100U);
			dp_digit = 2;

			if (v > 999)
			{
				v = 999;
			}
		}
	}

	uint8_t p0 = seg_pattern[(v / 100) % 10];
	uint8_t p1 = seg_pattern[(v / 10) % 10];
	uint8_t p2 = seg_pattern[v % 10];

	if (dp_digit == 0)
	{
		p0 |= SEG_DP;
	}
	else if (dp_digit == 1)
	{
		p1 |= SEG_DP;
	}

	set_patterns(p0, p1, p2, unit_segments);
}


//---- Show "----" ----
void display_show_dashes(void)
{
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		for (uint8_t k = 0; k < 4; k++)
		{
			display_patterns[k] = SEG_DASH;
		}
	}
}


//---- Brightness 0-100 % ----
void display_set_brightness(uint8_t percent)
{
	if (percent > 100)
	{
		percent = 100;
	}

	// Digit on-time in Timer2 ticks (of 78)
	uint8_t on_ticks =
		(uint8_t)(((uint16_t)percent * SLOT_TICKS + 50U) / 100U);

	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		blanked = (on_ticks == 0);

		if ((on_ticks == 0) || (on_ticks >= SLOT_TICKS))
		{
			// Full brightness (or off): no early switch-off needed
			dimming = 0;

			TIMSK2 &= ~(1 << OCIE2B);
		}
		else
		{
			// The count restarts at 0 one tick after Compare A (TOP);
			// Compare B at on_ticks - 1 gives on_ticks of on-time
			OCR2B = (uint8_t)(on_ticks - 1);

			dimming = 1;

			TIFR2 = (1 << OCF2B);

			TIMSK2 |= (1 << OCIE2B);
		}

		if (blanked)
		{
			PORTD |= ALL_DIGITS;
		}
	}
}


//---- Initialize display timer: 2 MHz / 64 / 78 = 400 Hz ----
// Mode 7 (fast PWM, TOP = OCR2A), output pins not connected: Compare A
// still fires once per 2.5 ms slot, and Compare B is free for dimming.
void display_timer2_init(void)
{
	OCR2A =
		(uint8_t)(SLOT_TICKS - 1);

	TCNT2 =
		0;

	TCCR2A =
		(1 << WGM21) |
		(1 << WGM20);

	TCCR2B =
		(1 << WGM22) |
		(1 << CS22);

	TIFR2 =
		(1 << OCF2A);

	TIMSK2 |=
		(1 << OCIE2A);

	display_set_brightness(DISPLAY_BRIGHTNESS);
}


//---- Multiplex display digit ----
// ISR_NOBLOCK re-enables interrupts straight away, so INT0 (the
// capture trigger) and the sampling ISRs can interrupt the display
// instead of waiting for it. At 500 Hz, 1 degree is only 5.6 us.
ISR(TIMER2_COMPA_vect, ISR_NOBLOCK)
{
	PORTD |=
		ALL_DIGITS;

	shift_byte(
		display_patterns[digit_index]
	);

	if (!blanked)
	{
		PORTD &=
			~digit_masks[digit_index];

		// Very dim settings: if Compare B already passed while this ISR
		// was running, switch straight back off
		// (TCNT2 is still at TOP for one tick after Compare A: not passed)
		uint8_t count = TCNT2;

		if (dimming && (count >= OCR2B) && (count < OCR2A))
		{
			PORTD |=
				ALL_DIGITS;
		}
	}

	digit_index++;

	if (digit_index >= 4)
	{
		digit_index = 0;
	}

	// Stale-value watchdog
	if (ticks_since_update < DISPLAY_STALE_TICKS)
	{
		ticks_since_update++;

		if (ticks_since_update == DISPLAY_STALE_TICKS)
		{
			for (uint8_t k = 0; k < 4; k++)
			{
				display_patterns[k] = SEG_DASH;
			}
		}
	}
}


//---- Dimming: end of the digit's on-time ----
ISR(TIMER2_COMPB_vect)
{
	PORTD |=
		ALL_DIGITS;
}


//---- Float -> hundredths, clamped (a negative or huge float cast to an
// unsigned integer is undefined in C) ----
static uint16_t to_hundredths(float x)
{
	float y = x * 100.0f + 0.5f;

	if (y < 0.0f)
	{
		return 0;
	}

	if (y > 65000.0f)
	{
		return 65000U;
	}

	return (uint16_t)y;
}


//---- Show next value: Vrms, I peak, P (spec) ----
void display_next_value(const PowerResult *r)
{
	static uint8_t display_mode = 0;

	switch (display_mode)
	{
		case 0:

			// Vrms: 13.4U
			display_value_unit(to_hundredths(r->v_rms), SEG_UNIT_V);

			break;

		case 1:

			// I peak in amps: 0.94A
			display_value_unit(to_hundredths(r->i_peak), SEG_UNIT_A);

			break;

		default:

			// Real power: 1.00W
			display_value_unit(to_hundredths(r->p), SEG_UNIT_W);

			break;
	}

	display_mode++;

	if (display_mode >= 3)
	{
		display_mode = 0;
	}
}
