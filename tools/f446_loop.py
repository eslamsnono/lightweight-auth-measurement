"""Start one scheme in an endless loop on the Nucleo-F446RE, for a current reading on JP6.

    py tools/f446_loop.py COM13 n|g|b|l|stop

The loop keeps running after this script ends. The next call first stops the running loop
and prints its counters (runs, failed runs, mean cycles), then starts the new one.
"""

import os
import sys
import time

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "gateway"))
import lwgw  # noqa: E402


STATE = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".f446_loop_state")


def stop_running(port):
    """Stops a running loop. Prints its counters and compares the time the board spent in
    the loop with the time since the loop was started, to show that it ran all the time."""
    import serial
    started = None
    if os.path.exists(STATE):
        label, t0, hz = open(STATE).read().split("|")
        started = (label, float(t0), float(hz))
    s = serial.Serial(port, 115200, timeout=1.0)
    found = False
    try:
        time.sleep(0.2)
        s.reset_input_buffer()
        t_stop = time.time()
        s.write(b"\n")
        end = time.time() + 8.0
        sent, next_send = 1, time.time() + 2.0
        while time.time() < end and not found:
            # After a long pause the first character does not always reach the board,
            # so the stop character is sent again when no reply has come.
            if time.time() >= next_send and sent < 3:
                s.write(b"\n")
                sent += 1
                next_send = time.time() + 2.0
            line = s.readline().decode("ascii", "replace").strip()
            if line.startswith("OK") and " n=" in line:
                f = dict(x.split("=", 1) for x in line.split()[1:] if "=" in x)
                n, fail, total = int(f["n"]), int(f.get("fail", 0)), int(f["sum"])
                text = f"previous loop: runs={n} failed={fail} mean cycles={total / max(n, 1):.0f}"
                if started:
                    in_loop = total / started[2]
                    text = (f"previous loop ({started[0]}): runs={n} failed={fail} "
                            f"mean cycles={total / max(n, 1):.0f}; in the runs {in_loop:.1f} s "
                            f"of {t_stop - started[1]:.1f} s since the start")
                print(text + (f" (stop character sent {sent} times)" if sent > 1 else ""))
                found = True
            elif line:
                print("board:", line)
    finally:
        s.close()
    if not found:
        print("previous loop: NO loop was running (no counters came back)")
    if os.path.exists(STATE):
        os.remove(STATE)


def main():
    port, code = sys.argv[1], sys.argv[2]
    stop_running(port)
    if code == "stop":
        return 0
    link = lwgw.SerialLink(port)
    try:
        ident, schemes, curve, hz = lwgw.identify(link)
        print("device:", ident.raw)
        if code == "n":
            command, label = "xn 0", "empty loop"
        else:
            if code not in schemes:
                print("this build does not contain scheme", code)
                return 1
            gw = lwgw.make_gateway(code, lwgw.Rnd(None), curve)
            gw.provision(link)
            gw.run(link)
            command, label = lwgw.SCHEMES[code][2] + " 0", lwgw.SCHEMES[code][0]
        link.write_raw(command + "\n")
        stamp = time.time()
        link.s.timeout = 1.5
        early = link.s.readline()
        if early:
            print("the loop ended at once:", early.decode("ascii", "replace").strip())
            return 1
        open(STATE, "w").write(f"{label}|{stamp}|{hz}")
        print(f"RUNNING: {label}, clock {hz / 1e6:.0f} MHz, curve {curve}")
    finally:
        link.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
