"""Compare the board's cycle counter with the PC clock.

    py tools/clockcheck.py COM13

The board runs the empty loop for two different lengths and reports the cycles of the whole
loop ('tot'). The difference of the two runs removes the fixed delay of the serial link:

    real clock = (tot2 - tot1) / (PC time 2 - PC time 1)
"""

import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
                                "gateway"))
import lwgw  # noqa: E402


def measure(link, n):
    best = None
    for _ in range(3):                      # the shortest PC time has the least link delay
        t0 = time.perf_counter()
        r = link.ok(f"xn {n}")
        wall = time.perf_counter() - t0
        if best is None or wall < best[1]:
            best = (r.f["tot"], wall)
    return best


def clock_check(port):
    link = lwgw.SerialLink(port)
    try:
        ident = link.ok("?")
        hz = int(ident.f["hz"])
        one = link.ok("xn 1").f["sum"]
        n_short = max(1, int(1.0 * hz / one))
        n_long = int(9.0 * hz / one)        # below 2^32 cycles at 180 MHz
        tot1, wall1 = measure(link, n_short)
        tot2, wall2 = measure(link, n_long)
    finally:
        link.close()
    real = (tot2 - tot1) / (wall2 - wall1)
    return ident.f.get("osc", "?"), hz, real


def main():
    osc, hz, real = clock_check(sys.argv[1])
    print(f"clock check: source {osc}, nominal {hz / 1e6:.3f} MHz, measured {real / 1e6:.4f} MHz, "
          f"difference {100.0 * (real - hz) / hz:+.3f} %")


if __name__ == "__main__":
    main()
