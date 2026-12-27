/* PC test program: the same command handler, over standard input and output. */
#include "plat.h"
#include "proto.h"
#include <stdio.h>

const char *plat_name(void) { return "pc"; }
uint32_t plat_clock_hz(void) { return 0; }
const char *plat_osc(void) { return "none"; }

int plat_getc(void)
{
    int ch = getchar();
    return ch == EOF ? -1 : ch;
}

int  plat_rx_ready(void) { return 1; }   /* a loop with n = 0 stops at once on the PC */
void plat_putc(char c) { putchar(c); }
void plat_flush(void) { fflush(stdout); }

uint32_t plat_cycles(void) { return 0; } /* time is measured on the board only */
void plat_marker(int on) { (void)on; }

void     plat_stack_paint(void) { }
uint32_t plat_stack_peak(void) { return 0; }
uint32_t plat_stack_base(void) { return 0; }
uint32_t plat_ram_free(void) { return 0; }

int main(void)
{
    proto_run();
    return 0;
}
