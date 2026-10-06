/*
 * display.h
 *
 * Created: 1/10/2026 10:14:05 pm
 *  Author: fbrad
 */ 


#ifndef DISPLAY_H_
#define DISPLAY_H_

#include <avr/io.h>
#include <stdint.h>

extern volatile uint8_t display_show_dashes;


// ===== DISPLAY INITIALIZATION =====
// Configures the shift-register and digit-select GPIO pins.
void display_init(void);


// ===== DISPLAY TIMER INITIALIZATION =====
// Configures Timer2 for four-digit display multiplexing.
void display_timer2_init(void);


// ===== DISPLAY NUMBER =====
// Converts a value into four precomputed seven-segment patterns.
void display_set_number(uint16_t value, uint8_t decimals);


// ===== NEXT DISPLAY VALUE =====
// Cycles the display through voltage, current, power, and phase.
void display_next_value(void);

void display_pause(void);
void display_resume(void);

#endif