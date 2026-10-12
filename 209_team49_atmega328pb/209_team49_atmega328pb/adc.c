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
#include "display.h"
#include "config.h"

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
static volatile uint8_t capturing = 0;

static volatile uint8_t timer0_overflow_count = 0;

static volatile uint8_t discard_first_sample = 0;

static volatile uint32_t bias_sum = 0;
static volatile uint8_t bias_count = 0;
static volatile uint8_t bias_first_conversion = 1;

typedef enum
{
	STATE_VOLTAGE,
	STATE_CURRENT,
	STATE_REST

} MeasurementState;

static volatile MeasurementState measurement_state =
STATE_VOLTAGE;


//---- Initialize Timer1 ----
void timer1_init(void)
{
	TCCR1A = 0;

	TCCR1B =
		(1 << WGM12);

	OCR1A =
		OCR1A_VALUE;

	TCNT1 = 0;

	TIMSK1 &=
		~(1 << OCIE1A);
}


//---- Start Timer1 sampling ----
void timer1_start(void)
{
	display_pause();

	usart_pause();

	TCNT1 = 0;

	TIFR1 =
	(1 << OCF1A);

	TIMSK1 |=
	(1 << OCIE1A);

	TCCR1B =
	(1 << WGM12) |
	(1 << CS11);

	ADCSRA |=
	(1 << ADSC);
}


//---- Stop Timer1 sampling ----
void timer1_stop(void)
{
	TCCR1B &= ~(
		(1 << CS12) |
		(1 << CS11) |
		(1 << CS10)
	);

	TCCR1B |=
		(1 << WGM12);

	TIMSK1 &=
		~(1 << OCIE1A);

	TIFR1 =
		(1 << OCF1A);

	display_resume();

	usart_resume();
}


//---- Initialize Timer0 ----
void timer0_init(void)
{
	TCCR0A = 0;

	TCCR0B =
		(1 << CS01) |
		(1 << CS00);

	TIMSK0 =
		(1 << TOIE0);

	TCNT0 = 0;
}


//---- Start Timer0 ----
void timer0_start(void)
{
	TCNT0 = 0;

	timer0_overflow_count = 0;

	TIFR0 =
		(1 << TOV0);

	TCCR0B =
		(1 << CS01) |
		(1 << CS00);
}


//---- Stop Timer0 ----
void timer0_stop(void)
{
	TCCR0B &= ~(
		(1 << CS02) |
		(1 << CS01) |
		(1 << CS00)
	);

	TIFR0 =
		(1 << TOV0);
}


//---- Initialize voltage zero crossing ----
void zc_init(void)
{
	DDRD &=
		~(1 << VZC_PIN);

	PORTD |=
		(1 << VZC_PIN);

	EICRA &= ~(
		(1 << ISC01) |
		(1 << ISC00)
	);

	EICRA |=
		(1 << ISC01) |
		(1 << ISC00);

	EIFR =
		(1 << INTF0);

	EIMSK |=
		(1 << INT0);
}


//---- Initialize ADC ----
void adc_init(void)
{
	//DDRB |=
	//(1 << DEBUG_PIN);
//
	//PORTB &=
	//~(1 << DEBUG_PIN);
	
	ADMUX =
		(1 << REFS0) |
		(1 << MUX1);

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

	ADCSRA |=
		(1 << ADSC);
}


//---- Process ADC conversion ----
ISR(ADC_vect)
{
	if (bias_collection)
	{
		if (bias_first_conversion)
		{
			bias_first_conversion = 0;

			ADCSRA |=
				(1 << ADSC);

			return;
		}

		bias_sum +=
			ADC;

		bias_count++;

		if (bias_count < BIAS_SAMPLES)
		{
			ADCSRA |=
				(1 << ADSC);

			return;
		}

		bias_raw =
			(uint16_t)(
				bias_sum /
				BIAS_SAMPLES
			);

		bias_collection = 0;

		ADMUX &= ~(
			(1 << MUX3) |
			(1 << MUX2) |
			(1 << MUX1) |
			(1 << MUX0)
		);

		discard_first_sample = 1;

		ADCSRA |=
			(1 << ADSC);

		return;
	}

	if (discard_first_sample)
	{
		discard_first_sample = 0;

		return;
	}

		if (!capturing)
		{
			return;
		}

if (measurement_state == STATE_VOLTAGE)
{
	v_samples[sample_index] =
	ADC;

	//PORTB ^=
	//(1 << DEBUG_PIN);
}
else if (measurement_state == STATE_CURRENT)
{
	i_samples[sample_index] =
	ADC;

	//PORTB ^=
	//(1 << DEBUG_PIN);
}


		sample_index++;


		if (sample_index >= SAMPLES_PER_CHANNEL)
		{
			sample_index = 0;

			timer1_stop();

			capturing = 0;


			if (measurement_state == STATE_VOLTAGE)
			{
				measurement_state =
				STATE_CURRENT;

				ADMUX &= ~(
				(1 << MUX3) |
				(1 << MUX2) |
				(1 << MUX1) |
				(1 << MUX0)
				);

				ADMUX |=
				(1 << MUX0);
			}
			else if (measurement_state == STATE_CURRENT)
			{
				measurement_state =
				STATE_REST;

				samples_ready = 1;

				ADMUX &= ~(
				(1 << MUX3) |
				(1 << MUX2) |
				(1 << MUX1) |
				(1 << MUX0)
				);

				discard_first_sample = 1;

				ADCSRA |=
				(1 << ADSC);
			}
		}
}


//---- Start timed ADC conversion ----
ISR(TIMER1_COMPA_vect)
{
	if (
		capturing &&
		!(ADCSRA & (1 << ADSC))
	)
	{
		ADCSRA |=
			(1 << ADSC);
	}
}


//---- Process voltage zero crossing ----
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
				(
					(uint16_t)timer0_overflow_count *
					256U
				);

			timer0_overflow_count = 0;

			freq_index++;

			if (
				freq_index >=
				CYCLES_TO_AVERAGE
			)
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


		if (capturing)
		{
			return;
		}


		if (measurement_state == STATE_REST)
		{
			measurement_state =
			STATE_VOLTAGE;

			return;
		}


		if (samples_ready)
		{
			return;
		}


		capturing = 1;

		sample_index = 0;

		timer1_start();
}


//---- Extend Timer0 count ----
ISR(TIMER0_OVF_vect)
{
	timer0_overflow_count++;
}