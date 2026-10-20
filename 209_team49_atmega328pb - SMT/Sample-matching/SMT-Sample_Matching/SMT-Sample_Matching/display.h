/*
 * display.h  -  SMT board
 */

#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <stdint.h>

void display_init(void);

void display_timer2_init(void);

// Shows value / 10^decimals on the 4 digits, leading zeros blanked
void display_set_number(uint16_t value, uint8_t decimals);

// Shows the next of Vrms, I peak (mA), P (W)
void display_next_value(void);

// Brightness 0-100 % (PWM on the 74HC595 OE pin)
void display_set_brightness(uint8_t percent);

#endif
