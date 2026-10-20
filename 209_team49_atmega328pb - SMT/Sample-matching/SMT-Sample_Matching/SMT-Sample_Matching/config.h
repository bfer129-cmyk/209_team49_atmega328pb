/*
 * config.h  -  SMT board, current design (V then I captured per cycle)
 *
 * Spec: 14 Vrms +-10 %, 500 Hz +-2 %, 2 MHz clock, ADC <= 10 kHz,
 *       UART 9600 8N1, LCD Vrms / I peak / P, scroll 1 s (shown as 13.4U / 0.94A / 1.00P).
 *
 * SMT board facts this file is based on:
 *  - 16 MHz crystal (Y1), divided by 8 in software -> 2 MHz
 *  - AREF pin tied to 5 V (same net as AVCC) -> external AREF setting
 *  - Divider R1/R6 is referenced to Vis (top of shunt): measures V_load
 *  - Both signal amps are INVERTING around 2.5VB
 *  - Zero crossing: Vzc (U3B, with hysteresis) on PB2, or the internal
 *    analogue comparator (Vvm on AIN0/PD6, 2.5VB on AIN1/PD7)
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>


//---- Clock ----

// Crystal frequency, and the system clock the spec asks for
#define F_OSC 16000000UL
#define F_CPU 2000000UL

// CLKPR divider = F_OSC / F_CPU (main.c sets it at start-up)
#if (F_OSC / F_CPU) == 1
#define SYSCLK_DIV_BITS 0
#elif (F_OSC / F_CPU) == 2
#define SYSCLK_DIV_BITS (1 << CLKPS0)
#elif (F_OSC / F_CPU) == 4
#define SYSCLK_DIV_BITS (1 << CLKPS1)
#elif (F_OSC / F_CPU) == 8
#define SYSCLK_DIV_BITS ((1 << CLKPS1) | (1 << CLKPS0))
#elif (F_OSC / F_CPU) == 16
#define SYSCLK_DIV_BITS (1 << CLKPS2)
#else
#error "F_OSC / F_CPU must be 1, 2, 4, 8 or 16"
#endif


//---- Sampling: 16 samples x 125 us = 2.000 ms = one 500 Hz cycle ----

#define SAMPLES_PER_CHANNEL 16
#define SAMPLES_SHIFT 4   // log2(SAMPLES_PER_CHANNEL)

// Timer1 prescaler 1 -> 0.5 us per tick
#define TIMER1_CLOCK_BITS (1 << CS10)

// (249 + 1) x 0.5 us = 125 us per sample -> 8 kHz ADC rate (spec <= 10 kHz).
// Start-up value; then adjusted so 16 samples span one measured cycle.
#define OCR1A_VALUE 249

// Limits for that adjustment (Timer1 ticks per sample):
// 230 = 115 us (conversion is 104 us; 8.7 kHz), 280 = 140 us (~446 Hz)
#define SAMPLE_TICKS_MIN 230UL
#define SAMPLE_TICKS_MAX 280UL

// 2 MHz / 16 = 125 kHz ADC clock -> 104 us per conversion
#define ADC_PRESCALER_BITS (1 << ADPS2)

#define BIAS_SAMPLES 32


//---- ADC channels and reference ----

// ADC reference: AVCC (REFS1:0 = 01), as in your 18 Oct firmware (the one
// your calibration below was measured with). AVCC (U4-18) and AREF (U4-20)
// are the same 5 V net on the SMT board, so external AREF (0) would read
// the same. Never select the internal 1.1 V.
#define ADC_REF_BITS (1 << REFS0)

// Start-up check of the 2.5VB rail (ADC6). Expected ~512 counts (2.5 V of 5 V).
// Outside this range the reading is treated as bad: a warning is printed and
// the nominal value is used instead, so the measurements stay sensible.
#define BIAS_MIN_RAW 200
#define BIAS_MAX_RAW 800
#define BIAS_NOMINAL_RAW 512

#define ADC_CH_V 0      // PC0 / ADC0 = Vvm
#define ADC_CH_I 1      // PC1 / ADC1 = Vim1
#define ADC_CH_BIAS 6   // PE2 / ADC6 = 2.5VB


//---- Zero crossing ----

// 0 = Vzc from U3B (comparator with ~50 mV hysteresis) on PB2, pin change
// 1 = internal analogue comparator, AIN0 (Vvm) vs AIN1 (2.5VB), no hysteresis
#define ZC_SOURCE 0

#define VZC_PIN PB2

// After an accepted rising edge, further edges are ignored for this long.
// 47 Timer0 counts x 32 us = 1.5 ms = 3/4 of a 500 Hz cycle. That blocks
// both chatter right after the crossing and false rising edges caused by
// noise at the falling crossing (1 ms later). Needed for ZC_SOURCE 1.
#define ZC_LOCKOUT_COUNTS 47


//---- Frequency and timing ----

#define timer0_prescaler 64

// 31.25 kHz -> about 62.5 counts per 500 Hz cycle
#define timer0_freq (F_CPU / timer0_prescaler)

#define CYCLES_TO_AVERAGE 100

// LCD scroll: 500 mains cycles = 1 s (0.98-1.02 s across the +-2 % range)
#define MAINS_CYCLES_PER_SCROLL 500

// I peak source:
// 0 = largest sample (noise pushes it high: ~19 % high at light load on the
//     THT board)
// 1 = sqrt(2) x Irms (exact for the sinusoidal R/L test loads)
#define IPEAK_FROM_RMS 0

// V peak source, same idea (THT board: largest sample read ~5 % high)
#define VPEAK_FROM_RMS 0


//---- ADC scaling ----

// The reference voltage: the board's 5 V rail (AVCC). Measure it at TP_5V
// with a multimeter WHILE RUNNING, at the final display brightness (the
// display current moves this rail), and put the real value here.
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_MAX 1024.0f


//---- UART: 9600 8N1 ----

#define BAUD_RATE 9600

// 2 MHz / (16 x 13) = 9615 baud (+0.16 %)
#define BAUD_PRESCALE 12

#define TX_BUFFER_SIZE 128

// UART report format.
// 0 = exactly the original format the website reads, nothing else:
//       rV, pV, rC, pC, rP, aP, qP, PF, th, fq, En, then a blank line
//     (only "Power Monitor Started" at power-up)
// 1 = the same 11 lines, then extra lines for calibration and debugging
//     (dp, DC levels, ph raw) and start-up / warning messages.
//     Turn on while calibrating; turn off for the website / demo.
#define UART_EXTRA 0


//---- Voltage channel (U2B) ----
// Divider R1 / R6 from Vac to Vis gives Vvs - Vis = V_load x R6 / (R1 + R6).
// U2B: - input through R15 (5.6k) + divider Thevenin R1||R6 (2.58k) = 8.18k,
//      + input through R21 (8.2k), feedback R12 = R25 = 12k.
// V_out = 2.5VB - (12k / 8.18k) x (Vvs - Vis)  -> inverted

#define Ra 55830.0f   // R1
#define Rb 2698.0f    // R6

#define RV_IN 8173.0f  // R15 + R1||R6
#define RV_FB 11980.0f // R12

#define V_INVERTED 1


//---- Current channel (U3A) ----
// V_out = 2.5VB - (R10 / R13) x V_shunt  -> inverted

#define RI_IN 3290.0f  // R13 = R19
#define RI_FB 11980.0f // R10 = R23

// R8 || R9 = 1 ohm || 1 ohm. The value your calibration below goes with.
// If you change it, redo CAL_I / OFFSET_I.
#define Rs 0.525f

#define I_INVERTED 1


//---- Calibration (see CALIBRATION.md for the full procedure) ----
// Order: ADC_REF -> DC level -> PHASE_CORR_DEG -> CAL_V -> CAL_I/OFFSET_I.
// Start from these reset values, then for each step:
//   CAL_V = CAL_V_old x (true Vrms / shown Vrms)
//   CAL_I, OFFSET_I from two loads (see CALIBRATION.md)
// Your 18 Oct values (30 % brightness, Rs 0.525, AVCC): matched the scope
// to ~0.5 % on V and I. Recheck after setting PHASE_CORR_DEG (P only).
#define CAL_V 1.000f
#define CAL_I 1.000f

// Reading offsets, added AFTER the gain:  shown = CAL x measured + OFFSET.
// OFFSET_V in volts (added to Vrms), OFFSET_I in mA (added to Irms).
// V peak / I peak follow when VPEAK_FROM_RMS / IPEAK_FROM_RMS = 1. P is
// scaled by the same factors, so PF and Q stay as measured.
// Fix the DC level below first: a wrong DC level is the usual real cause of
// a reading that is off by a fixed amount.
#define OFFSET_V 0.000f
#define OFFSET_I 0.0f

// Phase alignment between the V and I channels, in degrees.
// The two amplifiers don't delay the signal equally (e.g. C9 across R12 in
// the V amp), so V and I samples are misaligned and P is wrong, badly so at
// PF 0.6. The firmware rotates P and Q back by this angle.
// To calibrate: connect a plain RESISTOR load, read the UART line
//   "ph raw: -14.10deg ..."
// and copy that number here (sign included). After rebuilding, "th" should
// read ~0 deg and PF ~1.000 on the resistor.
// (+ = current appears to lag, - = current appears to lead.)
#define PHASE_CORR_DEG 0.0f

// Phase alignment between the V and I channels, in degrees.
// The two amplifiers don't delay the signal equally (e.g. C9 across R12 in
// the V amp), so V and I samples are misaligned and P is wrong, badly so at
// PF 0.6. The firmware rotates P and Q back by this angle.
// To calibrate: connect a plain RESISTOR load, read the UART line
//   "ph raw: -14.10deg ..."
// and copy that number here (sign included). After rebuilding, "th" should
// read ~0 deg and PF ~1.000 on the resistor.
// (+ = current appears to lag, - = current appears to lead.)
#define PHASE_CORR_DEG 0.0f


//---- DC level of each channel (what counts as "zero" in the samples) ----
// 0 = the 2.5VB rail reading (ADC6) + V_DC_TRIM / I_DC_TRIM below
// 1 = automatic: each cycle's own average (16 samples = exactly one mains
//     cycle), which also removes the op-amp offsets. Trims are ignored.
#define DC_REMOVE_AUTO 0

// ADC counts added to the 2.5VB reading for each channel (1 count = 4.9 mV).
// Copy the "DC" line from the UART report: it prints how far each channel's
// real DC level sits from 2.5VB. Fractions are fine (e.g. 1.5f).
#define V_DC_TRIM 0.0f
#define I_DC_TRIM 0.0f


//---- Fixed-point scaling ----

#define A_SHIFT 17
#define A_SCALE (1UL << A_SHIFT)


//---- Display (74HC595 + 4 digit lines) ----

// Digit select lines DS1-DS4 on PC2-PC5
#define DIGIT_PORT PORTC
#define DIGIT_DDR DDRC
#define DS1_PIN PC2
#define DS2_PIN PC3
#define DS3_PIN PC4
#define DS4_PIN PC5

// 1 = a digit is on when its line is low (as on the THT board)
#define DIGIT_ACTIVE_LOW 1

// Shift register: data PE0, clock PD2, latch PD4, output enable PD3
#define SH_DS_PORT PORTE
#define SH_DS_DDR DDRE
#define SH_DS_PIN PE0

#define SH_CP_PORT PORTD
#define SH_CP_DDR DDRD
#define SH_CP_PIN PD2

#define SH_ST_PORT PORTD
#define SH_ST_DDR DDRD
#define SH_ST_PIN PD4

// 74HC595 OE is active low: driven low = outputs on
#define SH_OE_PORT PORTD
#define SH_OE_DDR DDRD
#define SH_OE_PIN PD3

// Unit letter in the 4th digit: 13.4U, 0.94A, 1.00P (segments: bit 0 = a
// ... bit 6 = g). A 7-segment digit can't draw V or W, hence U and P.
#define SEG_UNIT_V 0x3E   // U
#define SEG_UNIT_A 0x77   // A
#define SEG_UNIT_P 0x73   // P

// Display brightness, 0-100 %. PD3 (OE) is also OC2B, so Timer2 drives OE
// with hardware PWM: no extra CPU time. Change at run time with
// display_set_brightness(). 100 = as bright as before (~99 %).
#define DISPLAY_BRIGHTNESS 30


//---- Debug ----

// Raw sample dump: ~180 bytes per block, stalls the main loop. Keep 0.
#define OUTPUT_SAMPLES 0

#endif
