/*
 * SHAKE128 (FIPS 202) on Keccak-f[1600].
 *
 * KECCAK_BACKEND 0: own plain C code with 64-bit lanes (any CPU; used for the PC tests).
 * KECCAK_BACKEND 1: the Keccak team's XKCP code for ARMv7-M (Cortex-M3/M4), assembly,
 *                   file KeccakP-1600-inplace-32bi-armv7m-le-gcc.s, not modified.
 *                   On 8-bit AVR (Arduino Nano): the XKCP file KeccakP-1600-avr8-fast.s with a
 *                   one-byte stack fix (see tools/patch_xkcp_avr8.py). Same five functions.
 */
#ifndef LW_KECCAK_H
#define LW_KECCAK_H

#include <stddef.h>
#include <stdint.h>

#define SHAKE128_RATE 168   /* bytes per block */

#ifndef KECCAK_BACKEND
#define KECCAK_BACKEND 0
#endif

typedef struct {
    union {
        uint64_t s[25];  /* backend 0: 25 lanes */
        uint32_t a[50];  /* backend 1: the XKCP state (bit-interleaved 32-bit words) */
    } u;
    uint32_t pos;        /* byte position inside the current block */
    uint32_t squeezing;  /* 0 while absorbing, 1 after finalize */
} shake128_ctx;

void shake128_init(shake128_ctx *c);
void shake128_absorb(shake128_ctx *c, const void *data, size_t len);
void shake128_finalize(shake128_ctx *c);
void shake128_squeeze(shake128_ctx *c, uint8_t *out, size_t len);
void shake128(const void *data, size_t len, uint8_t *out, size_t outlen);

/* Number of Keccak-f[1600] permutations run since the last reset (for the operation count). */
const char *keccak_backend_name(void);
uint32_t keccak_permutation_count(void);
void keccak_permutation_count_reset(void);

#endif
