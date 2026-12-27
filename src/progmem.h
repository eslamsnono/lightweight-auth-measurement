/*
 * Constants in flash memory.
 *
 * On the 8-bit AVR processors (Arduino Nano) a constant is copied to RAM at start-up unless
 * it is marked for the program memory and read with a special instruction. With 2 KB of RAM
 * this matters, so tables and text are kept in flash there. On every other platform these
 * macros do nothing and the code is the plain C it was before.
 */
#ifndef LW_PROGMEM_H
#define LW_PROGMEM_H

#include <string.h>

#ifdef __AVR__
#include <avr/pgmspace.h>
#define LW_FLASH              PROGMEM
#define LW_RD8(p)             pgm_read_byte(p)
#define LW_RD32(p)            pgm_read_dword(p)
#define LW_S(s)               PSTR(s)                          /* a text constant in flash */
#define LW_STREQ(a, lit)      (!strcmp_P((a), PSTR(lit)))
#else
#define LW_FLASH
#define LW_RD8(p)             (*(p))
#define LW_RD32(p)            (*(p))
#define LW_S(s)               (s)
#define LW_STREQ(a, lit)      (!strcmp((a), (lit)))
#endif

#endif
