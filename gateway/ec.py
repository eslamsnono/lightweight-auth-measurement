"""Small elliptic-curve arithmetic for the gateway side of the Li and Hu scheme.

Plain affine arithmetic in Python integers. It is written for clarity and for an
independent check of the sensor code. It is not constant time and must not be used
on a real server.
"""

from dataclasses import dataclass


@dataclass(frozen=True)
class Curve:
    name: str
    p: int
    a: int
    b: int
    gx: int
    gy: int
    n: int
    nbytes: int

    @property
    def G(self):
        return (self.gx, self.gy)


SECP192R1 = Curve(
    name="secp192r1",
    p=0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEFFFFFFFFFFFFFFFF,
    a=0xFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEFFFFFFFFFFFFFFFC,
    b=0x64210519E59C80E70FA7E9AB72243049FEB8DEECC146B9B1,
    gx=0x188DA80EB03090F67CBF20EB43A18800F4FF0AFD82FF1012,
    gy=0x07192B95FFC8DA78631011ED6B24CDD573F977A11E794811,
    n=0xFFFFFFFFFFFFFFFFFFFFFFFF99DEF836146BC9B1B4D22831,
    nbytes=24,
)

SECP256R1 = Curve(
    name="secp256r1",
    p=0xFFFFFFFF00000001000000000000000000000000FFFFFFFFFFFFFFFFFFFFFFFF,
    a=0xFFFFFFFF00000001000000000000000000000000FFFFFFFFFFFFFFFFFFFFFFFC,
    b=0x5AC635D8AA3A93E7B3EBBD55769886BC651D06B0CC53B0F63BCE3C3E27D2604B,
    gx=0x6B17D1F2E12C4247F8BCE6E563A440F277037D812DEB33A0F4A13945D898C296,
    gy=0x4FE342E2FE1A7F9B8EE7EB4A7C0F9E162BCE33576B315ECECBB6406837BF51F5,
    n=0xFFFFFFFF00000000FFFFFFFFFFFFFFFFBCE6FAADA7179E84F3B9CAC2FC632551,
    nbytes=32,
)

CURVES = {192: SECP192R1, 256: SECP256R1}

INF = None  # the point at infinity


def on_curve(cv, pt):
    if pt is INF:
        return False
    x, y = pt
    if not (0 <= x < cv.p and 0 <= y < cv.p):
        return False
    return (y * y - (x * x * x + cv.a * x + cv.b)) % cv.p == 0


def add(cv, p1, p2):
    if p1 is INF:
        return p2
    if p2 is INF:
        return p1
    x1, y1 = p1
    x2, y2 = p2
    if x1 == x2:
        if (y1 + y2) % cv.p == 0:
            return INF
        lam = (3 * x1 * x1 + cv.a) * pow(2 * y1, -1, cv.p) % cv.p
    else:
        lam = (y2 - y1) * pow(x2 - x1, -1, cv.p) % cv.p
    x3 = (lam * lam - x1 - x2) % cv.p
    y3 = (lam * (x1 - x3) - y1) % cv.p
    return (x3, y3)


def mul(cv, k, pt):
    k %= cv.n
    result = INF
    addend = pt
    while k:
        if k & 1:
            result = add(cv, result, addend)
        addend = add(cv, addend, addend)
        k >>= 1
    return result


def to_bytes(cv, pt):
    """X || Y, big-endian, no prefix byte (the format the sensor uses)."""
    if pt is INF:
        raise ValueError("point at infinity")
    return pt[0].to_bytes(cv.nbytes, "big") + pt[1].to_bytes(cv.nbytes, "big")


def from_bytes(cv, data):
    if len(data) != 2 * cv.nbytes:
        raise ValueError("wrong point length")
    pt = (int.from_bytes(data[: cv.nbytes], "big"), int.from_bytes(data[cv.nbytes :], "big"))
    if not on_curve(cv, pt):
        raise ValueError("point is not on the curve")
    return pt


def self_test():
    for cv in CURVES.values():
        assert on_curve(cv, cv.G), cv.name
        assert mul(cv, cv.n, cv.G) is INF, cv.name
        assert mul(cv, cv.n - 1, cv.G) == (cv.gx, cv.p - cv.gy), cv.name
        two = add(cv, cv.G, cv.G)
        assert on_curve(cv, two) and mul(cv, 2, cv.G) == two, cv.name
        assert mul(cv, 5, mul(cv, 7, cv.G)) == mul(cv, 35, cv.G), cv.name


if __name__ == "__main__":
    self_test()
    print("ec.py self-test passed")
