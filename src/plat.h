/* What the command handler needs from the platform (PC test program or a board). */
#ifndef LW_PLAT_H
#define LW_PLAT_H

#include <stdint.h>

const char *plat_name(void);
uint32_t plat_clock_hz(void);       /* CPU clock; 0 when unknown (PC) */
const char *plat_osc(void);         /* clock source in use: "hse" (crystal), "hsi", "ext" or "none" */
                                    /* on AVR the two texts above are constants in flash */

int  plat_getc(void);               /* waits for one byte; -1 at end of input (PC only) */
int  plat_rx_ready(void);           /* 1 when a byte is waiting */
void plat_putc(char c);
void plat_flush(void);

uint32_t plat_cycles(void);         /* free-running CPU cycle counter (wraps at 2^32) */
void plat_marker(int on);           /* test pin for an oscilloscope */

void     plat_stack_paint(void);    /* fill the unused stack with a known pattern */
uint32_t plat_stack_peak(void);     /* deepest stack use since the paint, in bytes from the top */
uint32_t plat_stack_base(void);     /* stack use at the caller, in bytes from the top */
uint32_t plat_ram_free(void);       /* RAM left for the stack, in bytes (builds with LW_IDENT_CAPS) */

/* Only in builds with LW_STANDALONE (energy measurement without a PC, see proto.h): */
void plat_nv_read(uint16_t offset, void *dst, uint16_t n);          /* memory that keeps its */
void plat_nv_write(uint16_t offset, const void *src, uint16_t n);   /* content without power */
void plat_fault(void);              /* shows a fault (LED on) and stops; does not return */

#endif
