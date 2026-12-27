/* Small helpers shared by the schemes. */
#ifndef LW_UTIL_H
#define LW_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Returns 1 when the two buffers are equal. The time does not depend on where they differ. */
int ct_memeq(const uint8_t *a, const uint8_t *b, size_t n);

void xor_bytes(uint8_t *dst, const uint8_t *a, const uint8_t *b, size_t n);

/*
 * MEASUREMENT-ONLY random generator (xorshift64*). It is NOT cryptographically secure.
 * The boards used here have no hardware random generator, and the reviewed papers leave
 * the random number out of their cost, so a cheap generator keeps the measured time of
 * the scheme itself clean. A real product must replace it.
 */
void     rng_seed(uint64_t seed);
uint64_t rng_state(void);
void     rng_set_state(uint64_t state);
void     rng_bytes(uint8_t *dst, size_t n);
int      rng_uecc(uint8_t *dst, unsigned n);   /* adapter for micro-ecc */

#endif
