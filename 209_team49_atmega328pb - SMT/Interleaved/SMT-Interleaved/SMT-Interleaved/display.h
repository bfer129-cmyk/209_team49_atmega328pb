/*
 * display.h  -  SMT board
 *
 * Created: 1/10/2026 10:14:05 pm
 * Author: fbrad
 */

#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <stdint.h>

#include "power.h"

void display_init(void);

void display_timer2_init(void);

// Shows value / 10^decimals on the 4 digits, leading zeros blanked
void display_set_number(uint16_t value, uint8_t decimals);

// Shows the next of Vrms, I peak (mA), P (W)
void display_next_value(const PowerResult *r);

#endif
