/*
 * config.h  -  interleaved-sampling version
 *
 * ADC alternates V, I, V, I ... at a fixed rate set by Timer1 in hardware.
 * Each 1 s window gives Vrms, Irms, I peak, P, Q, PF, phase and frequency.
 *
 * Spec: 14 Vrms +-10 %, 500 Hz +-2 %, 2 MHz clock, ADC <= 10 kHz,
 *       UART 9600 8N1, LCD shows Vrms / I peak (mA) / P (W), scroll 1 s.
 *
 * Voltage channel measures V_load (hardware change: R4's bottom moved from
 * GND to the Isensp node, R8 changed 5.6k -> 8.2k).
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>

#define F_CPU 2000000UL


//---- Sampling ----

// Timer1 ticks (prescaler 1 = 0.5 us) per conversion: 360 -> 180 us.
// ADC rate 5.56 kHz (spec <= 10 kHz); each channel 2.78 kHz.
// 5.56 samples per 500 Hz cycle is deliberately not a whole number, so the
// sample points walk across the waveform and the peak is found accurately.
#define SAMPLE_TICKS 360U

#define SAMPLE_PERIOD_S (SAMPLE_TICKS / (float)F_CPU)

// Measurement window: 5556 x 180 us = 1.000 s. Also the UART report
// and LCD scroll period.
#define WINDOW_SLOTS 5556U

// The next trigger must be at least this far ahead (Timer1 ticks) when
// OCR1B is written, or it is pushed to the following period (see adc.c).
#define ADC_ARM_MARGIN_TICKS 40U

// Samples are stored as ADC - 512. The real DC level of each channel is
// removed in software, so op-amp offsets and the Offset rail don't matter.
#define ADC_MID 512

// ADC channels
#define CH_V 0   // ADC0 / PC0 = Vmeas
#define CH_I 1   // ADC1 / PC1 = Imeas

// I peak source:
// 0 = half the peak-to-peak of all samples in the window (true measured
//     peak; noise biases it up slightly: about 1.2 % of full scale worst
//     case in the simulation)
// 1 = sqrt(2) x Irms (exact for sinusoidal R/L test loads)
#define IPEAK_FROM_RMS 0

// Frequency sanity limits (outside these, use nominal)
#define MAINS_NOMINAL_HZ 500.0f
#define MAINS_MIN_HZ 400.0f
#define MAINS_MAX_HZ 600.0f


//---- Scaling ----

// Measure the real 5 V rail with a multimeter and put the value here
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_COUNTS 1024.0f

// Voltage: divider R3/R4 referenced to Isensp, so the difference amp sees
// V_load x Rb / (Ra + Rb). R3||R4 (2.58k) + R10 (5.6k) = 8.18k matches
// R8 = 8.2k, so the gain is R7 / R8 = 1.
#define Ra 55810.0f   // R3 (measured)
#define Rb 2700.0f    // R4
#define RV_IN 8200.0f // R8
#define RV_FB 8200.0f // R7 = R11

// Current: shunt R5 || R6, difference amp gain R12 / R13
#define RI_IN 3345.0f // R13 = R17 (measured)
#define RI_FB 8226.0f // R12 = R18 (measured)
#define Rs 0.5f

// Calibration trims for the +-5 % FS spec: compare with a multimeter
// and set these to (true reading / displayed reading).
#define CAL_V 1.000f
#define CAL_I 1.000f

#define VOLTS_PER_COUNT \
	((ADC_REF / ADC_COUNTS) * ((Ra + Rb) / Rb) * (RV_IN / RV_FB) * CAL_V)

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
// the ISR cost, and it should be well under the 180 us sample period.
#define DEBUG_ISR_TIMING 0

#define DEBUG_PIN PB3

#endif
