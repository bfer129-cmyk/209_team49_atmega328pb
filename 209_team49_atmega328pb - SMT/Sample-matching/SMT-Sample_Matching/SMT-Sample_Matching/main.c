/*
 * 209_team49_atmega328pb.c  -  SMT board, current design
 *
 * Created: 9/09/2026 2:44:27 pm
 * Author : fbrad
 */

#include <avr/io.h>
#include <util/atomic.h>
#include <stdlib.h>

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

#if UART_EXTRA
	// Start-up check of the ADC reference and the 2.5VB rail (ADC6)
	{
		char buffer[8];

		uint16_t offset_mV =
			(uint16_t)(
				(float)bias_measured *
				ADC_REF /
				ADC_MAX *
				1000.0f +
				0.5f
			);

		usart_transmit_array("2.5VB rail: ");
		utoa(bias_measured, buffer, 10);
		usart_transmit_array(buffer);
		usart_transmit_array(" counts = ");
		utoa(offset_mV, buffer, 10);
		usart_transmit_array(buffer);
		usart_transmit_array(" mV (expect ~2500)\r\n");

		if (bias_out_of_range)
		{
			usart_transmit_array(
				"WARNING: 2.5VB reading out of range, using nominal 512."
				" Check ADC_REF_BITS, the 2.5VB rail and U2A.\r\n"
			);
		}
	}
#endif

	// "----" until the first real measurement arrives
	display_show_dashes();

	uint8_t have_result = 0;

	uint8_t seconds_without_report = 0;

	while (1)
	{
		main_processing();

		if (power_result_ready)
		{
			send_power_data_simple();

			power_result_ready = 0;

			// First result: show it straight away instead of the dashes
			if (!have_result)
			{
				have_result = 1;

				display_next_value();
			}

			seconds_without_report = 0;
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

		if (scroll_due && have_result)
		{
			display_next_value();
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

#if UART_EXTRA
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
