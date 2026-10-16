/*
 * adc.h  -  interleaved V/I sampler
 */

#ifndef ADC_H_
#define ADC_H_

#include <stdint.h>

#include "config.h"

// Running sums for one measurement window. Samples are (ADC - 512).
// Worst case per window: 2778 x 512^2 = 7.3e8, inside 32 bits.
typedef struct
{
	int32_t sum_v;       // sum of v
	int32_t sum_i;       // sum of i
	uint32_t sum_vv;     // sum of v^2
	uint32_t sum_ii;     // sum of i^2
	int32_t sum_vi_a;    // sum of v[k] x i[k+1]  (I taken one period after V)
	int32_t sum_vi_b;    // sum of i[k] x v[k+1]  (V taken one period after I)

	uint16_t n_v;
	uint16_t n_i;
	uint16_t n_a;
	uint16_t n_b;

	uint16_t n_slots;    // sample periods elapsed (sets the window time)
	uint16_t n_missed;   // slots skipped because the ISR ran late
	uint16_t zc_edges;   // rising zero crossings in the window

	int16_t i_max;
	int16_t i_min;

} Accum;

// Set by the ADC ISR when a window is complete
extern volatile uint8_t window_ready;

void sampler_init(void);

// The finished window (only valid while window_ready is 1)
const Accum *sampler_window(void);

// Clear the finished window and let the sampler use it again
void sampler_release(void);

#endif
