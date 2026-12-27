/*
 * Board support for the TI EK-TM4C123GXL (TM4C123GH6PM, Cortex-M4, 32 KB RAM, 256 KB flash),
 * written directly on the registers (no TivaWare, no vendor header).
 *
 *   clock   : OSC_MAIN=1 (default): the 16 MHz crystal of the board (main oscillator),
 *             used directly at 16 MHz with the PLL off (CLOCK_MHZ=16), or through the
 *             PLL at 80 MHz, the highest clock of this chip (CLOCK_MHZ=80).
 *             OSC_MAIN=0: the internal 16 MHz oscillator in place of the crystal.
 *   serial  : UART0 on PA0/PA1 at 115200 8N1, wired to the virtual COM port of the
 *             debug part of the board
 *   timer   : the cycle counter of the processor (DWT CYCCNT)
 *   marker  : PA2 is high while a measured run is in progress
 */
#include "tm4c123.h"
#include "plat.h"
#include "proto.h"

#ifndef CLOCK_MHZ
#define CLOCK_MHZ 16
#endif

#if CLOCK_MHZ == 16
#define CPU_HZ 16000000u
#elif CLOCK_MHZ == 80
#define CPU_HZ 80000000u
#else
#error "CLOCK_MHZ must be 16 or 80"
#endif

#ifndef OSC_MAIN
#define OSC_MAIN 1
#endif

#define BAUD        115200u
#define STACK_FILL  0xA5A5A5A5u
#define MARKER_PIN  (1u << 2)

extern uint32_t _estack, _stack_limit;

static const char *g_osc = "piosc";

static inline uint32_t read_msp(void)
{
    uint32_t sp;

    __asm__ volatile ("mrs %0, msp" : "=r"(sp));
    return sp;
}

/* Switches on the main oscillator (the 16 MHz crystal). Returns 0 when it is not used.
   The status bit only tells that the power-up time has passed, so the real frequency is
   checked from the PC with tools/clockcheck.py. */
static int mosc_start(void)
{
#if OSC_MAIN
    uint32_t n;

    SYSCTL_RCC &= ~RCC_MOSCDIS;
    for (n = 0; n < 2000000u; n++) {
        if (SYSCTL_RIS & RIS_MOSCPUPRIS) return 1;
    }
    SYSCTL_RCC |= RCC_MOSCDIS;
#endif
    return 0;
}

static void clock_init(void)
{
    int mosc = mosc_start();

    if (mosc) g_osc = "mosc";

#if CLOCK_MHZ == 16
    /* After reset the chip runs on the internal 16 MHz oscillator with the PLL bypassed
       and powered down. Select the crystal as the clock source; the PLL stays off. */
    if (mosc) {
        SYSCTL_RCC = (SYSCTL_RCC & ~(RCC_XTAL_MASK | RCC_OSCSRC_MASK | RCC_USESYSDIV)) |
                     RCC_BYPASS | RCC_XTAL_16MHZ | RCC_OSCSRC_MAIN;
    }
#else
    /* The five steps of data sheet section 5.3, with the RCC2 register. */
    SYSCTL_RCC2 |= RCC2_USERCC2;                            /* RCC2 fields are in use */
    SYSCTL_RCC2 |= RCC2_BYPASS2;                            /* 1. run from the raw clock source */
    SYSCTL_RCC &= ~RCC_USESYSDIV;
    SYSCTL_RCC = (SYSCTL_RCC & ~RCC_XTAL_MASK) | RCC_XTAL_16MHZ;       /* 2. 16 MHz reference */
    if (mosc) SYSCTL_RCC2 &= ~RCC2_OSCSRC2_MASK;            /*    source: main oscillator */
    SYSCTL_RCC2 &= ~RCC2_PWRDN2;                            /*    PLL on */
    SYSCTL_RCC2 |= RCC2_DIV400;                             /* 3. 400 MHz / (4 + 1) = 80 MHz */
    SYSCTL_RCC2 = (SYSCTL_RCC2 & ~RCC2_SYSDIV2_MASK) | (4u << 22);
    SYSCTL_RCC |= RCC_USESYSDIV;
    while (!(SYSCTL_RIS & RIS_PLLLRIS)) { }                 /* 4. wait for the PLL lock */
    SYSCTL_RCC2 &= ~RCC2_BYPASS2;                           /* 5. switch to the PLL */
#endif
}

static void io_init(void)
{
    uint32_t div64 = (CPU_HZ * 4u + BAUD / 2u) / BAUD;      /* 64 x clock / (16 x baud) */

    SYSCTL_RCGCGPIO |= 1u;                                  /* port A */
    SYSCTL_RCGCUART |= 1u;                                  /* UART0 */
    while (!(SYSCTL_PRGPIO & 1u)) { }
    while (!(SYSCTL_PRUART & 1u)) { }

    /* PA0, PA1: UART0 receive and transmit. PA2: output for the marker. */
    GPIOA_AFSEL = (GPIOA_AFSEL & ~0x07u) | 0x03u;
    GPIOA_PCTL = (GPIOA_PCTL & ~0x00000FFFu) | 0x00000011u;
    GPIOA_DIR = (GPIOA_DIR & ~0x07u) | MARKER_PIN;
    GPIOA_DEN |= 0x07u;
    GPIOA_DATA(MARKER_PIN) = 0;

    UART0_CTL = 0;                                          /* off while it is set up */
    UART0_IBRD = div64 >> 6;
    UART0_FBRD = div64 & 63u;
    UART0_LCRH = UART_LCRH_WLEN8 | UART_LCRH_FEN;           /* 8N1, FIFOs on */
    UART0_CC = 0;                                           /* clocked by the system clock */
    UART0_CTL = UART_CTL_UARTEN | UART_CTL_TXE | UART_CTL_RXE;

    CORE_DEMCR |= CORE_DEMCR_TRCENA;                        /* switch on the cycle counter */
    DWT_CYCCNT = 0;
    DWT_CTRL |= DWT_CTRL_CYCCNTENA;
}

const char *plat_name(void) { return "ek-tm4c123gxl"; }
uint32_t plat_clock_hz(void) { return CPU_HZ; }
const char *plat_osc(void) { return g_osc; }

int plat_rx_ready(void)
{
    return (UART0_FR & UART_FR_RXFE) == 0;
}

int plat_getc(void)
{
    while (UART0_FR & UART_FR_RXFE) { }
    return (int)(UART0_DR & 0xFFu);                         /* the upper bits are error flags */
}

void plat_putc(char c)
{
    while (UART0_FR & UART_FR_TXFF) { }
    UART0_DR = (uint8_t)c;
}

void plat_flush(void) { }

uint32_t plat_cycles(void) { return DWT_CYCCNT; }

void plat_marker(int on)
{
    GPIOA_DATA(MARKER_PIN) = on ? MARKER_PIN : 0;
}

void plat_stack_paint(void)
{
    uint32_t *p = &_stack_limit;
    uint32_t *sp = (uint32_t *)read_msp() - 8;              /* stay below the live frame */

    while (p < sp) *p++ = STACK_FILL;
}

uint32_t plat_stack_peak(void)
{
    const uint32_t *p = &_stack_limit;

    while (p < &_estack && *p == STACK_FILL) p++;
    return (uint32_t)((const uint8_t *)&_estack - (const uint8_t *)p);
}

uint32_t plat_stack_base(void)
{
    return (uint32_t)((const uint8_t *)&_estack - (const uint8_t *)read_msp());
}

int main(void)
{
    const char *hello = "# lwauth ready\n";

    clock_init();
    io_init();
    while (*hello) plat_putc(*hello++);
    proto_run();
    for (;;) { }
}
