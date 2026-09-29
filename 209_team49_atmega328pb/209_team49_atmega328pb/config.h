/*
 * confid.h
 *
 * Created: 10/09/2026 1:20:03 pm
 *  Author: fbrad
 */ 


#ifndef CONFIG_H_
#define CONFIG_H_

// ===== SYSTEM CLOCK =====
#define F_CPU 2000000UL

// ===== AC SIGNAL =====
#define SAMPLES_PER_CHANNEL 14

// ===== TIMER1 =====
#define OCR1A_VALUE 299

// ===== TIMER0 =====
#define timer0_prescaler 64
#define timer0_freq (F_CPU/timer0_prescaler)

// ===== ADC =====
#define ADC_REF 5.0f
#define ADC_MAX 1023.0f

// ===== USART =====
#define BAUD_RATE 9600
#define BAUD_PRESCALE 12

// ===== AVERAGING =====
#define CYCLES_TO_AVERAGE 25

// ===== COMPONENT VALUES =====
#define Ra 20780.0f
#define Rb 1000.0f
#define R1 1000.0f
#define R2 2500.0f
#define Rs 0.5f

// ===== FIXED-POINT SHIFT =====
#define A_SHIFT 17
#define A_SCALE (1UL << A_SHIFT)

// ===== ZERO-CROSSING =====
#define VZC_PIN PD2

#endif