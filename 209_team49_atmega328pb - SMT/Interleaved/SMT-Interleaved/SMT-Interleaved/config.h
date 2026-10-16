/*
 * config.h  -  SMT board, interleaved-sampling version
 *
 * ADC alternates V, I, V, I ... at a fixed rate set by Timer1 in hardware.
 * Each 1 s window gives Vrms, Irms, I peak, P, Q, PF, phase and frequency.
 *
 * Spec: 14 Vrms +-10 %, 500 Hz +-2 %, 2 MHz clock, ADC <= 10 kHz,
 *       UART 9600 8N1, LCD shows Vrms / I peak (mA) / P (W), scroll 1 s.
 *
 * SMT board facts this file is based on:
 *  - 16 MHz crystal (Y1), divided by 8 in software -> 2 MHz
 *  - AREF pin tied to 5 V -> ADC uses the external AREF setting
 *  - Divider R1/R6 is referenced to Vis (top of shunt): measures V_load
 *  - Both signal amps are INVERTING around 2.5VB
 *  - Zero crossing (frequency only): Vzc on PB2, or the internal comparator
 */

#ifndef CONFIG_H_
#define CONFIG_H_

#include <avr/io.h>


//---- Clock ----

#define F_OSC 16000000UL
#define F_CPU 2000000UL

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
// removed in software, so op-amp offsets and the 2.5VB level don't matter.
#define ADC_MID 512


//---- ADC channels and reference ----

// AREF is wired to 5 V on this board, so REFS1:0 must be 00 (external AREF).
// Never select AVCC or the internal 1.1 V: they would be shorted to AREF.
#define ADC_REF_BITS 0

#define CH_V 0   // PC0 / ADC0 = Vvm
#define CH_I 1   // PC1 / ADC1 = Vim1

// Channel alternation uses ch ^ 1, so CH_V and CH_I must differ only in bit 0


//---- Zero crossing (frequency only) ----

// 0 = Vzc from U3B on PB2 (pin change), 1 = internal analogue comparator
#define ZC_SOURCE 0

#define VZC_PIN PB2

// After an accepted rising edge, further edges are ignored for this long:
// 3000 Timer1 ticks = 1.5 ms = 3/4 of a 500 Hz cycle. Blocks chatter at the
// crossing and false edges from noise at the falling crossing.
#define ZC_LOCKOUT_TICKS 3000U

// Frequency sanity limits (outside these, use nominal)
#define MAINS_NOMINAL_HZ 500.0f
#define MAINS_MIN_HZ 400.0f
#define MAINS_MAX_HZ 600.0f


//---- Scaling ----

// AREF = the 5 V rail. Measure it and put the real value here.
#define ADC_REF 5.0f

// Datasheet: ADC = Vin x 1024 / Vref
#define ADC_COUNTS 1024.0f

// Voltage (U2B): Vvs - Vis = V_load x R6 / (R1 + R6).
// - input through R15 (5.6k) + divider Thevenin R1||R6 (2.58k) = 8.18k,
// + input through R21 (8.2k), feedback R12 = R25 = 12k. Inverting.
#define Ra 56000.0f    // R1
#define Rb 2700.0f     // R6
#define RV_IN 8176.0f  // R15 + R1||R6
#define RV_FB 12000.0f // R12

// Current (U3A): gain R10 / R13, inverting
#define RI_IN 3300.0f  // R13 = R19
#define RI_FB 12000.0f // R10 = R23
#define Rs 0.5f        // R8 || R9

// Signs of the two channels (both amps invert). Only the product matters
// for P and Q, but set both correctly in case one is ever changed.
#define V_SIGN (-1.0f)
#define I_SIGN (-1.0f)

// Calibration trims for the +-5 % FS spec: compare with a multimeter
// and set these to (true reading / displayed reading).
#define CAL_V 1.000f
#define CAL_I 1.000f

#define VOLTS_PER_COUNT \
	((ADC_REF / ADC_COUNTS) * ((Ra + Rb) / Rb) * (RV_IN / RV_FB) * CAL_V)

#define AMPS_PER_COUNT \
	((ADC_REF / ADC_COUNTS) * (RI_IN / RI_FB) / Rs * CAL_I)

// I peak source:
// 0 = half the peak-to-peak of all samples in the window (measured)
// 1 = sqrt(2) x Irms (exact for sinusoidal R/L test loads)
#define IPEAK_FROM_RMS 0


//---- UART: 9600 8N1 ----

// 2 MHz / (16 x 13) = 9615 baud (+0.16 %)
#define BAUD_PRESCALE 12

// Must be a power of two (index wraps with a mask)
#define TX_BUFFER_SIZE 128

// 1 = also send Irms, S, Q, PF, phase, frequency and skipped samples
#define UART_EXTRA 1


//---- Display (74HC595 + 4 digit lines) ----

#define DIGIT_PORT PORTC
#define DIGIT_DDR DDRC
#define DS1_PIN PC2
#define DS2_PIN PC3
#define DS3_PIN PC4
#define DS4_PIN PC5

// 1 = a digit is on when its line is low (as on the THT board)
#define DIGIT_ACTIVE_LOW 1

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


//---- Debug ----

// 1 = DEBUG_PIN is high while the ADC ISR runs. Scope it: the high time is
// the ISR cost, and it must stay well under the 180 us sample period.
// PB0 is unused on the SMT board (pin 12).
#define DEBUG_ISR_TIMING 0

#define DEBUG_PIN PB0

#endif
