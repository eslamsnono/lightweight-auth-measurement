/*
 * Sensor side of Braeken (Sensors, 2020), the protocol WITH storage on the server.
 *
 *   server -> sensor : R1
 *   sensor           : picks R2, H(R1, R2, ID_n, K_n) = (c1, c2, c3, c4, c5)
 *   sensor -> server : ID_n, R2, c3
 *   server -> sensor : c4
 *   sensor           : checks c4, then ID_n <- c1, K_n <- c2, SK = c4 xor c5
 *
 * H is SHAKE128. Lengths follow the paper: ID, K, R1, R2 are 128 bits and c3 is 256 bits.
 * The paper's bit counts (512 sent, 384 received) fix c4 at 256 bits; c5 has the same
 * length as c4 because SK = c4 xor c5.
 */
#ifndef LW_BRAEKEN_H
#define LW_BRAEKEN_H

#include <stdint.h>

#define BRK_ID_LEN  16
#define BRK_KEY_LEN 16
#define BRK_R_LEN   16
#define BRK_C1_LEN  16
#define BRK_C2_LEN  16
#define BRK_C3_LEN  32
#define BRK_C4_LEN  32
#define BRK_C5_LEN  32
#define BRK_OUT_LEN (BRK_C1_LEN + BRK_C2_LEN + BRK_C3_LEN + BRK_C4_LEN + BRK_C5_LEN)  /* 128 */
#define BRK_SK_LEN  32

/* M1 = ID_n | R2 | c3 */
#define BRK_M1_LEN (BRK_ID_LEN + BRK_R_LEN + BRK_C3_LEN)   /* 64 bytes = 512 bits */

#define BRK_OK        0
#define BRK_ERR_STATE 1   /* step 2 without step 1 */
#define BRK_ERR_AUTH  2   /* c4 does not match */

typedef struct {
    uint8_t id[BRK_ID_LEN];
    uint8_t k[BRK_KEY_LEN];
    uint8_t c[BRK_OUT_LEN];     /* c1..c5 kept between the two steps */
    uint8_t sk[BRK_SK_LEN];     /* session key of the last accepted run */
    uint8_t pending;
} braeken_sensor_t;

int braeken_sensor_step1(braeken_sensor_t *s, const uint8_t r1[BRK_R_LEN], uint8_t m1[BRK_M1_LEN]);
int braeken_sensor_step2(braeken_sensor_t *s, const uint8_t c4[BRK_C4_LEN]);

#endif
