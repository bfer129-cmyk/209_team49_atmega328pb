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

volatile uint16_t zc_energy_cycles = 0;
volatile uint16_t zc_scroll_cycles = 0;

// Sample period for the next capture, matched to the measured frequency
// so the 16 samples always span one cycle. Applied in timer1_start.
volatile uint16_t ocr1a_next = OCR1A_VALUE;

// Capture check: each capture is timed with Timer0 (32 us per count). If a
// trigger was missed, the 16 samples take one sample period longer, and the
// V/I pair is thrown away instead of being used out of line.
volatile uint16_t pairs_dropped = 0;

static volatile uint8_t capture_t0 = 0;
static volatile uint8_t capture_limit = 0;
static volatile uint8_t pair_bad = 0;

static volatile uint8_t last_tcnt0 = 0;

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

	TIMSK1 = 0;
}


//---- Start Timer1 sampling ----
void timer1_start(void)
{
	// Conversions are started by HARDWARE on every Timer1 Compare Match B
	// (ADC auto-trigger). Starting them in software from a timer interrupt
	// was too slow at 2 MHz: the interrupt delay plus the 104 us conversion
	// ran past the next sample, and "ADCSRA |= ADSC" also cleared a pending
	// "conversion done" flag, so results were lost and V and I drifted apart.

	// Timer1 is stopped here, so OCR1A/OCR1B are safe to change.
	// CTC: counts 0..OCR1A; Compare B at the top (OCR1B = OCR1A) once a period.
	OCR1A =
	ocr1a_next;

	OCR1B =
	ocr1a_next;

	// First compare 2 ticks (1 us) after the timer starts. (A compare on
	// the tick right after writing TCNT1 is blocked, hence 2 and not 1.)
	TCNT1 =
	ocr1a_next - 2;

	TIFR1 =
	(1 << OCF1A) |
	(1 << OCF1B);

	// The empty COMPB interrupt clears OCF1B, which re-arms the trigger
	TIMSK1 =
	(1 << OCIE1B);

	// Auto-trigger source: Timer1 Compare Match B
	ADCSRB =
	(1 << ADTS2) |
	(1 << ADTS0);

	// Plain write (not |=): leaves ADIF alone and doesn't start anything
	ADCSRA =
	(1 << ADEN) |
	(1 << ADIE) |
	(1 << ADATE) |
	ADC_PRESCALER_BITS;

	// Expected capture length: 15 periods + conversion + interrupt delay
	// (~140 us), in Timer0 counts of 32 us (= 64 Timer1 ticks), plus 2 counts
	// of margin. One missed trigger adds a whole period (~3.9 counts).
	capture_limit =
	(uint8_t)(
	(15UL * (ocr1a_next + 1UL) + 280UL) / 64UL +
	2UL
	);

	capture_t0 =
	TCNT0;

	TCCR1B =
	(1 << WGM12) |
	TIMER1_CLOCK_BITS;
}


//---- Stop Timer1 sampling ----
void timer1_stop(void)
{
	TCCR1B =
	(1 << WGM12);

	TIMSK1 = 0;

	TIFR1 =
	(1 << OCF1A) |
	(1 << OCF1B);

	// Back to single conversions (bias / discard conversions use ADSC)
	ADCSRA =
	(1 << ADEN) |
	(1 << ADIE) |
	ADC_PRESCALER_BITS;

	ADCSRB = 0;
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
	// Timer0 free-runs and is never reset: the frequency measurement and
	// the capture-length check both use 8-bit differences of TCNT0.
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
	
	// External AREF (wired to the board's 5 V), first channel ADC2 = Offset
	ADMUX =
		ADC_REF_BITS |
		(1 << MUX1);

	ADCSRA =
		(1 << ADEN) |
		(1 << ADIE) |
		ADC_PRESCALER_BITS;

	ADCSRB = 0;

	// Digital input buffers off on the analogue pins (less noise)
	DIDR0 =
		(1 << ADC0D) |
		(1 << ADC1D) |
		(1 << ADC2D);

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

		// Offset missing (board not powered yet): measure again
		if (
			bias_raw < BIAS_MIN_RAW ||
			bias_raw > BIAS_MAX_RAW
		)
		{
			bias_sum = 0;

			bias_count = 0;

			ADCSRA |=
				(1 << ADSC);

			return;
		}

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

			// Took longer than 16 periods: a trigger was missed
			if ((uint8_t)(TCNT0 - capture_t0) > capture_limit)
			{
				pair_bad = 1;
			}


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

				if (pair_bad)
				{
					pairs_dropped++;
				}
				else
				{
					samples_ready = 1;
				}

				pair_bad = 0;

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


//---- Re-arm the ADC auto-trigger ----
// Entering this interrupt clears OCF1B in hardware; nothing else to do.
EMPTY_INTERRUPT(TIMER1_COMPB_vect)


//---- Process voltage zero crossing ----
ISR(INT0_vect)
{
	// Real elapsed mains cycles, for energy and the 1 s LCD scroll
	zc_energy_cycles++;

	zc_scroll_cycles++;

	if (!freq_ready)
	{
		// One 500 Hz cycle is ~62.5 Timer0 counts, well under 256, so
		// an 8-bit difference of a free-running TCNT0 is enough.
		// (Writing TCNT0 = 0 here lost the ISR's own run time every
		// cycle, which read about 1 % high at 500 Hz.)
		uint8_t now =
			TCNT0;

		if (first_sample_freq)
		{
			first_sample_freq = 0;
		}
		else
		{
			freq_counts[freq_index] =
				(uint8_t)(now - last_tcnt0);

			freq_index++;

			if (
				freq_index >=
				CYCLES_TO_AVERAGE
			)
			{
				freq_index = 0;

				freq_ready = 1;

				first_sample_freq = 1;
			}
		}

		last_tcnt0 =
			now;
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