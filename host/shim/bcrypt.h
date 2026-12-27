/*
 * PC TEST ONLY. The old MinGW compiler on this PC has no <bcrypt.h>, which micro-ecc
 * includes on Windows for its default random source. The PC test program always sets
 * its own random function (lihu_init), so this stand-in is never called. It reports
 * failure if it ever is. It is not used in the board build.
 */
#ifndef LW_BCRYPT_SHIM_H
#define LW_BCRYPT_SHIM_H

#define NTSTATUS long
#define BCRYPT_USE_SYSTEM_PREFERRED_RNG 0x00000002
#define BCRYPT_SUCCESS(s) ((s) >= 0)

static NTSTATUS BCryptGenRandom(void *alg, PUCHAR buf, ULONG len, ULONG flags)
{
    (void)alg; (void)buf; (void)len; (void)flags;
    return -1;
}

#endif
