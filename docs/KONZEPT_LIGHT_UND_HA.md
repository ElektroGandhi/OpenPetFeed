# Konzept: OpenCatFeed Light und Home-Assistant-Integration (HACS)

Stand 15.12.2026, freigegeben. Entscheidungen des Maintainers (15.12.):

- Light-Variante für **ESP32-C5 und ESP32-C6**, jeweils als nacktes Entwicklerboard, **ohne Display**. Ein Gehäuse
  baut man sich selbst.
- Einrichtung über **BOOT-Taste und Web-App**.
- Anbindung an Home Assistant über eine **eigene Integration im Community-Store HACS**. MQTT bleibt als Alternative.
- **Erst das Konzept, dann bauen.**
- Nachgeklärt (15.12.): **C6 zuerst** (kein C5-Board da; C5 wird gebaut, aber als ungeprüft gekennzeichnet), Token
  schützt **nur schreibende** Anfragen, die Integration heißt **OpenPetFeed**, Tiere ohne Namen heißen auch in Light
  **Milow / Aayla**.
- **Light ist eine offene Aufgabe für Mitmachende** (15.12.): Wir kaufen kein weiteres Board und bauen Light nicht
  selbst. Wer sie will, findet in Abschnitt 3 und 3.4 alles für einen Pull-Request. Die API v1 (Abschnitt 4) ist fertig
  und gilt für beide Varianten.

## 1. Ziel

Wer nur die Software will, flasht ein günstiges Entwicklerboard, stellt es in die Nähe des Napfs und hat Web-App,
Kalorien, Füllziel, Gesundheit und Home Assistant, ohne 3D-Druck und Display. Die Vollversion „Milow“ mit Display
und Augen bleibt, wie sie ist.

## 2. Was es schon gibt

| Teil | Stand | Light braucht |
|---|---|---|
| Funk zum Napf (802.15.4), Koppeln, Tara, Ziele | läuft ohne Display | nichts |
| Web-App (im Board eingebettet) | läuft ohne Display | nichts |
| MQTT-Discovery für Home Assistant | läuft | nichts |
| Kalorien, Füllziel, Gesundheit, Klo, Tagebuch (SD) | läuft | nichts |
| Web-Wächter, Update per WLAN mit Rückfall | läuft | nichts |
| WLAN einrichten | langes Drücken am Display | BOOT-Taste |
| Napf koppeln | Display oder BOOT kurz | BOOT kurz (gibt es schon) |
| Chip anlernen | **nur am Display** | neue Schnittstelle, Knopf in der App |
| App an/aus, Display drehen | nur Display | entfällt |
| Augen, Display | Display | entfällt, dafür Status-LED |

Die Firmware hängt nur an drei Stellen am Display: `main.c` (LVGL, Touch), `ui_hub.c` und `board.c`.

## 3. Light-Firmware

### 3.1 Bau

- Neue Kconfig-Option `APP_HEADLESS`. Damit fallen LVGL, Display, Touch, Augen und die Display-Oberfläche weg.
- Je Board eine eigene Vorgabe: `sdkconfig.defaults.light_c6`, `sdkconfig.defaults.light_c5`.
- Zielboards: **ESP32-C6-DevKitC-1 (8 MB)** und **ESP32-C5-DevKitC-1 (8 MB)**. Mit 8 MB Flash bleibt die
  Partitionstabelle gleich, Update und Rückfall funktionieren wie bei Milow.
- Erwartung: Ohne LVGL und Display-Puffer sind etwa **100 KB RAM mehr frei** und die Firmware ist rund 0,7 MB kleiner.
  Das wird nach dem ersten Bau gemessen, nicht geschätzt.
- Release-Dateien: `opencatfeed-light-c6-X.Y.Z-komplett.bin` und `opencatfeed-light-c5-X.Y.Z-komplett.bin`.

### 3.2 Bedienung ohne Display

| Aktion | Light |
|---|---|
| Erster Start ohne WLAN | Einrichtungs-WLAN wie heute, Einrichtungsseite im Browser |
| BOOT kurz | Napf koppeln (120 s) |
| BOOT 5 s gedrückt | WLAN-Daten vergessen, Einrichtungs-WLAN startet |
| Chip anlernen | Web-App → Tier → „Chip anlernen“ (neu: `POST /api/learn`) |
| Status | Board-LED: blau = Einrichtung, grün = verbunden, gelb blinkend = Napf koppeln, rot = Napf offline |

### 3.3 Gehäuse

Kein eigenes Gehäuse. Die README nennt nur die Anforderungen: Abstand zum Napf höchstens 3–5 m, kein Metallgehäuse,
USB-Netzteil 5 V / 1 A, BOOT-Taste erreichbar.

### 3.4 Was ein Pull-Request für Light mitbringen sollte

Light ist bewusst als Beitrag gedacht. Ein PR wird gern angenommen, wenn er:

1. die Kconfig-Option `APP_HEADLESS` einführt und `main.c`, `ui_hub.c` und `board.c` sauber ausklammert (Milow muss
   unverändert bauen und alle Tests bestehen: `tools/run_tests.sh`),
2. `sdkconfig.defaults.light_c6` bzw. `…_c5` und eine Board-Datei für Pins (BOOT-Taste, LED) mitbringt,
3. BOOT kurz = koppeln, BOOT 5 s = `net_open_setup_and_restart()` + `web_token_clear()` umsetzt,
4. `OCF_VARIANT` auf `"light-c6"` / `"light-c5"` setzt (zu sehen in `/api/info`),
5. den Funktest am echten Napf belegt: koppeln, Mahlzeit, Tara, Zielgewicht, Update per WLAN mit Rückfall, und
   `/api/storage` nach 24 h (Speicher, `wifi_rssi`, `wifi_drops`),
6. die README um „Light bauen“ ergänzt (Board, Flashen, Einrichten).

## 4. Schnittstelle für eine Integration (API v1)

Die Web-API wird für fremde Programme festgezurrt. Die Änderungen gelten für Milow **und** Light.

1. **Version:** `GET /api/info` → `{api: 1, fw, variant: "milow" | "light-c5" | "light-c6", id, name}`. Die Integration
   prüft `api` und meldet eine zu alte Firmware verständlich.
2. **Zugangsschutz:** Ein Token (32 Zeichen, zufällig) schützt alle **schreibenden** Anfragen, sobald er eingeschaltet
   ist. Ab Werk ist er aus, damit bestehende Installationen weiterlaufen. Die Web-App zeigt ihn unter
   Einstellungen → Home Assistant; die Integration fragt ihn bei der Einrichtung ab. Lesen bleibt im Heimnetz offen
   (Entscheidung 15.12.).
3. **Erkennen im Netz:** mDNS-Dienst `_openpetfeed._tcp` mit `id`, `variant` und `api` im TXT-Eintrag. Home
   Assistant findet den Napf-Hub darüber von selbst (Zeroconf).
   **Gemessen 15.12.2026:** mDNS war auf dem Napf-Hub nie aktiv (startet nach der IP-Vergabe und verpasst sie).
   Eingeschaltet kündigte er sich an, beantwortete aber keine Anfragen. Eine Bremse durch mDNS ließ sich **nicht**
   belegen: Die gleichzeitig gemessene Langsamkeit (3 s je Verbindung) zeigte auch 1.11.0 – es war die Funkstrecke.
   Erkennung deshalb vorerst über **DHCP** (Home Assistant sieht die DHCP-Anfrage mit Hostname `opencatfeed`),
   manuelle IP als Ausweg; mDNS prüfen wir mit Light noch einmal sauber (A/B mit Wiederholung).
4. **Änderungen ohne ständiges Abfragen:** Die Integration fragt `GET /api/state` alle 10 s und lädt den Rest nur, wenn
   sich `v` geändert hat. Ein Ereignis-Strom (Server-Sent Events) kommt erst, wenn das Abfragen nicht reicht. Er kostet
   RAM, und RAM ist bei Milow knapp.
5. **Neu:** `POST /api/learn` (Chip anlernen), `POST /api/wifi/reset` (nur mit Token).

## 5. HACS-Integration „OpenPetFeed“ (`openpetfeed`)

- **Im selben Repo** wie die Firmware (Maintainer, 15.12.): `custom_components/openpetfeed` und `hacs.json`; HACS nutzt den
  GitHub-Spiegel `ElektroGandhi/OpenPetFeed`.
- Aufbau nach den Regeln von Home Assistant: Einrichtung per Klick (Config Flow), Zeroconf-Erkennung, manuelle IP als
  Ausweg, ein DataUpdateCoordinator, Übersetzungen Deutsch und Englisch, Diagnose-Daten ohne Token.
- **Geräte und Entitäten** wie heute bei MQTT: je Napf (Gewichte, Ziele, Klappe, Batterie, Kalorien heute) und je
  Tier (Gewicht, Idealgewicht, Tagesziel, Klo, Medikamente, Profil).
- **Aktionen:** `openpetfeed.tare`, `openpetfeed.set_target`, `openpetfeed.fill_target` (an/aus, Dose),
  `openpetfeed.med_given`, `openpetfeed.litter_visit`, `openpetfeed.diary_note`.
- **Klo-Anbindung eingebaut:** In den Optionen wählt man je Tier die Entitäten eines Katzenklos („letzte Benutzung“,
  „Gewicht“, optional „Aufenthaltszeit“). Die Integration schickt Besuche und nachgelieferte Gewichte an den Napf-Hub.
  Das ersetzt die Automation, die heute bei Milow läuft, und funktioniert mit jedem Klo, das solche Sensoren hat,
  nicht nur mit Neakasa.
- **Doppelte Geräte vermeiden:** Ist die Integration eingerichtet, schaltet der Napf-Hub die MQTT-Discovery auf Wunsch ab.
- **Prüfung:** `hassfest` und die HACS-Prüfung als GitHub-Action; Tests mit `pytest-homeassistant-custom-component`
  gegen den Board-Mock (`tools/webtest/mock_board.py`).

## 6. Reihenfolge

| Schritt | Inhalt | Ergebnis |
|---|---|---|
| 1 | API v1: `/api/info`, Token, `/api/learn`, `/api/wifi/reset` (mDNS verworfen, DHCP-Erkennung) | Firmware 1.12, App 3.7 |
| 2 | Light C6 – **offen für Beiträge** (Abschnitt 3.4) | PR von außen |
| 3 | Light C5 – **offen für Beiträge** (Abschnitt 3.4) | PR von außen |
| 4 | HACS-Integration: Grundgerüst, Entitäten, Aktionen, Klo-Anbindung, Tests | erledigt: 3.8.0 (15.12.2026) |
| 5 | README: HACS-Anleitung; Hinweis „Light gesucht“ unter Mitmachen | Doku |

Erledigt: Schritt 1 (3.7.0 / Firmware 1.12.0, 15.12.2026). Chip anlernen aus der App gibt es damit schon für Milow.

## 7. Offene Fragen

Keine. Light wartet auf einen Beitrag mit eigenem Board.
