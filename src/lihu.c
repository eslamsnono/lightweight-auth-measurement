#include "lihu.h"
#include "sha256.h"
#include "util.h"
#include "uECC.h"
#include "uECC_vli.h"
#include <string.h>

#if !uECC_ENABLE_VLI_API
#error "compile with -DuECC_ENABLE_VLI_API=1"
#endif

static uECC_Curve curve(void)
{
#if LIHU_CURVE == 192
    return uECC_secp192r1();
#else
    return uECC_secp256r1();
#endif
}

static void point_to_native(uECC_word_t *native, const uint8_t *bytes, unsigned nw)
{
    uECC_vli_bytesToNative(native, bytes, LIHU_NB);
    uECC_vli_bytesToNative(native + nw, bytes + LIHU_NB, LIHU_NB);
}

static void point_to_bytes(uint8_t *bytes, const uECC_word_t *native, unsigned nw)
{
    uECC_vli_nativeToBytes(bytes, LIHU_NB, native);
    uECC_vli_nativeToBytes(bytes + LIHU_NB, LIHU_NB, native + nw);
}

static int point_is_zero(const uECC_word_t *p, unsigned nw)
{
    return (int)uECC_vli_isZero(p, (wordcount_t)(2 * nw));
}

void lihu_init(void)
{
    uECC_set_rng(rng_uecc);
}

void lihu_sensor_load(lihu_sensor_t *s, const uint8_t prov[LIHU_PROV_LEN])
{
    const uint8_t *p = prov;

    memset(s, 0, sizeof(*s));
    memcpy(s->ids, p, LIHU_ID_LEN);   p += LIHU_ID_LEN;
    memcpy(s->pks, p, LIHU_PT_LEN);   p += LIHU_PT_LEN;
    memcpy(s->ks, p, LIHU_NB);        p += LIHU_NB;
    memcpy(s->tc, p, LIHU_TC_LEN);    p += LIHU_TC_LEN;
    memcpy(s->idsp, p, LIHU_ID_LEN);  p += LIHU_ID_LEN;
    memcpy(s->wtsp, p, LIHU_PT_LEN);  p += LIHU_PT_LEN;
    memcpy(s->xsp, p, LIHU_X_LEN);
}

int lihu_sensor_step1(lihu_sensor_t *s, uint8_t m1[LIHU_M1_LEN])
{
    uECC_Curve cv = curve();
    unsigned nw = uECC_curve_num_words(cv);
    unsigned nnw = uECC_curve_num_n_words(cv);
    uECC_word_t xs[uECC_MAX_WORDS];
    uECC_word_t pk[2 * uECC_MAX_WORDS];
    uECC_word_t as[2 * uECC_MAX_WORDS];
    uint8_t *as_b = m1;
    uint8_t *etc = m1 + LIHU_PT_LEN;
    uint8_t *vs1 = etc + LIHU_TC_LEN;
    uint8_t d[SHA256_LEN];
    sha256_ctx c;

    /* Random xs in [1, q-1]. */
    if (!uECC_generate_random_int(xs, uECC_curve_n(cv), (wordcount_t)nnw)) return LIHU_ERR_MATH;

    /* Point multiplication 1: As = xs.PKs. */
    point_to_native(pk, s->pks, nw);
    uECC_point_mult(as, pk, xs, cv);
    if (point_is_zero(as, nw)) return LIHU_ERR_MATH;
    point_to_bytes(as_b, as, nw);
    uECC_vli_nativeToBytes(s->xs, LIHU_NB, xs);

    /* Hash 1: ETC = TC xor h(As || Xsp). */
    sha256_init(&c);
    sha256_update(&c, as_b, LIHU_PT_LEN);
    sha256_update(&c, s->xsp, LIHU_X_LEN);
    sha256_final(&c, d);
    xor_bytes(etc, s->tc, d, LIHU_TC_LEN);

    /* Hash 2: Vs1 = h(IDs || TC || As || WTsp). */
    sha256_init(&c);
    sha256_update(&c, s->ids, LIHU_ID_LEN);
    sha256_update(&c, s->tc, LIHU_TC_LEN);
    sha256_update(&c, as_b, LIHU_PT_LEN);
    sha256_update(&c, s->wtsp, LIHU_PT_LEN);
    sha256_final(&c, vs1);

    s->pending = 1;
    return LIHU_OK;
}

int lihu_sensor_step2(lihu_sensor_t *s, const uint8_t m2[LIHU_M2_LEN])
{
    uECC_Curve cv = curve();
    unsigned nw = uECC_curve_num_words(cv);
    unsigned nnw = uECC_curve_num_n_words(cv);
    const uint8_t *asp_b = m2;
    const uint8_t *vsp = m2 + LIHU_PT_LEN;
    uECC_word_t xs[uECC_MAX_WORDS], ks[uECC_MAX_WORDS], e[uECC_MAX_WORDS];
    uECC_word_t asp[2 * uECC_MAX_WORDS];
    uECC_word_t sk[2 * uECC_MAX_WORDS];
    uint8_t sk_b[LIHU_PT_LEN];
    uint8_t tcnew[LIHU_TC_LEN];
    uint8_t d[SHA256_LEN];
    sha256_ctx c;

    if (!s->pending) return LIHU_ERR_STATE;
    s->pending = 0;

    point_to_native(asp, asp_b, nw);
#if LIHU_VALIDATE_POINT
    if (!uECC_valid_point(asp, cv)) return LIHU_ERR_POINT;
#endif

    /* e = xs.ks mod q, then point multiplication 2: SKs = e.Asp. */
    uECC_vli_bytesToNative(xs, s->xs, LIHU_NB);
    uECC_vli_bytesToNative(ks, s->ks, LIHU_NB);
    uECC_vli_modMult(e, xs, ks, uECC_curve_n(cv), (wordcount_t)nnw);
    uECC_point_mult(sk, asp, e, cv);
    memset(s->xs, 0, LIHU_NB);
    if (point_is_zero(sk, nw)) return LIHU_ERR_MATH;
    point_to_bytes(sk_b, sk, nw);

    /* Hash 3: TCnew = TC xor h(SKs || Asp). */
    sha256_init(&c);
    sha256_update(&c, sk_b, LIHU_PT_LEN);
    sha256_update(&c, asp_b, LIHU_PT_LEN);
    sha256_final(&c, d);
    xor_bytes(tcnew, s->tc, d, LIHU_TC_LEN);

    /* Hash 4: check Vsp = h(WTsp || IDsp || TCnew || Asp || SKs). */
    sha256_init(&c);
    sha256_update(&c, s->wtsp, LIHU_PT_LEN);
    sha256_update(&c, s->idsp, LIHU_ID_LEN);
    sha256_update(&c, tcnew, LIHU_TC_LEN);
    sha256_update(&c, asp_b, LIHU_PT_LEN);
    sha256_update(&c, sk_b, LIHU_PT_LEN);
    sha256_final(&c, d);
    if (!ct_memeq(d, vsp, LIHU_HASH_LEN)) return LIHU_ERR_AUTH;

    /* Hash 5: SSK = h(IDs || IDsp || SKs). */
    sha256_init(&c);
    sha256_update(&c, s->ids, LIHU_ID_LEN);
    sha256_update(&c, s->idsp, LIHU_ID_LEN);
    sha256_update(&c, sk_b, LIHU_PT_LEN);
    sha256_final(&c, s->ssk);

    /* Credential update: TC <- TCnew. */
    memcpy(s->tc, tcnew, LIHU_TC_LEN);
    return LIHU_OK;
}

int lihu_bench_point_mult(void)
{
    uECC_Curve cv = curve();
    unsigned nw = uECC_curve_num_words(cv);
    unsigned nnw = uECC_curve_num_n_words(cv);
    uECC_word_t k[uECC_MAX_WORDS];
    uECC_word_t r[2 * uECC_MAX_WORDS];

    if (!uECC_generate_random_int(k, uECC_curve_n(cv), (wordcount_t)nnw)) return LIHU_ERR_MATH;
    uECC_point_mult(r, uECC_curve_G(cv), k, cv);
    return point_is_zero(r, nw) ? LIHU_ERR_MATH : LIHU_OK;
}
