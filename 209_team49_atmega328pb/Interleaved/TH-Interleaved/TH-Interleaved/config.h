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

// ADC reference. On the THT board AREF (Xplained pin 34) is wired to your
// board's 5 V rail, so use the external AREF setting (REFS1:0 = 00).
// Selecting AVCC would connect the Xplained's own (USB) 5 V to your board's
// 5 V inside the chip. Never select the internal 1.1 V either.
#define ADC_REF_BITS (1<<REFS0)

// ADC channels
#define CH_V 0   // ADC0 / PC0 = Vmeas
#define CH_I 1   // ADC1 / PC1 = Imeas

// I peak source:
// 0 = half the peak-to-peak of all samples in the window (true measured
//     peak; noise biases it up slightly: about 1.2 % of full scale worst
//     case in the simulation)
// 1 = sqrt(2) x Irms (exact for sinusoidal R/L test loads)
#define IPEAK_FROM_RMS 0

// INT0 edges within this many Timer1 ticks of an accepted edge are ignored
// (noise near the crossing): 3000 x 0.5 us = 1.5 ms = 3/4 of a cycle
#define ZC_LOCKOUT_TICKS 3000U

// Frequency sanity limits (outside these, use nominal)
#define MAINS_NOMINAL_HZ 500.0f
#define MAINS_MIN_HZ 400.0f
#define MAINS_MAX_HZ 600.0f


//---- Scaling ----

// The ADC reference is your board's 5 V rail (the 78L05 output, at AREF).
// Measure it with a multimeter (not the USB 5 V) and put the value here.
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
#define VSENSE_R4_TO_ISENSP 1

#define Ra 55810.0f    // R3 (measured)
#define Rb 2700.0f     // R4
#define R_V10 5600.0f  // R10 (+ input resistor)
#define R_V11 8200.0f  // R11 (+ input to Offset)
#define R_V8 8200.0f   // R8  (- input resistor)   <- confirm on the board
#define R_V7 8200.0f   // R7  (feedback)

// Current: shunt R5 || R6, difference amp gain R12 / R13
#define RI_IN 3345.0f // R13 = R17 (measured)
#define RI_FB 8226.0f // R12 = R18 (measured)
#define Rs 0.553f

// Calibration trims for the +-5 % FS spec:
// CAL_V, CAL_I: (multimeter reading / displayed reading). Set CAL_V with the
//               load DISCONNECTED (no current, so the correction is zero).
// CAL_C:        scales the shunt correction c. With R4 on GND, set it last,
//               at full load, until V matches a multimeter across the load.
#define CAL_V 0.958f
#define CAL_I 0.984f
#define CAL_C 0.969f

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

// 1 = also send Irms, S, Q, PF, phase, frequency and skipped samples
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


//---- Debug ----

// 1 = PB3 is high while the ADC ISR runs. Put a scope on it: high time is
// the ISR cost, and it should be well under the 260 us sample period.
#define DEBUG_ISR_TIMING 0

#define DEBUG_PIN PB3

#endif
