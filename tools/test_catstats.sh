#!/bin/sh
# Statistik am Display (main/catstats.c) gegen die Formeln der Web-App (web/index.html) prüfen.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -O2 -Wall -Wextra -Imain tools/test_catstats.c main/catstats.c -o "$T/test_catstats"
python3 - "$T/events.txt" <<'PY'
import random, sys
random.seed(7)
with open(sys.argv[1], 'w') as f:
    for i in range(3000):
        a = random.choice([1, 1, 1, 1, 2, 5, 5, 6])
        lf = random.randint(-20, 800); rf = random.randint(-20, 800)
        lt = lf - random.choice([0, 0, 3, 8, 15, 60, 250, -5]); rt = rf - random.choice([0, 0, 2, 9, 40, 120, -7])
        f.write(f"{a} {random.randint(0, 900)} {lf} {lt} {rf} {rt}\n")
PY
"$T/test_catstats" < "$T/events.txt" > "$T/c.json"
node tools/test_catstats.mjs "$T/events.txt" "$T/c.json"
