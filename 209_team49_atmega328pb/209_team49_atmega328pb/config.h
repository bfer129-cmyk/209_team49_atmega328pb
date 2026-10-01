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
#define TX_BUFFER_SIZE 128

// ===== AVERAGING =====
#define CYCLES_TO_AVERAGE 100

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

// ===== DISPLAY =====
#define DS1_PIN  PD4
#define DS2_PIN  PD5
#define DS3_PIN  PD6
#define DS4_PIN  PD7

#define SH_CP_PIN PC3
#define SH_DS_PIN PC4
#define SH_ST_PIN PC5

#endif