/*
 * Register definitions for the TM4C123GH6PM, written from the data sheet
 * (Texas Instruments, "Tiva TM4C123GH6PM Microcontroller", June 12, 2014).
 * Only the registers that this firmware uses are listed. No vendor library is used.
 */
#ifndef LW_TM4C123_H
#define LW_TM4C123_H

#include <stdint.h>

#define REG32(addr) (*(volatile uint32_t *)(addr))

/* ---- System Control, base 0x400F.E000 (data sheet chapter 5) */
#define SYSCTL_RIS        REG32(0x400FE050u)    /* Raw Interrupt Status */
#define SYSCTL_RCC        REG32(0x400FE060u)    /* Run-Mode Clock Configuration */
#define SYSCTL_RCC2       REG32(0x400FE070u)    /* Run-Mode Clock Configuration 2 */
#define SYSCTL_RCGCGPIO   REG32(0x400FE608u)    /* GPIO Run Mode Clock Gating Control */
#define SYSCTL_RCGCUART   REG32(0x400FE618u)    /* UART Run Mode Clock Gating Control */
#define SYSCTL_PRGPIO     REG32(0x400FEA08u)    /* GPIO Peripheral Ready */
#define SYSCTL_PRUART     REG32(0x400FEA18u)    /* UART Peripheral Ready */

#define RIS_PLLLRIS       (1u << 6)             /* PLL has locked */
#define RIS_MOSCPUPRIS    (1u << 8)             /* main oscillator power-up time has passed */

#define RCC_MOSCDIS       (1u << 0)             /* main oscillator disabled */
#define RCC_OSCSRC_MASK   (3u << 4)             /* 0 = main oscillator, 1 = internal 16 MHz */
#define RCC_OSCSRC_MAIN   (0u << 4)
#define RCC_XTAL_MASK     (0x1Fu << 6)
#define RCC_XTAL_16MHZ    (0x15u << 6)          /* crystal value 16.0 MHz */
#define RCC_BYPASS        (1u << 11)
#define RCC_PWRDN         (1u << 13)
#define RCC_USESYSDIV     (1u << 22)

#define RCC2_OSCSRC2_MASK (7u << 4)             /* 0 = main oscillator, 1 = internal 16 MHz */
#define RCC2_BYPASS2      (1u << 11)
#define RCC2_PWRDN2       (1u << 13)
#define RCC2_SYSDIV2_MASK (0x7Fu << 22)         /* SYSDIV2 (6 bits) with SYSDIV2LSB below it */
#define RCC2_DIV400       (1u << 30)            /* divide the 400 MHz PLL output */
#define RCC2_USERCC2      (1u << 31)

/* ---- GPIO port A on the APB bus, base 0x4000.4000 (chapter 10) */
#define GPIOA_DATA(mask)  REG32(0x40004000u + ((uint32_t)(mask) << 2))   /* only the masked bits */
#define GPIOA_DIR         REG32(0x40004400u)
#define GPIOA_AFSEL       REG32(0x40004420u)
#define GPIOA_DEN         REG32(0x4000451Cu)
#define GPIOA_PCTL        REG32(0x4000452Cu)

/* ---- UART0, base 0x4000.C000 (chapter 14) */
#define UART0_DR          REG32(0x4000C000u)
#define UART0_FR          REG32(0x4000C018u)
#define UART0_IBRD        REG32(0x4000C024u)
#define UART0_FBRD        REG32(0x4000C028u)
#define UART0_LCRH        REG32(0x4000C02Cu)
#define UART0_CTL         REG32(0x4000C030u)
#define UART0_CC          REG32(0x4000CFC8u)

#define UART_FR_RXFE      (1u << 4)             /* receive FIFO empty */
#define UART_FR_TXFF      (1u << 5)             /* transmit FIFO full */
#define UART_LCRH_FEN     (1u << 4)             /* FIFOs on */
#define UART_LCRH_WLEN8   (3u << 5)             /* 8 data bits */
#define UART_CTL_UARTEN   (1u << 0)
#define UART_CTL_TXE      (1u << 8)
#define UART_CTL_RXE      (1u << 9)

/* ---- Cortex-M4 core: cycle counter of the Data Watchpoint and Trace unit */
#define CORE_DEMCR        REG32(0xE000EDFCu)
#define CORE_DEMCR_TRCENA (1u << 24)
#define DWT_CTRL          REG32(0xE0001000u)
#define DWT_CTRL_CYCCNTENA (1u << 0)
#define DWT_CYCCNT        REG32(0xE0001004u)

#endif
