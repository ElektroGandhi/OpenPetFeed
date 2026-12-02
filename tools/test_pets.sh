#!/bin/sh
# Tiere, Futterverlauf je Napf und Kalorien je Tier nach Chip (main/pets.c) am PC testen.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-misleading-indentation -Itools/host_stubs/pets -Imain tools/test_pets.c main/catstats.c main/kcal.c -lm -o "$T/t"
"$T/t"
