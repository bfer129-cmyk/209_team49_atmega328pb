/*
 * adc.h
 *
 * Created: 9/09/2026 2:45:29 pm
 * Author: fbrad
 */
#ifndef ADC_H_
#define ADC_H_

#include <avr/io.h>
#include <avr/interrupt.h>
#include "config.h"
#include "display.h"

extern volatile uint16_t v_samples[SAMPLES_PER_CHANNEL];
extern volatile uint16_t i_samples[SAMPLES_PER_CHANNEL];

extern volatile uint8_t samples_ready;

extern volatile uint8_t bias_collection;
extern volatile uint16_t bias_raw;

extern volatile uint16_t freq_counts[CYCLES_TO_AVERAGE];
extern volatile uint8_t freq_index;
extern volatile uint8_t freq_ready;
extern volatile uint8_t first_sample_freq;


// ===== ADC INITIALIZATION =====
// Initializes the ADC, timers, zero crossing, and startup bias reading.
void adc_init(void);


// ===== TIMER1 INITIALIZATION =====
// Configures Timer1 for regular ADC waveform sampling.
void timer1_init(void);


// ===== TIMER1 START =====
// Starts waveform sampling while pausing UART and display interrupts.
void timer1_start(void);


// ===== TIMER1 STOP =====
// Stops waveform sampling and restores UART and display interrupts.
void timer1_stop(void);


// ===== TIMER0 INITIALIZATION =====
// Configures Timer0 with prescaler 64 for frequency measurement.
void timer0_init(void);


// ===== TIMER0 START =====
// Starts Timer0 from zero for frequency timing.
void timer0_start(void);


// ===== TIMER0 STOP =====
// Stops Timer0 and clears its pending overflow flag.
void timer0_stop(void);


// ===== ZERO CROSSING INITIALIZATION =====
// Configures INT0 on PD2 for rising-edge zero-cross detection.
void zc_init(void);

#endif