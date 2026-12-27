/*
 * Board support for the Arduino Nano (ATmega328P, 16 MHz, 2 KB RAM, 32 KB flash),
 * written directly on the registers. No Arduino library is used.
 *
 *   clock   : the 16 MHz crystal or resonator of the board (set by the fuses, not by code)
 *   serial  : USART0 at 115200 8N1, wired to the USB chip of the board
 *   timer   : Timer1 counts every CPU cycle (prescaler 1). It is 16 bits wide, so an
 *             interrupt counts its overflows; the two together give a 32-bit cycle counter.
 *             The interrupt runs once in 65,536 cycles and costs about 40 cycles (0.06 %).
 *   marker  : PB0 (pin D8) is high while a measured run is in progress
 *   stack   : the RAM between the end of the variables and the stack pointer is filled
 *             with a pattern, and the part that a run has overwritten is its stack use
 *
 * Current measurement without a PC (builds with LW_STANDALONE=1). Two pins are read once
 * after reset; a wire from the pin to GND selects the mode:
 *
 *   no wire              normal: commands over the serial port
 *   D2 to GND            repeat the saved run for ever        (reading 1: scheme running)
 *   D3 to GND            deepest sleep mode (power-down)      (reading 2: processor asleep)
 *   D2 and D3 to GND     empty loop for ever                  (processor busy, no scheme)
 *
 * The saved run is kept in the EEPROM of the chip (commands sv and sq). The LED on D13 is
 * off in all modes; it is switched on only when a repeated run fails.
 */
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/wdt.h>
#include <avr/eeprom.h>
#include <avr/sleep.h>
#include "plat.h"
#include "progmem.h"
#include "proto.h"

#ifndef F_CPU
#define F_CPU 16000000UL
#endif
#define BAUD        115200UL
#define STACK_FILL  0xA5

#ifndef LW_STANDALONE
#define LW_STANDALONE 0
#endif

extern uint8_t __bss_end;               /* first RAM byte after the variables (linker symbol) */

static volatile uint16_t g_ovf;         /* overflows of Timer1 */

ISR(TIMER1_OVF_vect)
{
    g_ovf++;
}

const char *plat_name(void) { return LW_S("arduino-nano"); }
uint32_t plat_clock_hz(void) { return F_CPU; }
const char *plat_osc(void) { return LW_S("ext"); }

int plat_rx_ready(void)
{
    return (UCSR0A & _BV(RXC0)) != 0;
}

int plat_getc(void)
{
    while (!(UCSR0A & _BV(RXC0))) { }
    return UDR0;
}

void plat_putc(char c)
{
    while (!(UCSR0A & _BV(UDRE0))) { }
    UDR0 = (uint8_t)c;
}

void plat_flush(void) { }

uint32_t plat_cycles(void)
{
    uint8_t sreg = SREG;
    uint16_t lo, hi;

    cli();
    lo = TCNT1;
    hi = g_ovf;
    /* an overflow that has happened but is not counted yet */
    if ((TIFR1 & _BV(TOV1)) && lo < 0x8000u) hi++;
    SREG = sreg;
    return ((uint32_t)hi << 16) | lo;
}

void plat_marker(int on)
{
    if (on) PORTB |= _BV(PB0);
    else    PORTB &= (uint8_t)~_BV(PB0);
}

void plat_stack_paint(void)
{
    uint8_t *p = &__bss_end;
    uint8_t *sp = (uint8_t *)SP - 16;   /* stay below the live frame and the timer interrupt */

    while (p < sp) *p++ = STACK_FILL;
}

uint32_t plat_stack_peak(void)
{
    const uint8_t *p = &__bss_end;

    while (p <= (const uint8_t *)RAMEND && *p == STACK_FILL) p++;
    return (uint32_t)((const uint8_t *)RAMEND + 1 - p);
}

uint32_t plat_stack_base(void)
{
    return (uint32_t)(RAMEND - SP);
}

uint32_t plat_ram_free(void)
{
    return (uint32_t)((const uint8_t *)RAMEND + 1 - &__bss_end);
}

#if LW_STANDALONE
void plat_nv_read(uint16_t offset, void *dst, uint16_t n)
{
    eeprom_read_block(dst, (const void *)offset, n);
}

void plat_nv_write(uint16_t offset, const void *src, uint16_t n)
{
    eeprom_update_block(src, (void *)offset, n);
}

void plat_fault(void)
{
    cli();
    PORTB |= _BV(PB5);                              /* LED on */
    for (;;) { }
}

/* Reads the two mode pins: bit 0 = D2 is tied to GND, bit 1 = D3 is tied to GND. */
static uint8_t mode_pins(void)
{
    volatile uint16_t wait;
    uint8_t low;

    DDRD &= (uint8_t)~(_BV(DDD2) | _BV(DDD3));
    PORTD |= _BV(PD2) | _BV(PD3);                   /* pull-ups on */
    for (wait = 0; wait < 2000; wait++) { }         /* let the pins settle */
    low = (uint8_t)(~PIND) & (_BV(PD2) | _BV(PD3));
    PORTD &= (uint8_t)~low;                         /* no pull-up current through a wire to GND */
    return (uint8_t)(((low & _BV(PD2)) ? 1 : 0) | ((low & _BV(PD3)) ? 2 : 0));
}

static void sleep_for_ever(void)
{
    while (!(UCSR0A & _BV(TXC0))) { }               /* let the last character leave */
    cli();
    UCSR0B = 0;                                     /* serial port off */
    TCCR1B = 0;                                     /* timer off */
    TIMSK1 = 0;
    ADCSRA = 0;                                     /* converter off */
    ACSR = _BV(ACD);                                /* comparator off */
    set_sleep_mode(SLEEP_MODE_PWR_DOWN);
    sleep_enable();
    sleep_bod_disable();
    sleep_cpu();
    for (;;) { }
}
#endif

static void put_flash_str(const char *s)
{
    char ch;

    while ((ch = (char)LW_RD8(s++)) != 0) plat_putc(ch);
}

int main(void)
{
#if LW_STANDALONE
    uint8_t mode;
#endif

    MCUSR = 0;
    wdt_disable();

    DDRB |= _BV(DDB0) | _BV(DDB5);                  /* marker pin; LED pin */
    PORTB &= (uint8_t)~(_BV(PB0) | _BV(PB5));       /* both low, LED off */

    UCSR0A = _BV(U2X0);                             /* 16 MHz / (8 x 17) = 117,647 baud (+2.1 %) */
    UBRR0  = (uint16_t)(F_CPU / (8UL * BAUD) - 1);  /* this is the setting Arduino itself uses */
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
    UCSR0B = _BV(RXEN0) | _BV(TXEN0);

    TCCR1A = 0;
    TCCR1B = _BV(CS10);                             /* Timer1 at the CPU clock */
    TIMSK1 = _BV(TOIE1);
    sei();

#if LW_STANDALONE
    mode = mode_pins();
    if (mode == 2) {
        put_flash_str(LW_S("# sleep\n"));
        sleep_for_ever();
    }
    if (mode) proto_standalone(mode);               /* does not return */
#endif
    put_flash_str(LW_S("# lwauth ready\n"));
    proto_run();
    for (;;) { }
}
