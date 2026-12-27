"""Put the STM32F103 into Stop mode for the base current reading, or wake it again.

    py tools/f103_sleep.py COM13 sleep      the processor stops; read the base current now
    py tools/f103_sleep.py COM13 wake       wakes it and checks that it answers

Works only with the energy build (make f103 ENERGY=1).
"""

import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "gateway"))
import lwgw  # noqa: E402


def main():
    port, what = sys.argv[1], sys.argv[2]
    import serial
    if what == "sleep":
        link = lwgw.SerialLink(port)
        print("device:", link.ok("?").raw if hasattr(link.ok("?"), "raw") else "answers")
        link.close()
        s = serial.Serial(port, 115200, timeout=0.5)
        s.reset_input_buffer()
        s.write(b"\x1a"); s.flush()
        time.sleep(0.3)
        s.write(b"")                        # nothing more is sent, so the chip stays asleep
        s.close()
        print("SLEEPING: the processor is in Stop mode")
    else:
        s = serial.Serial(port, 115200, timeout=0.5)
        s.write(b"\n"); s.flush()           # this byte wakes the chip and is dropped
        time.sleep(0.3)
        s.reset_input_buffer()
        s.close()
        link = lwgw.SerialLink(port)
        r = link.ok("?")
        link.close()
        print("AWAKE:", r.f)
    return 0


if __name__ == "__main__":
    sys.exit(main())
