/* Bare-metal start-up for the STM32F103: vector table and reset handler. No library code. */
#include <stdint.h>

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;

int main(void);

void Reset_Handler(void)
{
    uint32_t *src = &_sidata;
    uint32_t *dst = &_sdata;

    while (dst < &_edata) *dst++ = *src++;      /* copy initialized data from flash to RAM */
    for (dst = &_sbss; dst < &_ebss; dst++) *dst = 0;

    main();
    for (;;) { }
}

void Default_Handler(void)
{
    for (;;) { }                                /* no interrupt is enabled in this firmware */
}

#define CORE_VECTORS 16
#define IRQ_VECTORS  60                         /* STM32F103: interrupts 0 to 59 at most (RM0008, Table 63) */

__attribute__((section(".isr_vector"), used))
void (*const g_vectors[CORE_VECTORS + IRQ_VECTORS])(void) = {
    (void (*)(void))&_estack,                   /* initial stack pointer */
    Reset_Handler,
    Default_Handler,                            /* NMI */
    Default_Handler,                            /* HardFault */
    Default_Handler,                            /* MemManage */
    Default_Handler,                            /* BusFault */
    Default_Handler,                            /* UsageFault */
    0, 0, 0, 0,
    Default_Handler,                            /* SVCall */
    Default_Handler,                            /* DebugMon */
    0,
    Default_Handler,                            /* PendSV */
    Default_Handler,                            /* SysTick */
    [CORE_VECTORS ... CORE_VECTORS + IRQ_VECTORS - 1] = Default_Handler
};
