#!/bin/sh
# Alle Tests, die ohne Board laufen:  tools/run_tests.sh [schnell]
#   schnell = nur die C-/Python-Tests (ohne Display-Simulator und Web-App, die LVGL und Chromium brauchen)
# Ergebnis: eine Zeile je Test, am Ende Summe; Rückgabewert 0 nur, wenn alles grün ist.
cd "$(dirname "$0")/.." || exit 2
fail=0; n=0
run() {
    n=$((n + 1)); printf '%-34s' "$1"; shift
    if out=$("$@" 2>&1); then echo "ok"; else echo "FEHLER"; echo "$out" | tail -15; fail=$((fail + 1)); fi
}
run "Statistik (Display = Web-App)" sh tools/test_catstats.sh
run "Name/Foto-Speicher"             sh tools/test_catinfo.sh
run "MQTT / Home Assistant"          sh tools/test_mqtt_ha.sh
run "Funkprotokoll (Sure-Petcare-Napf)" python3 tools/test_surepet.py
run "Doku (Links, Zahlen, Geheimnisse)" python3 tools/check_docs.py
if [ "$1" != schnell ]; then
    run "Display-Simulator"          sh tools/display_sim/run.sh
    run "Web-App (Chromium)"         sh tools/webtest/run.sh
fi
echo "---"; echo "$n Tests, $fail fehlgeschlagen"
[ "$fail" -eq 0 ]
