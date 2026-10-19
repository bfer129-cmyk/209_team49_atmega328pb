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
 * THT board (Xplained Mini). The voltage channel reports V_load: with R4
 * still on GND (the board as built) the firmware adds back the shunt
 * voltage the amp over-subtracts (VSENSE_R4_TO_GND, CAL_C).
 *
 * Calibration: see CALIBRATION.md. Display: 13.4U / 0.94A / 1.00W.
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>

#define F_CPU 2000000UL


//---- Sampling: 16 samples x 125 us = 2.000 ms = one 500 Hz cycle ----

#define SAMPLES_PER_CHANNEL 16
#define SAMPLES_SHIFT 4   // log2(SAMPLES_PER_CHANNEL)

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
#define IPEAK_FROM_RMS 1

// V peak source, same idea (largest sample read ~5 % high on this board).
// Always from Vrms when R4 is on GND.
#define VPEAK_FROM_RMS 1

// LCD scroll: 500 mains cycles = 1 s (0.98-1.02 s across the +-2 % range)
#define MAINS_CYCLES_PER_SCROLL 500


//---- ADC scaling ----

// ADC reference.
// (1 << REFS0) = AVCC (the Xplained's own 5 V). This is what worked on the
//                board, so it is the default.
// 0            = external AREF. Only if a multimeter shows ~5 V on the
//                AREF pin while this setting is in use. On the first test
//                with 0, every reading came out about 2x too high: AREF
//                wasn't really at 5 V (floating), so the ADC scale was off.
// Never select the internal 1.1 V.
#define ADC_REF_BITS (1 << REFS0)

// The reference voltage: with AVCC, the Xplained's 5 V (measure it at the
// Xplained's 5V pin). With external AREF, the voltage on the AREF pin.
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_MAX 1024.0f


//---- UART: 9600 8N1 ----

#define BAUD_RATE 9600

// 2 MHz / (16 x 13) = 9615 baud (+0.16 %)
#define BAUD_PRESCALE 12

#define TX_BUFFER_SIZE 128


//---- Voltage channel (V_load) ----
// Divider R3/R4 into the difference amp. The divider's Thevenin resistance
// R3||R4 = 2.58k sits in series with R10 (5.6k): 8.18k, which matches
// R8 = 8.2k, so the amp is balanced with gain R7 / R8 = 1.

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

// R5 || R6 (calibrated value, 16 Oct)
#define Rs 0.553f

// Channel signs: 1 if that amp inverts its signal (neither does on THT)
#define V_INVERTED 0
#define I_INVERTED 0


//---- Calibration (see CALIBRATION.md for the full procedure) ----
// Order: ADC_REF -> DC level -> PHASE_CORR_DEG -> CAL_V (no load)
//        -> CAL_I / OFFSET_I -> CAL_C (heaviest in-spec load).
// These are the values calibrated on this board on 16 Oct. After setting
// PHASE_CORR_DEG, re-check CAL_C (it was tuned with the misalignment in).
// CAL_V, CAL_I: true reading / displayed reading.
// CAL_C: scales the shunt correction c (only with VSENSE_R4_TO_GND 1).
//   If CAL_I changes, rescale it: CAL_C x CAL_I_old / CAL_I_new.
#define CAL_V 0.957f
#define CAL_I 0.974f
#define CAL_C 1.083f

// Reading offsets, added AFTER the gain:  shown = CAL x measured + OFFSET.
// OFFSET_V in volts (added to Vrms), OFFSET_I in mA (added to Irms).
// P and Q are scaled by the same factors, so PF and phase stay as measured.
#define OFFSET_V 0.000f
#define OFFSET_I 0.0f

// Phase alignment between the V and I channels, in degrees.
// The two amps don't delay the signal equally, so V and I samples are
// slightly misaligned and P is wrong (badly at PF 0.6). The firmware
// rotates P and Q back by this angle.
// To calibrate: plain RESISTOR load of 20 ohm or more (with R4 on GND a
// load below c ~ 10 ohm flips V_m), read the UART line
//   "ph raw: -3.20deg ..."
// and copy that number here, sign included. Afterwards "th" should read
// ~0 deg and PF ~1.000 on the resistor.
// (+ = current appears to lag, - = current appears to lead.)
#define PHASE_CORR_DEG 0.0f

// DC level of each channel (what counts as "zero" in the samples):
// 0 = the Offset rail reading + V_DC_TRIM / I_DC_TRIM below
// 1 = automatic: each cycle's own average (16 samples = exactly one mains
//     cycle), which also removes the op-amp offsets. Trims are ignored.
#define DC_REMOVE_AUTO 0

// ADC counts added to the Offset rail reading (1 count = 4.9 mV). Copy
// them from the UART line "DC vs Offset (counts): V +1.2  I -0.4".
#define V_DC_TRIM 0.0f
#define I_DC_TRIM 0.0f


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

// Raw sample dump: about 180 bytes per block at 9600 baud, which stalls
// the main loop. Leave at 0 except when debugging.
#define OUTPUT_SAMPLES 0

#define DEBUG_PIN PB3

#endif
