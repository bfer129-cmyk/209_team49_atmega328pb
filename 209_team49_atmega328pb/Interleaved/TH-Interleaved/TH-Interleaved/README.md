# THT power monitor: interleaved firmware

This is complete firmware for the THT board. The ADC alternates V, I, V, I at
3.85 kHz, and Timer1 starts each conversion in hardware. Once a second it works
out Vrms, I peak, P, Q, PF, phase (lead/lag), frequency and energy, sends them
over the UART (9600 8N1) and scrolls the LCD (Vrms → I peak → P).

## Files

| File | What it does |
|---|---|
| `config.h` | All settings: timing, pins, resistor values, calibration |
| `adc.c/.h` | ADC + Timer1 sampling, running sums, zero-crossing count (INT0) |
| `power.c/.h` | Turns one second of sums into V, I, P, Q, PF, phase, energy |
| `usart.c/.h` | Interrupt-driven UART and the report format |
| `display.c/.h` | 74HC595 multiplexed display, leading-zero blanking |
| `main.c` | Init, then: compute → display → report, once a second |

Atmel Studio: add **libm** under Toolchain → AVR/GNU Linker → Libraries.

## Set config.h to match your board (2 settings)

**1. Where R4's bottom end goes:** `VSENSE_R4_TO_ISENSP`
- `0`: still on GND (the board as built). The firmware adds back the
  over-subtracted shunt voltage: V_load = V_m + c × i.
- `1`: moved to Isensp (the hardware fix).

**2. R8's value:** `R_V8`. Measure the DC level at **TP_Vvf** with a multimeter:
- about **2.1 V** → R8 = 8200
- about **2.6 V** → R8 = 5600. This works too, but the voltage peaks reach
  about 3.8 V, which an LM324 clips.

The firmware works out the exact gain and the correction c from the resistor
values, including the divider's own 2.58k resistance. So any combination works
as long as config.h matches the board.

## ADC reference

AREF (Xplained pin 34) is wired to your board's 5 V rail, so the firmware uses
the **external AREF** setting (`ADC_REF_BITS 0`). The earlier version selected
AVCC, which connects the Xplained's USB 5 V to your board's 5 V inside the chip.

## Calibration

1. **`ADC_REF`:** your board's 5 V rail, measured at AREF / TP_5V
   (not the USB 5 V).
2. **`CAL_V`:** with the load disconnected or very light, set to
   multimeter V ÷ displayed V.
3. **`CAL_I`:** at full load, set to multimeter I ÷ displayed I.
4. **`CAL_C`** (only if R4 is on GND): at full load, adjust until V matches a
   multimeter across the load.

## Test results (host simulation)

The firmware was compiled with gcc against mocked AVR registers. It was driven
by an exact model of the THT difference amp (independent of the firmware's own
maths), plus the timers, the ADC (timing, channel latching, quantisation,
noise, offsets) and INT0. Spec range: 12.6/14/15.4 V, 490/500/510 Hz,
2.5/7.5 VA, PF 0.6/0.8/0.99, lead and lag.

| Board | Vrms | I peak | P | PF (abs) |
|---|---|---|---|---|
| R4 on GND, R8 8.2k | 0.03% | 1.1% | 0.05% | 0.001 |
| R4 on GND, R8 5.6k | 0.02% | 1.2% | 0.04% | 0.001 |
| R4 on Isensp, R8 8.2k | 0.04% | 1.1% | 0.05% | 0.001 |
| R4 on Isensp, R8 5.6k | 0.02% | 1.2% | 0.03% | 0.001 |

All errors are worst case, as % of full scale. Lead/lag was correct in every case.

- **Wrong setting** (board R4 on GND, firmware set to Isensp): 39% V error.
  The setting matters.
- **0.5% of ADC interrupts arriving 40–360 µs late:** worst P error 0.38%.
- **Not modelled:** op-amp clipping (R8 = 5.6k with an LM324) and real AVR
  timing.

## Check on the board: "skipped"

The first hardware run (at 180 µs per sample) skipped about 1510 of 5556
slots a second (27%): the ADC interrupt couldn't keep up at 2 MHz. That makes
the readings jumpy, especially phase, P and Q. The sample period is now 260 µs,
and the interrupt reschedules the next conversion before doing anything else.

- **Healthy:** "skipped" stays at 0 or a handful per second.
- **Still in the hundreds:** check the build is optimised (Atmel Studio
  Toolchain → Optimization: -O1 or -Os, not -O0). Then set
  `DEBUG_ISR_TIMING 1` and scope PB3: the high time is the interrupt's cost
  and must stay well under 260 µs.

## UART report (example: 14 V, 7.5 VA, PF 0.6 lag)

```
V: 14.00 V
Ipk: 762 mA
P: 4.485 W
E: 2.494 mWh
Irms: 536 mA  S: 7.499 VA  Q: 5.998 var
PF: 0.598 lag  phi: 53.2 deg  f: 500.0 Hz  skipped: 0
```

The spec asks for V, peak I, P and energy (the first four lines).
`UART_EXTRA 0` turns the extra lines off.
