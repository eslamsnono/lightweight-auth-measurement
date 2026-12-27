"""One table from the measurement files in results/.

    py tools/summary.py [results]

Time in ms = cycles / clock frequency. 'max' is the highest observed value.
"""

import csv
import glob
import os
import re
import statistics
import sys

ORDER = ["Gope and Hwang 2016", "Braeken 2020 (with storage)", "Li and Hu 2024"]


def load(path):
    with open(path, newline="") as f:
        rows = list(csv.reader(f))
    hz = int(re.search(r"hz=(\d+)", rows[0][0]).group(1))
    items = {}
    for r in rows[2:]:
        items.setdefault(r[0], []).append((int(r[2]), int(r[3])))
    return hz, items


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "results"
    files = sorted(glob.glob(os.path.join(root, "f446re_c*mhz.csv")))
    files += sorted(glob.glob(os.path.join(root, "tiva_c*mhz.csv")))
    files += sorted(glob.glob(os.path.join(root, "f103_c*mhz.csv")))
    files += sorted(glob.glob(os.path.join(root, "nano_*.csv")))
    out = [["setting", "item", "runs", "mean_cycles", "sd_cycles", "min_cycles", "max_cycles",
            "mean_ms", "max_ms", "stack_bytes"]]
    for path in files:
        name = os.path.basename(path)[:-4]
        hz, items = load(path)
        keys = [k for k in ORDER if k in items] + [k for k in items if k not in ORDER]
        print(f"\n{name}  (clock {hz // 1000000} MHz)")
        print(f"  {'item':32s} {'runs':>5s} {'mean cycles':>12s} {'sd':>7s} {'min':>9s} {'max':>9s} "
              f"{'mean ms':>9s} {'max ms':>9s} {'stack B':>8s}")
        for k in keys:
            cyc = [c for c, _ in items[k]]
            stack = max(s for _, s in items[k])
            mean = statistics.fmean(cyc)
            sd = statistics.stdev(cyc) if len(cyc) > 1 else 0.0
            print(f"  {k:32s} {len(cyc):5d} {mean:12.1f} {sd:7.1f} {min(cyc):9d} {max(cyc):9d} "
                  f"{1000 * mean / hz:9.4f} {1000 * max(cyc) / hz:9.4f} {stack:8d}")
            out.append([name, k, len(cyc), f"{mean:.1f}", f"{sd:.2f}", min(cyc), max(cyc),
                        f"{1000 * mean / hz:.4f}", f"{1000 * max(cyc) / hz:.4f}", stack])
    with open(os.path.join(root, "summary.csv"), "w", newline="") as f:
        csv.writer(f).writerows(out)
    print("\nsaved:", os.path.join(root, "summary.csv"))


if __name__ == "__main__":
    main()
