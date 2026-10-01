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

int main(void) {
	usart_int();
	display_init();
	display_timer2_init();
	adc_init();
	
	while (bias_collection) {}
	compute_constants();
	
	usart_transmit_array("Power Monitor Started\r\n");
	
	// Initial display
	display_set_number(0, 2);
	
	static uint8_t  display_state = 0;   // 0 = value, 1 = dashes
	static uint16_t display_counter = 0;
	static uint16_t threshold;
	
	while (1) {
		main_processing();
		
		if (power_result_ready) {
			send_power_data_simple();
			power_result_ready = 0;
			
			// Value: 10 batches (~500 ms) | Dashes: 5 batches (~250 ms)
			threshold = (display_state == 0) ? 1 : 1;
			
			display_counter++;
			if (display_counter >= threshold) {
				display_counter = 0;
				
				if (display_state == 0) {
					// Currently showing value ? switch to dashes
					display_show_dashes = 1;
					display_state = 1;
					} else {
					// Currently showing dashes ? switch to next value
					display_next_value();
					display_state = 0;
				}
			}
		}
	}
	
	return 0;
}