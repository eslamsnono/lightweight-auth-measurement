"""Load each Nano firmware, test it, check its clock, and measure it.

    py tools/run_matrix_nano.py COM14 [runs for the hash schemes] [runs for Li and Hu] [plain|uecc]

The last argument selects the SHA-256 code: our own plain C (default) or the one of micro-ecc.
With 'uecc' the Braeken build is left out, because it does not use SHA-256, and the result
files get the ending _shauecc.

The Nano holds one scheme per firmware, so there are four firmware builds
(Gope and Hwang, Braeken, Li and Hu with the 192-bit and with the 256-bit curve)
for each compiler option (-Os, -O2). One CSV file per build goes to results/.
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
    runs_hash = sys.argv[2] if len(sys.argv) > 2 else "1000"
    runs_ecc = sys.argv[3] if len(sys.argv) > 3 else "100"
    sha = sys.argv[4] if len(sys.argv) > 4 else "plain"
    tag = "" if sha == "plain" else "_sha" + sha
    py = sys.executable
    failed = []
    builds = [("gope", "256", runs_hash, "100"), ("braeken", "256", runs_hash, "100"),
              ("lihu", "192", runs_ecc, "20"), ("lihu", "256", runs_ecc, "20")]
    if sha != "plain":
        builds = [b for b in builds if b[0] != "braeken"]
    for opt in ("-Os", "-O2"):
        for variant, curve, runs, op_runs in builds:
            name = f"nano_{variant}{'_c' + curve if variant == 'lihu' else ''}{opt}{tag}"
            print(f"\n===== {name} =====", flush=True)
            rc, out = run(["make", "nano-flash", f"VARIANT={variant}", f"CURVE={curve}",
                           f"OPT={opt}", "MEAS=1", f"SHA={sha}", f"NANO_PORT={port}"])
            if rc or "bytes of flash verified" not in out:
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
                           "--op-runs", op_runs, "--out", f"results/{name}.csv"])
            print(out.strip(), flush=True)
            if rc or "WARNING" in out:
                failed.append(name + " (measure)")
    print("\nfailed:", failed if failed else "none", flush=True)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
