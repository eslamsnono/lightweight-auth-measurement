"""Make the interrupt-safe copy of the XKCP Keccak-p[1600] code for 8-bit AVR.

    py tools/patch_xkcp_avr8.py

The XKCP file KeccakP-1600-avr8-fast.s reserves 40 bytes on the stack for its five
temporary lanes, but it then uses the 40 bytes that START AT the stack pointer address.
On AVR the stack pointer points to the next FREE byte, so the first of these bytes is
not reserved: an interrupt stores its return address there and one lane is damaged.
(The file says it was tested on a simulator, where no interrupt runs.)

Our firmware has one interrupt (the overflow of the cycle counter), so SHAKE128 gave
wrong results on the board. The copy made here reserves 41 bytes and uses the 40 bytes
above the stack pointer address. Nothing else is changed. Cost: 2 cycles per round.

The downloaded file in third_party/ is not touched. The result is
boards/arduino-nano/KeccakP-1600-avr8-fast-irqsafe.s (same CC0 public-domain terms).
"""

import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, "third_party", "XKCP", "lib", "low", "KeccakP-1600", "AVR8",
                   "KeccakP-1600-avr8-fast.s")
DST = os.path.join(ROOT, "target", "nano", "KeccakP-1600-avr8-fast-irqsafe.s")

CHANGES = [
    # 1. reserve 41 bytes; the lanes start one byte above the stack pointer address
    ("""    sbiw     rZ, 40
    in      r0, 0x3F
    cli
    out     sp+1, rZ+1
    out     sp, rZ          ; Z points to 5 C lanes
    out     0x3F, r0
""",
     """    sbiw     rZ, 41         ; LWAUTH: was 40
    in      r0, 0x3F
    cli
    out     sp+1, rZ+1
    out     sp, rZ
    out     0x3F, r0
    adiw    rZ, 1           ; LWAUTH: Z points to 5 C lanes, above the free stack byte
"""),
    # 2. theta: the two lane pointers
    ("""    adiw    TCminus, 4*8
    adiw    TCplus,  1*8
""",
     """    adiw    TCminus, 4*8+1  ; LWAUTH: +1
    adiw    TCplus,  1*8+1  ; LWAUTH: +1
"""),
    # 3. chi, iota and the next theta: the lane pointer
    ("""    in      rX, sp          ; 5 * C
    in      rX+1, sp+1
""",
     """    in      rX, sp          ; 5 * C
    in      rX+1, sp+1
    adiw    rX, 1           ; LWAUTH: +1
"""),
    # 4. give the 41 bytes back
    ("""    in      rX, sp            ; free 5 C lanes
    in      rX+1, sp+1
    adiw    rX, 40
""",
     """    in      rX, sp            ; free 5 C lanes
    in      rX+1, sp+1
    adiw    rX, 41          ; LWAUTH: was 40
"""),
]

HEADER = """; LWAUTH: this is a changed copy of XKCP lib/low/KeccakP-1600/AVR8/KeccakP-1600-avr8-fast.s,
; made by tools/patch_xkcp_avr8.py. The only change: the five temporary lanes are kept
; one byte higher on the stack, so that an interrupt does not overwrite them.
; Every changed line is marked with LWAUTH.
;
"""


def main():
    with open(SRC, encoding="utf-8", newline="") as f:
        text = f.read()
    eol = "\r\n" if "\r\n" in text else "\n"
    text = text.replace("\r\n", "\n")
    for old, new in CHANGES:
        if text.count(old) != 1:
            raise SystemExit("the XKCP file is not the expected version; nothing written")
        text = text.replace(old, new)
    with open(DST, "w", encoding="utf-8", newline="") as f:
        f.write((HEADER + text).replace("\n", eol))
    print("written:", DST)


if __name__ == "__main__":
    main()
