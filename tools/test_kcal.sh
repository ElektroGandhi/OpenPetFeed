#!/bin/sh
# Kalorien: Board (main/kcal.c) und Web-App (web/index.html) rechnen gleich (Mahlzeit, Tagesziel, Energieformel).
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Imain tools/test_kcal.c main/kcal.c -lm -o "$T/t"
"$T/t" > "$T/c.json"
node tools/test_kcal.mjs "$T/c.json"
