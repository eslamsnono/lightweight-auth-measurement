#include "gope.h"
#include "sha256.h"
#include "util.h"
#include <string.h>

int gope_sensor_process(gope_sensor_t *s, const uint8_t ma2[GOPE_MA2_LEN],
                        uint8_t ma3[GOPE_MA3_LEN])
{
    const uint8_t *aid = ma2;
    const uint8_t *skp = ma2 + GOPE_HASH_LEN;
    const uint8_t *t   = skp + GOPE_KEY_LEN;
    const uint8_t *v2  = t + GOPE_TS_LEN;
    uint8_t d[SHA256_LEN];
    uint8_t sk[GOPE_KEY_LEN];
    uint8_t tp[GOPE_TS_LEN];
    uint32_t t_rx;
    sha256_ctx c;

    /* Check that the timestamp T is fresh. */
    t_rx = ((uint32_t)t[0] << 16) | ((uint32_t)t[1] << 8) | (uint32_t)t[2];
    if (((s->now - t_rx) & 0xFFFFFFu) > s->max_delay) return GOPE_ERR_TIME;

    /* Hash 1: V2 = h(AID_U || SK' || T || K_gs). */
    sha256_init(&c);
    sha256_update(&c, aid, GOPE_HASH_LEN);
    sha256_update(&c, skp, GOPE_KEY_LEN);
    sha256_update(&c, t, GOPE_TS_LEN);
    sha256_update(&c, s->k_gs, GOPE_KEY_LEN);
    sha256_final(&c, d);
    if (!ct_memeq(d, v2, GOPE_HASH_LEN)) return GOPE_ERR_AUTH;

    /* Hash 2: SK = h(K_gs) xor SK'. */
    sha256(s->k_gs, GOPE_KEY_LEN, d);
    xor_bytes(sk, d, skp, GOPE_KEY_LEN);

    /* Timestamp T' of the sensor. */
    tp[0] = (uint8_t)(s->now >> 16);
    tp[1] = (uint8_t)(s->now >> 8);
    tp[2] = (uint8_t)(s->now);

    /* Hash 3: V3 = h(SK || K_gs || Sn_id || T'). */
    sha256_init(&c);
    sha256_update(&c, sk, GOPE_KEY_LEN);
    sha256_update(&c, s->k_gs, GOPE_KEY_LEN);
    sha256_update(&c, s->sn_id, GOPE_ID_LEN);
    sha256_update(&c, tp, GOPE_TS_LEN);
    sha256_final(&c, d);

    /* M_A3 = T' | Sn_id | V3. */
    memcpy(ma3, tp, GOPE_TS_LEN);
    memcpy(ma3 + GOPE_TS_LEN, s->sn_id, GOPE_ID_LEN);
    memcpy(ma3 + GOPE_TS_LEN + GOPE_ID_LEN, d, GOPE_HASH_LEN);

    /* Hash 4: key update K_gs = h(K_gs || Sn_id). */
    sha256_init(&c);
    sha256_update(&c, s->k_gs, GOPE_KEY_LEN);
    sha256_update(&c, s->sn_id, GOPE_ID_LEN);
    sha256_final(&c, d);
    memcpy(s->k_gs, d, GOPE_KEY_LEN);

    memcpy(s->sk, sk, GOPE_KEY_LEN);
    return GOPE_OK;
}
