/*
 * Board support for an STM32F103 board of the Maple kind (STM32F103xB, Cortex-M3,
 * 20 KB RAM, 128 KB flash), written directly on the registers (no HAL, no vendor header).
 *
 *   clock   : OSC_HSE=1 (default): the 8 MHz crystal of the board through the PLL,
 *             x2 = 16 MHz (CLOCK_MHZ=16) or x9 = 72 MHz, the highest clock of this chip
 *             (CLOCK_MHZ=72, two flash wait states).
 *             OSC_HSE=0, or when the crystal does not start: the internal 8 MHz oscillator.
 *             The PLL then gets 4 MHz, so the clocks are 16 MHz and 64 MHz (not 72 MHz).
 *   serial  : USART1 on PA9 (transmit) and PA10 (receive) at 115200 8N1. The board has no
 *             USB-to-serial chip, so the two pins go to the serial port of an ST-LINK.
 *   timer   : the cycle counter of the processor (DWT CYCCNT)
 *   marker  : PA8 is high while a measured run is in progress
 *   LED     : LW_LED=1 (default) switches the LED on at the start, to show that the
 *             firmware runs (PB1 and PA5, the two LED pins of the Maple boards)
 *   sleep   : LW_SLEEP=1 (energy build only): the byte 0x1A on the serial line puts the
 *             processor into Stop mode, where it draws only some microamperes. The next
 *             byte on the serial line wakes it, and this byte is lost. The supply current
 *             in Stop mode is the base reading (everything on the board but the processor).
 */
#include "stm32f103.h"
#include "plat.h"
#include "proto.h"

#ifndef CLOCK_MHZ
#define CLOCK_MHZ 16
#endif

#if CLOCK_MHZ != 16 && CLOCK_MHZ != 72
#error "CLOCK_MHZ must be 16 or 72"
#endif

#ifndef OSC_HSE
#define OSC_HSE 1
#endif

#ifndef LW_LED
#define LW_LED 1
#endif

#ifndef LW_SLEEP
#define LW_SLEEP 0
#endif

#define BAUD        115200u
#define SLEEP_BYTE  0x1Au
#define STACK_FILL  0xA5A5A5A5u
#define MARKER_PIN  8u

extern uint32_t _estack, _stack_limit;

static const char *g_osc = "hsi";
static uint32_t g_hz = 8000000u;

static inline uint32_t read_msp(void)
{
    uint32_t sp;

    __asm__ volatile ("mrs %0, msp" : "=r"(sp));
    return sp;
}

/* Switches on the crystal oscillator. Returns 0 when it is not used or does not start.
   The ready bit only tells that the oscillator runs, so the real frequency is checked
   from the PC with tools/clockcheck.py. */
static int hse_start(void)
{
#if OSC_HSE
    uint32_t n;

    RCC_CR |= RCC_CR_HSEON;
    for (n = 0; n < 400000u; n++) {
        if (RCC_CR & RCC_CR_HSERDY) return 1;
    }
    RCC_CR &= ~RCC_CR_HSEON;
#endif
    return 0;
}

static void clock_init(void)
{
    uint32_t cfgr = 0;
    int hse = hse_start();

    if (hse) g_osc = "hse";

#if CLOCK_MHZ == 16
    /* Flash: no wait state up to 24 MHz, which is the state after reset. */
    if (hse) cfgr = RCC_CFGR_PLLSRC_HSE | RCC_CFGR_PLLMUL(2);      /* 8 MHz x 2 */
    else     cfgr = RCC_CFGR_PLLMUL(4);                            /* 4 MHz x 4 */
    g_hz = 16000000u;
#else
    /* Flash: two wait states above 48 MHz. The low-speed bus may run at 36 MHz at most. */
    FLASH_ACR = (FLASH_ACR & ~FLASH_ACR_LATENCY_MASK) | 2u | FLASH_ACR_PRFTBE;
    if (hse) {
        cfgr = RCC_CFGR_PLLSRC_HSE | RCC_CFGR_PLLMUL(9) | RCC_CFGR_PPRE1_DIV2;   /* 8 MHz x 9 */
        g_hz = 72000000u;
    } else {
        cfgr = RCC_CFGR_PLLMUL(16) | RCC_CFGR_PPRE1_DIV2;          /* 4 MHz x 16 */
        g_hz = 64000000u;
    }
#endif

    RCC_CFGR = cfgr;                                        /* still on the internal oscillator */
    RCC_CR |= RCC_CR_PLLON;
    while (!(RCC_CR & RCC_CR_PLLRDY)) { }
    RCC_CFGR = cfgr | RCC_CFGR_SW_PLL;                      /* switch to the PLL */
    while ((RCC_CFGR & RCC_CFGR_SWS_MASK) != RCC_CFGR_SWS_PLL) { }
}

static void io_init(void)
{
    RCC_APB2ENR |= RCC_APB2ENR_AFIOEN | RCC_APB2ENR_IOPAEN | RCC_APB2ENR_IOPBEN |
                   RCC_APB2ENR_USART1EN;
    (void)RCC_APB2ENR;

    /* PA8: marker output, low. PA9: USART1 transmit. PA10: USART1 receive with pull-up. */
    GPIOA_BSRR = (1u << (MARKER_PIN + 16)) | (1u << 10);
    GPIOA_CRH = (GPIOA_CRH & ~0x00000FFFu) |
                (PIN_OUT_2MHZ << 0) | (PIN_AF_2MHZ << 4) | (PIN_IN_PULL << 8);

#if LW_LED
    GPIOA_BSRR = 1u << 5;
    GPIOB_BSRR = 1u << 1;
    GPIOA_CRL = (GPIOA_CRL & ~0x00F00000u) | (PIN_OUT_2MHZ << 20);
    GPIOB_CRL = (GPIOB_CRL & ~0x000000F0u) | (PIN_OUT_2MHZ << 4);
#endif

    /* USART1 is on the high-speed bus, which runs at the system clock. */
    USART1_BRR = (g_hz + BAUD / 2u) / BAUD;
    USART1_CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;

    CORE_DEMCR |= CORE_DEMCR_TRCENA;                        /* switch on the cycle counter */
    DWT_CYCCNT = 0;
    DWT_CTRL |= DWT_CTRL_CYCCNTENA;
}

#if LW_SLEEP
/* Stop mode until a falling edge on PA10 (the start bit of the next byte from the PC).
   The edge is used as an event, so no interrupt handler is needed. After the wake-up the
   chip runs on the internal oscillator, so the clock is set up again. */
static void sleep_until_rx(void)
{
    while (!(USART1_SR & (1u << 6))) { }                    /* last byte has left the line */

    RCC_APB1ENR |= RCC_APB1ENR_PWREN;
    (void)RCC_APB1ENR;
    PWR_CR = (PWR_CR & ~PWR_CR_PDDS) | PWR_CR_LPDS;
    EXTI_FTSR |= 1u << 10;
    EXTI_EMR |= 1u << 10;
    CORE_SCR |= CORE_SCR_SLEEPDEEP;
    __asm__ volatile ("sev\n wfe\n wfe");                  /* clear an old event, then sleep */
    CORE_SCR &= ~CORE_SCR_SLEEPDEEP;
    EXTI_EMR &= ~(1u << 10);

    clock_init();                                           /* takes longer than one byte */
    (void)USART1_SR;                                        /* the byte that woke the chip was */
    (void)USART1_DR;                                        /* received at a wrong clock: drop it */
}
#endif

const char *plat_name(void) { return "stm32f103-maple"; }
uint32_t plat_clock_hz(void) { return g_hz; }
const char *plat_osc(void) { return g_osc; }

int plat_rx_ready(void)
{
    return (USART1_SR & (USART_SR_RXNE | USART_SR_ORE)) != 0;
}

int plat_getc(void)
{
    for (;;) {
        uint32_t sr = USART1_SR;

        if (sr & USART_SR_RXNE) {
            uint32_t c = USART1_DR & 0xFFu;

#if LW_SLEEP
            if (c == SLEEP_BYTE) { sleep_until_rx(); continue; }
#endif
            return (int)c;
        }
        if (sr & USART_SR_ORE) (void)USART1_DR;             /* clears the overrun flag */
    }
}

void plat_putc(char c)
{
    while (!(USART1_SR & USART_SR_TXE)) { }
    USART1_DR = (uint8_t)c;
}

void plat_flush(void) { }

uint32_t plat_cycles(void) { return DWT_CYCCNT; }

void plat_marker(int on)
{
    GPIOA_BSRR = on ? (1u << MARKER_PIN) : (1u << (MARKER_PIN + 16));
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
