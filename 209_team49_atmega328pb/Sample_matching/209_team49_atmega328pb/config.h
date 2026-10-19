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

// Start-up offset check: expected ~2.1 V -> 2.1 / 5.0 x 1024 = ~430 counts.
// A value outside this window means the board isn't powered yet, so the
// offset is measured again until it is. Centre it on your TP_Offset reading.
#define BIAS_MIN_RAW 330
#define BIAS_MAX_RAW 530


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
#define IPEAK_FROM_RMS 1

// 1 = V peak = 1.414 x Vrms (clean sine source); 0 = largest sample
#define VPEAK_FROM_RMS 1

// LCD scroll: 500 mains cycles = 1 s (0.98-1.02 s across the +-2 % range)
#define MAINS_CYCLES_PER_SCROLL 500


//---- ADC scaling ----

// ADC reference. On the THT board AREF (Xplained pin 34) is wired to your
// board's 5 V rail, so use the external AREF setting (REFS1:0 = 00).
// Selecting AVCC would connect the Xplained's own (USB) 5 V to your board's
// 5 V inside the chip. Never select the internal 1.1 V either.
#define ADC_REF_BITS (1<<REFS0)// REFS1:0 = 01 → AVCC as ADC reference

// The reference is your board's 5 V rail (78L05 output, at AREF).
// Measure it with a multimeter (not the USB 5 V) and put the value here.
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_MAX 1023.0f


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

#define Ra 55810.0f   // R3 (measured)
#define Rb 2700.0f    // R4

#define RV_IN 8200.0f // R8 (8.2k: confirm on the board)
#define RV_FB 8200.0f // R7 = R11


//---- Original voltage wiring (R4 to GND) ----
// 1 = board NOT reworked: R4's bottom still goes to GND, so the amp outputs
//     0.0462 x Vin - V_shunt. The firmware adds back c x i to get V_load.
//     Needs R8 = 8.2k (check: TP_Vvf reads ~2.1 V DC).
// 0 = R4 moved to Isensp (hardware fix).
#define VSENSE_R4_TO_GND 1

// c = (1/a - 1) x Rs, a = 0.0462 (Vin to amp output), for R8 = 8.2k.
// Fine-tune it with CAL_C below, not here.
#define VSENSE_CORR_OHMS 10.32f


//---- Current channel ----

#define RI_IN 3345.0f // R13 = R17 (measured)
#define RI_FB 8226.0f // R12 = R18 (measured)

// R5 || R6
#define Rs 0.553f


//---- Calibration (see TUNING.md) ----
// CAL_V, CAL_I: multimeter reading / displayed reading.
//   Set CAL_V with the load DISCONNECTED (no current, so the shunt
//   correction is exactly zero), then CAL_I at an in-spec load.
// CAL_C: scales the shunt correction c (only used with VSENSE_R4_TO_GND 1).
//   Set it last, at the heaviest in-spec load, until V matches a multimeter
//   across the load.
#define CAL_V 1.007038259f
#define CAL_I 1.176980901f
#define CAL_C 0.969f
#define CAL_I_OFFSET_mA_X10 0UL   // offset off
#define CAL_I_OFFSET_FULL_mA 100U


//---- Fixed-point scaling ----

#define A_SHIFT 17
#define A_SCALE (1UL << A_SHIFT)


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

// Raw sample dump: about 180 bytes per block at 9600 baud, which stalls
// the main loop. Leave at 0 except when debugging.
#define OUTPUT_SAMPLES 0

#define DEBUG_PIN PB3

#endif