/*
 * adc.c  -  interleaved V/I sampler
 *
 * Timer1 runs free (0.5 us ticks). Each Compare Match B starts an ADC
 * conversion in hardware, so ISR latency never affects sample timing.
 * The ADC ISR moves OCR1B on by one period, alternates the channel and
 * accumulates sums and the V x I cross products of neighbouring samples.
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>

#include "config.h"
#include "adc.h"

static Accum acc_buf[2];

// Window being filled by the ISR. The other one belongs to main while
// window_ready is 1.
static Accum *volatile acc_active = &acc_buf[0];

volatile uint8_t window_ready = 0;

static volatile uint16_t zc_edges = 0;

// Channel latched by the conversion currently running
static uint8_t ch_running = CH_V;

// Timer1 time (OCR1B) that started the conversion currently running
static uint16_t trig_time = SAMPLE_TICKS;

// Previous sample, for the cross products
static int16_t prev_x = 0;
static uint8_t prev_ch = CH_V;
static uint8_t prev_valid = 0;


//---- Zero a window (inline: a function call in the ISR costs extra pushes) ----
static inline __attribute__((always_inline)) void accum_clear(Accum *a)
{
	uint8_t *p = (uint8_t *)a;

	for (uint8_t k = 0; k < sizeof(Accum); k++)
	{
		p[k] = 0;
	}

	a->i_max = INT16_MIN;
	a->i_min = INT16_MAX;
}


//---- Set up ADC, Timer1 and INT0 ----
void sampler_init(void)
{
	accum_clear(&acc_buf[0]);
	accum_clear(&acc_buf[1]);

#if DEBUG_ISR_TIMING
	DDRB |= (1 << DEBUG_PIN);
	PORTB &= ~(1 << DEBUG_PIN);
#endif

	// Digital input buffers off on the analogue pins (less noise)
	DIDR0 = (1 << ADC0D) | (1 << ADC1D) | (1 << ADC2D);

	// ADC: external AREF (wired to the board's 5 V), first conversion on V
	ADMUX = ADC_REF_BITS | CH_V;
	ch_running = CH_V;

	// Auto-trigger source: Timer1 Compare Match B
	ADCSRB = (1 << ADTS2) | (1 << ADTS0);

	// Enable, auto-trigger, interrupt, clock 2 MHz / 16 = 125 kHz
	// (104 us conversion, inside the 260 us period)
	ADCSRA = (1 << ADEN) | (1 << ADATE) | (1 << ADIE) | (1 << ADPS2);

	// Timer1: normal mode (free-running), prescaler 1 -> 0.5 us ticks,
	// wraps every 32.8 ms. First conversion at TCNT1 = SAMPLE_TICKS.
	// No Timer1 interrupts: the ADC only needs the OCF1B flag.
	TCCR1A = 0;
	TCCR1B = 0;
	TCNT1 = 0;
	trig_time = SAMPLE_TICKS;
	OCR1B = trig_time;
	TIMSK1 = 0;
	TIFR1 = (1 << OCF1A) | (1 << OCF1B);
	TCCR1B = (1 << CS10);

	// INT0 on the rising edge of Vzc: only used to measure frequency
	DDRD &= ~(1 << VZC_PIN);
	PORTD |= (1 << VZC_PIN);
	EICRA = (EICRA & ~((1 << ISC01) | (1 << ISC00))) | (1 << ISC01) | (1 << ISC00);
	EIFR = (1 << INTF0);
	EIMSK |= (1 << INT0);
}


//---- Finished window ----
const Accum *sampler_window(void)
{
	return (acc_active == &acc_buf[0]) ? &acc_buf[1] : &acc_buf[0];
}


//---- Hand the finished window back ----
void sampler_release(void)
{
	accum_clear((Accum *)sampler_window());

	window_ready = 0;
}


//---- One conversion finished ----
ISR(ADC_vect)
{
#if DEBUG_ISR_TIMING
	PORTB |= (1 << DEBUG_PIN);
#endif

	// Time-critical part first: schedule the next trigger one period after
	// the last one. If that slot is already past (or too close to arm
	// safely), skip whole periods: timing stays on the grid, and we know
	// exactly how many slots were lost. Differences wrap correctly in 16 bits.
	uint16_t now = TCNT1;
	uint16_t next = trig_time + SAMPLE_TICKS;
	uint8_t missed = 0;

	while ((int16_t)(next - now) < (int16_t)ADC_ARM_MARGIN_TICKS)
	{
		next += SAMPLE_TICKS;
		missed++;
	}

	uint8_t ch_done = ch_running;
	uint8_t ch_next = ch_done ^ 1;

	// Datasheet "Changing Channel": with auto-triggering, ADMUX is safe to
	// change after a conversion and before the trigger flag is cleared.
	// The next conversion can't start until OCF1B is cleared, so it always
	// gets the new channel.
	ADMUX = ADC_REF_BITS | ch_next;

	OCR1B = next;
	TIFR1 = (1 << OCF1B);

	trig_time = next;
	ch_running = ch_next;

	// Result of the conversion that just finished
	int16_t x = (int16_t)ADC - ADC_MID;

	// After a skipped slot the next sample is more than one period away,
	// so it must not be paired with this one.

	Accum *a = acc_active;

	int32_t sq = (int32_t)x * x;

	if (ch_done == CH_V)
	{
		a->sum_v += x;
		a->sum_vv += (uint32_t)sq;
		a->n_v++;

		if (prev_valid && (prev_ch == CH_I))
		{
			// V taken one period after I
			a->sum_vi_b += (int32_t)prev_x * x;
			a->n_b++;
		}
	}
	else
	{
		a->sum_i += x;
		a->sum_ii += (uint32_t)sq;
		a->n_i++;

		if (x > a->i_max)
		{
			a->i_max = x;
		}

		if (x < a->i_min)
		{
			a->i_min = x;
		}

		if (prev_valid && (prev_ch == CH_V))
		{
			// I taken one period after V
			a->sum_vi_a += (int32_t)prev_x * x;
			a->n_a++;
		}
	}

	prev_x = x;
	prev_ch = ch_done;
	prev_valid = (missed == 0);

	a->n_slots += (uint16_t)(1 + missed);
	a->n_missed += missed;

	if (a->n_slots >= WINDOW_SLOTS)
	{
		if (!window_ready)
		{
			// Hand this window to main and start filling the other one
			a->zc_edges = zc_edges;
			zc_edges = 0;

			acc_active = (a == &acc_buf[0]) ? &acc_buf[1] : &acc_buf[0];

			window_ready = 1;
		}
		else if (a->n_slots >= 2 * WINDOW_SLOTS)
		{
			// Main hasn't taken the last window for a whole second.
			// Drop this one rather than let the sums overflow.
			accum_clear(a);
			zc_edges = 0;
		}

		// Otherwise keep accumulating: the window just runs a little
		// longer, and n_slots records exactly how long.
	}

#if DEBUG_ISR_TIMING
	PORTB &= ~(1 << DEBUG_PIN);
#endif
}


//---- Rising zero crossing of V ----
static uint16_t last_zc_tcnt1 = 0;

ISR(INT0_vect)
{
	// Ignore extra edges from noise near the crossing
	uint16_t now = TCNT1;

	if ((uint16_t)(now - last_zc_tcnt1) < ZC_LOCKOUT_TICKS)
	{
		return;
	}

	last_zc_tcnt1 = now;

	zc_edges++;
}
