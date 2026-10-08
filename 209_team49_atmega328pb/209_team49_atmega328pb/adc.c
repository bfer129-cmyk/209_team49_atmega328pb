/*
 * adc.c
 *
 * Created: 9/09/2026 2:45:02 pm
 * Author: fbrad
 */

#include <avr/io.h>
#include <avr/interrupt.h>

#include "adc.h"
#include "usart.h"


volatile uint16_t v_samples[SAMPLES_PER_CHANNEL];
volatile uint16_t i_samples[SAMPLES_PER_CHANNEL];

volatile uint8_t samples_ready = 0;

volatile uint8_t bias_collection = 1;
volatile uint16_t bias_raw = 0;

volatile uint16_t freq_counts[CYCLES_TO_AVERAGE];
volatile uint8_t freq_index = 0;
volatile uint8_t freq_ready = 0;
volatile uint8_t first_sample_freq = 1;

static volatile uint8_t sample_index = 0;
static volatile uint8_t adc_channel = 0;
static volatile uint8_t capturing = 0;

static volatile uint8_t timer0_overflow_count = 0;
static volatile uint8_t discard_first_sample = 0;


// ===== TIMER1 INITIALIZATION =====
// Configures Timer1 in CTC mode and leaves it stopped.
void timer1_init(void)
{
	TCCR1A = 0;

	TCCR1B = (1 << WGM12);

	OCR1A = OCR1A_VALUE;

	TCNT1 = 0;

	TIMSK1 &= ~(1 << OCIE1A);
}


// ===== TIMER1 START =====
// Starts Timer1 while pausing display and UART timing interference.
void timer1_start(void)
{
	// Completely blank the display during analogue sampling
	display_pause();

	// Pause UART interrupts
	usart_pause();

	TCNT1 = 0;

	TIFR1 = (1 << OCF1A);

	TIMSK1 |= (1 << OCIE1A);

	TCCR1B =
	(1 << WGM12) |
	(1 << CS10);
}

// ===== TIMER1 STOP =====
// Stops Timer1 and restores display and UART interrupts.
void timer1_stop(void)
{
	TCCR1B &= ~(
	(1 << CS12) |
	(1 << CS11) |
	(1 << CS10)
	);

	TCCR1B |= (1 << WGM12);

	TIMSK1 &= ~(1 << OCIE1A);

	TIFR1 = (1 << OCF1A);

	display_resume();

	usart_resume();
}


// ===== TIMER0 INITIALIZATION =====
// Configures Timer0 with prescaler 64 for frequency measurement.
void timer0_init(void)
{
	TCCR0A = 0;

	TCCR0B =
	(1 << CS01) |
	(1 << CS00);

	TIMSK0 = (1 << TOIE0);

	TCNT0 = 0;
}


// ===== TIMER0 START =====
// Starts Timer0 from zero using the divide-by-64 clock.
void timer0_start(void)
{
	TCNT0 = 0;

	timer0_overflow_count = 0;

	TIFR0 = (1 << TOV0);

	TCCR0B =
	(1 << CS01) |
	(1 << CS00);
}


// ===== TIMER0 STOP =====
// Stops Timer0 and clears any pending overflow flag.
void timer0_stop(void)
{
	TCCR0B &= ~(
	(1 << CS02) |
	(1 << CS01) |
	(1 << CS00)
	);

	TIFR0 = (1 << TOV0);
}


// ===== ZERO CROSSING INITIALIZATION =====
// Configures INT0 for a rising-edge zero-cross interrupt.
void zc_init(void)
{
	DDRD &= ~(1 << VZC_PIN);

	PORTD |= (1 << VZC_PIN);

	EICRA &= ~(
	(1 << ISC01) |
	(1 << ISC00)
	);

	EICRA |=
	(1 << ISC01) |
	(1 << ISC00);

	EIFR = (1 << INTF0);

		EIMSK |= (1 << INT0);
	}


	// ===== ADC INITIALIZATION =====
	// Configures the 250 kHz ADC and starts one startup bias conversion.
	void adc_init(void)
	{
		// Uses AVCC as the ADC voltage reference.
		ADMUX =
		(ADMUX & ~((1 << REFS1) | (1 << REFS0))) |
		(1 << REFS0);

		ADMUX &= ~(
		(1 << MUX3) |
		(1 << MUX2) |
		(1 << MUX1) |
		(1 << MUX0)
		);

		ADMUX |= (1 << MUX1);

		ADCSRA =
		(1 << ADEN) |
		(1 << ADIE) |
		(1 << ADPS1) |
		(1 << ADPS0);

		ADCSRB = 0;

		timer1_init();

		timer0_init();

		zc_init();

		sei();

		ADCSRA |= (1 << ADSC);
	}


	// ===== ADC INTERRUPT =====
	// Stores the startup bias or the current voltage/current waveform sample.
	ISR(ADC_vect)
	{
		if (bias_collection)
		{
			bias_raw = ADC;

			bias_collection = 0;

			ADMUX &= ~(
			(1 << MUX3) |
			(1 << MUX2) |
			(1 << MUX1) |
			(1 << MUX0)
			);

			return;
		}
		
		if (discard_first_sample)
		{
			discard_first_sample = 0;

			// Immediately start a fresh conversion
			ADCSRA |= (1 << ADSC);

			return;
		}

		if (adc_channel == 0)
		{
			v_samples[sample_index] = ADC;
		}
		else
		{
			i_samples[sample_index] = ADC;
		}


		sample_index++;


		if (sample_index >= SAMPLES_PER_CHANNEL)
		{
			sample_index = 0;

			timer1_stop();

			capturing = 0;


			if (adc_channel == 0)
			{
				adc_channel = 1;

				ADMUX &= ~(
				(1 << MUX3) |
				(1 << MUX2) |
				(1 << MUX1) |
				(1 << MUX0)
				);

				ADMUX |= (1 << MUX0);
				discard_first_sample = 1;
			}
			else
			{
				adc_channel = 0;

				ADMUX &= ~(
				(1 << MUX3) |
				(1 << MUX2) |
				(1 << MUX1) |
				(1 << MUX0)
				);
				discard_first_sample = 1;
				samples_ready = 1;
			}
		}
	}


	// ===== TIMER1 COMPARE INTERRUPT =====
	// Starts each timed ADC conversion when the ADC is idle.
	ISR(TIMER1_COMPA_vect)
	{
		if (!(ADCSRA & (1 << ADSC)))
		{
			ADCSRA |= (1 << ADSC);
		}
	}


	// ===== ZERO CROSSING INTERRUPT =====
	// Measures frequency and starts the next waveform capture.
	ISR(INT0_vect)
	{
		if (!freq_ready)
		{
			if (first_sample_freq)
			{
				first_sample_freq = 0;

				TCNT0 = 0;

				timer0_overflow_count = 0;
			}
			else
			{
				freq_counts[freq_index] =
				(uint16_t)TCNT0 +
				((uint16_t)timer0_overflow_count * 256U);

				timer0_overflow_count = 0;

				freq_index++;


				if (freq_index >= CYCLES_TO_AVERAGE)
				{
					freq_index = 0;

					freq_ready = 1;

					timer0_stop();

					first_sample_freq = 1;
				}


				TCNT0 = 0;
			}
		}


		if (bias_collection)
		{
			return;
		}


		if (samples_ready)
		{
			return;
		}


		if (capturing)
		{
			return;
		}


		capturing = 1;

		timer1_start();
	}


	// ===== TIMER0 OVERFLOW INTERRUPT =====
	// Extends Timer0 beyond its native 8-bit count range.
	ISR(TIMER0_OVF_vect)
	{
		timer0_overflow_count++;
	}