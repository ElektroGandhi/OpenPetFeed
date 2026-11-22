# Mitmachen

Danke fürs Interesse! OpenCatFeed ist ein Hobbyprojekt – Fehlerberichte, Messungen am eigenen Napf und Verbesserungen
sind willkommen. (English is fine too.)

## Fehler melden
Bitte angeben: Firmware-Version (Hub-Seite am Display oder `version` in `/api/state`), Napf-Hardware/-Firmware
(Hub-Seite), was passiert ist und was erwartet war. Am hilfreichsten ist ein serielles Log:
`tools/capture.sh fehler 120` (schreibt `captures/fehler.log`). **Vor dem Anhängen prüfen:** WLAN-Namen,
Passwörter oder MQTT-Zugangsdaten unkenntlich machen.

## Änderungen
1. Bauen: `idf.py build` muss ohne Warnungen aus `main/` durchlaufen.
2. Tests, die ohne Board laufen (siehe README, Abschnitt „Tests“):
   `tools/test_catstats.sh`, `tools/test_catinfo.sh`, `tools/test_mqtt_ha.sh`, `python3 tools/test_surepet.py`,
   `tools/display_sim/run.sh` (Display-Seiten, keine abgeschnittenen Texte), `tools/webtest/run.sh` (Web-App).
3. Gehäuse: nur über den Generator (`hardware/gehaeuse/generator/`), nie die STL/3MF von Hand ändern; danach
   `wall_check.py`, `insertion_test.py` und `bambu/build_all.sh` laufen lassen.
4. Die Regeln für Bedienung und Aussehen stehen in [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md) – bitte beachten
   (große Schrift, nie negative Gramm, Farben links türkis/rechts orange …).
5. Keine Zugangsdaten, keine Marken/Logos/Grafiken von Sure Petcare.

Code steht unter MIT, Modelle/Bilder/Doku unter CC BY-SA 4.0 – mit einem Beitrag stimmst du dem zu.
