/*
 * Board support for the NUCLEO-F446RE, written directly on the registers (no HAL).
 *
 *   clock   : OSC_HSE=1 (default): the 8 MHz clock that the ST-LINK part of the board
 *             supplies from its crystal (HSE in bypass mode), through the PLL, to
 *             16 MHz (CLOCK_MHZ=16) or 180 MHz (CLOCK_MHZ=180, over-drive, 5 wait states).
 *             OSC_HSE=0, or no 8 MHz clock found: the internal oscillator (HSI),
 *             direct at 16 MHz or through the PLL at 180 MHz.
 *   serial  : USART2 on PA2/PA3 at 115200 8N1, wired to the ST-LINK virtual COM port
 *   timer   : the cycle counter of the processor (DWT CYCCNT)
 *   marker  : PA8 (Arduino D7) is high while a measured run is in progress
 */
#include "stm32f446xx.h"
#include "plat.h"
#include "proto.h"

#ifndef CLOCK_MHZ
#define CLOCK_MHZ 16
#endif

#if CLOCK_MHZ == 16
#define CPU_HZ   16000000u
#define PCLK1_HZ 16000000u
#elif CLOCK_MHZ == 180
#define CPU_HZ   180000000u
#define PCLK1_HZ 45000000u
#else
#error "CLOCK_MHZ must be 16 or 180"
#endif

#ifndef OSC_HSE
#define OSC_HSE 1
#endif

#define BAUD        115200u
#define STACK_FILL  0xA5A5A5A5u

extern uint32_t _estack, _stack_limit;

static const char *g_osc = "hsi";

/* Starts the external 8 MHz clock input. Returns 0 when no clock arrives. */
static int hse_start(void)
{
#if OSC_HSE
    uint32_t n;

    RCC->CR |= RCC_CR_HSEBYP;                               /* a clock signal, not a crystal */
    RCC->CR |= RCC_CR_HSEON;
    for (n = 0; n < 400000u; n++) {
        if (RCC->CR & RCC_CR_HSERDY) return 1;
    }
    RCC->CR &= ~RCC_CR_HSEON;
    RCC->CR &= ~RCC_CR_HSEBYP;
#endif
    return 0;
}

static void pll_start(uint32_t src, uint32_t m, uint32_t n, uint32_t p_bits)
{
    RCC->PLLCFGR = (m << RCC_PLLCFGR_PLLM_Pos) | (n << RCC_PLLCFGR_PLLN_Pos) |
                   (p_bits << RCC_PLLCFGR_PLLP_Pos) | src |
                   (8u << RCC_PLLCFGR_PLLQ_Pos) | (2u << RCC_PLLCFGR_PLLR_Pos);
    RCC->CR |= RCC_CR_PLLON;
}

static void pll_select(void)
{
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }
    RCC->CFGR = (RCC->CFGR & ~RCC_CFGR_SW) | RCC_CFGR_SW_PLL;
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }
}

static void clock_init(void)
{
    int hse = hse_start();

    if (hse) g_osc = "hse";

#if CLOCK_MHZ == 16
    if (!hse) return;                                       /* HSI 16 MHz, the state after reset */
    /* 8 MHz / 4 = 2 MHz, x 64 = 128 MHz, / 8 = 16 MHz; no wait states are needed */
    pll_start(RCC_PLLCFGR_PLLSRC_HSE, 4u, 64u, 3u);
    pll_select();
#else
    RCC->APB1ENR |= RCC_APB1ENR_PWREN;
    PWR->CR |= PWR_CR_VOS;                                  /* voltage scale 1 */

    /* 2 MHz x 180 = 360 MHz, / 2 = 180 MHz */
    if (hse) pll_start(RCC_PLLCFGR_PLLSRC_HSE, 4u, 180u, 0u);
    else     pll_start(RCC_PLLCFGR_PLLSRC_HSI, 8u, 180u, 0u);

    PWR->CR |= PWR_CR_ODEN;                                 /* over-drive, needed above 168 MHz */
    while (!(PWR->CSR & PWR_CSR_ODRDY)) { }
    PWR->CR |= PWR_CR_ODSWEN;
    while (!(PWR->CSR & PWR_CSR_ODSWRDY)) { }

    FLASH->ACR = FLASH_ACR_LATENCY_5WS | FLASH_ACR_PRFTEN | FLASH_ACR_ICEN | FLASH_ACR_DCEN;
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_PPRE1 | RCC_CFGR_PPRE2)) |
                RCC_CFGR_PPRE1_DIV4 | RCC_CFGR_PPRE2_DIV2;  /* APB1 45 MHz, APB2 90 MHz */
    pll_select();
#endif
}

static void io_init(void)
{
    RCC->AHB1ENR |= RCC_AHB1ENR_GPIOAEN;
    RCC->APB1ENR |= RCC_APB1ENR_USART2EN;
    (void)RCC->APB1ENR;                                     /* short delay after the clock enable */

    /* PA2, PA3: alternate function 7 (USART2). PA8: output. */
    GPIOA->MODER = (GPIOA->MODER & ~((3u << 4) | (3u << 6) | (3u << 16))) |
                   (2u << 4) | (2u << 6) | (1u << 16);
    GPIOA->AFR[0] = (GPIOA->AFR[0] & ~((15u << 8) | (15u << 12))) | (7u << 8) | (7u << 12);

    USART2->BRR = (PCLK1_HZ + BAUD / 2) / BAUD;
    USART2->CR1 = USART_CR1_TE | USART_CR1_RE | USART_CR1_UE;

    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;         /* switch on the cycle counter */
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
}

const char *plat_name(void) { return "nucleo-f446re"; }
uint32_t plat_clock_hz(void) { return CPU_HZ; }
const char *plat_osc(void) { return g_osc; }

int plat_rx_ready(void)
{
    return (USART2->SR & USART_SR_RXNE) != 0;
}

int plat_getc(void)
{
    for (;;) {
        uint32_t sr = USART2->SR;
        if (sr & USART_SR_RXNE) return (int)(USART2->DR & 0xFFu);
        if (sr & USART_SR_ORE) (void)USART2->DR;            /* clear an overrun */
    }
}

void plat_putc(char c)
{
    while (!(USART2->SR & USART_SR_TXE)) { }
    USART2->DR = (uint8_t)c;
}

void plat_flush(void) { }

uint32_t plat_cycles(void) { return DWT->CYCCNT; }

void plat_marker(int on)
{
    GPIOA->BSRR = on ? (1u << 8) : (1u << (8 + 16));
}

void plat_stack_paint(void)
{
    uint32_t *p = &_stack_limit;
    uint32_t *sp = (uint32_t *)__get_MSP() - 8;             /* stay below the live frame */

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
    return (uint32_t)((const uint8_t *)&_estack - (const uint8_t *)__get_MSP());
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
