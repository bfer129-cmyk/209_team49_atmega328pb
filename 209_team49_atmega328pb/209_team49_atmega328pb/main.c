/*
 * 209_team49_atmega328pb.c
 *
 * Created: 9/09/2026 2:44:27 pm
 * Author : fbrad
 */

#include <avr/io.h>

#include "usart.h"
#include "adc.h"
#include "display.h"


//---- Run power monitor ----
int main(void)
{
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

	display_next_value();

	static uint16_t display_counter = 0;

	static const uint16_t display_threshold = 1;

	while (1)
	{
		main_processing();

		if (power_result_ready)
		
		{
			send_power_data_simple();

			power_result_ready = 0;

			display_counter++;

			if (
				display_counter >=
				display_threshold
			)
			{
				display_counter = 0;

				display_next_value();
			}
		}
	}

	return 0;
}