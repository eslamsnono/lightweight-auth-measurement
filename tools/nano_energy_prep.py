"""Prepare the Nano for one current reading: load a firmware, save one run, check the loop.

    py tools/nano_energy_prep.py COM14 gope|braeken|lihu [192|256] [-Os|-O2] [plain|uecc]

After this the Nano holds the firmware and one saved run. With a wire from D2 to GND it
repeats that run for ever after power-up; with a wire from D3 to GND it sleeps.
"""

import os
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def run(cmd):
    p = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True, errors="replace")
    return p.returncode, p.stdout + p.stderr


def main():
    port, variant = sys.argv[1], sys.argv[2]
    curve = sys.argv[3] if len(sys.argv) > 3 else "256"
    opt = sys.argv[4] if len(sys.argv) > 4 else "-Os"
    sha = sys.argv[5] if len(sys.argv) > 5 else "plain"
    rc, out = run(["make", "nano-flash", f"VARIANT={variant}", f"CURVE={curve}", f"OPT={opt}",
                   "MEAS=1", f"SHA={sha}", f"NANO_PORT={port}"])
    if rc or "bytes of flash verified" not in out:
        print(out[-1500:])
        return 1
    print("firmware loaded and verified")
    time.sleep(1.0)
    rc, out = run([sys.executable, "gateway/lwgw.py", "--port", port, "save"])
    print(out.strip().splitlines()[-1])
    if rc:
        print(out[-1500:])
        return 1

    import serial
    s = serial.Serial(port, 115200, timeout=30)
    try:
        s.readline()                        # start-up line after the reset
        s.write(b"sa\n")
        line = s.readline().decode("ascii", "replace").strip()
        print("loop check:", line)
        ok = line.startswith("# standalone") and " rc=0 " in line + " "
        time.sleep(1.0)
    finally:
        s.close()
    print("READY" if ok else "FAILED")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
