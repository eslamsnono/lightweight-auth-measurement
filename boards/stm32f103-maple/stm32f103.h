/*
 * Register definitions for the STM32F103 (medium density), only what this firmware uses.
 * Addresses and bit positions are from the reference manual RM0008. No vendor header.
 */
#ifndef LW_STM32F103_H
#define LW_STM32F103_H

#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))

/* Reset and clock control */
#define RCC_CR              REG32(0x40021000u)
#define RCC_CFGR            REG32(0x40021004u)
#define RCC_APB2ENR         REG32(0x40021018u)

#define RCC_CR_HSION        (1u << 0)
#define RCC_CR_HSEON        (1u << 16)
#define RCC_CR_HSERDY       (1u << 17)
#define RCC_CR_PLLON        (1u << 24)
#define RCC_CR_PLLRDY       (1u << 25)

#define RCC_CFGR_SW_MASK    (3u << 0)
#define RCC_CFGR_SW_PLL     (2u << 0)
#define RCC_CFGR_SWS_MASK   (3u << 2)
#define RCC_CFGR_SWS_PLL    (2u << 2)
#define RCC_CFGR_PPRE1_DIV2 (4u << 8)       /* low-speed bus clock = system clock / 2 */
#define RCC_CFGR_PLLSRC_HSE (1u << 16)      /* PLL input: crystal (0: internal oscillator / 2) */
#define RCC_CFGR_PLLMUL(n)  (((uint32_t)(n) - 2u) << 18)   /* multiply by n, n = 2 to 16 */

#define RCC_APB2ENR_AFIOEN  (1u << 0)
#define RCC_APB2ENR_IOPAEN  (1u << 2)
#define RCC_APB2ENR_IOPBEN  (1u << 3)
#define RCC_APB2ENR_USART1EN (1u << 14)

/* Flash access control: wait states */
#define FLASH_ACR           REG32(0x40022000u)
#define FLASH_ACR_LATENCY_MASK 7u
#define FLASH_ACR_PRFTBE    (1u << 4)

/* Ports A and B: four configuration bits per pin (CRL: pins 0 to 7, CRH: pins 8 to 15) */
#define GPIOA_CRL           REG32(0x40010800u)
#define GPIOA_CRH           REG32(0x40010804u)
#define GPIOA_BSRR          REG32(0x40010810u)
#define GPIOB_CRL           REG32(0x40010C00u)
#define GPIOB_BSRR          REG32(0x40010C10u)

#define PIN_OUT_2MHZ        0x2u            /* output, push-pull, 2 MHz */
#define PIN_AF_2MHZ         0xAu            /* alternate function, push-pull, 2 MHz */
#define PIN_IN_PULL         0x8u            /* input with pull-up or pull-down (by the output bit) */

/* USART1 */
#define USART1_SR           REG32(0x40013800u)
#define USART1_DR           REG32(0x40013804u)
#define USART1_BRR          REG32(0x40013808u)
#define USART1_CR1          REG32(0x4001380Cu)

#define USART_SR_ORE        (1u << 3)
#define USART_SR_RXNE       (1u << 5)
#define USART_SR_TXE        (1u << 7)
#define USART_CR1_RE        (1u << 2)
#define USART_CR1_TE        (1u << 3)
#define USART_CR1_UE        (1u << 13)

/* Stop mode with wake-up by an edge on a pin (only in the energy build) */
#define RCC_APB1ENR         REG32(0x4002101Cu)
#define RCC_APB1ENR_PWREN   (1u << 28)
#define PWR_CR              REG32(0x40007000u)
#define PWR_CR_LPDS         (1u << 0)       /* regulator in low-power mode during Stop */
#define PWR_CR_PDDS         (1u << 1)       /* 0: Stop mode, 1: Standby mode */
#define EXTI_EMR            REG32(0x40010404u)
#define EXTI_FTSR           REG32(0x4001040Cu)
#define CORE_SCR            REG32(0xE000ED10u)
#define CORE_SCR_SLEEPDEEP  (1u << 2)

/* Cycle counter of the processor core */
#define CORE_DEMCR          REG32(0xE000EDFCu)
#define CORE_DEMCR_TRCENA   (1u << 24)
#define DWT_CTRL            REG32(0xE0001000u)
#define DWT_CTRL_CYCCNTENA  (1u << 0)
#define DWT_CYCCNT          REG32(0xE0001004u)

#endif
