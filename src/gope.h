/*
 * Sensor-node side of Gope and Hwang (IEEE Trans. Ind. Electron., 2016),
 * authentication phase, messages M_A2 (gateway -> sensor) and M_A3 (sensor -> gateway).
 *
 * Our choices, stated in the paper:
 *  - h() is SHA-256 with the output cut to 128 bits, because the paper names SHA-256
 *    and counts hash values as 128 bits in its message sizes.
 *  - identity 128 bits, key 128 bits, session key 128 bits, timestamp 24 bits
 *    (the lengths the paper uses for its message sizes; the key length is our choice).
 *  - the timestamp is a 24-bit tick counter, big-endian on the wire.
 */
#ifndef LW_GOPE_H
#define LW_GOPE_H

#include <stdint.h>

#define GOPE_ID_LEN   16
#define GOPE_KEY_LEN  16
#define GOPE_HASH_LEN 16
#define GOPE_TS_LEN   3

/* M_A2 = AID_U | SK' | T | V2 */
#define GOPE_MA2_LEN (GOPE_HASH_LEN + GOPE_KEY_LEN + GOPE_TS_LEN + GOPE_HASH_LEN)   /* 51 */
/* M_A3 = T' | Sn_id | V3 */
#define GOPE_MA3_LEN (GOPE_TS_LEN + GOPE_ID_LEN + GOPE_HASH_LEN)                    /* 35 */

#define GOPE_OK        0
#define GOPE_ERR_TIME  1   /* timestamp T is not fresh */
#define GOPE_ERR_AUTH  2   /* V2 does not verify */

typedef struct {
    uint8_t  sn_id[GOPE_ID_LEN];
    uint8_t  k_gs[GOPE_KEY_LEN];     /* key shared with the gateway, updated after each run */
    uint8_t  sk[GOPE_KEY_LEN];       /* session key of the last accepted run */
    uint32_t now;                    /* sensor clock in ticks (24 bits used) */
    uint32_t max_delay;              /* allowed age of T in ticks */
} gope_sensor_t;

int gope_sensor_process(gope_sensor_t *s, const uint8_t ma2[GOPE_MA2_LEN],
                        uint8_t ma3[GOPE_MA3_LEN]);

#endif
