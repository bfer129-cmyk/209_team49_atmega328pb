/*
 * confid.h
 *
 * Created: 10/09/2026 1:20:03 pm
 *  Author: fbrad
 */ 


#ifndef CONFIG_H_
#define CONFIG_H_

#define F_CPU 2000000UL

#define SAMPLES_PER_CHANNEL 25
#define OCR1A_VALUE 159

#define timer0_prescaler 64
#define timer0_freq (F_CPU / timer0_prescaler)

#define ADC_REF 5.0f
#define ADC_MAX 1023.0f

#define BAUD_RATE 9600
#define BAUD_PRESCALE 12
#define TX_BUFFER_SIZE 128

#define PHASE_OFFSET_MDEG 0UL

#define CYCLES_TO_AVERAGE 200


// ===== VOLTAGE SENSING =====

// Input divider
#define Ra 56000.0f
#define Rb 2700.0f

// Voltage conditioning op-amp
#define RV_IN 2700.0f
#define RV_FB 8200.0f


// ===== CURRENT SENSING =====

// Current conditioning op-amp
#define RI_IN 3300.0f
#define RI_FB 8200.0f
#define Rs 0.5f


#define A_SHIFT 17
#define A_SCALE (1UL << A_SHIFT)


#define VZC_PIN PD2

#define DS1_PIN PD4
#define DS2_PIN PD5
#define DS3_PIN PD6
#define DS4_PIN PD7

#define SH_CP_PIN PC3
#define SH_DS_PIN PC4
#define SH_ST_PIN PC5


#define voltage_LED PB0
#define curret_LED PB1
#define power_LED PB2
#define energy_LED PB3


#endif
