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
2. Tests, die ohne Board laufen: **`tools/run_tests.sh`** (alle auf einmal; Einzelheiten im README, Abschnitt
   „Tests ohne Board“). Ohne LVGL und Chromium: `tools/run_tests.sh schnell`. CI: Gitea führt bei jedem Pull-Request `tools/run_tests.sh ci` aus
   (Funkprotokoll und Doku), GitHub alle Tests außer dem Display-Simulator. Die übrigen Tests bitte lokal laufen lassen.
3. Gehäuse: nur über den Generator (`hardware/gehaeuse/generator/`), nie die STL/3MF von Hand ändern; danach
   `wall_check.py`, `insertion_test.py` und `bambu/build_all.sh` laufen lassen.
4. Die Regeln für Bedienung und Aussehen stehen in [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md) – bitte beachten
   (große Schrift, nie negative Gramm, Farben links türkis/rechts orange …).
5. Keine Zugangsdaten, keine Marken/Logos/Grafiken von Sure Petcare.

Sicherheitsfragen: [SECURITY.md](SECURITY.md). Umgangston: [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).
Hintergrund, Vorgaben und Lehren aus der Entwicklung: [docs/LEARNINGS.md](docs/LEARNINGS.md).

Code steht unter MIT, Modelle/Bilder/Doku unter CC BY-SA 4.0 – mit einem Beitrag stimmst du dem zu.

## Gesucht: OpenCatFeed Light

Eine Variante ohne Display für ein nacktes ESP32-C6- oder ESP32-C5-Entwicklerboard (8 MB Flash), für alle, die nur die
Software wollen. Wir bauen sie nicht selbst – ein Pull-Request ist herzlich willkommen. Was er mitbringen sollte, steht
in [docs/KONZEPT_LIGHT_UND_HA.md](docs/KONZEPT_LIGHT_UND_HA.md), Abschnitt 3.4.
