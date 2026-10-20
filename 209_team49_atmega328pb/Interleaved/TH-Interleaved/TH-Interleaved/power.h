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

	float dc_v_volts;   // DC level of the V channel at the ADC pin (~Offset)
	float dc_i_volts;   // DC level of the I channel at the ADC pin (~Offset)
	float dc_v_counts;  // same, in ADC counts from 512 (for V_DC_TRIM)
	float dc_i_counts;  // same, in ADC counts from 512 (for I_DC_TRIM)
	float phase_raw_deg; // V/I phase before PHASE_CORR_DEG (calibration)
	uint8_t i_reversed; // 1 if P came out negative (see power.c)

} PowerResult;

extern PowerResult power;

void power_update(const Accum *w);

#endif
