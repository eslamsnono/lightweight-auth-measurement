"""Load each firmware setting on the TI EK-TM4C123GXL, test it, check its clock, and measure it.

    py tools/run_matrix_tiva.py COM15 [runs]

Settings: curve 192 or 256, compiler option -Os or -O2, clock 16 or 80 MHz (eight in all).
One CSV file per setting goes to results/.
"""

import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "gateway"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from clockcheck import clock_check  # noqa: E402


def run(cmd):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace")
    return p.returncode, p.stdout + p.stderr


def main():
    port = sys.argv[1]
    runs = sys.argv[2] if len(sys.argv) > 2 else "1000"
    py = sys.executable
    failed = []
    for clock in ("16", "80"):
        for opt in ("-Os", "-O2"):
            for curve in ("192", "256"):
                name = f"tiva_c{curve}{opt}_{clock}mhz"
                print(f"\n===== {name} =====", flush=True)
                rc, out = run(["make", "tiva-flash", f"CURVE={curve}", f"OPT={opt}", f"CLOCK={clock}"])
                if rc or "** Verified OK **" not in out:
                    print(out[-1500:])
                    failed.append(name + " (load)")
                    continue
                print("loaded and verified", flush=True)
                time.sleep(1.0)
                rc, out = run([py, "gateway/lwgw.py", "--port", port, "test", "--runs", "5"])
                print(out.strip().splitlines()[-1], flush=True)
                if rc:
                    print(out[-1500:])
                    failed.append(name + " (test)")
                    continue
                osc, hz, real = clock_check(port)
                print(f"clock check: source {osc}, nominal {hz / 1e6:.3f} MHz, measured "
                      f"{real / 1e6:.4f} MHz, difference {100.0 * (real - hz) / hz:+.3f} %",
                      flush=True)
                rc, out = run([py, "gateway/lwgw.py", "--port", port, "measure", "--runs", runs,
                               "--op-runs", "100", "--out", f"results/{name}.csv"])
                print(out.strip(), flush=True)
                if rc:
                    failed.append(name + " (measure)")
    print("\nfailed:", failed if failed else "none", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
