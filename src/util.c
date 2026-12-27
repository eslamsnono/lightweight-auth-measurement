#include "util.h"

int ct_memeq(const uint8_t *a, const uint8_t *b, size_t n)
{
    uint8_t diff = 0;
    size_t i;

    for (i = 0; i < n; i++) diff |= (uint8_t)(a[i] ^ b[i]);
    return diff == 0;
}

void xor_bytes(uint8_t *dst, const uint8_t *a, const uint8_t *b, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++) dst[i] = (uint8_t)(a[i] ^ b[i]);
}

static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;

void rng_seed(uint64_t seed)
{
    g_rng = seed ? seed : 0x9E3779B97F4A7C15ULL;   /* the state must never be zero */
}

uint64_t rng_state(void) { return g_rng; }

void rng_set_state(uint64_t state) { rng_seed(state); }

static uint64_t rng_next(void)
{
    g_rng ^= g_rng >> 12;
    g_rng ^= g_rng << 25;
    g_rng ^= g_rng >> 27;
    return g_rng * 0x2545F4914F6CDD1DULL;
}

void rng_bytes(uint8_t *dst, size_t n)
{
    size_t i = 0;

    while (i < n) {
        uint64_t v = rng_next();
        int k;
        for (k = 0; k < 8 && i < n; k++, i++) dst[i] = (uint8_t)(v >> (8 * k));
    }
}

int rng_uecc(uint8_t *dst, unsigned n)
{
    rng_bytes(dst, n);
    return 1;
}
