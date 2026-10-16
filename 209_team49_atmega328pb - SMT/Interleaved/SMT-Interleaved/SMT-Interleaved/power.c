/*
 * power.c  -  turns one window of sums into measurements
 *
 * Runs once a second in the main loop, so float maths is fine here.
 *
 * Why the cross products work:
 * V and I are sampled alternately, one period T apart, so no V sample
 * lines up in time with an I sample. With wT = 2 pi f T:
 *
 *   Sa = mean( v(t) i(t+T) ) = Vrms Irms cos(theta - wT)
 *   Sb = mean( v(t+T) i(t) ) = Vrms Irms cos(theta + wT)
 *
 * Adding and subtracting:
 *
 *   P = (Sa + Sb) / (2 cos wT)
 *   Q = (Sa - Sb) / (2 sin wT)
 *
 * So the skew cancels exactly, and Q comes out with its sign
 * (lead or lag), which zero-crossing phase measurement can't give.
 */

#include <math.h>
#include <stdint.h>

#include "config.h"
#include "power.h"

PowerResult power;

static float energy_carry_uWh = 0.0f;


//---- Update all measurements from one window ----
void power_update(const Accum *w)
{
	if ((w->n_v < 2) || (w->n_i < 2) || (w->n_a == 0) || (w->n_b == 0))
	{
		return;
	}

	// Means: the DC level of each channel (op-amp offsets, Offset rail)
	float mv = (float)w->sum_v / w->n_v;
	float mi = (float)w->sum_i / w->n_i;

	// Variance = mean square with the DC removed (counts^2)
	float var_v = (float)w->sum_vv / w->n_v - mv * mv;
	float var_i = (float)w->sum_ii / w->n_i - mi * mi;

	if (var_v < 0.0f)
	{
		var_v = 0.0f;
	}

	if (var_i < 0.0f)
	{
		var_i = 0.0f;
	}

	// Cross products with the DC removed (counts^2)
	float sa = (float)w->sum_vi_a / w->n_a - mv * mi;
	float sb = (float)w->sum_vi_b / w->n_b - mv * mi;

	// Both amps on the SMT board invert; apply the channel signs so P and
	// Q come out with their real signs.
	sa *= V_SIGN * I_SIGN;
	sb *= V_SIGN * I_SIGN;

	// Window length and frequency
	float t_window = w->n_slots * SAMPLE_PERIOD_S;

	float f = w->zc_edges / t_window;

	if ((f < MAINS_MIN_HZ) || (f > MAINS_MAX_HZ))
	{
		f = MAINS_NOMINAL_HZ;
	}

	// Undo the V/I sampling skew
	float wt = 2.0f * (float)M_PI * f * SAMPLE_PERIOD_S;

	float p_counts = (sa + sb) / (2.0f * cosf(wt));
	float q_counts = (sa - sb) / (2.0f * sinf(wt));

	// Scale to real units
	float v_rms = VOLTS_PER_COUNT * sqrtf(var_v);
	float i_rms = AMPS_PER_COUNT * sqrtf(var_i);

	float p = VOLTS_PER_COUNT * AMPS_PER_COUNT * p_counts;
	float q = VOLTS_PER_COUNT * AMPS_PER_COUNT * q_counts;

	// Negative P on a passive load means the current sense is reversed
	uint8_t reversed = 0;

	if (p < 0.0f)
	{
		p = -p;
		q = -q;
		reversed = 1;
	}

	float s = v_rms * i_rms;

	float pf = (s > 0.0f) ? (p / s) : 0.0f;

	if (pf > 1.0f)
	{
		pf = 1.0f;
	}

	float phase = atan2f(q, p) * (180.0f / (float)M_PI);

#if IPEAK_FROM_RMS
	float i_peak = 1.41421356f * i_rms;
#else
	// Peak from the extremes: half of peak-to-peak, so the DC level drops out
	float i_peak = AMPS_PER_COUNT * 0.5f * (float)(w->i_max - w->i_min);
#endif

	// Energy for this window. Whole uWh are added; the fraction carries over.
	float e_uWh = p * t_window * (1.0e6f / 3600.0f) + energy_carry_uWh;

	uint32_t e_whole = (uint32_t)e_uWh;

	energy_carry_uWh = e_uWh - (float)e_whole;

	power.energy_uWh += e_whole;

	power.v_rms = v_rms;
	power.i_rms = i_rms;
	power.i_peak = i_peak;
	power.p = p;
	power.q = q;
	power.s = s;
	power.pf = pf;
	power.phase_deg = phase;
	power.freq_hz = f;
	power.missed = w->n_missed;
	power.i_reversed = reversed;
}
