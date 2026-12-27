#include "braeken.h"
#include "keccak.h"
#include "util.h"
#include <string.h>

#define OFF_C1 0
#define OFF_C2 (OFF_C1 + BRK_C1_LEN)
#define OFF_C3 (OFF_C2 + BRK_C2_LEN)
#define OFF_C4 (OFF_C3 + BRK_C3_LEN)
#define OFF_C5 (OFF_C4 + BRK_C4_LEN)

int braeken_sensor_step1(braeken_sensor_t *s, const uint8_t r1[BRK_R_LEN], uint8_t m1[BRK_M1_LEN])
{
    uint8_t r2[BRK_R_LEN];
    shake128_ctx h;

    rng_bytes(r2, BRK_R_LEN);

    /* The one hash of the scheme: H(R1, R2, ID_n, K_n) = (c1, c2, c3, c4, c5). */
    shake128_init(&h);
    shake128_absorb(&h, r1, BRK_R_LEN);
    shake128_absorb(&h, r2, BRK_R_LEN);
    shake128_absorb(&h, s->id, BRK_ID_LEN);
    shake128_absorb(&h, s->k, BRK_KEY_LEN);
    shake128_finalize(&h);
    shake128_squeeze(&h, s->c, BRK_OUT_LEN);

    /* M1 = ID_n | R2 | c3. */
    memcpy(m1, s->id, BRK_ID_LEN);
    memcpy(m1 + BRK_ID_LEN, r2, BRK_R_LEN);
    memcpy(m1 + BRK_ID_LEN + BRK_R_LEN, s->c + OFF_C3, BRK_C3_LEN);

    s->pending = 1;
    return BRK_OK;
}

int braeken_sensor_step2(braeken_sensor_t *s, const uint8_t c4[BRK_C4_LEN])
{
    int ok;

    if (!s->pending) return BRK_ERR_STATE;
    s->pending = 0;

    ok = ct_memeq(c4, s->c + OFF_C4, BRK_C4_LEN);
    if (ok) {
        memcpy(s->id, s->c + OFF_C1, BRK_ID_LEN);                       /* ID_n <- c1 */
        memcpy(s->k, s->c + OFF_C2, BRK_KEY_LEN);                       /* K_n  <- c2 */
        xor_bytes(s->sk, s->c + OFF_C4, s->c + OFF_C5, BRK_SK_LEN);     /* SK = c4 xor c5 */
    }
    memset(s->c, 0, BRK_OUT_LEN);
    return ok ? BRK_OK : BRK_ERR_AUTH;
}
