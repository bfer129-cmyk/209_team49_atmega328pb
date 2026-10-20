/*
 * display.h  -  THT board
 */

#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <avr/io.h>
#include <stdint.h>

#include "power.h"

void display_init(void);

void display_timer2_init(void);

// Shows value / 10^decimals on the 4 digits
void display_set_number(
	uint16_t value,
	uint8_t decimals
);

// Three significant digits (value in hundredths) + a unit letter in the
// 4th digit, e.g. (94, SEG_UNIT_A) -> "0.94A", (1340, SEG_UNIT_V) -> "13.4U"
void display_value_unit(
	uint16_t hundredths,
	uint8_t unit_segments
);

// Shows the next of Vrms, I peak, P
void display_next_value(const PowerResult *r);

// Shows "----" (no valid measurement yet)
void display_show_dashes(void);

// Brightness 0-100 %
void display_set_brightness(uint8_t percent);

void display_pause(void);

void display_resume(void);

#endif
