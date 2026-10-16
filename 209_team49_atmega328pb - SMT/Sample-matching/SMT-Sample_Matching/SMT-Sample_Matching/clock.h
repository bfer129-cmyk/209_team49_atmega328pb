/*
 * clock.h  -  set the system clock prescaler (SMT board, 16 MHz crystal)
 *
 * Fuses: select the external crystal (low-power crystal oscillator,
 * 8-16 MHz). CKDIV8 doesn't matter: this code sets the divider itself.
 */

#ifndef CLOCK_H_
#define CLOCK_H_

#include <avr/io.h>

#include "config.h"

//---- Divide the crystal down to F_CPU (call first thing in main) ----
static inline void system_clock_init(void)
{
#if defined(__AVR__)
	// CLKPR must be written twice within 4 clock cycles with interrupts
	// off, so this is done in assembly (same method as avr-libc's
	// clock_prescale_set()).
	uint8_t enable = (1 << CLKPCE);
	uint8_t div = SYSCLK_DIV_BITS;

	__asm__ __volatile__ (
		"in __tmp_reg__, __SREG__" "\n\t"
		"cli" "\n\t"
		"sts %1, %0" "\n\t"
		"sts %1, %2" "\n\t"
		"out __SREG__, __tmp_reg__"
		:
		: "d" (enable),
		  "M" (_SFR_MEM_ADDR(CLKPR)),
		  "d" (div)
		: "r0"
	);
#else
	// Host-side test build
	CLKPR = (1 << CLKPCE);
	CLKPR = SYSCLK_DIV_BITS;
#endif
}

#endif
