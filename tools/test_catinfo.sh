#!/bin/sh
# Foto-/Namensspeicher (main/catinfo.c) am PC testen: A/B-Plätze, Abbruch, Stromausfall beim Umschalten.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-misleading-indentation -Itools/host_stubs/catinfo -Imain -include stdio.h tools/test_catinfo.c -o "$T/t"
"$T/t" 2> "$T/log.txt"
