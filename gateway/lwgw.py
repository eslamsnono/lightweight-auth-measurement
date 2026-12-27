"""Gateway side of the three schemes, for tests on the PC and measurements on a board.

    py gateway/lwgw.py --exe build/host/sensor256.exe test
    py gateway/lwgw.py --port COM5 test
    py gateway/lwgw.py --port COM5 measure --runs 1000 --out results/run1.csv
    py gateway/lwgw.py --port COM5 loop --scheme g

The gateway code here is an independent second implementation of each protocol
(Python, hashlib, own curve arithmetic), so a successful run also checks the C code.
"""

import argparse
import csv
import hashlib
import os
import random
import statistics
import subprocess
import sys
import time

import ec


# ---------------------------------------------------------------- links

class Reply:
    def __init__(self, raw):
        self.raw = raw.strip()
        toks = self.raw.split()
        self.ok = bool(toks) and toks[0] == "OK"
        self.data = b""
        self.f = {}
        for t in toks[1:]:
            if "=" in t:
                k, v = t.split("=", 1)
                self.f[k] = int(v) if v.isdigit() else v
            elif len(t) % 2 == 0 and all(ch in "0123456789abcdef" for ch in t):
                self.data = bytes.fromhex(t)

    def __repr__(self):
        return self.raw


class Link:
    def cmd(self, line):
        raise NotImplementedError

    def ok(self, line):
        r = self.cmd(line)
        if not r.ok:
            raise RuntimeError(f"command '{line[:40]}' failed: {r.raw}")
        return r


class ProcLink(Link):
    """Talks to the PC test program through its standard input and output."""

    def __init__(self, exe):
        self.p = subprocess.Popen([os.path.abspath(exe)], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE,
                                  text=True, bufsize=1)

    def cmd(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        out = self.p.stdout.readline()
        if not out:
            raise RuntimeError("the test program ended")
        return Reply(out)

    def write_raw(self, data):
        self.p.stdin.write(data)
        self.p.stdin.flush()

    def read_reply(self):
        return Reply(self.p.stdout.readline())

    def close(self):
        self.p.stdin.close()
        self.p.wait(timeout=5)


class SerialLink(Link):
    """Talks to a board through its serial port."""

    def __init__(self, port, baud=115200, timeout=30):
        import serial  # pyserial
        self.s = serial.Serial(port, baud, timeout=2.5)
        # A board with auto-reset (Arduino Nano) restarts when the port is opened: its
        # bootloader runs for about a second, then the firmware sends its start-up line.
        # A board without auto-reset sends nothing here, and the wait just ends.
        self.s.readline()
        self.s.timeout = timeout
        time.sleep(0.2)
        self.s.write(b"\n")
        time.sleep(0.2)
        self.s.reset_input_buffer()

    def cmd(self, line):
        self.s.write((line + "\n").encode("ascii"))
        return self.read_reply()

    def write_raw(self, data):
        self.s.write(data.encode("ascii"))

    def read_reply(self):
        while True:
            out = self.s.readline()
            if not out.endswith(b"\n"):
                raise RuntimeError("no reply from the board (timeout)")
            if not out.startswith(b"#"):        # skip the start-up line of the firmware
                return Reply(out.decode("ascii", "replace"))

    def close(self):
        self.s.close()


# ---------------------------------------------------------------- helpers

def h256(*parts):
    return hashlib.sha256(b"".join(parts)).digest()


def h128(*parts):
    return h256(*parts)[:16]


def xor(a, b):
    assert len(a) == len(b)
    return bytes(x ^ y for x, y in zip(a, b))


class Rnd:
    def __init__(self, seed=None):
        self.r = random.Random(seed) if seed is not None else None

    def bytes(self, n):
        return self.r.randbytes(n) if self.r else os.urandom(n)

    def scalar(self, n):
        while True:
            k = int.from_bytes(self.bytes((n.bit_length() + 7) // 8), "big")
            if 2 <= k < n - 2:   # the sensor library does not support 1, n-2 and n-1
                return k


class AuthError(Exception):
    pass


# ---------------------------------------------------------------- Gope and Hwang (2016)

class GopeGateway:
    """Gateway side for the sensor node: builds M_A2 and checks M_A3."""

    MAX_DELAY = 2

    def __init__(self, rnd):
        self.rnd = rnd
        self.sn_id = rnd.bytes(16)
        self.k_gs = rnd.bytes(16)
        self.now = 1000
        # user-side values, needed only to form AID_U as the paper defines it
        self.id_u, self.k_ug, self.ts_ug = rnd.bytes(16), rnd.bytes(16), rnd.bytes(8)
        self.sk = None

    def provision(self, link):
        link.ok("pg " + (self.sn_id + self.k_gs).hex())
        self.set_time(link)

    def set_time(self, link):
        link.ok("time " + self.now.to_bytes(3, "big").hex())

    def make_ma2(self):
        n_u = self.rnd.bytes(16)
        aid = h128(self.id_u, self.k_ug, n_u, self.ts_ug)       # AID_U
        self.sk = self.rnd.bytes(16)
        skp = xor(h128(self.k_gs), self.sk)                     # SK' = h(K_gs) xor SK
        t = self.now.to_bytes(3, "big")
        v2 = h128(aid, skp, t, self.k_gs)                       # V2
        return aid + skp + t + v2

    def check_ma3(self, ma3):
        tp, sn_id, v3 = ma3[:3], ma3[3:19], ma3[19:35]
        if ((self.now - int.from_bytes(tp, "big")) & 0xFFFFFF) > self.MAX_DELAY:
            raise AuthError("T' is not fresh")
        if sn_id != self.sn_id:
            raise AuthError("wrong Sn_id")
        if v3 != h128(self.sk, self.k_gs, self.sn_id, tp):
            raise AuthError("V3 does not verify")
        self.k_gs = h128(self.k_gs, self.sn_id)                 # K_gs update
        return self.sk

    def run(self, link):
        """One authentication. Returns (session key, list of replies with the measurements)."""
        self.now = (self.now + 1) & 0xFFFFFF
        self.set_time(link)
        r = link.cmd("g " + self.make_ma2().hex())
        if not r.ok:
            raise AuthError(r.raw)
        return self.check_ma3(r.data), [r]


# ---------------------------------------------------------------- Braeken (2020), with storage

class BraekenServer:
    def __init__(self, rnd):
        self.rnd = rnd
        self.cur = (rnd.bytes(16), rnd.bytes(16))    # (ID_n, K_n)
        self.prev = None                             # (ID_n+1, K_n+1) in the paper's table
        self.sk = None

    def provision(self, link):
        link.ok("pb " + (self.cur[0] + self.cur[1]).hex())

    def hello(self):
        self.r1 = self.rnd.bytes(16)
        return self.r1

    def on_m1(self, m1):
        idn, r2, c3 = m1[:16], m1[16:32], m1[32:64]
        if idn == self.cur[0]:
            k, which = self.cur[1], "cur"
        elif self.prev and idn == self.prev[0]:
            k, which = self.prev[1], "prev"
        else:
            raise AuthError("unknown identity")
        out = hashlib.shake_128(self.r1 + r2 + idn + k).digest(128)
        c1, c2, c3x, c4, c5 = out[:16], out[16:32], out[32:64], out[64:96], out[96:128]
        if c3 != c3x:
            raise AuthError("c3 does not verify")
        if which == "cur":
            self.prev = self.cur
        self.cur = (c1, c2)
        self.sk = xor(c4, c5)
        return c4

    def run(self, link):
        r1 = link.cmd("b1 " + self.hello().hex())
        if not r1.ok:
            raise AuthError(r1.raw)
        c4 = self.on_m1(r1.data)
        r2 = link.cmd("b2 " + c4.hex())
        if not r2.ok:
            raise AuthError(r2.raw)
        return self.sk, [r1, r2]


# ---------------------------------------------------------------- Li and Hu (2024)

class LiHuServer:
    """Trusted authority (registration) and server side."""

    def __init__(self, rnd, bits):
        self.rnd = rnd
        self.cv = cv = ec.CURVES[bits]
        nb = cv.nbytes
        self.ids, self.idsp = rnd.bytes(16), rnd.bytes(16)
        self.xsp = rnd.bytes(32)

        # sensor registration: Rs = rs.P, PKs = Rs + r_ta.P, ks = rs + r_ta mod q
        rs, r_ta = rnd.scalar(cv.n), rnd.scalar(cv.n)
        self.pks = ec.add(cv, ec.mul(cv, rs, cv.G), ec.mul(cv, r_ta, cv.G))
        self.ks = (rs + r_ta) % cv.n
        assert ec.mul(cv, self.ks, cv.G) == self.pks
        self.tc = h256(self.ids, r_ta.to_bytes(nb, "big"))[:16]          # TC = h1(IDs || r_ta)
        self.pr_tc = self.tc

        # server registration (the paper prints Rs here; the protocol needs Rsp)
        rsp, r_ta2 = rnd.scalar(cv.n), rnd.scalar(cv.n)
        self.pksp = ec.add(cv, ec.mul(cv, rsp, cv.G), ec.mul(cv, r_ta2, cv.G))
        self.ksp = (rsp + r_ta2) % cv.n

        self.wtsp = ec.mul(cv, self.ks, self.pksp)     # held by the sensor
        self.wts = ec.mul(cv, self.ksp, self.pks)      # held by the server
        assert self.wtsp == self.wts
        self.login = None
        self.ssk = None

    def record(self):
        cv = self.cv
        return (self.ids + ec.to_bytes(cv, self.pks) + self.ks.to_bytes(cv.nbytes, "big") +
                self.tc + self.idsp + ec.to_bytes(cv, self.wtsp) + self.xsp)

    def provision(self, link):
        link.ok("pl " + self.record().hex())

    def on_m1(self, m1):
        cv = self.cv
        pl = 2 * cv.nbytes
        as_b, etc, vs1 = m1[:pl], m1[pl:pl + 16], m1[pl + 16:pl + 48]
        tc_rx = xor(etc, h256(as_b, self.xsp)[:16])
        if tc_rx == self.tc:
            self.pr_tc = self.tc
            self.login = vs1
        elif tc_rx == self.pr_tc:
            raise AuthError("sensor uses the previous credential: resynchronization needed")
        else:
            raise AuthError("unknown credential")
        wts_b = ec.to_bytes(cv, self.wts)
        if vs1 != h256(self.ids, self.tc, as_b, wts_b):
            raise AuthError("Vs1 does not verify")
        a_s = ec.from_bytes(cv, as_b)
        xsp = self.rnd.scalar(cv.n)
        asp_b = ec.to_bytes(cv, ec.mul(cv, xsp, self.pksp))              # Asp = xsp.PKsp
        sk_b = ec.to_bytes(cv, ec.mul(cv, xsp * self.ksp % cv.n, a_s))   # SKsp = (xsp.ksp).As
        self.ssk = h256(self.ids, self.idsp, sk_b)
        self.tc = xor(self.tc, h256(sk_b, asp_b)[:16])
        vsp = h256(wts_b, self.idsp, self.tc, asp_b, sk_b)
        return asp_b + vsp

    def run(self, link):
        r1 = link.cmd("l1")
        if not r1.ok:
            raise AuthError(r1.raw)
        m2 = self.on_m1(r1.data)
        r2 = link.cmd("l2 " + m2.hex())
        if not r2.ok:
            raise AuthError(r2.raw)
        return self.ssk, [r1, r2]


SCHEMES = {
    "g": ("Gope and Hwang 2016", "kg", "xg"),
    "b": ("Braeken 2020 (with storage)", "kb", "xb"),
    "l": ("Li and Hu 2024", "kl", "xl"),
}


def make_gateway(code, rnd, curve):
    if code == "g":
        return GopeGateway(rnd)
    if code == "b":
        return BraekenServer(rnd)
    return LiHuServer(rnd, curve)


# What the connected firmware can do. A small board reports smaller buffers, and may be
# built without the self-test or the repeat commands (fields bin, out, st, rep, ram).
CAPS = {"bin": 288, "out": 160, "st": 1, "rep": 1, "ram": 0}


def identify(link):
    r = link.ok("?")
    for k in CAPS:
        if k in r.f:
            CAPS[k] = int(r.f[k])
    schemes = str(r.f.get("schemes", ""))
    return r, [c for c in "gbl" if c in schemes], int(r.f.get("curve", 0)), int(r.f.get("hz", 0))


# ---------------------------------------------------------------- tests

class Checker:
    def __init__(self):
        self.passed = 0
        self.failed = 0

    def check(self, cond, what):
        if cond:
            self.passed += 1
        else:
            self.failed += 1
            print("   FAIL:", what)

    def expect_reject(self, fn, what):
        try:
            fn()
        except AuthError:
            self.passed += 1
            return
        self.failed += 1
        print("   FAIL (accepted):", what)


def flip(data, index=0):
    b = bytearray(data)
    b[index] ^= 1
    return bytes(b)


def test_hashes(link, ck, rnd, is_pc):
    lengths = list(range(0, 130)) + [167, 168, 169, 200, 255, 288]
    lengths = sorted(set(n for n in lengths + [CAPS["bin"]] if n <= CAPS["bin"]))
    for n in lengths:
        msg = rnd.bytes(n)
        r = link.ok("hs " + msg.hex())
        ck.check(r.data == hashlib.sha256(msg).digest(), f"SHA-256, {n} bytes")
        outlens = (16, 32, 128, 160, 400) if is_pc else (16, 32, 128, 160)
        for outlen in outlens:
            if outlen > CAPS["out"]:
                continue
            r = link.ok(f"hk {outlen} {msg.hex()}")
            ck.check(r.data == hashlib.shake_128(msg).digest(outlen),
                     f"SHAKE128, {n} bytes in, {outlen} out")
    print(f" hashes: SHA-256 and SHAKE128 compared with hashlib for {len(lengths)} lengths")


def test_gope(link, ck, rnd, runs):
    gw = GopeGateway(rnd)
    gw.provision(link)
    for _ in range(runs):
        sk, _ = gw.run(link)
        ck.check(link.ok("kg").data == sk, "Gope: session keys differ")
    if CAPS["rep"]:
        ck.check(link.ok(f"xg 50").f.get("fail") == 0, "Gope: repeat loop")

    # a changed V2 must be rejected and must leave the sensor unchanged
    gw.now += 1
    gw.set_time(link)
    good = gw.make_ma2()
    r = link.cmd("g " + flip(good, 40).hex())
    ck.check(not r.ok and r.f.get("rc") == 2, "Gope: changed V2 accepted")
    r = link.cmd("g " + flip(good, 20).hex())
    ck.check(not r.ok and r.f.get("rc") == 2, "Gope: changed SK' accepted")
    r = link.cmd("g " + good.hex())
    ck.check(r.ok, "Gope: good message after a bad one")
    gw.check_ma3(r.data)
    # the same M_A2 again: the key has been updated, so it must fail
    r = link.cmd("g " + good.hex())
    ck.check(not r.ok and r.f.get("rc") == 2, "Gope: replayed M_A2 accepted")
    # an old timestamp must be rejected
    stale = gw.make_ma2()
    gw.now += 10
    gw.set_time(link)
    r = link.cmd("g " + stale.hex())
    ck.check(not r.ok and r.f.get("rc") == 1, "Gope: old timestamp accepted")
    sk, _ = gw.run(link)
    ck.check(link.ok("kg").data == sk, "Gope: run after the negative tests")
    # a gateway must reject a changed M_A3
    gw.now += 1
    gw.set_time(link)
    r = link.ok("g " + gw.make_ma2().hex())
    ck.expect_reject(lambda: gw.check_ma3(flip(r.data, 30)), "Gope: changed V3")
    print(f" Gope and Hwang: {runs} runs and 6 negative tests")


def test_braeken(link, ck, rnd, runs):
    sv = BraekenServer(rnd)
    sv.provision(link)
    for _ in range(runs):
        sk, _ = sv.run(link)
        ck.check(link.ok("kb").data == sk, "Braeken: session keys differ")
    if CAPS["rep"]:
        ck.check(link.ok("xb 50").f.get("fail") == 0, "Braeken: repeat loop")

    r = link.cmd("b2 " + bytes(32).hex())
    ck.check(not r.ok and r.f.get("rc") == 1, "Braeken: step 2 without step 1")
    # wrong c4: the sensor keeps its old identity and key, the server has moved on.
    # The next run must still work, through the previous record of the server.
    r1 = link.ok("b1 " + sv.hello().hex())
    c4 = sv.on_m1(r1.data)
    r = link.cmd("b2 " + flip(c4).hex())
    ck.check(not r.ok and r.f.get("rc") == 2, "Braeken: changed c4 accepted")
    sk, _ = sv.run(link)
    ck.check(link.ok("kb").data == sk, "Braeken: run after a lost last message")
    sk, _ = sv.run(link)
    ck.check(link.ok("kb").data == sk, "Braeken: second run after recovery")
    # a server must reject a changed c3
    r1 = link.ok("b1 " + sv.hello().hex())
    ck.expect_reject(lambda: sv.on_m1(flip(r1.data, 40)), "Braeken: changed c3")
    c4 = sv.on_m1(r1.data)
    link.ok("b2 " + c4.hex())
    print(f" Braeken: {runs} runs and 4 negative tests")


def test_lihu(link, ck, rnd, runs, curve):
    sv = LiHuServer(rnd, curve)
    sv.provision(link)
    for _ in range(runs):
        ssk, _ = sv.run(link)
        ck.check(link.ok("kl").data == ssk, "Li and Hu: session keys differ")
    if CAPS["rep"]:
        ck.check(link.ok("xl 3").f.get("fail") == 0, "Li and Hu: repeat loop")

    r = link.cmd("l2 " + bytes(2 * sv.cv.nbytes + 32).hex())
    ck.check(not r.ok and r.f.get("rc") == 1, "Li and Hu: step 2 without step 1")
    # a server must reject a changed Vs1 and a changed ETC
    r1 = link.ok("l1")
    ck.expect_reject(lambda: sv.on_m1(flip(r1.data, len(r1.data) - 1)), "Li and Hu: changed Vs1")
    ck.expect_reject(lambda: sv.on_m1(flip(r1.data, 2 * sv.cv.nbytes)), "Li and Hu: changed ETC")
    m2 = sv.on_m1(r1.data)
    # the sensor must reject a changed Vsp
    r = link.cmd("l2 " + flip(m2, len(m2) - 1).hex())
    ck.check(not r.ok and r.f.get("rc") == 2, "Li and Hu: changed Vsp accepted")
    # after that the two sides hold different credentials (the paper's resynchronization
    # phase is not implemented), so a new registration is loaded
    sv = LiHuServer(rnd, curve)
    sv.provision(link)
    ssk, _ = sv.run(link)
    ck.check(link.ok("kl").data == ssk, "Li and Hu: run after a new registration")
    print(f" Li and Hu ({sv.cv.name}): {runs} runs and 4 negative tests")


def cmd_test(link, args):
    rnd = Rnd(args.seed if args.seed is not None else 20261226)
    ident, schemes, curve, _ = identify(link)
    print("device:", ident.raw)
    ec.self_test()
    link.ok("seed " + rnd.bytes(8).hex())
    ck = Checker()
    if ident.f.get("plat") == "pc" and "out" not in ident.f:
        CAPS["out"] = 512               # the PC test program has a longer reply buffer
    if CAPS["st"]:
        test_hashes(link, ck, rnd, ident.f.get("plat") == "pc")
    if "g" in schemes:
        test_gope(link, ck, rnd, args.runs)
    if "b" in schemes:
        test_braeken(link, ck, rnd, args.runs)
    if "l" in schemes:
        test_lihu(link, ck, rnd, min(args.runs, 10), curve)
    print(f"checks passed: {ck.passed}, failed: {ck.failed}")
    return 1 if ck.failed else 0


# ---------------------------------------------------------------- measurements

def stats(values):
    return {
        "n": len(values),
        "mean": statistics.fmean(values),
        "sd": statistics.stdev(values) if len(values) > 1 else 0.0,
        "min": min(values),
        "max": max(values),
    }


def cmd_measure(link, args):
    rnd = Rnd(args.seed)
    ident, schemes, curve, hz = identify(link)
    print("device:", ident.raw)
    link.ok("seed " + os.urandom(8).hex())
    rows = []

    def show(label, cyc, stack):
        if CAPS["ram"] and max(stack) + 16 >= CAPS["ram"]:
            print(f" WARNING: {label}: the stack reached the end of the free RAM "
                  f"({CAPS['ram']} bytes), so it has probably overflowed")
        s = stats(cyc)
        ms = (lambda c: 1000.0 * c / hz) if hz else (lambda c: float("nan"))
        print(f" {label:34s} n={s['n']:5d}  cycles mean={s['mean']:.0f} sd={s['sd']:.1f} "
              f"min={s['min']} max={s['max']}  |  ms mean={ms(s['mean']):.4f} "
              f"max={ms(s['max']):.4f}  |  stack max={max(stack)} B")

    for code in schemes:
        if args.scheme and code not in args.scheme:
            continue
        gw = make_gateway(code, rnd, curve)
        gw.provision(link)
        cyc, stack = [], []
        peak = 0
        for i in range(args.runs):
            _, replies = gw.run(link)
            c = sum(r.f["c"] for r in replies)
            s = max(r.f["s"] - r.f["b"] for r in replies)
            peak = max(peak, max(r.f["s"] for r in replies))
            cyc.append(c)
            stack.append(s)
            rows.append([SCHEMES[code][0], i, c, s] + [r.f["c"] for r in replies])
        show(SCHEMES[code][0], cyc, stack)
        if CAPS["ram"]:
            print(f"   deepest stack from the top of the RAM: {peak} of {CAPS['ram']} free bytes")
            if peak + 16 >= CAPS["ram"]:
                print(" WARNING: the stack reached the end of the free RAM")

    # single operations, for the calculated time (operation count x time of one operation)
    ops = [("SHA-256, 16 bytes", "os 16"), ("SHA-256, 51 bytes", "os 51"),
           ("SHA-256, 64 bytes", "os 64"), ("SHA-256, 128 bytes", "os 128"),
           ("SHAKE128, 64 in, 128 out", "ok 64 128")]
    if "l" in schemes:
        ops.append((f"point multiplication, {curve} bits", "oe"))
    if not CAPS["st"]:
        ops = []
    for label, command in ops:
        cyc, stack = [], []
        for i in range(args.op_runs):
            r = link.ok(command)
            cyc.append(r.f["c"])
            stack.append(r.f["s"] - r.f["b"])
            rows.append([label, i, r.f["c"], r.f["s"] - r.f["b"]])
        show(label, cyc, stack)

    if args.out:
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        with open(args.out, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["# " + ident.raw])
            w.writerow(["item", "run", "cycles", "stack_bytes", "step1_cycles", "step2_cycles"])
            w.writerows(rows)
        print("saved:", args.out)
    return 0


def cmd_loop(link, args):
    """Runs one scheme again and again, so that a meter on the IDD jumper shows its current."""
    rnd = Rnd(args.seed)
    ident, schemes, curve, hz = identify(link)
    print("device:", ident.raw)
    code = args.scheme[0] if args.scheme else "g"
    if code == "n":
        command, label = "xn 0", "empty loop"
    else:
        if code not in schemes:
            print("this build does not contain scheme", code)
            return 1
        gw = make_gateway(code, rnd, curve)
        gw.provision(link)
        gw.run(link)
        command, label = SCHEMES[code][2] + " 0", SCHEMES[code][0]
    link.write_raw(command + "\n")
    input(f"{label} is running. Read the current now, then press Enter to stop... ")
    link.write_raw("\n")
    r = link.read_reply()
    print(r.raw)
    if r.ok and r.f.get("n"):
        mean = r.f["sum"] / r.f["n"]
        line = f"runs={r.f['n']} failed={r.f['fail']} mean cycles={mean:.0f}"
        if hz:
            line += f" mean time={1000.0 * mean / hz:.4f} ms"
        print(line)
    return 0


def cmd_save(link, args):
    """Runs one authentication and saves it in the chip, for the loop without a PC."""
    rnd = Rnd(args.seed)
    ident, schemes, curve, hz = identify(link)
    print("device:", ident.raw)
    if len(schemes) != 1:
        print("this needs a firmware with exactly one scheme")
        return 1
    code = schemes[0]
    link.ok("seed " + os.urandom(8).hex())
    gw = make_gateway(code, rnd, curve)
    gw.provision(link)
    if code == "l":
        link.ok("sv")               # Li and Hu: the next run is saved while it runs
        _, replies = gw.run(link)
    else:
        _, replies = gw.run(link)
        link.ok("sv")
    r = link.ok("sq")
    cyc = sum(x.f["c"] for x in replies)
    print(f"{SCHEMES[code][0]}: one run of {cyc} cycles saved, valid={r.f.get('valid')}")
    return 0 if r.f.get("valid") == 1 else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--exe", help="PC test program")
    ap.add_argument("--port", help="serial port of the board, for example COM5")
    ap.add_argument("--seed", type=int, default=None, help="fixed seed for repeatable runs")
    sub = ap.add_subparsers(dest="action", required=True)
    p = sub.add_parser("test")
    p.add_argument("--runs", type=int, default=20)
    p = sub.add_parser("measure")
    p.add_argument("--runs", type=int, default=1000)
    p.add_argument("--op-runs", type=int, default=100)
    p.add_argument("--scheme", default="", help="letters of the schemes to run: g, b, l")
    p.add_argument("--out", default="")
    p = sub.add_parser("loop")
    p.add_argument("--scheme", default="g", help="g, b, l, or n for the empty loop")
    sub.add_parser("save")
    args = ap.parse_args()

    if bool(args.exe) == bool(args.port):
        ap.error("give exactly one of --exe and --port")
    link = ProcLink(args.exe) if args.exe else SerialLink(args.port)
    try:
        return {"test": cmd_test, "measure": cmd_measure, "loop": cmd_loop,
                "save": cmd_save}[args.action](link, args)
    finally:
        link.close()


if __name__ == "__main__":
    sys.exit(main())
