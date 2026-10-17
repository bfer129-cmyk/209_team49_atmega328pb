/*
 * 209_team49_atmega328pb.c  -  SMT board, current design
 *
 * Created: 9/09/2026 2:44:27 pm
 * Author : fbrad
 */

#include <avr/io.h>
#include <util/atomic.h>
#include <avr/interrupt.h>
#include "usart.h"
#include "adc.h"
#include "display.h"
#include "clock.h"


//---- Run power monitor ----
int main(void)
{
	
	// 16 MHz crystal / 8 = 2 MHz. Must come before anything timed.
	system_clock_init();

	usart_int();

	display_init();

	display_timer2_init();
	sei();
	
	adc_init();

	while (bias_collection)
	{
	}

	compute_constants();

	usart_transmit_array(
		"Power Monitor Started\r\n"
	);

	display_set_number(
		0,
		2
	);

	while (1)
	{
		main_processing();

		if (power_result_ready)
		{
			send_power_data_simple();

			power_result_ready = 0;
		}

		// LCD scroll every 1 s, timed by mains cycles counted in the zero-crossing ISR
		uint8_t scroll_due = 0;

		ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
		{
			if (zc_scroll_cycles >= MAINS_CYCLES_PER_SCROLL)
			{
				zc_scroll_cycles -= MAINS_CYCLES_PER_SCROLL;

				scroll_due = 1;
			}
		}

		if (scroll_due)
		{
			display_next_value();
		}
	}

	return 0;
}
