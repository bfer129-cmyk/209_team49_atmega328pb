/*
 * config.h
 *
 * Created: 10/09/2026 1:20:03 pm
 * Author: fbrad
 *
 * Updated for the ELECTENG 209 spec:
 *   source 14 Vrms +-10 %, 500 Hz +-2 %, MCU clock 2 MHz,
 *   ADC conversion rate <= 10 kHz, UART 9600 8N1, LCD scroll 1 s.
 *
 * Voltage channel now measures V_load (needs the hardware change:
 * R4's bottom moved from GND to the Isensp node, R8 changed 5.6k -> 8.2k).
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>

#define F_CPU 2000000UL


//---- Sampling: 16 samples x 125 us = 2.000 ms = one 500 Hz cycle ----

#define SAMPLES_PER_CHANNEL 16

// Timer1 prescaler 1 -> 0.5 us per tick
#define TIMER1_CLOCK_BITS (1 << CS10)

// (249 + 1) x 0.5 us = 125 us per sample -> 8 kHz ADC rate (spec: <= 10 kHz).
// This is the start-up value; once the frequency is measured, the period
// is adjusted so 16 samples always span one cycle (see average_and_store).
#define OCR1A_VALUE 249

// Limits for that adjustment, in Timer1 ticks per sample:
// 230 ticks = 115 us (conversion takes 104 us; 8.7 kHz, under 10 kHz)
// 280 ticks = 140 us (covers down to ~446 Hz)
#define SAMPLE_TICKS_MIN 230UL
#define SAMPLE_TICKS_MAX 280UL

// 2 MHz / 16 = 125 kHz ADC clock -> 104 us per conversion (fits in 125 us).
// Free-running bias conversions run at 125 kHz / 13 = 9.6 kHz, also under 10 kHz.
#define ADC_PRESCALER_BITS (1 << ADPS2)

#define BIAS_SAMPLES 32


//---- Frequency and timing ----

#define timer0_prescaler 64

// 31.25 kHz -> about 62.5 counts per 500 Hz cycle (never overflows now)
#define timer0_freq (F_CPU / timer0_prescaler)

#define CYCLES_TO_AVERAGE 100

// I peak source:
// 0 = largest sample. 16 samples locked to the zero crossing can miss the
//     true peak by up to 2 %, and noise pushes it up; worst case in the
//     simulation was 3.5 % of full scale.
// 1 = sqrt(2) x Irms. Exact for the sinusoidal (R/L) test loads; 0.2 %.
#define IPEAK_FROM_RMS 0

// LCD scroll: 500 mains cycles = 1 s (0.98-1.02 s across the +-2 % range)
#define MAINS_CYCLES_PER_SCROLL 500


//---- ADC scaling ----

// Measure the real 5 V rail with a multimeter and put the value here
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_MAX 1024.0f


//---- UART: 9600 8N1 ----

#define BAUD_RATE 9600

// 2 MHz / (16 x 13) = 9615 baud (+0.16 %)
#define BAUD_PRESCALE 12

#define TX_BUFFER_SIZE 128


//---- Voltage channel (V_load) ----
// Divider R3/R4 is now referenced to the shunt top (Isensp), so
// Vsensp - Vsensn = V_load x Rb / (Ra + Rb).
// The divider's Thevenin resistance R3||R4 = 2.58k sits in series with
// R10 (5.6k): 8.18k, which matches R8 = 8.2k, so the amp is balanced
// with gain R7 / R8 = 1.

#define Ra 56000.0f   // R3 (measured)
#define Rb 2700.0f    // R4

#define RV_IN 8200.0f // R8 (8.2k: confirm on the board)
#define RV_FB 8200.0f // R7 = R11


//---- Original voltage wiring (R4 to GND) ----
// 1 = board NOT reworked: R4's bottom still goes to GND, so the amp outputs
//     0.0462 x Vin - V_shunt. The firmware adds back c x i to get V_load.
//     Needs R8 = 8.2k (check: TP_Vvf reads ~2.1 V DC).
// 0 = R4 moved to Isensp (hardware fix).
#define VSENSE_R4_TO_GND 0

// c = (1/a - 1) x Rs, a = 0.0462 (Vin to amp output). Calibrate: with the
// full load on, adjust until V matches a multimeter across the load.
#define VSENSE_CORR_OHMS 10.32f


//---- Current channel ----

#define RI_IN 3345.0f // R13 = R17 (measured)
#define RI_FB 8226.0f // R12 = R18 (measured)

// R5 || R6. To calibrate against a multimeter, nudge Ra (voltage)
// and Rs (current) until the readings agree.
#define Rs 0.4638f


//---- Fixed-point scaling ----

#define A_SHIFT 17
#define A_SCALE (1UL << A_SHIFT)


//---- Pins ----

#define VZC_PIN PB2

#define DS1_PIN PC2
#define DS2_PIN PC3
#define DS3_PIN PC4
#define DS4_PIN PC5

#define SH_CP_PIN PD2
#define SH_DS_PIN PE0
#define SH_ST_PIN PD4


//---- Debug ----

// Raw sample dump: about 180 bytes per block at 9600 baud, which stalls
// the main loop. Leave at 0 except when debugging.
#define OUTPUT_SAMPLES 0

#define DEBUG_PIN PB3

#endif
