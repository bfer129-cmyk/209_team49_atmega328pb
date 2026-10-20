/*
 * 209_team49_atmega328pb.c  -  SMT board, current design
 *
 * Created: 9/09/2026 2:44:27 pm
 * Author : fbrad
 */

#include <avr/io.h>
#include <util/atomic.h>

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

			// No report for 3 s: almost every V/I pair is being dropped
			// because samples were missed. Say so instead of staying silent.
			seconds_without_report++;

			if (seconds_without_report >= 3)
			{
				seconds_without_report = 0;

				// Old numbers would look valid: show "----" instead
				display_show_dashes();

				have_result = 0;

				uint16_t dropped;

				ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
				{
					dropped = pairs_dropped;
				}

				char buffer[8];

				utoa(dropped, buffer, 10);

				usart_transmit_array("No report yet: ");
				usart_transmit_array(buffer);
				usart_transmit_array(
					" V/I pairs dropped (samples missed)."
					" Check the build is optimised (-Os).\r\n"
				);
#endif
			}
		}
	}

	return 0;
}
