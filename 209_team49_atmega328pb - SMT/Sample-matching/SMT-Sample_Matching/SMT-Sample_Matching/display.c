/*
 * display.c  -  SMT board
 *
 * 4-digit multiplexed display through a 74HC595.
 * Digit lines DS1-DS4 on PC2-PC5; shift register data PE0, clock PD2,
 * latch PD4, output enable PD3 (see config.h). Timer2 refreshes one
 * digit every 2.5 ms (100 Hz frame rate).
 *
 * Shows three digits plus a unit letter, scrolling every second:
 *   13.4U  (Vrms)    0.94A  (I peak)    1.00P  (real power, W)
 * Three significant digits with the decimal point moved as needed
 * (x.xx, xx.x, xxx).
 *
 * Dimming: PD3 is also Timer2's OC2B pin. Timer2 runs in fast PWM mode
 * with TOP = OCR2A, so the same timer that steps the digits also drives
 * OE: OE goes high (off) at the start of each digit slot and low (on)
 * when the count reaches OCR2B. A larger OCR2B = dimmer.
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "config.h"
#include "display.h"
#include "usart.h"

#define SEG_BLANK 0x00
#define SEG_DP 0x80
#define SEG_DASH 0x40   // middle segment (g)

#define ALL_DIGITS \
	((1 << DS1_PIN) | (1 << DS2_PIN) | (1 << DS3_PIN) | (1 << DS4_PIN))

static volatile uint8_t digit_index = 0;

// Watchdog: if no new number is shown for 3 s (1200 slots of 2.5 ms), the
// display switches to "----" by itself, so a stalled measurement (no
// zero-crossing signal, no samples) never leaves old numbers looking valid.
#define DISPLAY_STALE_TICKS 1200U

static volatile uint16_t ticks_since_update = 0;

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


//---- Digit line helpers ----
static inline void digits_all_off(void)
{
#if DIGIT_ACTIVE_LOW
	DIGIT_PORT |= ALL_DIGITS;
#else
	DIGIT_PORT &= (uint8_t)~ALL_DIGITS;
#endif
}

static inline void digit_on(uint8_t mask)
{
#if DIGIT_ACTIVE_LOW
	DIGIT_PORT &= (uint8_t)~mask;
#else
	DIGIT_PORT |= mask;
#endif
}


//---- Initialize display pins ----
void display_init(void)
{
	SH_DS_DDR |= (1 << SH_DS_PIN);
	SH_CP_DDR |= (1 << SH_CP_PIN);
	SH_ST_DDR |= (1 << SH_ST_PIN);
	SH_OE_DDR |= (1 << SH_OE_PIN);

	SH_CP_PORT &= (uint8_t)~(1 << SH_CP_PIN);
	SH_ST_PORT &= (uint8_t)~(1 << SH_ST_PIN);

	// 74HC595 outputs on (OE is active low) until Timer2 takes the pin
	// over for the brightness PWM in display_timer2_init()
	SH_OE_PORT &= (uint8_t)~(1 << SH_OE_PIN);

	DIGIT_DDR |= ALL_DIGITS;

	digits_all_off();
}


//---- Shift segment byte into the 595 and latch ----
static void shift_byte(uint8_t pattern)
{
	// Test the top bit and shift the byte: (1 << bit) with a variable
	// bit compiles to a slow shift loop on AVR.
	for (uint8_t i = 0; i < 8; i++)
	{
		if (pattern & 0x80)
		{
			SH_DS_PORT |= (1 << SH_DS_PIN);
		}
		else
		{
			SH_DS_PORT &= (uint8_t)~(1 << SH_DS_PIN);
		}

		SH_CP_PORT |= (1 << SH_CP_PIN);
		SH_CP_PORT &= (uint8_t)~(1 << SH_CP_PIN);

		pattern <<= 1;
	}

	SH_ST_PORT |= (1 << SH_ST_PIN);
	SH_ST_PORT &= (uint8_t)~(1 << SH_ST_PIN);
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

	// The ISR reads these: update all four together
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		for (uint8_t k = 0; k < 4; k++)
		{
			display_patterns[k] = p[k];
		}

		ticks_since_update = 0;
	}
}


//---- Set brightness: 0-100 % ----
// Fast PWM, non-inverting on OC2B (= OE, active low): OE is high (outputs
// off) from the start of the slot until the count passes OCR2B, then low
// (on) until TOP. On-time = (77 - OCR2B) of 78 ticks.
// OCR2A/OCR2B are double-buffered in PWM mode: safe to change any time.
void display_set_brightness(uint8_t percent)
{
	if (percent > 100)
	{
		percent = 100;
	}

	uint8_t on_ticks =
		(uint8_t)(((uint16_t)percent * 78U + 50U) / 100U);

	if (on_ticks > 77)
	{
		on_ticks = 77;
	}

	OCR2B = (uint8_t)(77 - on_ticks);
}


//---- Three digits + unit letter: value is in hundredths ----
// 0.94 -> "0.94A", 13.40 -> "13.4U", 1.00 -> "1.00P", 123.4 -> "123U"
void display_value_unit(uint16_t hundredths, uint8_t unit_segments)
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

	uint8_t p[4];

	p[0] = seg_pattern[(v / 100) % 10];
	p[1] = seg_pattern[(v / 10) % 10];
	p[2] = seg_pattern[v % 10];
	p[3] = unit_segments;

	if (dp_digit == 0)
	{
		p[0] |= SEG_DP;
	}
	else if (dp_digit == 1)
	{
		p[1] |= SEG_DP;
	}

	// The ISR reads these: update all four together
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		for (uint8_t k = 0; k < 4; k++)
		{
			display_patterns[k] = p[k];
		}

		ticks_since_update = 0;
	}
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


//---- Initialize display timer: 2 MHz / 64 / 78 = 400 Hz ----
// Mode 7 (fast PWM, TOP = OCR2A): the COMPA interrupt still fires once per
// 2.5 ms digit slot, exactly as before; OC2B on PD3 gives the dimming.
void display_timer2_init(void)
{
	OCR2A = 77;

	display_set_brightness(DISPLAY_BRIGHTNESS);

	TCNT2 = 0;

	TCCR2A =
		(1 << COM2B1) |
		(1 << WGM21) |
		(1 << WGM20);

	TCCR2B =
		(1 << WGM22) |
		(1 << CS22);

	TIFR2 = (1 << OCF2A);
	TIMSK2 |= (1 << OCIE2A);
}


//---- Multiplex display digit ----
// ISR_NOBLOCK: interrupts are re-enabled at once, so the zero-crossing
// and sampling ISRs never wait behind the display.
ISR(TIMER2_COMPA_vect, ISR_NOBLOCK)
{
	digits_all_off();

	shift_byte(display_patterns[digit_index]);

	digit_on(digit_masks[digit_index]);

	digit_index = (uint8_t)((digit_index + 1) & 0x03);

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


//---- Show next value: Vrms, I peak, P (spec) ----
void display_next_value(void)
{
	static uint8_t display_mode = 0;

	switch (display_mode)
	{
		case 0:
			// Vrms: 13.4U (hundredths of a volt = cV)
			display_value_unit(power_data.voltage_rms_cV, SEG_UNIT_V);
			break;

		case 1:
			// I peak in amps: 0.94A (mA -> hundredths of an amp)
			display_value_unit(
				(uint16_t)((power_data.current_peak_mA + 5U) / 10U),
				SEG_UNIT_A
			);
			break;

		default:
			// Real power: 1.00P (hundredths of a watt = cW)
			display_value_unit(power_data.real_power_cW, SEG_UNIT_P);
			break;
	}

	display_mode++;

	if (display_mode >= 3)
	{
		display_mode = 0;
	}
}
