/*
 * SHA-256 (FIPS 180-4).
 *
 * SHA256_BACKEND 0: own plain C code, no tables other than the round constants (default).
 * SHA256_BACKEND 1: the SHA-256 that comes with micro-ecc (compile micro-ecc with
 *                   -DuECC_SUPPORTS_SHA256=1). On the 8-bit AVR it has an assembly
 *                   compression function (-DuECC_EMBEDDED_SHA_ASM=1), which is used on the
 *                   Arduino Nano. The library is not modified; it is called through its
 *                   documented hash context.
 */
#ifndef LW_SHA256_H
#define LW_SHA256_H

#include <stddef.h>
#include <stdint.h>

#define SHA256_LEN 32

#ifndef SHA256_BACKEND
#define SHA256_BACKEND 0
#endif

#if SHA256_BACKEND == 1
#include "uECC.h"
/* The context of the library. It must not be copied after sha256_init(). */
typedef struct {
    uECC_SHA256_HashContext hc;
} sha256_ctx;
#else
typedef struct {
    uint32_t h[8];
    uint64_t total;   /* bytes hashed so far */
    uint8_t  buf[64];
    uint32_t fill;    /* bytes waiting in buf */
} sha256_ctx;
#endif

const char *sha256_backend_name(void);   /* a text constant (in flash on AVR) */

void sha256_init(sha256_ctx *c);
void sha256_update(sha256_ctx *c, const void *data, size_t len);
void sha256_final(sha256_ctx *c, uint8_t out[SHA256_LEN]);
void sha256(const void *data, size_t len, uint8_t out[SHA256_LEN]);

#endif
