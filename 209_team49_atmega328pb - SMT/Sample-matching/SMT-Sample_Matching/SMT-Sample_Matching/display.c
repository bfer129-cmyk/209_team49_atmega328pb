/*
 * display.c  -  SMT board
 *
 * 4-digit multiplexed display through a 74HC595.
 * Digit lines DS1-DS4 on PC2-PC5; shift register data PE0, clock PD2,
 * latch PD4, output enable PD3 (see config.h). Timer2 refreshes one
 * digit every 2.5 ms (100 Hz frame rate).
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/atomic.h>

#include "config.h"
#include "display.h"
#include "usart.h"

#define SEG_BLANK 0x00
#define SEG_DP 0x80

#define ALL_DIGITS \
	((1 << DS1_PIN) | (1 << DS2_PIN) | (1 << DS3_PIN) | (1 << DS4_PIN))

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

	// 74HC595 outputs on (OE is active low)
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
	}
}


//---- Initialize display timer: 2 MHz / 64 / 78 = 400 Hz ----
void display_timer2_init(void)
{
	OCR2A = 77;            // 2 MHz / 64 / 78 = 400 Hz (TOP)
	OCR2B = 22;            // on-time = (OCR2B + 1) / 78  -> 22 ? 30 %
	TCCR2A = (1 << COM2B1) | (1 << COM2B0)   // OC2B (OE) inverting PWM
	| (1 << WGM21) | (1 << WGM20);    // fast PWM, mode 7
	TCCR2B = (1 << WGM22) | (1 << CS22);     // TOP = OCR2A, clk/64
	TCNT2 = 0;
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
}


//---- Show next value: Vrms, I peak, P (spec) ----
void display_next_value(void)
{
	static uint8_t display_mode = 0;

	switch (display_mode)
	{
		case 0:
			// Vrms as xx.xx V
			display_set_number(power_data.voltage_rms_cV, 2);
			break;

		case 1:
			// I peak in mA
			display_set_number(power_data.current_peak_mA, 0);
			break;

		default:
			// Real power as xx.xx W
			display_set_number(power_data.real_power_cW, 2);
			break;
	}

	display_mode++;

	if (display_mode >= 3)
	{
		display_mode = 0;
	}
}
