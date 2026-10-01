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

extern volatile uint16_t display_value;
extern volatile uint8_t  display_dp_mask;
extern volatile uint8_t  display_show_dashes;

void display_init(void);
void display_timer2_init(void);
void display_set_number(uint16_t value, uint8_t decimals);
void display_next_value(void);

#endif