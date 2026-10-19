/*
 * usart.c  -  interrupt-driven UART, 9600 8N1
 */

#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>

#include "config.h"
#include "usart.h"

// Lets the host-side test drain the buffer; empty on the real hardware
#ifndef USART_WAIT_HOOK
#define USART_WAIT_HOOK()
#endif

#define TX_MASK (TX_BUFFER_SIZE - 1)

static volatile char tx_buffer[TX_BUFFER_SIZE];

static volatile uint8_t tx_head = 0;
static volatile uint8_t tx_tail = 0;


//---- Initialize UART ----
void usart_init(void)
{
	UBRR0H = 0;
	UBRR0L = BAUD_PRESCALE;

	UCSR0B = (1 << TXEN0);

	// 8 data bits, no parity, 1 stop bit
	UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);
}


//---- Queue one byte (waits if the buffer is full) ----
void usart_put_char(char c)
{
	uint8_t next = (uint8_t)((tx_head + 1) & TX_MASK);

	while (next == tx_tail)
	{
		USART_WAIT_HOOK();
	}

	tx_buffer[tx_head] = c;
	tx_head = next;

	// Read-modify-write, but safe: the only ISR that touches UCSR0B is the
	// UDRE ISR clearing UDRIE0, and we want UDRIE0 set here regardless.
	UCSR0B |= (1 << UDRIE0);
}


//---- Queue a string ----
void usart_put_str(const char *s)
{
	while (*s)
	{
		usart_put_char(*s++);
	}
}


//---- Unsigned decimal ----
static void put_u32(uint32_t v)
{
	char buf[11];
	uint8_t n = 0;

	do
	{
		buf[n++] = (char)('0' + (v % 10));
		v /= 10;
	}
	while (v);

	while (n)
	{
		usart_put_char(buf[--n]);
	}
}


//---- Fixed-point decimal ----
void usart_put_fixed(int32_t value, uint8_t decimals)
{
	uint32_t mag;

	if (value < 0)
	{
		usart_put_char('-');
		mag = (uint32_t)(-value);
	}
	else
	{
		mag = (uint32_t)value;
	}

	uint32_t div = 1;

	for (uint8_t k = 0; k < decimals; k++)
	{
		div *= 10;
	}

	put_u32(mag / div);

	if (decimals)
	{
		usart_put_char('.');

		uint32_t frac = mag % div;

		for (uint32_t d = div / 10; d > 0; d /= 10)
		{
			usart_put_char((char)('0' + (frac / d) % 10));
		}
	}
}


//---- Round a float to a scaled integer ----
static int32_t scaled(float x, float scale)
{
	float y = x * scale;

	return (int32_t)((y >= 0.0f) ? (y + 0.5f) : (y - 0.5f));
}


//---- One "label: value unit" line ----
static void put_line(const char *label, int32_t value, uint8_t decimals,
                     const char *unit)
{
	usart_put_str(label);
	usart_put_str(": ");
	usart_put_fixed(value, decimals);
	usart_put_str(unit);
	usart_put_str("\r\n");
}


//---- Send one report ----
// Same labels and formats as the sample-matching firmware, so the ESP32
// web page parses either version:
//   rV: 13.40V  pV: 18.95V  rC: 267mA  pC: 378mA  rP: 3.47W  aP: 3.58VA
//   qP: 0.87VAR  PF: 0.970  th: 14.100deg lag  fq: 502.4Hz  En: 3mWh  dp: 0
void usart_report(const PowerResult *r)
{
	put_line("rV", scaled(r->v_rms, 100.0f), 2, "V");

	// V peak = sqrt(2) x Vrms (same as VPEAK_FROM_RMS in sample matching)
	put_line("pV", scaled(1.41421356f * r->v_rms, 100.0f), 2, "V");

	put_line("rC", scaled(r->i_rms, 1000.0f), 0, "mA");
	put_line("pC", scaled(r->i_peak, 1000.0f), 0, "mA");

	put_line("rP", scaled(r->p, 100.0f), 2, "W");
	put_line("aP", scaled(r->s, 100.0f), 2, "VA");

	// Q magnitude; the sign is the lead / lag on the "th" line
	put_line("qP", scaled((r->q >= 0.0f) ? r->q : -r->q, 100.0f), 2, "VAR");

	put_line("PF", scaled(r->pf, 1000.0f), 3, "");

	// Phase after correction, + = current lags
	usart_put_str("th: ");
	usart_put_fixed(scaled((r->phase_deg >= 0.0f) ? r->phase_deg : -r->phase_deg,
	                       1000.0f), 3);
	usart_put_str((r->phase_deg >= 0.0f) ? "deg lag\r\n" : "deg lead\r\n");

	put_line("fq", scaled(r->freq_hz, 10.0f), 1, "Hz");

	put_line("En", (int32_t)(r->energy_uWh / 1000UL), 0, "mWh");

	// Sample slots skipped because the ADC interrupt ran late (should be 0
	// or a handful; same role as "dp" in sample matching)
	put_line("dp", (int32_t)r->missed, 0, "");

#if UART_EXTRA
	// Reference check: both DC levels should be ~2.1 V (the Offset rail).
	// Far off (e.g. ~4 V) means ADC_REF_BITS / ADC_REF don't match the board.
	usart_put_str("DC at ADC: V ");
	usart_put_fixed(scaled(r->dc_v_volts, 1000.0f), 3);
	usart_put_str(" V  I ");
	usart_put_fixed(scaled(r->dc_i_volts, 1000.0f), 3);
	usart_put_str(" V (expect ~2.1)\r\n");

	// Same levels in ADC counts from 512: what V_DC_TRIM / I_DC_TRIM would be
	usart_put_str("DC vs 512 (counts): V ");
	usart_put_fixed(scaled(r->dc_v_counts, 10.0f), 1);
	usart_put_str("  I ");
	usart_put_fixed(scaled(r->dc_i_counts, 10.0f), 1);
#if DC_REMOVE_AUTO
	usart_put_str("  (auto: removed)\r\n");
#else
	usart_put_str("  (trims in use: V ");
	usart_put_fixed(scaled(V_DC_TRIM, 10.0f), 1);
	usart_put_str(" I ");
	usart_put_fixed(scaled(I_DC_TRIM, 10.0f), 1);
	usart_put_str(")\r\n");
#endif

	// Phase calibration: "ph raw" = V/I phase BEFORE correction (signed,
	// + = current lags). On a plain resistor, copy it into PHASE_CORR_DEG.
	usart_put_str("ph raw: ");
	usart_put_fixed(scaled(r->phase_raw_deg, 100.0f), 2);
	usart_put_str("deg  corr: ");
	usart_put_fixed(scaled(PHASE_CORR_DEG, 100.0f), 2);
	usart_put_str("deg\r\n");
#endif

	if (r->i_reversed)
	{
#if VSENSE_R4_TO_ISENSP
		usart_put_str("P < 0 (shown as positive): I polarity reversed\r\n");
#else
		usart_put_str("P < 0 (shown as positive): raise CAL_C (shunt correction too small)\r\n");
#endif
	}

	usart_put_str("\r\n");
}


//---- Send the next queued byte ----
ISR(USART_UDRE_vect)
{
	if (tx_head == tx_tail)
	{
		UCSR0B &= ~(1 << UDRIE0);
	}
	else
	{
		UDR0 = tx_buffer[tx_tail];
		tx_tail = (uint8_t)((tx_tail + 1) & TX_MASK);
	}
}
