"""Print the flash and static RAM use of every firmware variant.

    py tools/sizes.py <path to arm-none-eabi-size> build/f446 -Os 16
    py tools/sizes.py <path to avr-size> build/nano -Os nano

flash       = text + data   (code, constants, and the start values of initialized variables)
static RAM  = data + bss    (all variables that exist for the whole run; the stack is extra)
The cost of one scheme is its variant minus the 'base' variant, which has the same
start-up code, serial port and command handler but no scheme.
"""

import os
import subprocess
import sys


def read_size(size_tool, elf):
    out = subprocess.run([size_tool, elf], capture_output=True, text=True, check=True).stdout
    text, data, bss = (int(x) for x in out.splitlines()[1].split()[:3])
    return text + data, data + bss


def main():
    size_tool, root, opt, clock = sys.argv[1:5]
    tag = sys.argv[5] if len(sys.argv) > 5 else ""
    variants = [
        ("base (no scheme)", "base", "256"),
        ("Gope and Hwang", "gope", "256"),
        ("Braeken, with storage", "braeken", "256"),
        ("Li and Hu, secp192r1", "lihu", "192"),
        ("Li and Hu, secp256r1", "lihu", "256"),
        ("all schemes + self-test, secp192r1", "all", "192"),
        ("all schemes + self-test, secp256r1", "all", "256"),
    ]
    rows = []
    for label, variant, curve in variants:
        folder = f"{variant}-c{curve}{opt}{tag}" if clock == "nano" else f"{variant}-c{curve}{opt}-{clock}mhz{tag}"
        elf = os.path.join(root, folder, "lwauth.elf")
        if os.path.exists(elf):
            rows.append((label, *read_size(size_tool, elf)))
    if not rows:
        print("no firmware found in", root)
        return 1
    base_flash, base_ram = rows[0][1], rows[0][2]
    keccak = "own plain C SHAKE128" if tag else "XKCP assembly SHAKE128"
    if clock == "nano":
        keccak = "XKCP assembly SHAKE128, " + ("micro-ecc SHA-256" if tag else "own plain C SHA-256")
    if clock == "nano":
        print(f"\nArduino Nano (ATmega328P), compiler option {opt}, clock 16 MHz, {keccak} (bytes)")
    else:
        kind = sys.argv[6] if len(sys.argv) > 6 else ""
        board = {"tiva": "TI EK-TM4C123GXL", "f103": "STM32F103 Maple"}.get(kind, "NUCLEO-F446RE")
        print(f"\n{board}, compiler option {opt}, clock {clock} MHz, {keccak} (bytes)")
    print(f"{'firmware':38s} {'flash':>8s} {'static RAM':>11s} {'flash - base':>13s} {'RAM - base':>11s}")
    for label, flash, ram in rows:
        print(f"{label:38s} {flash:8d} {ram:11d} {flash - base_flash:13d} {ram - base_ram:11d}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
