# OpenCatFeed – der Hub im Kater

![Version](https://img.shields.io/badge/Version-1.0.0-informational) ![ESP32-C6](https://img.shields.io/badge/ESP32--C6-ESP--IDF%205.5-E7352C)
![LVGL](https://img.shields.io/badge/LVGL-8.4-2196F3) ![Home Assistant](https://img.shields.io/badge/Home%20Assistant-MQTT%20Discovery-41BDF5)
![3D-Druck](https://img.shields.io/badge/3D--Druck-Bambu%20AMS%205%20Farben-00AE42) ![Lizenz](https://img.shields.io/badge/Lizenz-MIT%20%2B%20CC%20BY--SA%204.0-blue)

Lokaler Hub-Ersatz für den **SurePet Feeder Connect** – ohne Cloud, ohne Original-Hub, ohne Konto. Eingebaut in
einen 3D-gedruckten Kater, dessen Sonnenbrille das Display ist: Die Augen hinter der Brille zeigen, wie voll die
Näpfe sind. Dazu eine Web-App fürs Handy und auf Wunsch Home Assistant.

> **English summary:** OpenCatFeed replaces the cloud hub of the SurePet Feeder Connect with a Waveshare
> ESP32-C6-Touch-LCD-1.47 that talks to the feeder directly over IEEE 802.15.4. It shows the bowls as cat eyes on the
> display (the display is the sunglasses of a 3D-printed cat), serves a phone web app, and publishes to Home
> Assistant via MQTT discovery. Firmware (ESP-IDF 5.5), web app, printable case (Bambu X1C/P1S/A1 projects,
> standard 3MF, STL) and all docs are included. Documentation is in German; the code is commented in English.

![Kater mit Display-Brille](hardware/gehaeuse/bilder/vorschau.png)

## Das Paket

| | |
|---|---|
| [docs/STUECKLISTE.md](docs/STUECKLISTE.md) | alle Teile, Filamentmengen, Werkzeug |
| [docs/AUFBAU.md](docs/AUFBAU.md) | Schritt für Schritt: drucken, flashen, löten, zusammenbauen, einrichten, Fehlersuche |
| [hardware/gehaeuse/](hardware/gehaeuse/README.md) | 3MF-Projekte (Bambu X1C/P1S/A1 + Standard), STLs, Rastverbindungen, Generator |
| [docs/API.md](docs/API.md) | HTTP-API, MQTT-Topics, Belegung des Flash |
| [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md) | was wie geprüft ist, Regeln für Änderungen, nächste Schritte |
| [docs/PROTOKOLL.md](docs/PROTOKOLL.md) | Funkprotokoll des Feeder Connect (eigene Analyse) |
| `main/`, `components/` | Firmware (ESP-IDF 5.5) |
| `web/` | Web-App (eine HTML-Datei, wird in die Firmware eingebettet) |
| `firmware/` | fertig gebaute Firmware 1.0.0 zum direkten Flashen |
| `tools/` | Flashen, Mitschnitte, Protokoll-Decoder, Display-Simulator, Tests |

## Was das Gerät kann

**Napf** – am echten Feeder Connect geprüft (Hardware 12 / Firmware 406)
- Koppeln über die Hub-Seite am Display („Koppeln“, dann Connect am Napf); überlebt Neustarts und Updates
- Klappe auf/zu mit Unterscheidung eigene Katze, fremde Katze oder Hand; Fressdauer, Gewicht links/rechts, Batterie.
  Die Chipnummer sendet der Napf mit, sie wird aber noch nicht ausgewertet.
- Tara (der Napf bestätigt sie); nie negative Grammzahlen
- Zielgewicht und Schließverzögerung der Klappe senden – eingebaut, die Reaktion des Napfs ist aber noch nicht geprüft
- Verlauf im Flash (~32 000 Ereignisse), bleibt über Neustarts und Updates erhalten

**Display – die Sonnenbrille des Katers**

<img src="docs/augen/im_gehaeuse.png" alt="Augen in der Brille" width="100%">

- Klappe zu: zwei Katzenaugen hinter dunklem Glas, links grün, rechts bernstein. Jedes Auge ist so weit offen, wie
  sein Napf gefüllt ist (im Verhältnis zum Zielgewicht oder zur letzten Befüllung); leer = Lid zu. Blinzeln alle 25–60 s.
- Katze am Napf: Glas heller, Pupillen groß und zappelig; nach einer Mahlzeit kurz zufriedene „^ ^“.
- Nassfutter-Napf (einstellbar) leer: das Auge macht das andere nach.
- Antippen: 5 Seiten – Napf, Tara/Ziel, Verlauf, Statistik (mit Name und Foto der Katze), Hub/WLAN.
  15 s ohne Berührung → zurück zu den Augen. Nachtruhe und Helligkeit einstellbar, Bild um 180° drehbar.
- Alle Zustände: [docs/augen/zustaende.png](docs/augen/zustaende.png), alle Seiten: [docs/display/](docs/display/)

**Web-App** (Handy, „Zum Home-Bildschirm“): Heute, Verlauf, Einblicke, Napf (Tara, Zielgewicht, Klappe, Display,
Name/Foto). Name und Foto liegen auf dem Board – jedes Handy sieht dieselbe Katze. Hell/Dunkel, auch bei 320 px Breite.

<p><img src="docs/app/light-home.png" width="24%"> <img src="docs/app/light-timeline.png" width="24%">
<img src="docs/app/light-insights.png" width="24%"> <img src="docs/app/dark-feeder.png" width="24%"></p>

**Home Assistant:** MQTT mit Discovery – Gewicht links/rechts, Batterie, letzte Mahlzeit, Fressdauer, Klappe, Katze
am Napf, Tara-Knopf, Zielgewicht. Einrichtung in der App unter „Napf → Home Assistant“.

**WLAN:** Beim ersten Start öffnet das Board das Setup-WLAN **OpenCatFeed-Setup**. Das Passwort ist **für jedes
Gerät eigen** und steht groß auf dem Display. Ist das Heim-WLAN später nicht erreichbar, öffnet sich das Setup-WLAN
nach etwa einer halben Minute wieder. Uhrzeit per NTP (Europe/Berlin).

## Sicherheit
OpenCatFeed hat **keine Anmeldung**: Wer im selben WLAN ist, kann die Werte sehen und Tara, Zielgewicht und
Einstellungen ändern. Nur im eigenen Heim-WLAN betreiben, nicht in offenen Netzen, und den Port nicht ins Internet
freigeben. Passwörter (WLAN, MQTT) liegen nur im Flash des Boards und werden nie wieder angezeigt – unverschlüsselt:
wer das Board in der Hand hat, könnte sie auslesen.

## Fertige Firmware flashen

`firmware/` enthält Version **1.0.0** (Prüfsummen in `SHA256SUMS`). Werkzeug: [esptool](https://github.com/espressif/esptool)
(`pip install esptool`), Board per USB-C am Rechner. Port unter Windows z. B. `COM5`, unter macOS `/dev/cu.usbmodem…`.

**Erstinstallation** (eine Datei; setzt alle Einstellungen zurück):
```sh
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash 0x0 firmware/opencatfeed-1.0.0-komplett.bin
```

**Update** (Kopplung, WLAN, Tara, Verlauf und Foto bleiben erhalten):
```sh
cd firmware
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 opencatfeed.bin
```

> **Ehrlicher Stand:** Version 1.0.0 ist gebaut und mit allen Tests ohne Board geprüft, **lief aber noch nicht auf
> dem Board**. Der am echten Napf erprobte Prototyp liegt in `firmware/prototyp-2026-11-22/`
> (gleicher Update-Befehl in diesem Ordner).
> Details: [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md).

## Selbst bauen

```sh
# einmalig: ESP-IDF 5.5 installieren (Linux/macOS; Windows: ESP-IDF-Installer von Espressif)
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf   # getestet mit 5.5.6
~/esp/esp-idf/install.sh esp32c6

. ~/esp/esp-idf/export.sh
idf.py build                       # lädt LVGL 8.4, esp_lvgl_port, mdns (Versionen in dependencies.lock)
idf.py -p /dev/ttyACM0 flash monitor
```

## Tests (ohne Board)

| Befehl | Prüft |
|---|---|
| `tools/display_sim/run.sh [ordner]` | echte Display-Oberfläche (LVGL) am PC: Bilder aller Seiten, keine abgeschnittenen Texte |
| `gcc -O2 -Imain tools/eye_preview.c main/eye_draw.c -o ep && ./ep out/` | Augen-Renderer, Bilder aller Zustände (`tools/eye_sheet.py` setzt sie zusammen) |
| `tools/test_catstats.sh` | Statistik am Display = Formeln der Web-App |
| `tools/test_catinfo.sh` | Name/Foto-Speicher: A/B-Plätze, abgebrochener Upload, Stromausfall |
| `tools/test_mqtt_ha.sh` | MQTT: Discovery-JSON, HA-Vorlagen (Jinja2), Befehle, Neustart des Clients |
| `tools/webtest/run.sh [ordner]` | Web-App gegen einen Board-Mock: Upload, zweites Handy, ohne Verbindung, 320 px, Kontrast, Tippflächen |
| `python3 tools/test_surepet.py` | Protokoll-Decoder/Encoder |
| `hardware/gehaeuse/generator/wall_check.py`, `insertion_test.py`, `bambu/support_check.py` | Wandstärken, Rastverbindungen, keine Stützen in Hohlräumen |

Benötigt: gcc, zlib, Python 3 mit `jinja2`, für die Web-Tests Node.js mit `playwright-core` und Chromium.

## Aufbau des Codes

| Datei | Inhalt |
|---|---|
| `main/radio.c` | 802.15.4-Empfang/Senden, Koordinator-Modus |
| `main/surepet_proto.c` | Ver-/Entschlüsselung, Nachrichten bauen/zerlegen |
| `main/hub.c` | Kopplung, Beacons, Befehle, Zustand, Software-Tara, letzte Befüllung |
| `main/catlog.c`, `main/catstats.c` | Verlauf im Flash (Ringspeicher), Statistik (gleiche Formeln wie die Web-App) |
| `main/ui_hub.c`, `main/eye_draw.c` | LVGL-Oberfläche: Seiten, Katzenaugen, Nachtruhe; Augen-Renderer (reines C) |
| `main/net.c`, `main/web.c` | WLAN, Setup-WLAN, mDNS, NTP; HTTP-API, WLAN-/MQTT-Seiten, Web-App |
| `main/catinfo.c` | Name/Foto der Katze (NVS + Partition `photo`, A/B) |
| `main/mqtt_ha.c` | MQTT mit Home-Assistant-Discovery |
| `main/settings.c` | Display-Einstellungen |
| `web/index.html` | Web-App (eine Datei), Manifest, Icons |

## Rechtliches

OpenCatFeed ist ein unabhängiges Hobbyprojekt und steht in **keiner Verbindung zu Sure Petcare**. „SurePet“,
„Sure Petcare“ und „Feeder Connect“ sind Marken ihrer Inhaber und werden nur genannt, um zu beschreiben, mit
welchem Gerät die Firmware zusammenarbeitet. Es werden keine Logos, Grafiken oder Software von Sure Petcare
verwendet. Das Funkprotokoll wurde zur Herstellung der Interoperabilität eigenständig analysiert.
Nutzung auf eigene Gefahr – insbesondere bei der Fütterung von Tieren: Der Hub ersetzt nicht den Blick in den Napf.

## Lizenz

- Quellcode (`main/`, `web/`, `tools/`, `hardware/gehaeuse/generator/`): [MIT](LICENSE)
- 3D-Modelle, 3MF/STL, Bilder und Dokumentation: [CC BY-SA 4.0](LICENSE-CC-BY-SA-4.0.txt)
- `components/`: Fremdcode, eigene Lizenzen – siehe [components/NOTICE.md](components/NOTICE.md)

Mitmachen: [CONTRIBUTING.md](CONTRIBUTING.md) · Änderungen: [CHANGELOG.md](CHANGELOG.md)
