/* SHAKE128 (FIPS 202) on Keccak-f[1600]. See keccak.h for the two backends. */
#include "keccak.h"
#include "progmem.h"
#include <string.h>

static uint32_t g_perm_count;

uint32_t keccak_permutation_count(void) { return g_perm_count; }
void keccak_permutation_count_reset(void) { g_perm_count = 0; }

#if KECCAK_BACKEND == 1
/* ------------------------------------------------------------------ XKCP, ARMv7-M assembly */

/* Functions of third_party/XKCP/lib/low/KeccakP-1600/ARM (see KeccakP-1600-SnP.h there). */
void KeccakP1600_Initialize(void *state);
void KeccakP1600_AddByte(void *state, unsigned char data, unsigned int offset);
void KeccakP1600_AddBytes(void *state, const unsigned char *data, unsigned int offset,
                          unsigned int length);
void KeccakP1600_Permute_24rounds(void *state);
void KeccakP1600_ExtractBytes(const void *state, unsigned char *data, unsigned int offset,
                              unsigned int length);

#ifdef __AVR__
const char *keccak_backend_name(void) { return LW_S("xkcp-avr8"); }
#else
const char *keccak_backend_name(void) { return "xkcp-armv7m"; }
#endif

static void permute(shake128_ctx *c)
{
    g_perm_count++;
    KeccakP1600_Permute_24rounds(c->u.a);
}

void shake128_init(shake128_ctx *c)
{
    KeccakP1600_Initialize(c->u.a);
    c->pos = 0;
    c->squeezing = 0;
}

void shake128_absorb(shake128_ctx *c, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;

    while (len > 0) {
        uint32_t n = SHAKE128_RATE - c->pos;

        if (n > len) n = (uint32_t)len;
        KeccakP1600_AddBytes(c->u.a, p, c->pos, n);
        c->pos += n;
        p += n;
        len -= n;
        if (c->pos == SHAKE128_RATE) {
            permute(c);
            c->pos = 0;
        }
    }
}

void shake128_finalize(shake128_ctx *c)
{
    KeccakP1600_AddByte(c->u.a, 0x1F, c->pos);              /* domain separation, first pad bit */
    KeccakP1600_AddByte(c->u.a, 0x80, SHAKE128_RATE - 1);   /* last pad bit */
    permute(c);
    c->pos = 0;
    c->squeezing = 1;
}

void shake128_squeeze(shake128_ctx *c, uint8_t *out, size_t len)
{
    while (len > 0) {
        uint32_t n;

        if (c->pos == SHAKE128_RATE) {
            permute(c);
            c->pos = 0;
        }
        n = SHAKE128_RATE - c->pos;
        if (n > len) n = (uint32_t)len;
        KeccakP1600_ExtractBytes(c->u.a, out, c->pos, n);
        c->pos += n;
        out += n;
        len -= n;
    }
}

#else
/* ------------------------------------------------------------------ own plain C code */

const char *keccak_backend_name(void) { return "plain-c"; }

static const uint64_t RC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL
};
static const uint8_t ROTC[24] = {
    1, 3, 6, 10, 15, 21, 28, 36, 45, 55, 2, 14, 27, 41, 56, 8, 25, 43, 62, 18, 39, 61, 20, 44
};
static const uint8_t PILN[24] = {
    10, 7, 11, 17, 18, 3, 5, 16, 8, 21, 24, 4, 15, 23, 19, 13, 12, 2, 20, 14, 22, 9, 6, 1
};

#define ROL64(x, n) (((x) << (n)) | ((x) >> (64 - (n))))

static void keccak_f1600(uint64_t s[25])
{
    uint64_t bc[5], t;
    int i, j, r;

    g_perm_count++;
    for (r = 0; r < 24; r++) {
        /* theta */
        for (i = 0; i < 5; i++) bc[i] = s[i] ^ s[i + 5] ^ s[i + 10] ^ s[i + 15] ^ s[i + 20];
        for (i = 0; i < 5; i++) {
            t = bc[(i + 4) % 5] ^ ROL64(bc[(i + 1) % 5], 1);
            for (j = 0; j < 25; j += 5) s[j + i] ^= t;
        }
        /* rho and pi */
        t = s[1];
        for (i = 0; i < 24; i++) {
            j = PILN[i];
            bc[0] = s[j];
            s[j] = ROL64(t, ROTC[i]);
            t = bc[0];
        }
        /* chi */
        for (j = 0; j < 25; j += 5) {
            for (i = 0; i < 5; i++) bc[i] = s[j + i];
            for (i = 0; i < 5; i++) s[j + i] ^= (~bc[(i + 1) % 5]) & bc[(i + 2) % 5];
        }
        /* iota */
        s[0] ^= RC[r];
    }
}

/* Lanes are little-endian byte strings; these two helpers do not depend on the CPU byte order. */
static void xor_byte(uint64_t s[25], uint32_t pos, uint8_t b)
{
    s[pos >> 3] ^= (uint64_t)b << (8 * (pos & 7));
}

static uint8_t get_byte(const uint64_t s[25], uint32_t pos)
{
    return (uint8_t)(s[pos >> 3] >> (8 * (pos & 7)));
}

void shake128_init(shake128_ctx *c)
{
    memset(c, 0, sizeof(*c));
}

void shake128_absorb(shake128_ctx *c, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    size_t i;

    for (i = 0; i < len; i++) {
        xor_byte(c->u.s, c->pos++, p[i]);
        if (c->pos == SHAKE128_RATE) {
            keccak_f1600(c->u.s);
            c->pos = 0;
        }
    }
}

void shake128_finalize(shake128_ctx *c)
{
    xor_byte(c->u.s, c->pos, 0x1F);               /* SHAKE domain separation and first pad bit */
    xor_byte(c->u.s, SHAKE128_RATE - 1, 0x80);    /* last pad bit */
    keccak_f1600(c->u.s);
    c->pos = 0;
    c->squeezing = 1;
}

void shake128_squeeze(shake128_ctx *c, uint8_t *out, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        if (c->pos == SHAKE128_RATE) {
            keccak_f1600(c->u.s);
            c->pos = 0;
        }
        out[i] = get_byte(c->u.s, c->pos++);
    }
}

#endif

void shake128(const void *data, size_t len, uint8_t *out, size_t outlen)
{
    shake128_ctx c;
    shake128_init(&c);
    shake128_absorb(&c, data, len);
    shake128_finalize(&c);
    shake128_squeeze(&c, out, outlen);
}
