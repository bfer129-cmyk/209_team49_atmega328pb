/*
 * display.h
 *
 * Created: 1/10/2026 10:14:05 pm
 * Author: fbrad
 */

#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <avr/io.h>
#include <stdint.h>

void display_init(void);

void display_timer2_init(void);

void display_set_number(
	uint16_t value,
	uint8_t decimals
);

void display_next_value(void);

void display_pause(void);

void display_resume(void);

#endif