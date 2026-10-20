/*
 * config.h  -  interleaved-sampling version
 *
 * ADC alternates V, I, V, I ... at a fixed rate set by Timer1 in hardware.
 * Each 1 s window gives Vrms, Irms, I peak, P, Q, PF, phase and frequency.
 *
 * Spec: 14 Vrms +-10 %, 500 Hz +-2 %, 2 MHz clock, ADC <= 10 kHz,
 *       UART 9600 8N1, LCD shows Vrms / I peak (mA) / P (W), scroll 1 s.
 *
 * THT board. Works with the voltage sense wired either way (see
 * "Voltage channel" below): the firmware works out the exact gain and the
 * shunt correction from the resistor values, so set those to match the board.
 *
 * Calibration: see CALIBRATION.md. Display: 13.4U / 0.94A / 1.00W.
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>

#define F_CPU 2000000UL


//---- Sampling ----

// Timer1 ticks (prescaler 1 = 0.5 us) per conversion: 520 -> 260 us.
// ADC rate 3.85 kHz (spec <= 10 kHz); each channel 1.92 kHz.
// At 2 MHz that leaves 520 CPU cycles per sample for the ADC interrupt plus
// everything else. (360 ticks was too tight on the real board: about 27 %
// of slots were skipped.)
// 7.69 samples per 500 Hz cycle is deliberately not a whole number, so the
// sample points walk across the waveform and the peak is found accurately.
#define SAMPLE_TICKS 520U

#define SAMPLE_PERIOD_S (SAMPLE_TICKS / (float)F_CPU)

// Measurement window: 3846 x 260 us = 1.000 s. Also the UART report
// and LCD scroll period.
#define WINDOW_SLOTS 3846U

// The next trigger must be at least this far ahead (Timer1 ticks) when
// OCR1B is written, or it is pushed to the following period (see adc.c).
#define ADC_ARM_MARGIN_TICKS 40U

// Samples are stored as ADC - 512. The real DC level of each channel is
// removed in software, so op-amp offsets and the Offset rail don't matter.
#define ADC_MID 512

// ADC reference.
// (1 << REFS0) = AVCC (the Xplained's own 5 V). This is what worked on the
//                board, so it is the default.
// 0            = external AREF. Only if a multimeter shows ~5 V on the
//                AREF pin while this setting is in use. On the first test
//                with 0, every reading came out about 2x too high: AREF
//                wasn't really at 5 V (floating), so the ADC scale was off.
// Never select the internal 1.1 V.
#define ADC_REF_BITS (1 << REFS0)

// ADC channels
#define CH_V 0   // ADC0 / PC0 = Vmeas
#define CH_I 1   // ADC1 / PC1 = Imeas

// I peak source:
// 0 = half the peak-to-peak of all samples in the window (true measured
//     peak; noise biases it up slightly: about 1.2 % of full scale worst
//     case in the simulation)
// 1 = sqrt(2) x Irms (exact for sinusoidal R/L test loads)
#define IPEAK_FROM_RMS 1

// INT0 edges within this many Timer1 ticks of an accepted edge are ignored
// (noise near the crossing): 3000 x 0.5 us = 1.5 ms = 3/4 of a cycle
#define ZC_LOCKOUT_TICKS 3000U

// Frequency sanity limits (outside these, use nominal)
#define MAINS_NOMINAL_HZ 500.0f
#define MAINS_MIN_HZ 400.0f
#define MAINS_MAX_HZ 600.0f


//---- Scaling ----

// The reference voltage: with AVCC, the Xplained's 5 V (measure it at the
// Xplained's 5V pin). With external AREF, the voltage on the AREF pin.
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_COUNTS 1024.0f

//---- Voltage channel ----
//
// Difference amp: Vsensp (R3/R4 divider tap) -> R10 -> + input, R11 to Offset;
// Vsensn (top of the shunt, Isensp) -> R8 -> - input, R7 feedback.
// The divider's own resistance R3||R4 (2.58k) is in series with R10.
//
// Where R4's bottom end goes:
//   VSENSE_R4_TO_ISENSP 1 = moved to Isensp (the hardware fix): measures V_load
//   VSENSE_R4_TO_ISENSP 0 = still on GND (original board): the amp subtracts
//                           the full shunt voltage, and the firmware adds the
//                           missing part back (V_load = V_m + c x i)
// Check before choosing R8: TP_Vvf DC level ~2.1 V -> R8 = 8.2k,
// ~2.6 V -> R8 = 5.6k (then the peaks reach ~3.8 V: clips on an LM324).
#define VSENSE_R4_TO_ISENSP 0

#define Ra 55810.0f    // R3 (measured)
#define Rb 2700.0f     // R4
#define R_V10 5600.0f  // R10 (+ input resistor)
#define R_V11 8200.0f  // R11 (+ input to Offset)
#define R_V8 8200.0f   // R8  (- input resistor)   <- confirm on the board
#define R_V7 8200.0f   // R7  (feedback)

// Current: shunt R5 || R6, difference amp gain R12 / R13
#define RI_IN 3345.0f // R13 = R17 (measured)
#define RI_FB 8226.0f // R12 = R18 (measured)
#define Rs 0.553f   // calibrated value, 16 Oct

//---- Calibration (see CALIBRATION.md for the full procedure) ----
// Order: ADC_REF -> DC level -> PHASE_CORR_DEG -> CAL_V (no load)
//        -> CAL_I / OFFSET_I -> CAL_C (heaviest in-spec load).
// Interleaved values worked out on 16 Oct (c here already includes Rs, so
// CAL_C differs from the sample-matching value). After setting
// PHASE_CORR_DEG, re-check CAL_C (it was tuned with the misalignment in).
// CAL_V, CAL_I: true reading / displayed reading.
// CAL_C: scales the shunt correction c (R4 on GND only).
//   If CAL_I changes, rescale it: CAL_C x CAL_I_old / CAL_I_new.
#define CAL_V 0.958f
#define CAL_I 0.974f
#define CAL_C 0.969f

// Reading offsets, added AFTER the gain:  shown = CAL x measured + OFFSET.
// OFFSET_V in volts (added to Vrms), OFFSET_I in mA (added to Irms).
// P and Q are scaled by the same factors, so PF and phase stay as measured.
#define OFFSET_V 0.000f
#define OFFSET_I 0.0f

// Phase alignment between the V and I channels, in degrees.
// The interleaved maths cancels the SAMPLING skew exactly, but not a delay
// inside the amplifiers. The firmware rotates P and Q back by this angle.
// To calibrate: plain RESISTOR load of 20 ohm or more (with R4 on GND a
// load below c ~ 10 ohm flips V_m), read the UART line
//   "ph raw: -3.20deg ..."
// and copy that number here, sign included. Afterwards "th" should read
// ~0 deg and PF ~1.000 on the resistor.
// (+ = current appears to lag, - = current appears to lead.)
#define PHASE_CORR_DEG 0.0f

// DC level of each channel (what counts as "zero" in the samples):
// 1 = automatic: the average of all samples in the 1 s window. This
//     removes the Offset rail AND the op-amp offsets exactly; keep it
//     unless you have a reason not to.
// 0 = fixed: 512 counts + V_DC_TRIM / I_DC_TRIM (ADC counts, 1 count =
//     4.9 mV). The report's "DC vs 512" line prints the real levels.
#define DC_REMOVE_AUTO 1
#define V_DC_TRIM 0.0f
#define I_DC_TRIM 0.0f

// -- Derived voltage-channel constants (no need to edit) --
// k  = divider ratio, Rth = divider's own resistance
// wp = share of the + input signal reaching V+, G = non-inverting gain
// Vout - DC = a x V_load + (shunt term), with:
//   R4 on GND:    + side sees k x (V_load + Vs)         -> a = k wp G
//   R4 on Isensp: + side sees Vs + k x V_load           -> a = k wp G
//   - side always sees Vs x R7/R8
// so V_load = (Vout - DC) / a + c x i, with c in ohms:
//   R4 on GND:    c = (R7/R8 / a - 1) x Rs     (~10.3 ohm with R8 = 8.2k)
//   R4 on Isensp: c = (R7/R8 - wp G) / a x Rs  (~0 when the amp is balanced)
#define V_K (Rb / (Ra + Rb))
#define V_RTH (Ra * Rb / (Ra + Rb))
#define V_WP (R_V11 / (R_V10 + V_RTH + R_V11))
#define V_G (1.0f + R_V7 / R_V8)
#define V_B (R_V7 / R_V8)
#define V_A (V_K * V_WP * V_G)

#if VSENSE_R4_TO_ISENSP
#define V_CORR_OHMS_CALC ((V_B - V_WP * V_G) / V_A * Rs)
#else
#define V_CORR_OHMS_CALC ((V_B / V_A - 1.0f) * Rs)
#endif

#define V_CORR_OHMS (V_CORR_OHMS_CALC * CAL_C)

// Volts of V_m (the uncorrected reading) per ADC count
#define VOLTS_PER_COUNT ((ADC_REF / ADC_COUNTS) / V_A * CAL_V)

#define AMPS_PER_COUNT \
	((ADC_REF / ADC_COUNTS) * (RI_IN / RI_FB) / Rs * CAL_I)


//---- UART: 9600 8N1 ----

// 2 MHz / (16 x 13) = 9615 baud (+0.16 %)
#define BAUD_PRESCALE 12

// Must be a power of two (index wraps with a mask)
#define TX_BUFFER_SIZE 128

// 1 = also send the DC-level and phase-calibration lines
#define UART_EXTRA 1


//---- Pins ----

#define VZC_PIN PD2

#define DS1_PIN PD4
#define DS2_PIN PD5
#define DS3_PIN PD6
#define DS4_PIN PD7

#define SH_CP_PIN PC3
#define SH_DS_PIN PC4
#define SH_ST_PIN PC5


//---- Display ----

// Brightness 0-100 %. The digit is switched off early in each 2.5 ms slot
// (Timer2 Compare B). 100 = always on (no extra interrupt).
#define DISPLAY_BRIGHTNESS 100

// Unit letter in the 4th digit: 13.4U, 0.94A, 1.00W (segments: bit 0 = a
// ... bit 6 = g). A 7-segment digit can't draw a real W; 0x2A (b, d, f) is
// the usual stand-in. Change these if your team prefers other shapes.
#define SEG_UNIT_V 0x3E   // U
#define SEG_UNIT_A 0x77   // A
#define SEG_UNIT_W 0x2A   // P (approximation)


//---- Debug ----

// 1 = PB3 is high while the ADC ISR runs. Put a scope on it: high time is
// the ISR cost, and it should be well under the 260 us sample period.
#define DEBUG_ISR_TIMING 0

#define DEBUG_PIN PB3

#endif
