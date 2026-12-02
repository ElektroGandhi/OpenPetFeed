#!/bin/sh
# Gesundheit (main/health.c, main/web_health.c) am PC testen: Zusätze, Medikamentenpläne (nächste Gabe, fällig),
# Klo- und Gewichtstage in Ortszeit (Mitternacht, Zeitumstellung), Ring von 180 Tagen, Neustart, klo.jsonl auf der
# SD-Karte, HTTP-Schnittstelle. Braucht ESP-IDF (für cJSON) unter $IDF_PATH oder ~/esp/esp-idf.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
J=${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON
gcc -std=gnu11 -O1 -Wall -Wextra -Werror -Itools/host_stubs/health -Imain -I"$J" tools/test_health.c "$J/cJSON.c" -lm -o "$T/t"
"$T/t" "$T"
