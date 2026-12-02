#!/bin/sh
# Speicherwächter (main/memwatch.c) am PC testen: wann war der Arbeitsspeicher am knappsten, und was lief da.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
gcc -std=gnu11 -O1 -Wall -Wextra -Itools/host_stubs/memwatch -Imain tools/test_memwatch.c -o "$T/t"
"$T/t"
