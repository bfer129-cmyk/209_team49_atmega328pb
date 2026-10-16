/*
 * power.h  -  turns one window of sums into measurements
 */

#ifndef POWER_H_
#define POWER_H_

#include <stdint.h>

#include "adc.h"

typedef struct
{
	float v_rms;        // V (load voltage)
	float i_rms;        // A
	float i_peak;       // A
	float p;            // W
	float q;            // var, + = inductive (current lags)
	float s;            // VA
	float pf;
	float phase_deg;    // + = current lags
	float freq_hz;

	uint32_t energy_uWh;

	uint16_t missed;    // skipped sample slots in the last window
	uint8_t i_reversed; // 1 if the current sense polarity looks reversed

} PowerResult;

extern PowerResult power;

void power_update(const Accum *w);

#endif
