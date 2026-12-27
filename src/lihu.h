/*
 * Sensor side of Li and Hu (Sensors, 2024), authentication and key agreement phase.
 *
 *   sensor           : picks xs, As = xs.PKs
 *                      ETC = TC xor h(As || Xsp),  Vs1 = h(IDs || TC || As || WTsp)
 *   sensor -> server : As, ETC, Vs1
 *   server -> sensor : Asp, Vsp
 *   sensor           : SKs = (xs.ks mod q).Asp,  TCnew = TC xor h(SKs || Asp)
 *                      checks Vsp = h(WTsp || IDsp || TCnew || Asp || SKs)
 *                      SSK = h(IDs || IDsp || SKs),  TC <- TCnew
 *
 * Our choices, stated in the paper:
 *  - curve: secp192r1 (fits the 384-bit point of the paper) or secp256r1, set by LIHU_CURVE.
 *  - h() is SHA-256 (256 bits). TC is 128 bits as in the paper, so the hash that is
 *    XORed with TC is cut to its first 128 bits.
 *  - Vsp uses SKs as its last input, as in Fig. 2 of the paper (the text uses SSKs).
 *  - a point is sent and hashed as X || Y, big-endian, without a prefix byte.
 *  - Xsp is 256 bits (the paper's length for a random number).
 *  - the paper does not say that the sensor checks that Asp is on the curve.
 *    LIHU_VALIDATE_POINT=1 adds this check; the default 0 follows the paper.
 */
#ifndef LW_LIHU_H
#define LW_LIHU_H

#include <stdint.h>

#ifndef LIHU_CURVE
#define LIHU_CURVE 256
#endif
#ifndef LIHU_VALIDATE_POINT
#define LIHU_VALIDATE_POINT 0
#endif

#if LIHU_CURVE == 192
#define LIHU_NB 24
#elif LIHU_CURVE == 256
#define LIHU_NB 32
#else
#error "LIHU_CURVE must be 192 or 256"
#endif

#define LIHU_ID_LEN   16
#define LIHU_TC_LEN   16
#define LIHU_X_LEN    32
#define LIHU_HASH_LEN 32
#define LIHU_PT_LEN   (2 * LIHU_NB)

/* M1 = As | ETC | Vs1,  M2 = Asp | Vsp */
#define LIHU_M1_LEN (LIHU_PT_LEN + LIHU_TC_LEN + LIHU_HASH_LEN)
#define LIHU_M2_LEN (LIHU_PT_LEN + LIHU_HASH_LEN)

/* Provisioning record = IDs | PKs | ks | TC | IDsp | WTsp | Xsp */
#define LIHU_PROV_LEN (LIHU_ID_LEN + LIHU_PT_LEN + LIHU_NB + LIHU_TC_LEN + LIHU_ID_LEN + \
                       LIHU_PT_LEN + LIHU_X_LEN)

#define LIHU_OK        0
#define LIHU_ERR_STATE 1   /* step 2 without step 1 */
#define LIHU_ERR_AUTH  2   /* Vsp does not verify */
#define LIHU_ERR_MATH  3   /* random number or point multiplication failed */
#define LIHU_ERR_POINT 4   /* Asp is not a valid point (only with LIHU_VALIDATE_POINT=1) */

typedef struct {
    uint8_t ids[LIHU_ID_LEN];
    uint8_t pks[LIHU_PT_LEN];
    uint8_t ks[LIHU_NB];
    uint8_t tc[LIHU_TC_LEN];        /* dynamic credential, updated after each run */
    uint8_t idsp[LIHU_ID_LEN];
    uint8_t wtsp[LIHU_PT_LEN];
    uint8_t xsp[LIHU_X_LEN];
    uint8_t xs[LIHU_NB];            /* kept between the two steps */
    uint8_t ssk[LIHU_HASH_LEN];     /* session key of the last accepted run */
    uint8_t pending;
} lihu_sensor_t;

void lihu_init(void);   /* call once before the first step */
void lihu_sensor_load(lihu_sensor_t *s, const uint8_t prov[LIHU_PROV_LEN]);
int  lihu_sensor_step1(lihu_sensor_t *s, uint8_t m1[LIHU_M1_LEN]);
int  lihu_sensor_step2(lihu_sensor_t *s, const uint8_t m2[LIHU_M2_LEN]);

/* One point multiplication of the base point by a random number, for the time of one operation. */
int  lihu_bench_point_mult(void);

#endif
