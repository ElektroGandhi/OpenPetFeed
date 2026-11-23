# Änderungen

Versionen nach [Semantic Versioning](https://semver.org/lang/de/). Die Firmware-Version steht auf der Hub-Seite des
Displays, in der Web-App (Napf) und in `/api/state` (`version`).

## 1.1.0 – 2026-11-23
Milow bekommt seinen Auftritt. Die Firmware bleibt 1.0.0 (unverändert).

**Gehäuse „Milow“**
- Rückenstreifen wie beim echten Milow: ein schwarzer Streifen genau auf der Wirbelsäule – am Kopf schmal, über dem
  Rücken breit, zum Schwanz wieder schmal und oben auf dem Schwanz entlang.
- 40 % mehr schwarze Streifen (77 statt 55: Rumpf, Brust, Keulen, Vorderbeine, Schwanzringe, Stirn, Kopfseiten),
  etwas schmaler, damit sie einzeln erkennbar bleiben.
- Druckdateien heißen jetzt `Milow_X1C.3mf`, `Milow_P1S.3mf`, `Milow_A1.3mf`, `Milow_Standard.3mf`.

**Repo**
- Maskottchen Milow (`docs/bilder/milow.svg`), die Geschichte hinter dem Projekt, Titelbild, animierte Augen
  (gerendert mit dem Firmware-Code, `tools/augen_gif.py`), Bildergalerie.
- README auf Deutsch, dazu `README.en.md` auf Englisch.
- App-Screenshots mit Milow und 30 Tagen Beispieldaten (`tools/webtest/screenshots.mjs`).

## 1.0.0 – 2026-11-22
Erste vollständige Ausgabe: Firmware, Web-App, Gehäuse, Doku.

**Firmware**
- Augen neu gezeichnet (Iris füllt das Auge, Fasern, Schlitzpupille, Glanzpunkte), ans Gehäuse angepasst; alle
  Funktionen des Prototyps (Füllstand, Solidarität, Farben, Brillenglas, Aufregung, Nachtruhe); neu: geschlossenes
  Lid bei leerem Napf, „^ ^“ nach einer Mahlzeit. Renderer in reinem C, schnell genug für den C6
  (nur 32-Bit-Rechnung, ein Auge pro Takt), Funkschleife mit Vorrang vor der Oberfläche.
- Statistik-Seite am Display (mit Name und Foto der Katze); Hub-Seite als Kartenliste, beim ersten Start sichtbar.
- Name und Foto der Katze auf dem Board (Partition `photo`, A/B-Plätze, stromausfallsicher; Foto entfernen).
- Home Assistant: MQTT mit Discovery, Einrichtung unter `/mqtt`.
- Setup-WLAN mit eigenem, zufälligem Passwort je Gerät (statt eines festen Passworts); öffnet sich wieder, wenn
  das Heim-WLAN nicht erreichbar ist; WLAN-Liste auf der Setup-Seite.
- WLAN- und MQTT-Seite im Design der App; zu lange Eingaben werden abgelehnt statt abgeschnitten.
- LVGL nutzt den normalen Heap (der feste 48-KB-Topf konnte volllaufen).

**Web-App**
- Keine Demo-Daten mehr am echten Board – ohne Verbindung ein Hinweis mit „Nochmal versuchen“.
- Kontraste ≥ 4,5:1, Tippflächen ≥ 44 px, 320 px Breite; Schalter statt An/Aus-Knöpfen; Farben wie am Display
  (links türkis, rechts orange); Profil über Bild/Name; Links zu WLAN und Home Assistant.

**Gehäuse „Milow“**
- Sitzender Tigerkater, Display als Sonnenbrille, 4 Druckteile, alles rastet. Bambu-Projekte für X1C/P1S/A1
  (5 Filamente, gesliced), Standard-3MF, STLs.
- Gegenüber dem ersten Entwurf: M2-Langlöcher in der richtigen Richtung, mehr Wand um Brillenschacht und
  Halszapfen, flachere Abzieh-Rampe an der Brille, größerer USB-C-Schlitz, USB-Einsatz mit gerader Rastfläche und
  Hebelkerbe, Innenraum des Körpers mit selbsttragendem Dach; keine Stützen in geschlossenen Räumen (im G-Code geprüft).

**Werkzeuge und Tests**
- Display-Simulator (`tools/display_sim`), Tests für Foto-Speicher, MQTT, Web-App (Layout, Kontrast, Offline),
  Wandstärken und Stützen; `bambu/build_all.sh` baut und prüft die Bambu-Projekte.

## 0.1.0 – 2026-11-22 – Prototyp
- Hub-Ersatz am echten Feeder Connect geprüft: Koppeln, Klappe, Chip, Gewichte, Tara, Batterie, Verlauf im Flash.
- Display mit Katzenaugen (Füllstand), Web-App, WLAN-Einrichtung, NTP. Firmware in `firmware/prototyp-2026-11-22/`.
