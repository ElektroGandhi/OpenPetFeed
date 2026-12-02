#!/bin/sh
# Tagebuch auf der SD-Karte (main/diary.c) am PC testen: die "Karte" ist ein Ordner.
# Zweimal: normal und mit einem Merkzettel fuer nur 2 Vermerke (laeuft dauernd ueber, Nachpruefung muss stimmen).
# Braucht ESP-IDF (für cJSON) unter $IDF_PATH oder ~/esp/esp-idf.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
J=${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON
for P in 32 2; do
    gcc -std=gnu11 -O1 -Wall -Wextra -DDIARY_PENDING=$P -Itools/host_stubs/diary -Imain -I"$J" \
        tools/test_diary.c "$J/cJSON.c" -lm -o "$T/t$P"
    mkdir "$T/k$P"
    "$T/t$P" "$T/k$P" 2> "$T/log$P.txt"
done
