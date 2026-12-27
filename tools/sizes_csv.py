"""Turn the printed size tables of 'make sizes', 'make nano-sizes', 'make tiva-sizes' and
'make f103-sizes' into one file, results/sizes.csv, for the charts.

    (make sizes; make nano-sizes; make tiva-sizes; make f103-sizes) | py tools/sizes_csv.py results/sizes.csv
"""

import re
import sys


def main():
    out = sys.argv[1]
    board, opt, rows = None, None, []
    for line in sys.stdin:
        line = line.rstrip()
        m = re.match(r"^(.*?), compiler option (-O\w+), clock", line)
        if m:
            board, opt = m.group(1), m.group(2)
            continue
        m = re.match(r"^(\S.*?)\s{2,}(\d+)\s+(\d+)\s+(-?\d+)\s+(-?\d+)$", line)
        if m and board:
            rows.append((board, opt, m.group(1).strip(), m.group(2), m.group(3)))
    with open(out, "w", newline="\n") as f:
        f.write("# flash = text + data, static RAM = data + bss, from the size tool on each firmware file (bytes)\n")
        f.write("board,opt,firmware,flash,static_ram\n")
        for r in rows:
            f.write(",".join('"%s"' % x if "," in x else x for x in r) + "\n")
    print("saved:", out, "-", len(rows), "rows")
    return 0


if __name__ == "__main__":
    sys.exit(main())
