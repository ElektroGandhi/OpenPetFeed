# Entwicklung: Stand, Regeln, nächste Schritte

## Was wie geprüft ist (ehrlich)

| Teil | Geprüft | Noch offen |
|---|---|---|
| Funk zum Feeder Connect (HW 12, FW 406): Koppeln, Klappe, Gewichte, Batterie, Tara, Verlauf im Flash | **am echten Napf** (Prototyp-Firmware `firmware/prototyp-2026-11-22/`) | – |
| WLAN-Koexistenz (Napf wird mit aktivem WLAN weiter beantwortet) | am echten Napf (Prototyp) | – |
| Zielgewicht und Schließverzögerung senden | Befehle gebaut wie beim Original-Hub; Config `09` wird vom Napf nur bestätigt, liefert keine Werte | ob und wie der Napf reagiert (Napf meldet die Werte wohl nur nach seinem Start) |
| Update über WLAN (OTA) mit Rückfall, neue Partitionstabelle, WLAN-Wächter (45 s), Napf-Firmware per Get `0b` | **am echten Board** (Übergabe-Stand vom 23.11.2026, 00:50); der Rückfall hat einmal im Ernstfall gegriffen | – |
| SD-Karte: Verlaufs-Archiv und Firmware-Datei; seit 1.7.0 immer eingebunden, Formatieren aus der App | gebaut; App-Anzeige und Formatieren im Web-Test (`test_neu.mjs`, `test_gesundheit.mjs`) | **am Gerät ungetestet** (keine Karte eingelegt) |
| Eine große Schale (`/api/bowls`, Napf-Config `0x0c`) | Statistik, MQTT, Display-Simulator, Web-Test | **am echten Napf ungetestet** |
| Chipnummer in jedem Verlaufseintrag, Namen je Chip | Statistik/MQTT/Web-Test mit fremdem Chip | im Betrieb noch nicht gesehen; 7 Byte → 15-stellige Nummer aus dem Heimtierausweis noch nicht entschlüsselt |
| Firmware 1.2.0–1.3.0 (1.1.0 + Übergabe zusammengeführt) | alle PC-Tests grün (unten); **am echten Board per WLAN installiert und selbst bestätigt** (23.11.2026): Verlauf, Kopplung, Name, Chip erhalten. Ein erster Bau mit LVGL-Speicher aus dem Heap (`CONFIG_LV_MEM_CUSTOM`) hing in der Bilddrehung – der Rückfall griff, jetzt wieder der 48-KB-Pool | freien Heap im Dauerbetrieb beobachten (Konsole `status`) |
| Mehrere Näpfe (bis 4), Tiere getrennt von den Näpfen (Zuordnung nach Chip), Fotos von Tier 2–4 im Flash hinter den Partitionen | `test_catinfo.sh` (Fotos/Namen je Tier getrennt, über Neustart), `test_mqtt_ha.sh` (2 Näpfe, eigene Geräte und Topics), Display-Simulator (2. Napf), Web-Test `test_tiere.mjs` (Napf-Auswahl) | **mit einem zweiten echten Napf ungetestet** (keiner vorhanden); Anmelden des Foto-Bereichs `esp_partition_register_external` am Board |
| `nvs2` (zweiter NVS-Bereich), Sorten mit Packungsangaben, Futterverlauf mit Bestandteilen, Rückfall auf 1.6.0 | `test_pets.sh` (Übernahme aus `sorts`/`f<N>`, Nummern, `sorts2`/`fd<N>`, 1.6.0-Schlüssel bleiben aktuell, Änderung nach einem Rückfall wird übernommen), `test_gesundheit.mjs` (Sorte mit Bestandteilen, kcal aus den Bestandteilen, gleiche Nummer nach Änderung) | **am echten Board ungetestet**: `nvs2` anlegen, Milows Sorten und Futter übernehmen |
| Gesundheit: Zusätze, Medikamentenpläne, Klo- und Gewichtstage, Nährwerte nach FEDIAF | `tools/test_health.sh` (Tage in Ortszeit samt Zeitumstellung, nächste Gabe, fällig auch alle 2 Tage, Enddatum, frühe Gabe, 12-h-Fenster, Ring von 180 Tagen, Neustart, `klo.jsonl`, ohne `nvs2`, HTTP), `test_gesundheit.mjs` (Gewicht ins Profil, Nährwerte 93,4 g Protein je 1000 kcal, Taurin je Tag, Plan mit zwei Uhrzeiten, Gabe, 2 Klo-Besuche) | echte Werte aus Home Assistant (Katzenklo noch nicht angebunden), Nährwerte gegen Milows Futter |
| Tagebuch auf der SD-Karte (Text, Fotos, Gaben) | `tools/test_diary.sh` (Ordner als Karte: neueste zuerst, je Tier, Blättern, Löschen samt Foto, Kartenwechsel, kaputte Zeilen, Zufallslauf gegen ein Modell, zweimal: normal und mit überlaufendem Merkzettel), `test_gesundheit.mjs` (Eintrag mit Foto, Löschen mit zwei Tipps, ohne Karte) | **am Gerät ungetestet** (keine Karte eingelegt) |
| Kalorien, Meine Sorten, Mischung | `test_kcal.sh` (Board = App, 128 Fälle, am Fehlerfall geprüft), `test_pets.sh` (Sortenliste: speichern, voll, löschen, Übernahme aus den Näpfen), `check_docs.py` (Richtwerte plausibel), `test_tiere.mjs` (Sorte eintragen und mit einmal Antippen wählen, Formel, Mischung 60/40 = 268,4 kcal, höchstens 4 Sorten, Fenster passt auf den Bildschirm, Ziel 260 kcal) | Werte gegen echte Packungen von Milows Futter |
| Display-Sperre (5 s halten, Countdown), Augen je Napf wischen | Display-Simulator (Countdown, Name beim Wechsel, keine abgeschnittenen Texte) | Bedienung am echten Touch: Schwelle 15 px gegen Wischen, Gefühl der 5 s |
| Display-Oberfläche | `tools/display_sim` (echte `ui_hub.c` mit LVGL am PC): alle 4 Seiten, keine abgeschnittenen Texte, Hub mit „Chip anlernen“ (auch ohne Tier, langer Name) und App-Schalter (Rückfrage läuft ab, zweites Tippen schaltet); LVGL-Speicher Spitze 43 784 B, Budget 45 300 B | Ablesbarkeit am echten Display, Touch; Chip anlernen mit dem echten Napf |
| Augen | `tools/eye_preview.c`: alle Zustände; Rechenzeit gemessen (≈ 1,7 Mio. Befehle je Auge am PC) | Bildrate am C6, Lage hinter der Brille (Vorzeichen in `eye_cx()`) |
| Statistik, Lieblingsschale | `tools/test_catstats.sh`: Board = Formeln der Web-App, auch mit Zufallsverläufen aus `tools/gen_catstats_events.py` (große Schale, fremde Chips) | – |
| Name/Foto/Chip-Speicher | `tools/test_catinfo.sh`: A/B-Plätze, Abbruch, Stromausfall an jeder Stelle, 128-KB- und 256-KB-Partition, Chip → Tier, Übernahme aus 1.4 | – |
| Tiere, Futterverlauf, „Meine Sorten“ | `tools/test_pets.sh`: Übernahme aus 1.4, Futterverlauf sortiert/Korrektur/Löschen, kcal je Tier nach Chip an mehreren Näpfen, Cache, „Meine Sorten“ (speichern, voll bei 16, löschen, Übernahme aus den Näpfen) | – |
| MQTT | `tools/test_mqtt_ha.sh`: Discovery, HA-Vorlagen (Jinja2), Befehle, Neustart des Clients; seit 1.7.0 Gesundheit je Tier (Medikamente nur mit Schalter) und `…/tierN/klo/set` (retained, zu lang, zu tief, falsche Werte werden verworfen) | echter Broker, Home Assistant |
| Web-App | `tools/webtest/run.sh`: Upload, zweites Handy, ohne Verbindung, 320 px, Kontrast, Tippflächen; `test_neu.mjs`: Speicher, Firmware-Update, große Schale, Chips; `test_tiere.mjs`: Hund/Katze, Futter, Kalorien, Kontrast im Hunde- und Misch-Look hell/dunkel; `test_gesundheit.mjs`: Reiter „Tier“, Einstellungen hinter dem Zahnrad, Spruch ohne Verbindung, Kontrast und Tippflächen der neuen Fenster | Safari/iPhone als Home-Bildschirm-App |
| Gehäuse (Steckteile) | Wandstärken (`wall_check.py`), Einsteck-Simulation + Dehnung, keine Überschneidung Steckteil/Grundkörper außer den gewollten Quetschrippen, Stützen nicht in Hohlräumen (`bambu/support_check.py`), Bambu Studio slict alle 4 P1S-Projekte | **gedruckt und zusammengebaut (30.11.2026, Fotos im README)** – ein Provisorium: Stifte mussten abgeschnitten und vieles geklebt werden, einige Teile kamen gebrochen aus dem Drucker |

## Regeln für Änderungen (vom Nutzer festgelegt)

- Große Schrift; Startseite schlicht: nur Gewichte, Klappe, grüner/roter Punkt (kein dBm, kein „zuletzt“)
- Tara und Zielgewicht nur auf Seite 2; Tara mit Rückfrage und 5-s-Countdown, Zielgewicht nur per −/+
- Nie negative Grammzahlen anzeigen
- Die **Web-App ist der Haupteinstellpunkt**, das Display nur für schnelle Aktionen
- Updates bevorzugt: WLAN, dann USB, dann SD-Karte
- Augen: Öffnung = Füllstand / Zielgewicht, ohne Ziel / letzte Befüllung (Anstieg > 2 g, nur bei Klappe „Hand zu“)
- Das Display ist selbst die Sonnenbrille: kein gezeichneter Rahmen, kein Ausgrauen
- Schale mit dem Lieblingsfutter (bis 2.2.0 „Nassfutter-Napf“) leer → Auge übernimmt Farbe und Öffnung des anderen Auges
- Seit 3.0.0: Der Hub läuft auch ohne App (Grammzahl, Ziel, Tara, Koppeln, Chip anlernen am Display); Statistik nur in der App
- Farben überall gleich: **links türkis/grün, rechts orange/bernstein**
- Keine Zugangsdaten im Code; das Setup-WLAN hat ein eigenes, zufälliges Passwort je Gerät
- Keine Sure-Petcare-Marke, -Logos oder -Grafiken
- Web-App: Design beibehalten (hell Creme/Ingwer, dunkel Nachtblau), Kontrast ≥ 4,5:1, Tippflächen ≥ 44 px

## Nächste Schritte

> **Projektstand 04.12.2026:** Die Software hat einen Stand erreicht, der im Alltag voll reicht; neue Versionen kommen
> ab und zu, ohne Fahrplan. Das Gehäuse ist ein erster Entwurf: gesteckt, aber die Halterungen passen nicht gut und
> brechen schnell (mit Kleber hält es); eine Nachentwicklung ist nicht geplant. Die Liste unten sammelt offene Prüfungen und Ideen, sie ist **kein Fahrplan**.

0. Firmware 1.10.0 (3.4.0): Füllziel aus dem Tagesziel (Nass eine Dose, Trocken der Rest), Web-Wächter. Die LEDs am Napf
   folgen dem Zielgewicht (am echten Napf geprüft, Dezember 2026). Offen: die Integration OpenPetFeed (3.8.0) mit dem
   echten Board installieren und dabei die Klo-Automation ablösen. Web-Wächter am 05.12. am Fehlerfall geprüft (Neustart nach 102 s, Grund in
   `reset`). 1.10.1: Display drehen aus der App.
   Davor 1.9.0 (3.3.0): Tier-Seite zum Anschauen, Einstellungen unter „Bearbeiten“, Gewicht automatisch vom
   Katzenklo (je Tier abschaltbar). Davor 1.8.1 (3.2.0) auf dem Board (04.12.2026, per WLAN, nach 5 min stabil, 50 KB
   frei, Tiefstwert 20 KB). Das Katzenklo (Neakasa M1) meldet seine Besuche über eine
   Home-Assistant-Automation an `…/tier1/klo/set`.
   Davor 1.8.0 (3.1.0, 04.12.2026, per WLAN, nach 5 min stabil, rund 50 KB frei mit SD-Karte).
   1.7.0 blieb mit eingelegter Karte einmal stehen (Tiefstwert 6,7 KB); seit 1.8.0 Display-Puffer 20 Zeilen und
   Neustart bei Hängern (`/api/storage` → `reset`). Beobachten: `reset` und `heap_low`. Offen: BCS für Milow.
   Vorher: Firmware 1.7.0 (3.0.0) lief auf dem Board (03.12.2026, per WLAN, nach 5 min stabil): Milow (Chip, Gewicht,
   Ziel), 240 Einträge, „Meine Sorten“ (ids 1, 2) und Futterverlauf übernommen, `nvs2` angelegt (56 Einträge), App-Schalter
   „an“, Home Assistant zeigt „Gewicht (Klo)“ und „Klo-Besuche heute“. Frei rund 55 KB (1.6.0: 65 KB), Tiefstwert 26,6 KB.
   Offen am Gerät: „Chip anlernen“ am echten Napf, App-Schalter aus/an, mit SD-Karte Tagebuch, Foto, Gabe, Formatieren.
1. Firmware 1.6.0 läuft auf dem Board (02.12.2026, per WLAN; „Meine Sorten“ übernommen, 238 Einträge erhalten).
   Speicherwächter `/api/storage` → `heap_low` beobachten: unter 1.5.1 lag der Tiefstwert bei 13,9 KB während
   `/api/events` (ein Abruf allein kostet etwa 8 KB, vermutlich liefen mehrere Anfragen gleichzeitig). 1.5.1: 74 KB frei. Davor 1.5.0 (per WLAN, selbst bestätigt; Milow, Chip, Gewicht, Futter,
   Einstellungen, 235 Einträge übernommen, Kalorien-Schalter am Board an/aus geprüft). Offen: Seite „Alle“ und
   Tierverwaltung mit einem zweiten echten Tier/Napf, Augen-Ruckler nach einer Mahlzeit beobachten (die Tageswerte
   werden dann neu gerechnet). Vorher 1.4.0 (02.12.2026, per WLAN; Verlauf, Kopplung, Name erhalten). Offen: Sperre und
   Countdown am echten Touch, Futter eintragen, später einen zweiten Napf koppeln.
   1.4.1 ändert nur die eingebettete App (Hundebilder), Aufspielen nur nötig, wenn ein Hund eingetragen ist.

2. Firmware 1.3.1 lief ab 25.11.2026 auf dem Board (per WLAN). Freien Heap im Dauerbetrieb beobachten (Konsole `status`;
   beim Start war er im Übergabe-Stand kurz ≈ 3 KB), Augen, Web-App und MQTT ansehen.
3. Chipnummer im Betrieb bestätigen und die 7 Byte in die 15-stellige Nummer aus dem Heimtierausweis übersetzen.
4. SD-Karte (FAT32) testen: Archiv an, Update per Datei auf der Karte.
5. Große Schale am echten Napf: umstellen, leere Schale tarieren.
6. Zielgewicht/Schließverzögerung: nach „Batterien kurz raus“ im `/api/log` nachsehen, was der Napf meldet.
7. Gehäuse überarbeiten: Es ist ein Provisorium (Stifte abgeschnitten, vieles geklebt, Teile gebrochen aus dem
   Drucker). USB-Halbschalen (seit 1.5.0) drucken, Passungen (Brille, Hals, USB-Einsatz) prüfen, ggf. Überdeckungen
   in `build3.py` anpassen. Hilfe von außen ist willkommen.
8. Lage der Augen hinter der Brille prüfen (`EYE_CASE_SHIFT`, Vorzeichen in `eye_cx()`).
9. Protokoll: Schlüssel-Bytes 34/38 der FW 406 unsicher, ab Byte 42 unbekannt (lange Nachrichten nur teilweise
   lesbar); Napf-Nachrichten 10/11/16 deuten (`PROTOKOLL.md`, Abschnitt „Abfragen am echten Napf“).

Lernnotizen und Testliste für den ersten Druck: [LEARNINGS.md](LEARNINGS.md).

Schnittstellen und Flash-Belegung: [API.md](API.md). Funkprotokoll: [PROTOKOLL.md](PROTOKOLL.md).
