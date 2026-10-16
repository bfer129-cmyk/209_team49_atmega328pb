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


//---- Send one report ----
void usart_report(const PowerResult *r)
{
	// Spec: voltage, peak current, power and energy

	usart_put_str("V: ");
	usart_put_fixed(scaled(r->v_rms, 100.0f), 2);
	usart_put_str(" V\r\n");

	usart_put_str("Ipk: ");
	usart_put_fixed(scaled(r->i_peak, 1000.0f), 0);
	usart_put_str(" mA\r\n");

	usart_put_str("P: ");
	usart_put_fixed(scaled(r->p, 1000.0f), 3);
	usart_put_str(" W\r\n");

	usart_put_str("E: ");
	usart_put_fixed((int32_t)r->energy_uWh, 3);
	usart_put_str(" mWh\r\n");

#if UART_EXTRA
	usart_put_str("Irms: ");
	usart_put_fixed(scaled(r->i_rms, 1000.0f), 0);
	usart_put_str(" mA  S: ");
	usart_put_fixed(scaled(r->s, 1000.0f), 3);
	usart_put_str(" VA  Q: ");
	usart_put_fixed(scaled(r->q, 1000.0f), 3);
	usart_put_str(" var\r\n");

	usart_put_str("PF: ");
	usart_put_fixed(scaled(r->pf, 1000.0f), 3);
	usart_put_str(r->q >= 0.0f ? " lag  phi: " : " lead  phi: ");
	usart_put_fixed(scaled(r->phase_deg, 10.0f), 1);
	usart_put_str(" deg  f: ");
	usart_put_fixed(scaled(r->freq_hz, 10.0f), 1);
	usart_put_str(" Hz  skipped: ");
	put_u32(r->missed);

	if (r->i_reversed)
	{
#if VSENSE_R4_TO_ISENSP
		usart_put_str("  (I polarity reversed)");
#else
		usart_put_str("  (P < 0: shunt correction too small, raise CAL_C)");
#endif
	}

	usart_put_str("\r\n");
#endif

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
