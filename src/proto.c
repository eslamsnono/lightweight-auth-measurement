#include "proto.h"
#include "plat.h"
#include "util.h"
#include "sha256.h"
#include "keccak.h"
#include "progmem.h"
#include <string.h>

#ifndef WITH_GOPE
#define WITH_GOPE 1
#endif
#ifndef WITH_BRAEKEN
#define WITH_BRAEKEN 1
#endif
#ifndef WITH_LIHU
#define WITH_LIHU 1
#endif
#ifndef WITH_SELFTEST
#define WITH_SELFTEST 1      /* hs, hk, os, ok, oe commands */
#endif
#ifndef WITH_REPLAY
#define WITH_REPLAY 1        /* xg, xb, xl commands; they keep a copy of the sensor state */
#endif
#ifndef OUT_MAX_LEN
#define OUT_MAX_LEN 160      /* longest reply payload in bytes */
#endif

#if WITH_GOPE
#include "gope.h"
#endif
#if WITH_BRAEKEN
#include "braeken.h"
#endif
#if WITH_LIHU
#include "lihu.h"
#endif

#ifndef BIN_MAX_LEN
#define BIN_MAX_LEN  288     /* longest hex argument in bytes */
#endif
/* LW_STREAM_INPUT 0: a whole command line is stored and then split (PC, 32-bit boards).
   LW_STREAM_INPUT 1: the line is decoded while it arrives, so no line buffer is needed.
                      This is for boards with very little RAM (Arduino Nano). */
#ifndef LW_STREAM_INPUT
#define LW_STREAM_INPUT 0
#endif
/* LW_IDENT_CAPS 1: the identify reply also gives the buffer sizes, the free RAM and
   whether the self-test and repeat commands are in the build. */
#ifndef LW_IDENT_CAPS
#define LW_IDENT_CAPS 0
#endif
/* LW_STANDALONE 1: commands sv and sq, and proto_standalone() (see proto.h). */
#ifndef LW_STANDALONE
#define LW_STANDALONE 0
#endif

#if LW_STREAM_INPUT
#define TOK_MAX_LEN 12
static char    g_tok[TOK_MAX_LEN];
static uint8_t g_eol = 1;    /* 1 when the end of the current line has been read */
static uint8_t g_eof;        /* 1 at the end of the input (PC test program only) */
#else
#define LINE_MAX_LEN 640
static char    g_line[LINE_MAX_LEN];
#endif
static uint8_t g_bin[BIN_MAX_LEN];
/* The reply buffer is kept in every build, so that the build without a scheme has the
   same buffers and the difference to it is the cost of the scheme alone. */
static uint8_t g_out[OUT_MAX_LEN] __attribute__((used));

/* ---------- output ---------- */

/* Every text that goes to put_str is a constant; on AVR these constants are in flash. */
#ifdef __AVR__
static void put_str(const char *s)
{
    char ch;

    while ((ch = (char)LW_RD8(s++)) != 0) plat_putc(ch);
}
#else
static void put_str(const char *s)
{
    while (*s) plat_putc(*s++);
}
#endif

__attribute__((unused)) static void put_hex(const uint8_t *p, size_t n)
{
    static const char digits[] LW_FLASH = "0123456789abcdef";
    size_t i;

    for (i = 0; i < n; i++) {
        plat_putc(LW_RD8(&digits[p[i] >> 4]));
        plat_putc(LW_RD8(&digits[p[i] & 15]));
    }
}

static void put_u64(uint64_t v)
{
    char tmp[21];
    int i = 0;

    do {
        tmp[i++] = (char)('0' + (int)(v % 10));
        v /= 10;
    } while (v);
    while (i) plat_putc(tmp[--i]);
}

static void put_kv(const char *key, uint64_t v)
{
    plat_putc(' ');
    put_str(key);
    plat_putc('=');
    put_u64(v);
}

static void end_line(void)
{
    plat_putc('\n');
    plat_flush();
}

#if LW_STREAM_INPUT
static void skip_line(void);
#define LINE_DONE() skip_line()   /* read the rest of the command before the reply is sent */
#else
#define LINE_DONE() ((void)0)
#endif

static void reply_err(const char *why)
{
    LINE_DONE();
    put_str(LW_S("ER "));
    put_str(why);
    end_line();
}

/* ---------- input ---------- */

#if LW_STREAM_INPUT
/* The next character of the current line, or -1 at its end. */
static int line_char(void)
{
    int ch;

    if (g_eol) return -1;
    do {
        ch = plat_getc();
    } while (ch == '\r');
    if (ch < 0) g_eof = 1;
    if (ch < 0 || ch == '\n') {
        g_eol = 1;
        return -1;
    }
    return ch;
}

static void skip_line(void)
{
    while (line_char() >= 0) { }
}

static int skip_spaces(void)
{
    int ch;

    do {
        ch = line_char();
    } while (ch == ' ');
    return ch;
}

/* The next word of the line (command name or number). It stays valid until the next call. */
static char *next_tok(char **pp)
{
    uint8_t n = 0;
    int ch = skip_spaces();

    (void)pp;
    if (ch < 0) return 0;
    while (ch >= 0 && ch != ' ') {
        if (n < TOK_MAX_LEN - 1) g_tok[n++] = (char)ch;
        ch = line_char();
    }
    g_tok[n] = 0;
    return g_tok;
}

#else
static int read_line(void)
{
    size_t n = 0;

    for (;;) {
        int ch = plat_getc();
        if (ch < 0) return -1;
        if (ch == '\r') continue;
        if (ch == '\n') break;
        if (n < LINE_MAX_LEN - 1) g_line[n++] = (char)ch;
    }
    g_line[n] = 0;
    return (int)n;
}

static char *next_tok(char **pp)
{
    char *p = *pp, *start;

    while (*p == ' ') p++;
    if (!*p) {
        *pp = p;
        return 0;
    }
    start = p;
    while (*p && *p != ' ') p++;
    if (*p) *p++ = 0;
    *pp = p;
    return start;
}

#endif

static int hex_val(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}

#if LW_STREAM_INPUT
/* Reads the next hex argument straight from the line. Returns the number of bytes
   (0 when there is no argument), or -1 on bad hex or when it does not fit. */
static int arg_hex(uint8_t *out, size_t max)
{
    size_t n = 0;
    int ch = skip_spaces();

    while (ch >= 0 && ch != ' ') {
        int a = hex_val((char)ch), b;

        ch = line_char();
        if (ch < 0 || ch == ' ') return -1;
        b = hex_val((char)ch);
        if (a < 0 || b < 0 || n >= max) return -1;
        out[n++] = (uint8_t)((a << 4) | b);
        ch = line_char();
    }
    return (int)n;
}

#else
/* Returns the number of bytes, or -1 on bad hex or when it does not fit. */
static int hex2bin(const char *h, uint8_t *out, size_t max)
{
    size_t n = 0;

    if (!h) return -1;
    while (h[0] && h[1]) {
        int a = hex_val(h[0]), b = hex_val(h[1]);
        if (a < 0 || b < 0 || n >= max) return -1;
        out[n++] = (uint8_t)((a << 4) | b);
        h += 2;
    }
    return h[0] ? -1 : (int)n;
}

#endif

static int parse_u32(const char *s, uint32_t *v)
{
    uint32_t r = 0;

    if (!s || !*s) return 0;
    while (*s) {
        if (*s < '0' || *s > '9') return 0;
        r = r * 10 + (uint32_t)(*s - '0');
        s++;
    }
    *v = r;
    return 1;
}

/* Reads a hex argument that must be exactly `len` bytes long. */
#if LW_STREAM_INPUT
static int arg_bytes(char **pp, uint8_t *out, size_t len)
{
    (void)pp;
    return arg_hex(out, len) == (int)len;
}
#else
static int arg_bytes(char **pp, uint8_t *out, size_t len)
{
    return hex2bin(next_tok(pp), out, len) == (int)len;
}
#endif

/* ---------- timing ---------- */

#if WITH_GOPE || WITH_BRAEKEN || WITH_LIHU || WITH_SELFTEST
#define HAVE_TIMED 1
#else
#define HAVE_TIMED 0
#endif

#if HAVE_TIMED
static uint32_t m_t0, m_cyc, m_peak, m_base;

static void m_begin(void)
{
    plat_stack_paint();
    m_base = plat_stack_base();
    plat_marker(1);
    m_t0 = plat_cycles();
}

static void m_end(void)
{
    m_cyc = plat_cycles() - m_t0;
    plat_marker(0);
    m_peak = plat_stack_peak();
}

static void put_meas(void)
{
    put_kv(LW_S("c"), m_cyc);
    put_kv(LW_S("s"), m_peak);
    put_kv(LW_S("b"), m_base);
}

static void reply_ok(const uint8_t *data, size_t n, int timed)
{
    LINE_DONE();
    put_str(LW_S("OK"));
    if (n) {
        plat_putc(' ');
        put_hex(data, n);
    }
    if (timed) put_meas();
    end_line();
}

static void reply_rc(int rc)
{
    LINE_DONE();
    put_str(LW_S("ER rc="));
    put_u64((uint64_t)rc);
    put_meas();
    end_line();
}
#else
static void reply_ok(const uint8_t *data, size_t n, int timed)
{
    (void)data; (void)n; (void)timed;
    LINE_DONE();
    put_str(LW_S("OK"));
    end_line();
}
#endif

/* ---------- repeat loops ---------- */

typedef int (*run_fn)(void);

static void run_loop(run_fn fn, uint32_t n)
{
    uint32_t done = 0, fails = 0, cmin = 0xFFFFFFFFu, cmax = 0;
    uint64_t sum = 0;
    uint32_t start;

    plat_marker(1);
    start = plat_cycles();
    while (n ? (done < n) : !plat_rx_ready()) {
        uint32_t t0 = plat_cycles(), dt;
        int rc = fn();
        dt = plat_cycles() - t0;
        if (rc) fails++;
        if (dt < cmin) cmin = dt;
        if (dt > cmax) cmax = dt;
        sum += dt;
        done++;
    }
    start = plat_cycles() - start;   /* whole loop, valid while it is shorter than 2^32 cycles */
    plat_marker(0);

    put_str(LW_S("OK"));
    put_kv(LW_S("n"), done);
    put_kv(LW_S("fail"), fails);
    put_kv(LW_S("min"), cmin);
    put_kv(LW_S("max"), cmax);
    put_kv(LW_S("sum"), sum);
    put_kv(LW_S("tot"), start);
    end_line();
}

static volatile uint32_t g_sink;

static int run_nothing(void)
{
    uint32_t i;

    for (i = 0; i < 1000; i++) g_sink += i;
    return 0;
}

/* ---------- saved run (builds with LW_STANDALONE) ---------- */
#if LW_STANDALONE
/* Layout of the non-volatile memory: a 4-byte head, then the record of the scheme.
   The record is only used by the firmware build that wrote it (scheme, curve and size
   are checked). */
#define NV_MAGIC 0xA7
#define NV_DATA  4

#if WITH_LIHU
static uint8_t g_nv_armed;   /* Li and Hu: the next run is saved */
#endif

static void nv_head_write(uint8_t magic, uint8_t scheme, uint16_t size)
{
    uint8_t h[4];

    h[0] = magic;
    h[1] = scheme;
    h[2] = (uint8_t)(size >> 8);
    h[3] = (uint8_t)size;
    plat_nv_write(0, h, 4);
}

static int nv_head_ok(uint8_t scheme, uint16_t size)
{
    uint8_t h[4];

    plat_nv_read(0, h, 4);
    return h[0] == NV_MAGIC && h[1] == scheme && h[2] == (uint8_t)(size >> 8) &&
           h[3] == (uint8_t)size;
}
#endif

/* ---------- Gope and Hwang ---------- */
#if WITH_GOPE
static gope_sensor_t g_gope;
#if WITH_REPLAY
static struct {
    gope_sensor_t st;
    uint8_t ma2[GOPE_MA2_LEN];
    int valid;
} g_gope_rep, g_gope_try;

static int rep_gope(void)
{
    uint8_t ma3[GOPE_MA3_LEN];
    gope_sensor_t s = g_gope_rep.st;

    return gope_sensor_process(&s, g_gope_rep.ma2, ma3);
}
#endif

static int cmd_gope(const char *cmd, char **pp)
{
    if (LW_STREQ(cmd, "pg")) {
        if (!arg_bytes(pp, g_bin, GOPE_ID_LEN + GOPE_KEY_LEN)) { reply_err(LW_S("arg")); return 1; }
        memset(&g_gope, 0, sizeof(g_gope));
        memcpy(g_gope.sn_id, g_bin, GOPE_ID_LEN);
        memcpy(g_gope.k_gs, g_bin + GOPE_ID_LEN, GOPE_KEY_LEN);
        g_gope.max_delay = 2;
#if WITH_REPLAY
        g_gope_rep.valid = 0;
#endif
        reply_ok(0, 0, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "time")) {
        if (!arg_bytes(pp, g_bin, GOPE_TS_LEN)) { reply_err(LW_S("arg")); return 1; }
        g_gope.now = ((uint32_t)g_bin[0] << 16) | ((uint32_t)g_bin[1] << 8) | g_bin[2];
        reply_ok(0, 0, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "g")) {
        int rc;

        if (!arg_bytes(pp, g_bin, GOPE_MA2_LEN)) { reply_err(LW_S("arg")); return 1; }
#if WITH_REPLAY
        g_gope_try.st = g_gope;
        memcpy(g_gope_try.ma2, g_bin, GOPE_MA2_LEN);
#endif
        m_begin();
        rc = gope_sensor_process(&g_gope, g_bin, g_out);
        m_end();
        if (rc) { reply_rc(rc); return 1; }
#if WITH_REPLAY
        g_gope_rep = g_gope_try;
        g_gope_rep.valid = 1;
#endif
        reply_ok(g_out, GOPE_MA3_LEN, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "kg")) { reply_ok(g_gope.sk, GOPE_KEY_LEN, 0); return 1; }
#if WITH_REPLAY
    if (LW_STREQ(cmd, "xg")) {
        uint32_t n;
        if (!parse_u32(next_tok(pp), &n)) { reply_err(LW_S("arg")); return 1; }
        if (!g_gope_rep.valid) { reply_err(LW_S("no run to repeat")); return 1; }
        run_loop(rep_gope, n);
        return 1;
    }
#endif
    return 0;
}
#endif

/* ---------- Braeken ---------- */
#if WITH_BRAEKEN
static braeken_sensor_t g_brk;
#if WITH_REPLAY
static struct {
    braeken_sensor_t st;
    uint64_t rng;
    uint8_t r1[BRK_R_LEN];
    uint8_t c4[BRK_C4_LEN];
    int valid;
} g_brk_rep, g_brk_try;

static int rep_brk(void)
{
    uint8_t m1[BRK_M1_LEN];
    braeken_sensor_t s = g_brk_rep.st;
    int rc;

    rng_set_state(g_brk_rep.rng);
    rc = braeken_sensor_step1(&s, g_brk_rep.r1, m1);
    if (rc) return rc;
    return braeken_sensor_step2(&s, g_brk_rep.c4);
}
#endif

static int cmd_braeken(const char *cmd, char **pp)
{
    int rc;

    if (LW_STREQ(cmd, "pb")) {
        if (!arg_bytes(pp, g_bin, BRK_ID_LEN + BRK_KEY_LEN)) { reply_err(LW_S("arg")); return 1; }
        memset(&g_brk, 0, sizeof(g_brk));
        memcpy(g_brk.id, g_bin, BRK_ID_LEN);
        memcpy(g_brk.k, g_bin + BRK_ID_LEN, BRK_KEY_LEN);
#if WITH_REPLAY
        g_brk_rep.valid = 0;
#endif
        reply_ok(0, 0, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "b1")) {
        if (!arg_bytes(pp, g_bin, BRK_R_LEN)) { reply_err(LW_S("arg")); return 1; }
#if WITH_REPLAY
        g_brk_try.st = g_brk;
        g_brk_try.rng = rng_state();
        memcpy(g_brk_try.r1, g_bin, BRK_R_LEN);
#endif
        m_begin();
        rc = braeken_sensor_step1(&g_brk, g_bin, g_out);
        m_end();
        if (rc) { reply_rc(rc); return 1; }
        reply_ok(g_out, BRK_M1_LEN, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "b2")) {
        if (!arg_bytes(pp, g_bin, BRK_C4_LEN)) { reply_err(LW_S("arg")); return 1; }
        m_begin();
        rc = braeken_sensor_step2(&g_brk, g_bin);
        m_end();
        if (rc) { reply_rc(rc); return 1; }
#if WITH_REPLAY
        g_brk_rep = g_brk_try;
        memcpy(g_brk_rep.c4, g_bin, BRK_C4_LEN);
        g_brk_rep.valid = 1;
#endif
        reply_ok(0, 0, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "kb")) { reply_ok(g_brk.sk, BRK_SK_LEN, 0); return 1; }
#if WITH_REPLAY
    if (LW_STREQ(cmd, "xb")) {
        uint32_t n;
        uint64_t keep = rng_state();
        if (!parse_u32(next_tok(pp), &n)) { reply_err(LW_S("arg")); return 1; }
        if (!g_brk_rep.valid) { reply_err(LW_S("no run to repeat")); return 1; }
        run_loop(rep_brk, n);
        rng_set_state(keep);
        return 1;
    }
#endif
    return 0;
}
#endif

/* ---------- Li and Hu ---------- */
#if WITH_LIHU
static lihu_sensor_t g_lihu;
#if LW_STANDALONE
/* Record: sensor state before step 1 | random generator state | message M2.
   The state is restored from the non-volatile memory before every repeat, so that no
   second copy of it is needed in the RAM. */
#define NV_LIHU_SIZE (sizeof(lihu_sensor_t) + 8 + LIHU_M2_LEN)
#define NV_LIHU_CODE ((uint8_t)(LIHU_CURVE == 192 ? 'l' : 'L'))

static void nv_lihu_before_step1(void)
{
    uint64_t r = rng_state();

    if (!g_nv_armed) return;
    nv_head_write(0, 0, 0);                                  /* not valid until step 2 is accepted */
    plat_nv_write(NV_DATA, &g_lihu, sizeof(g_lihu));
    plat_nv_write(NV_DATA + sizeof(g_lihu), &r, 8);
    g_nv_armed = 2;
}

static void nv_lihu_after_step2(void)
{
    if (g_nv_armed != 2) return;
    plat_nv_write(NV_DATA + sizeof(g_lihu) + 8, g_bin, LIHU_M2_LEN);
    nv_head_write(NV_MAGIC, NV_LIHU_CODE, NV_LIHU_SIZE);
    g_nv_armed = 0;
}

static int rep_lihu_nv(void)
{
    uint64_t r;
    int rc;

    plat_nv_read(NV_DATA, &g_lihu, sizeof(g_lihu));
    plat_nv_read(NV_DATA + sizeof(g_lihu), &r, 8);
    plat_nv_read(NV_DATA + sizeof(g_lihu) + 8, g_bin, LIHU_M2_LEN);
    rng_set_state(r);
    rc = lihu_sensor_step1(&g_lihu, g_out);
    if (rc) return rc;
    return lihu_sensor_step2(&g_lihu, g_bin);
}
#endif
#if WITH_REPLAY
static struct {
    lihu_sensor_t st;
    uint64_t rng;
    uint8_t m2[LIHU_M2_LEN];
    int valid;
} g_lihu_rep, g_lihu_try;

static int rep_lihu(void)
{
    uint8_t m1[LIHU_M1_LEN];
    lihu_sensor_t s = g_lihu_rep.st;
    int rc;

    rng_set_state(g_lihu_rep.rng);
    rc = lihu_sensor_step1(&s, m1);
    if (rc) return rc;
    return lihu_sensor_step2(&s, g_lihu_rep.m2);
}
#endif

static int cmd_lihu(const char *cmd, char **pp)
{
    int rc;

    if (LW_STREQ(cmd, "pl")) {
        if (!arg_bytes(pp, g_bin, LIHU_PROV_LEN)) { reply_err(LW_S("arg")); return 1; }
        lihu_sensor_load(&g_lihu, g_bin);
#if WITH_REPLAY
        g_lihu_rep.valid = 0;
#endif
        reply_ok(0, 0, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "l1")) {
#if WITH_REPLAY
        g_lihu_try.st = g_lihu;
        g_lihu_try.rng = rng_state();
#endif
#if LW_STANDALONE
        nv_lihu_before_step1();
#endif
        m_begin();
        rc = lihu_sensor_step1(&g_lihu, g_out);
        m_end();
        if (rc) { reply_rc(rc); return 1; }
        reply_ok(g_out, LIHU_M1_LEN, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "l2")) {
        if (!arg_bytes(pp, g_bin, LIHU_M2_LEN)) { reply_err(LW_S("arg")); return 1; }
        m_begin();
        rc = lihu_sensor_step2(&g_lihu, g_bin);
        m_end();
        if (rc) { reply_rc(rc); return 1; }
#if WITH_REPLAY
        g_lihu_rep = g_lihu_try;
        memcpy(g_lihu_rep.m2, g_bin, LIHU_M2_LEN);
        g_lihu_rep.valid = 1;
#endif
#if LW_STANDALONE
        nv_lihu_after_step2();
#endif
        reply_ok(0, 0, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "kl")) { reply_ok(g_lihu.ssk, LIHU_HASH_LEN, 0); return 1; }
#if WITH_REPLAY
    if (LW_STREQ(cmd, "xl")) {
        uint32_t n;
        uint64_t keep = rng_state();
        if (!parse_u32(next_tok(pp), &n)) { reply_err(LW_S("arg")); return 1; }
        if (!g_lihu_rep.valid) { reply_err(LW_S("no run to repeat")); return 1; }
        run_loop(rep_lihu, n);
        rng_set_state(keep);
        return 1;
    }
#endif
    return 0;
}
#endif

/* ---------- self-test and single operations ---------- */
#if WITH_SELFTEST
static int cmd_selftest(const char *cmd, char **pp)
{
    uint32_t a, b;
    int n;

    if (LW_STREQ(cmd, "hs")) {
#if LW_STREAM_INPUT
        n = arg_hex(g_bin, BIN_MAX_LEN);
#else
        char *t = next_tok(pp);
        n = t ? hex2bin(t, g_bin, BIN_MAX_LEN) : 0;
#endif
        if (n < 0) { reply_err(LW_S("arg")); return 1; }
        sha256(g_bin, (size_t)n, g_out);
        reply_ok(g_out, SHA256_LEN, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "hk")) {
#if LW_STREAM_INPUT
        if (!parse_u32(next_tok(pp), &a) || a > sizeof(g_out)) { reply_err(LW_S("arg")); return 1; }
        n = arg_hex(g_bin, BIN_MAX_LEN);
#else
        char *t;
        if (!parse_u32(next_tok(pp), &a) || a > sizeof(g_out)) { reply_err(LW_S("arg")); return 1; }
        t = next_tok(pp);
        n = t ? hex2bin(t, g_bin, BIN_MAX_LEN) : 0;
#endif
        if (n < 0) { reply_err(LW_S("arg")); return 1; }
        shake128(g_bin, (size_t)n, g_out, a);
        reply_ok(g_out, a, 0);
        return 1;
    }
    if (LW_STREQ(cmd, "os")) {
        if (!parse_u32(next_tok(pp), &a) || a > BIN_MAX_LEN) { reply_err(LW_S("arg")); return 1; }
        memset(g_bin, 0x5A, a);
        m_begin();
        sha256(g_bin, a, g_out);
        m_end();
        reply_ok(0, 0, 1);
        return 1;
    }
    if (LW_STREQ(cmd, "ok")) {
        if (!parse_u32(next_tok(pp), &a) || !parse_u32(next_tok(pp), &b) ||
            a > BIN_MAX_LEN || b > sizeof(g_out)) { reply_err(LW_S("arg")); return 1; }
        memset(g_bin, 0x5A, a);
        m_begin();
        shake128(g_bin, a, g_out, b);
        m_end();
        reply_ok(0, 0, 1);
        return 1;
    }
#if WITH_LIHU
    if (LW_STREQ(cmd, "oe")) {
        int rc;
        m_begin();
        rc = lihu_bench_point_mult();
        m_end();
        if (rc) reply_rc(rc); else reply_ok(0, 0, 1);
        return 1;
    }
#endif
    return 0;
}
#endif

/* ---------- saved run: commands and the loop without a PC ---------- */
#if LW_STANDALONE
void proto_standalone(int mode);

static int cmd_saved(const char *cmd)
{
    if (LW_STREQ(cmd, "sv")) {
#if WITH_LIHU
        g_nv_armed = 1;
        reply_ok(0, 0, 0);
#elif WITH_GOPE && WITH_REPLAY
        if (!g_gope_rep.valid) { reply_err(LW_S("no run to save")); return 1; }
        plat_nv_write(NV_DATA, &g_gope_rep, sizeof(g_gope_rep));
        nv_head_write(NV_MAGIC, 'g', sizeof(g_gope_rep));
        reply_ok(0, 0, 0);
#elif WITH_BRAEKEN && WITH_REPLAY
        if (!g_brk_rep.valid) { reply_err(LW_S("no run to save")); return 1; }
        plat_nv_write(NV_DATA, &g_brk_rep, sizeof(g_brk_rep));
        nv_head_write(NV_MAGIC, 'b', sizeof(g_brk_rep));
        reply_ok(0, 0, 0);
#else
        reply_err(LW_S("not in this build"));
#endif
        return 1;
    }
    if (LW_STREQ(cmd, "sa")) {              /* start the loop without a wire (ends at reset) */
        LINE_DONE();
        proto_standalone(1);
    }
    if (LW_STREQ(cmd, "sq")) {
        int ok = 0;
#if WITH_LIHU
        ok = nv_head_ok(NV_LIHU_CODE, NV_LIHU_SIZE);
#elif WITH_GOPE && WITH_REPLAY
        ok = nv_head_ok('g', sizeof(g_gope_rep));
#elif WITH_BRAEKEN && WITH_REPLAY
        ok = nv_head_ok('b', sizeof(g_brk_rep));
#endif
        LINE_DONE();
        put_str(LW_S("OK"));
        put_kv(LW_S("valid"), (uint64_t)ok);
        end_line();
        return 1;
    }
    return 0;
}

void proto_standalone(int mode)
{
    run_fn fn = run_nothing;
    uint32_t t0, dt;
    int rc;

#if WITH_LIHU
    lihu_init();
#endif
    if (mode != 3) {
#if WITH_LIHU
        if (!nv_head_ok(NV_LIHU_CODE, NV_LIHU_SIZE)) fn = 0;
        else fn = rep_lihu_nv;
#elif WITH_GOPE && WITH_REPLAY
        if (!nv_head_ok('g', sizeof(g_gope_rep))) fn = 0;
        else { plat_nv_read(NV_DATA, &g_gope_rep, sizeof(g_gope_rep)); fn = rep_gope; }
#elif WITH_BRAEKEN && WITH_REPLAY
        if (!nv_head_ok('b', sizeof(g_brk_rep))) fn = 0;
        else { plat_nv_read(NV_DATA, &g_brk_rep, sizeof(g_brk_rep)); fn = rep_brk; }
#else
        fn = 0;
#endif
        if (!fn) {
            put_str(LW_S("# standalone: no saved run for this firmware"));
            end_line();
            plat_fault();
        }
    }
    t0 = plat_cycles();
    rc = fn();
    dt = plat_cycles() - t0;
    put_str(LW_S("# standalone"));
    put_kv(LW_S("mode"), (uint64_t)mode);
    put_kv(LW_S("rc"), (uint64_t)rc);
    put_kv(LW_S("c"), dt);
    end_line();
    if (rc) plat_fault();
    plat_marker(1);
    for (;;) {
        if (fn()) plat_fault();
    }
}
#endif

/* ---------- main loop ---------- */

static void cmd_identify(void)
{
    put_str(LW_S("OK lwauth 1 plat="));
    put_str(plat_name());
    put_kv(LW_S("hz"), plat_clock_hz());
    put_str(LW_S(" osc="));
    put_str(plat_osc());
    put_str(LW_S(" schemes="));
#if WITH_GOPE
    put_str(LW_S("g"));
#endif
#if WITH_BRAEKEN
    put_str(LW_S("b"));
#endif
#if WITH_LIHU
    put_str(LW_S("l"));
    put_kv(LW_S("curve"), LIHU_CURVE);
#endif
#if WITH_BRAEKEN || WITH_SELFTEST
    put_str(LW_S(" keccak="));
    put_str(keccak_backend_name());
#endif
#if LW_IDENT_CAPS
    put_str(LW_S(" sha="));
    put_str(sha256_backend_name());
    put_kv(LW_S("bin"), BIN_MAX_LEN);
    put_kv(LW_S("out"), OUT_MAX_LEN);
    put_kv(LW_S("st"), WITH_SELFTEST);
    put_kv(LW_S("rep"), WITH_REPLAY);
    put_kv(LW_S("ram"), plat_ram_free());
#endif
    end_line();
}

void proto_run(void)
{
#if !HAVE_TIMED
    g_out[0] = 0;   /* keeps the reply buffer in the build without a scheme (see g_out) */
#endif
#if WITH_LIHU
    lihu_init();
#endif
    for (;;) {
#if LW_STREAM_INPUT
        char *p = 0;
        char *cmd;

        skip_line();            /* whatever is left of the last command */
        g_eol = 0;
        cmd = next_tok(&p);
        if (g_eof) return;
#else
        char *p = g_line;
        char *cmd;

        if (read_line() < 0) return;
        cmd = next_tok(&p);
#endif
        if (!cmd) continue;

        if (LW_STREQ(cmd, "?")) { cmd_identify(); continue; }
        if (LW_STREQ(cmd, "seed")) {
            uint64_t s = 0;
            int i;
            if (!arg_bytes(&p, g_bin, 8)) { reply_err(LW_S("arg")); continue; }
            for (i = 0; i < 8; i++) s = (s << 8) | g_bin[i];
            rng_seed(s);
            reply_ok(0, 0, 0);
            continue;
        }
        if (LW_STREQ(cmd, "xn")) {
            uint32_t n;
            if (!parse_u32(next_tok(&p), &n)) { reply_err(LW_S("arg")); continue; }
            run_loop(run_nothing, n);
            continue;
        }
#if WITH_GOPE
        if (cmd_gope(cmd, &p)) continue;
#endif
#if WITH_BRAEKEN
        if (cmd_braeken(cmd, &p)) continue;
#endif
#if WITH_LIHU
        if (cmd_lihu(cmd, &p)) continue;
#endif
#if WITH_SELFTEST
        if (cmd_selftest(cmd, &p)) continue;
#endif
#if LW_STANDALONE
        if (cmd_saved(cmd)) continue;
#endif
        reply_err(LW_S("unknown command"));
    }
}
