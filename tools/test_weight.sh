#!/bin/sh
# Welche Gewichte zählen (seit 1.14.0, main/health_weight.c, main/web_weight.c) am PC testen: automatische Prüfung
# gegen den Median der Vortage, verwerfen und bestätigen von Hand, Schalter, HTTP-Schnittstelle, Milows Dezember.
# Braucht ESP-IDF (für cJSON) unter $IDF_PATH oder ~/esp/esp-idf.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
J=${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Itools/host_stubs/health -Imain -I"$J" tools/test_weight.c "$J/cJSON.c" -lm -o "$T/t"
"$T/t" "$T"
