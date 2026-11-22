# Entwicklung: Stand, Regeln, nächste Schritte

## Was wie geprüft ist (ehrlich)

| Teil | Geprüft | Noch offen |
|---|---|---|
| Funk zum Feeder Connect (HW 12, FW 406): Koppeln, Klappe, Gewichte, Batterie, Tara, Verlauf im Flash | **am echten Napf** (Prototyp-Firmware `firmware/prototyp-2026-11-22/`) | – |
| WLAN-Koexistenz (Napf wird mit aktivem WLAN weiter beantwortet) | am echten Napf (Prototyp) | – |
| Zielgewicht und Schließverzögerung senden | Befehle gebaut wie beim Original-Hub | ob und wie der Napf reagiert |
| Firmware 1.0.0 (Augen neu, Statistik-Seite, Name/Foto, MQTT, Setup-WLAN mit eigenem Passwort, Rückfall auf das Setup-WLAN) | gebaut ohne Warnungen; Teile am PC getestet (unten) | **am Board noch nicht gelaufen** |
| Display-Oberfläche | `tools/display_sim` (echte `ui_hub.c` mit LVGL am PC): alle Seiten, keine abgeschnittenen Texte | Ablesbarkeit am echten Display, Touch |
| Augen | `tools/eye_preview.c`: alle Zustände; Rechenzeit gemessen (≈ 1,7 Mio. Befehle je Auge am PC) | Bildrate am C6, Lage hinter der Brille (Vorzeichen in `eye_cx()`) |
| Statistik | `tools/test_catstats.sh`: Display = Formeln der Web-App | – |
| Name/Foto-Speicher | `tools/test_catinfo.sh`: A/B-Plätze, Abbruch, Stromausfall an jeder Stelle | – |
| MQTT | `tools/test_mqtt_ha.sh`: Discovery, HA-Vorlagen (Jinja2), Befehle, Neustart des Clients | echter Broker, Home Assistant |
| Web-App | `tools/webtest/run.sh`: Upload, zweites Handy, ohne Verbindung, 320 px, Kontrast, Tippflächen | Safari/iPhone als Home-Bildschirm-App |
| Gehäuse | Wandstärken (`wall_check.py`), Einsteck-Simulation + Dehnung, Kollisionen, Stützen nicht in Hohlräumen (`bambu/support_check.py`), Bambu Studio slict alle drei Projekte | **nicht gedruckt** – Passungen am echten Druck prüfen |

## Regeln für Änderungen (vom Nutzer festgelegt)

- Große Schrift; Startseite schlicht: nur Gewichte, Klappe, grüner/roter Punkt (kein dBm, kein „zuletzt“)
- Tara und Zielgewicht nur auf Seite 2; Tara mit Rückfrage und 5-s-Countdown, Zielgewicht nur per −/+
- Nie negative Grammzahlen anzeigen
- Augen: Öffnung = Füllstand / Zielgewicht, ohne Ziel / letzte Befüllung (Anstieg > 2 g zwischen Klappe auf und zu)
- Das Display ist selbst die Sonnenbrille: kein gezeichneter Rahmen, kein Ausgrauen
- Nassfutter-Napf leer → Auge übernimmt Farbe und Öffnung des anderen Auges
- Farben überall gleich: **links türkis/grün, rechts orange/bernstein**
- Keine Zugangsdaten im Code; das Setup-WLAN hat ein eigenes, zufälliges Passwort je Gerät
- Keine Sure-Petcare-Marke, -Logos oder -Grafiken
- Web-App: Design beibehalten (hell Creme/Ingwer, dunkel Nachtblau), Kontrast ≥ 4,5:1, Tippflächen ≥ 44 px

## Nächste Schritte

1. Firmware 1.0.0 aufs Board, Setup-WLAN mit dem Passwort vom Display, Web-App und MQTT im Heim-WLAN prüfen
   (Log „free heap after MQTT start“ beobachten).
2. Gehäuse drucken, Passungen (Brille, Hals, USB-Einsatz) prüfen, ggf. Überdeckungen in `build3.py` anpassen.
3. Lage der Augen hinter der Brille prüfen (`EYE_CASE_SHIFT`, Vorzeichen in `eye_cx()`).
4. Protokoll: Schlüssel-Bytes 34/38 der FW 406 unsicher, ab Byte 42 unbekannt (lange Nachrichten nur teilweise lesbar);
   Chipnummer auswerten (mehrere Katzen unterscheiden).
5. Optional: Firmware-Update über WLAN (OTA) – bewusst noch nicht eingebaut.

Schnittstellen und Flash-Belegung: [API.md](API.md). Funkprotokoll: [PROTOKOLL.md](PROTOKOLL.md).
