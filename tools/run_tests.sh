#!/bin/sh
# Alle Tests, die ohne Board laufen:  tools/run_tests.sh [schnell|ci]
#   schnell = nur die C-/Python-Tests (ohne Display-Simulator und Web-App, die LVGL und Chromium brauchen)
#   ci      = nur, was ohne gcc und ESP-IDF geht (Funkprotokoll, Doku); so läuft es im Gitea-Runner
# Ergebnis: eine Zeile je Test, am Ende Summe; Rückgabewert 0 nur, wenn alles grün ist.
cd "$(dirname "$0")/.." || exit 2
fail=0; n=0
run() {
    n=$((n + 1)); printf '%-34s' "$1"; shift
    # on failure: every FEHL line with its group (== name), then the end - a flaky check far up stays visible
    if out=$("$@" 2>&1); then echo "ok"; else echo "FEHLER"; echo "$out" | grep -E '^(== |FEHL)' | grep -B1 '^FEHL'
        echo "$out" | tail -15; fail=$((fail + 1)); fi
}
run "Funkprotokoll (Sure-Petcare-Napf)" python3 tools/test_surepet.py
run "Doku (Links, Zahlen, Geheimnisse)" python3 tools/check_docs.py
run "Übersetzungen Firmware"       python3 tools/check_i18n.py
if [ "$1" = ci ]; then
    echo "nur lokal (brauchen gcc, ESP-IDF, LVGL, Chromium): Statistik, Kalorien, Name/Foto/Chip-Speicher, Tiere, Gesundheit, Tagebuch, Speicherwächter, MQTT, Display-Simulator, Web-App"
    echo "---"; echo "$n Tests, $fail fehlgeschlagen"
    [ "$fail" -eq 0 ]; exit
fi
run "Statistik (Display = Web-App)" sh tools/test_catstats.sh
run "Kalorien (Board = Web-App)"     sh tools/test_kcal.sh
run "Name/Foto/Chip-Speicher"        sh tools/test_catinfo.sh
run "Tiere, Futterverlauf, kcal/Tier" sh tools/test_pets.sh
run "Gesundheit (Klo, Medikamente)" sh tools/test_health.sh
run "Gewicht (Ausreißer)"          sh tools/test_weight.sh
run "Tagebuch (SD-Karte)"           sh tools/test_diary.sh
run "Speicherwächter"               sh tools/test_memwatch.sh
run "MQTT / Home Assistant"          sh tools/test_mqtt_ha.sh
if "${OCF_HA_PYTHON:-python3}" -c "import pytest_homeassistant_custom_component" 2>/dev/null; then
    run "HA-Integration OpenPetFeed"     sh tools/hass/test.sh
else
    echo "HA-Integration OpenPetFeed        übersprungen (OCF_HA_PYTHON mit pytest-homeassistant-custom-component setzen)"
fi
if [ "$1" != schnell ]; then
    if [ -d managed_components/lvgl__lvgl/src ]; then
        run "Display-Simulator"          sh tools/display_sim/run.sh
    else
        echo "Display-Simulator                 übersprungen (LVGL fehlt: erst idf.py build)"
    fi
    run "Web-App (Chromium)"         sh tools/webtest/run.sh
fi
echo "---"; echo "$n Tests, $fail fehlgeschlagen"
[ "$fail" -eq 0 ]
