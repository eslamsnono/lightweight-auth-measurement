"""Draw the charts of the paper from the result files. No value is typed here by hand.

    py tools/charts.py results ../journal_sn/figures

Reads   results/summary.csv         run time and stack (tools/summary.py)
        results/sizes.csv           flash and static RAM (tools/sizes_csv.py)
        results/energy_*.csv        current readings and energy per run
Writes  fig_runtime.svg, fig_memory.svg, fig_energy.svg and preview.html

The charts are plain SVG text, so the script needs only the Python standard library.
All charts use the compiler option -Os and the 16 MHz clock, which every board has.
"""

import csv
import math
import os
import sys

# ---- what is drawn -----------------------------------------------------------------------

SCHEMES = [                     # key, name in the legend, colour (fixed per scheme)
    ("gope", "Gope and Hwang (2016)", "#257de0"),
    ("braeken", "Braeken (2020)", "#f47230"),
    ("lihu192", "Li and Hu (2024), 192-bit curve", "#00b894"),
    ("lihu256", "Li and Hu (2024), 256-bit curve", "#f2a600"),
]

BOARDS = [                      # key, name, second line, RAM bytes, flash bytes
    ("nano", "Arduino Nano", "Class 0 · ATmega328P, 8 bit", 2048, 32768),
    ("f103", "STM32F103 Maple", "Class 1 · Cortex-M3", 20480, 131072),
    ("tiva", "EK-TM4C123GXL", "Class 2 · Cortex-M4F", 32768, 262144),
    ("f446re", "Nucleo-F446RE", "Class 3 · Cortex-M4F", 131072, 524288),
]

INK, INK2, GRID, AXIS = "#191919", "#666666", "#e7e7e7", "#c2c2c2"
FONT = "font-family=\"'Segoe UI', Arial, Helvetica, sans-serif\""

# ---- reading the result files --------------------------------------------------------------


def rows_of(path):
    with open(path, newline="") as f:
        return list(csv.DictReader(line for line in f if not line.startswith("#")))


def load(results):
    time_ms, stack, flash, ram, energy_uj, current = {}, {}, {}, {}, {}, {}

    item = {"Gope and Hwang 2016": "gope", "Braeken 2020 (with storage)": "braeken"}
    for r in rows_of(os.path.join(results, "summary.csv")):
        s = r["setting"]
        if "-Os" not in s or "shauecc" in s:
            continue
        if s.startswith("nano_"):
            board, curve = "nano", ("192" if "c192" in s else "256")
        elif s.endswith("_16mhz"):
            board, curve = s.split("_")[0], ("192" if "c192" in s else "256")
        else:
            continue
        key = item.get(r["item"]) or ("lihu" + curve if r["item"] == "Li and Hu 2024" else None)
        if key:
            time_ms[board, key] = float(r["mean_ms"])
            stack[board, key] = int(r["stack_bytes"])

    name = {"NUCLEO-F446RE": "f446re", "Arduino Nano (ATmega328P)": "nano",
            "TI EK-TM4C123GXL": "tiva", "STM32F103 Maple": "f103"}
    firmware = {"Gope and Hwang": "gope", "Braeken, with storage": "braeken",
                "Li and Hu, secp192r1": "lihu192", "Li and Hu, secp256r1": "lihu256"}
    for r in rows_of(os.path.join(results, "sizes.csv")):
        if r["opt"] == "-Os" and r["firmware"] in firmware:
            k = name[r["board"]], firmware[r["firmware"]]
            flash[k], ram[k] = int(r["flash"]), int(r["static_ram"])

    def scheme_key(text):
        if text.startswith("Gope"):
            return "gope"
        if text.startswith("Braeken"):
            return "braeken"
        if text.startswith("Li and Hu"):
            return "lihu192" if "192" in text else "lihu256"
        return None

    for r in rows_of(os.path.join(results, "energy_nano.csv")):
        k = scheme_key(r["scheme"])
        energy_uj["nano", k] = float(r["energy_mJ"]) * 1000.0
        current["nano", k] = float(r["processor_mA"])
    for board in ("f103", "tiva", "f446re"):
        for r in rows_of(os.path.join(results, "energy_%s.csv" % board)):
            k = scheme_key(r["loop"])
            if k and r["clock_MHz"] == "16":
                energy_uj[board, k] = float(r["energy_uJ"])
                current[board, k] = float(r["processor_mA"])
    return time_ms, stack, flash, ram, energy_uj, current

# ---- small drawing helpers -----------------------------------------------------------------


def text(x, y, s, size=11, fill=INK, anchor="start", weight="normal"):
    return ('<text x="%.1f" y="%.1f" font-size="%g" fill="%s" text-anchor="%s" font-weight="%s" %s>%s</text>'
            % (x, y, size, fill, anchor, weight, FONT, s))


def bar(x0, y, w, h, fill, opacity=1.0, round_end=True):
    """Horizontal bar from the baseline x0: square at the baseline, rounded at the data end."""
    w = max(w, 1.0)
    r = min(4.0, h / 2.0, w) if round_end else 0.0
    d = ("M%.1f %.1f H%.1f Q%.1f %.1f %.1f %.1f V%.1f Q%.1f %.1f %.1f %.1f H%.1f Z"
         % (x0, y, x0 + w - r, x0 + w, y, x0 + w, y + r, y + h - r, x0 + w, y + h, x0 + w - r, y + h, x0))
    return '<path d="%s" fill="%s" fill-opacity="%g"/>' % (d, fill, opacity)


def legend(x, y, extra=None):
    out, cx = [], x
    for _, label, colour in SCHEMES:
        out.append('<rect x="%.1f" y="%.1f" width="11" height="11" rx="2" fill="%s"/>' % (cx, y - 9.5, colour))
        out.append(text(cx + 16, y, label, 11, INK2))
        cx += 16 + 6.1 * len(label) + 18
    if extra:
        out.append(text(x, y + 18, extra, 11, INK2))
    return out


def fmt_num(v):
    if v >= 1000:
        return "{:,.0f}".format(v)
    if v >= 100:
        return "%.1f" % v
    if v >= 10:
        return "%.2f" % v
    return "%.3f" % v


def fmt_energy(uj):
    """Three significant digits, because the current reading has 1 mA steps."""
    v, unit = (uj / 1000.0, "mJ") if uj >= 1000 else (uj, "µJ")
    return ("%.0f" if v >= 100 else "%.1f" if v >= 10 else "%.2f") % v + " " + unit


BAR_H, BAR_GAP, GROUP_GAP = 14, 2, 20
GROUP_H = len(SCHEMES) * (BAR_H + BAR_GAP) - BAR_GAP


def frame(width, height, title):
    return ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%d" height="%d">' % (width, height, width, height),
            '<rect width="%d" height="%d" fill="#ffffff"/>' % (width, height),
            text(16, 24, title, 13, INK, weight="600")]


def group_labels(x, y0):
    out = []
    for i, (_, name, sub, _, _) in enumerate(BOARDS):
        y = y0 + i * (GROUP_H + GROUP_GAP)
        out.append(text(x, y + GROUP_H / 2 - 3, name, 12, INK, "end", "600"))
        out.append(text(x, y + GROUP_H / 2 + 12, sub, 10.5, INK2, "end"))
    return out

# ---- chart on a logarithmic axis (run time, energy) ---------------------------------------


def log_chart(title, axis_title, values, lo, hi, tick_label, value_label, spread=None, note=None):
    left, plot_w, right, top = 190, 420, 130, 74
    plot_h = len(BOARDS) * (GROUP_H + GROUP_GAP) - GROUP_GAP
    width, height = left + plot_w + right, top + plot_h + (74 if note else 56)
    decades = int(round(math.log10(hi / lo)))

    def xpos(v):
        return left + plot_w * math.log10(v / lo) / decades

    out = frame(width, height, title) + legend(16, 48)
    for d in range(decades + 1):
        x = left + plot_w * d / decades
        out.append('<line x1="%.1f" y1="%d" x2="%.1f" y2="%d" stroke="%s" stroke-width="1"/>'
                   % (x, top - 6, x, top + plot_h + 6, AXIS if d == 0 else GRID))
        out.append(text(x, top + plot_h + 21, tick_label(lo * 10 ** d), 10.5, INK2, "middle"))
    out.append(text(left + plot_w / 2, top + plot_h + 40, axis_title, 11, INK2, "middle"))
    out += group_labels(left - 12, top)

    for i, (board, *_r) in enumerate(BOARDS):
        for j, (key, _, colour) in enumerate(SCHEMES):
            v = values[board, key]
            y = top + i * (GROUP_H + GROUP_GAP) + j * (BAR_H + BAR_GAP)
            out.append(bar(left, y, xpos(v) - left, BAR_H, colour))
            end = xpos(v)
            if spread:                                      # uncertainty of the reading
                rel = spread[board, key]
                x1, x2, ym = xpos(v * (1 - rel)), xpos(v * (1 + rel)), y + BAR_H / 2
                out.append('<path d="M%.1f %.1f H%.1f M%.1f %.1f V%.1f M%.1f %.1f V%.1f" stroke="%s" '
                           'stroke-width="1.2" fill="none"/>' % (x1, ym, x2, x1, ym - 3.5, ym + 3.5, x2, ym - 3.5, ym + 3.5, INK))
                end = x2
            out.append(text(end + 6, y + BAR_H - 3.5, value_label(v), 10.5, INK))
    if note:
        out.append(text(16, height - 12, note, 10.5, INK2))
    return "\n".join(out + ["</svg>"])

# ---- memory chart (share of the device memory, linear axis) -------------------------------


def memory_chart(stack, flash, ram):
    left, plot_w, right = 190, 420, 130
    plot_h = len(BOARDS) * (GROUP_H + GROUP_GAP) - GROUP_GAP
    panel_h = plot_h + 78
    width, height = left + plot_w + right, 92 + 2 * panel_h + 14
    out = frame(width, height, "Memory use of each scheme as a share of the device memory (-Os)")
    out += legend(16, 48, "RAM bars: the solid part is the static RAM, the light part is the largest stack use.")

    def panel(top, heading, used, limit_of, split=None):
        p = [text(16, top - 10, heading, 12, INK, weight="600")]
        for t in range(0, 101, 20):
            x = left + plot_w * t / 100.0
            dashed = ' stroke-dasharray="6 4" stroke-width="1.5"' if t == 100 else ' stroke-width="1"'
            p.append('<line x1="%.1f" y1="%d" x2="%.1f" y2="%d" stroke="%s"%s/>'
                     % (x, top - 6, x, top + plot_h + 6, INK2 if t == 100 else (AXIS if t == 0 else GRID), dashed))
            p.append(text(x, top + plot_h + 21, "%d%%" % t, 10.5, INK2, "middle"))
        p.append(text(left + plot_w, top - 10, "device limit", 10.5, INK2, "middle"))
        p.append(text(left + plot_w / 2, top + plot_h + 40, "share of the device memory", 11, INK2, "middle"))
        p += group_labels(left - 12, top)
        for i, b in enumerate(BOARDS):
            board, limit = b[0], limit_of(b)
            for j, (key, _, colour) in enumerate(SCHEMES):
                y = top + i * (GROUP_H + GROUP_GAP) + j * (BAR_H + BAR_GAP)
                total = used(board, key)
                w = plot_w * total / limit
                if split:                                   # static part solid, stack part light
                    w1 = plot_w * split(board, key) / limit
                    p.append(bar(left, y, w1, BAR_H, colour, round_end=False))
                    if w - w1 > 3:
                        p.append(bar(left + w1 + 2, y, w - w1 - 2, BAR_H, colour, 0.45))
                else:
                    p.append(bar(left, y, w, BAR_H, colour))
                label = "{:,} B ({:.0f}%)".format(total, 100.0 * total / limit)
                if 100.0 * total / limit < 1:
                    label = "{:,} B ({:.1f}%)".format(total, 100.0 * total / limit)
                p.append(text(left + max(w, 1) + 6, y + BAR_H - 3.5, label, 10.5, INK))
        return p

    top1 = 104
    out += panel(top1, "RAM: static RAM plus largest stack use",
                 lambda b, k: ram[b, k] + stack[b, k], lambda b: b[3], split=lambda b, k: ram[b, k])
    out += panel(top1 + panel_h, "Flash: complete firmware with one scheme",
                 lambda b, k: flash[b, k], lambda b: b[4])
    return "\n".join(out + ["</svg>"])

# ---- main -----------------------------------------------------------------------------------


def main():
    results, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    time_ms, stack, flash, ram, energy_uj, current = load(results)
    for b in BOARDS:                                        # stop if a value is missing
        for s in SCHEMES:
            for name, d in (("time", time_ms), ("stack", stack), ("flash", flash), ("ram", ram), ("energy", energy_uj)):
                if (b[0], s[0]) not in d:
                    raise SystemExit("missing %s for %s on %s" % (name, s[0], b[0]))

    def time_tick(v):
        return ("%g ms" % v) if v < 1000 else ("%g s" % (v / 1000.0))

    def energy_tick(v):
        return ("%g µJ" % v) if v < 1000 else (("%g mJ" % (v / 1e3)) if v < 1e6 else ("%g J" % (v / 1e6)))

    charts = {
        "fig_runtime.svg": log_chart(
            "Run time of one authentication on the device side (16 MHz, -Os, mean of the runs)",
            "run time, logarithmic scale", time_ms, 0.1, 10000.0, time_tick, lambda v: fmt_num(v) + " ms"),
        "fig_memory.svg": memory_chart(stack, flash, ram),
        "fig_energy.svg": log_chart(
            "Energy of one authentication on the device side (16 MHz, -Os)",
            "energy per run, logarithmic scale", energy_uj, 10.0, 1e6, energy_tick, fmt_energy),
        # The uncertainty from the 1 mA step of the supply display (1 mA / processor current) is
        # stated in the text of the paper, not drawn (user, 27 Dec 2026). To draw it again, pass
        # spread={k: 1.0 / current[k] for k in energy_uj} to log_chart.
    }
    for name, svg in charts.items():
        with open(os.path.join(outdir, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(svg + "\n")
        print("saved:", os.path.join(outdir, name))
    with open(os.path.join(outdir, "preview.html"), "w", encoding="utf-8", newline="\n") as f:
        f.write("<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\"><title>Draft charts</title></head>\n"
                "<body style=\"margin:24px;background:#f9f9f9\">\n"
                + "\n".join('<p><img src="%s" style="max-width:100%%;border:1px solid #ddd"></p>' % n for n in charts)
                + "\n</body></html>\n")
    print("saved:", os.path.join(outdir, "preview.html"))

    print("\nvalues drawn (board, scheme: time ms | RAM static+stack | flash | energy uJ | processor mA)")
    for b in BOARDS:
        for s in SCHEMES:
            k = b[0], s[0]
            print("  %-7s %-8s %10.4f | %4d+%4d | %6d | %10.1f | %g"
                  % (k[0], k[1], time_ms[k], ram[k], stack[k], flash[k], energy_uj[k], current[k]))
    return 0


if __name__ == "__main__":
    sys.exit(main())
