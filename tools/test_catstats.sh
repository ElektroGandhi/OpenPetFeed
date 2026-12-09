#!/bin/sh
# Statistik am Display (main/catstats.c) gegen die Formeln der Web-App (web/index.html) prüfen,
# inklusive Lieblingsnapf (wie schnell nach dem Befüllen leer), Modus „eine große Schale“ und Chips
# (ist der Chip der eigenen Katze benannt, zählen fremde Katzen nicht mit).
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -O2 -Wall -Wextra -Imain tools/test_catstats.c main/catstats.c -o "$T/test_catstats"
for seed in 7 11 23 42; do
    python3 tools/gen_catstats_events.py "$seed" > "$T/events.txt"
    for named in "" named; do
        echo "--- Testlauf $seed ${named:-ohne Chipnamen}"
        "$T/test_catstats" $named < "$T/events.txt" > "$T/c.json"
        node tools/test_catstats.mjs "$T/events.txt" "$T/c.json" $named
    done
done
# since 1.10.4: a visit starts with at most what was left (Milow's real events of 09.12.2026)
gcc -O2 -Wall -Wextra -Imain tools/test_continuity.c main/catstats.c -lm -o "$T/test_continuity"
"$T/test_continuity"
