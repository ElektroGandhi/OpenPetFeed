#!/bin/sh
# MQTT/Home-Assistant-Modul am PC testen (ESP-IDF-Teile durch tools/host_stubs ersetzt).
# Braucht ESP-IDF (für cJSON) unter $IDF_PATH oder ~/esp/esp-idf und Python mit jinja2.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
J=${IDF_PATH:-$HOME/esp/esp-idf}/components/json/cJSON
gcc -std=gnu11 -O1 -Wall -Wextra -Wno-unused-function -Itools/host_stubs -Imain -I"$J" -include stdbool.h \
    tools/test_mqtt_ha.c main/catstats.c main/kcal.c "$J/cJSON.c" -lm -o "$T/t"
"$T/t" > "$T/out.txt" 2> "$T/log.txt"
python3 -c "import jinja2" 2>/dev/null || { echo "jinja2 fehlt für die Prüfung der Home-Assistant-Vorlagen: pip install jinja2"; exit 2; }
python3 tools/check_mqtt_ha.py "$T/out.txt"
# since 1.13.0: the same run in English may only change names (same topics and unique_ids)
OCF_LANG=en "$T/t" > "$T/out_en.txt" 2> /dev/null
python3 tools/check_mqtt_ha_lang.py "$T/out.txt" "$T/out_en.txt"
