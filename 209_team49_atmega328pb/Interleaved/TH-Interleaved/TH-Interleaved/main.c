/*
 * main.c  -  power monitor, interleaved-sampling version (THT board)
 *
 * Every 1 s window: compute, report on UART, scroll the LCD.
 * Link with libm (Atmel Studio: Toolchain > AVR/GNU Linker > Libraries,
 * add "libm" if it isn't already listed).
 */

#include <avr/io.h>
#include <avr/interrupt.h>

#include "config.h"
#include "adc.h"
#include "power.h"
#include "usart.h"
#include "display.h"


int main(void)
{
	usart_init();

	display_init();

	display_timer2_init();

	sampler_init();

	sei();

	usart_put_str("Power Monitor Started\r\n");

	// "----" until the first 1 s window is ready
	display_show_dashes();

	while (1)
	{
		if (window_ready)
		{
			power_update(sampler_window());

			// Release before the UART work, so the sampler never has to wait
			sampler_release();

			display_next_value(&power);

			usart_report(&power);
		}
	}

	return 0;
}
