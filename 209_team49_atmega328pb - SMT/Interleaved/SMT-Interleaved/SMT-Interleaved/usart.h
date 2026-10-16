/*
 * usart.h  -  interrupt-driven UART, 9600 8N1
 */

#ifndef USART_H_
#define USART_H_

#include <stdint.h>

#include "power.h"

void usart_init(void);

void usart_put_char(char c);

void usart_put_str(const char *s);

// Prints value / 10^decimals, e.g. (1402, 2) -> "14.02"
void usart_put_fixed(int32_t value, uint8_t decimals);

// Sends the report for one window
void usart_report(const PowerResult *r);

#endif
