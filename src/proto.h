/*
 * Line-based command handler, the same on the PC and on the board.
 * One command per line, arguments in hex. Replies start with "OK" or "ER".
 *
 *   ?                     identify
 *   seed <hex8>           seed the measurement random generator
 *   hs <hex>              SHA-256 of the bytes               (self-test)
 *   hk <outlen> <hex>     SHAKE128 of the bytes              (self-test)
 *   os <len>              time one SHA-256 over <len> bytes
 *   ok <inlen> <outlen>   time one SHAKE128
 *   oe                    time one elliptic-curve point multiplication
 *
 *   pg <Sn_id|K_gs>       load the Gope and Hwang sensor         time <hex3> sets its clock
 *   g  <M_A2>             run it, reply M_A3
 *   pb <ID|K>             load the Braeken sensor
 *   b1 <R1>               step 1, reply ID|R2|c3                 b2 <c4>  step 2
 *   pl <record>           load the Li and Hu sensor
 *   l1                    step 1, reply As|ETC|Vs1               l2 <Asp|Vsp>  step 2
 *   kg / kb / kl          show the session key (laboratory use only)
 *
 *   xg / xb / xl <n>      repeat the last accepted run n times from the same start state
 *                         (n = 0: until a byte arrives), for timing and current measurement
 *   xn <n>                empty loop of the same shape, for the current of the idle processor
 *
 * A timed reply ends with  c=<cycles> s=<peak stack> b=<stack at the call>.
 */
#ifndef LW_PROTO_H
#define LW_PROTO_H

void proto_run(void);   /* returns only at end of input (PC) */

/*
 * Builds with LW_STANDALONE=1 (Arduino Nano), for the current measurement without a PC:
 *
 *   sv        save one accepted run in the non-volatile memory of the chip
 *             (Li and Hu: give sv first, then run once; the other schemes: run once, then sv)
 *   sq        reply valid=1 when a saved run for this firmware is present
 *   sa        start the loop of the saved run now, as the wire on D2 does (ends at reset)
 *
 * proto_standalone(1) repeats the saved run for ever, proto_standalone(3) runs the empty
 * loop for ever. Before the loop it sends one line with the result and the cycles of the
 * first run. A failed run stops the loop through plat_fault().
 */
void proto_standalone(int mode);

#endif
