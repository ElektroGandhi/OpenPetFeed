# Schnittstellen

Alles läuft lokal im eigenen WLAN, ohne Cloud. **Es gibt keine Anmeldung:** wer im selben WLAN ist, kann die
Werte lesen und Tara/Zielgewicht/Einstellungen ändern. OpenCatFeed gehört deshalb nur ins eigene (Heim-)WLAN,
nicht in ein offenes Gäste- oder Firmennetz, und der HTTP-Port darf nicht ins Internet weitergeleitet werden.

Adresse: `http://opencatfeed.local` (mDNS) oder die IP-Adresse, die das Display auf der Hub-Seite zeigt.

## HTTP

Antworten sind JSON (`Cache-Control: no-store`), Gewichte in Gramm mit einer Nachkommastelle, nach der Tara,
nie negativ. Zeiten sind Unix-Sekunden (UTC).

**Mehrere Näpfe (seit Firmware 1.4.0):** bis zu 4 Näpfe, Nummer `dev` 0…3 (0 = der bisherige Napf). Alles, was einen
Napf betrifft, nimmt `?dev=N` in der Adresse oder `"dev": N` im JSON; ohne Angabe gilt der erste gekoppelte Napf
(abwärtskompatibel). `/api/events` liefert alle Näpfe, jeder Eintrag mit `dev`.

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/state?dev=N` | `dev, devs: [{dev, name, species, online}]` (alle gekoppelten Näpfe), `pairing` (Sekunden, 0 = aus), `kcal_today, kcal_known` (Futter aller heutigen Mahlzeiten bekannt), `kcal_goal`, dazu für den Napf `dev`: `paired, online, decoded, need_restart, battery_v, fw` (Napf-Firmware), `bowls` (1/2), `left_g, right_g, target_l, target_r, lid_open, close_delay` (`fast/normal/slow/unknown`), `tare_acks, now, version` (Hub-Firmware). Bei einer großen Schale (`bowls` 1) steht das Gesamtgewicht in `left_g`, `right_g` ist 0 |
| GET | `/api/events?limit=N` | Verlauf aller Näpfe, neueste zuerst (Standard 3000): `[{t, dev, action, secs, l_from, l_to, r_from, r_to, chip, big}]` – `action` 1 Katze, 2 fremde Katze, 5 von Hand; `chip` (14 Hex-Ziffern), wenn der Napf eine Chipnummer gemeldet hat (Einträge ab 23.11.2026); `big: 1` im Modus „eine große Schale“ |
| POST | `/api/tare` | `{}` → `{ok, tare_acks}`; erledigt, sobald `tare_acks` in `/api/state` größer ist (der Napf bestätigt beim nächsten Kontakt, ~5–10 s) |
| POST | `/api/target` | `{bowl: 0\|1, grams: 0…500}` → `{ok}` |
| POST | `/api/close_delay` | `{mode: "fast"\|"normal"\|"slow"}` → `{ok}` (Klappe schließt sofort / nach 4 s / nach 20 s) |
| POST | `/api/bowls` | `{bowls: 1\|2}` → `{ok}`; 1 = eine große Schale auf beiden Wiegezellen. Danach die leere Schale neu tarieren |
| GET | `/api/settings` | `{brightness 5…100, night_on, night_from "HH:MM", night_to, wet_l, wet_r, sd_archive, ota_allowed}` |
| POST | `/api/settings` | beliebige Teilmenge davon → alle Einstellungen |
| GET | `/api/cat?dev=N` | Tier am Napf: `{dev, name, photo, thumb, v, jpg_max, species ("cat"/"dog"), weight_g, factor_pct, goal_set (0 = berechnet), goal (kcal/Tag), food: [[links], [rechts]]}` – je Schale die Futterwechsel `{since, kcal (je 100 g), name}`, älteste zuerst; `v` ändert sich bei jeder Änderung (bleibt über Neustarts) |
| POST | `/api/cat?dev=N` | beliebige Teilmenge: `{name}` (UTF-8, höchstens 48 Byte, keine Steuerzeichen), `{species, weight_g (≤ 65 000), factor_pct (40…250), goal_set (0…9000)}`, `{food: {bowl 0\|1, kcal 0…900, name (≤ 39 Byte), since?}}` (ohne `since`: ab jetzt; ein Wechsel innerhalb von 10 min ersetzt den letzten) → wie GET |
| POST | `/api/pair` | `{seconds: 0…600}` (Standard 120) – Koppeln eines weiteren Napfs öffnen → `{ok, pairing}` |
| POST | `/api/forget` | `{dev}` – Napf entkoppeln; Name, Foto, Tierprofil und Futter werden gelöscht, der Verlauf bleibt |
| GET | `/futter.json` | Futterdatenbank (Hund und Katze, Open Pet Food Facts, ODbL): `{quelle, lizenz, futter: [{n, m, a, t, k, s, c, de}]}` – siehe `tools/futter/futter_bauen.py` |
| GET | `/api/photo?dev=N` | JPEG (404, wenn keins). Alle Foto-Aufrufe nehmen `?dev=N` |
| POST | `/api/photo?kind=jpg` | Rohdaten JPEG, höchstens `jpg_max` (40 KB bei 128 KB `photo`) → wie `GET /api/cat` |
| POST | `/api/photo?kind=thumb` | 96×96 RGB565, big-endian, genau 18 432 Byte (Vorschaubild fürs Display) |
| DELETE | `/api/photo` | Foto (JPEG und Vorschaubild) entfernen → wie `GET /api/cat` |
| GET | `/api/chips` | `[{chip, name}]` – Namen für Chipnummern. Sobald ein Chip einen Namen hat, zählen Einträge mit anderen Chips als fremde Katze (nicht in Statistik, „letzte Mahlzeit“ und MQTT) |
| POST | `/api/chips` | `{chip: "14 Hex-Ziffern", name}` (höchstens 24 Byte), `name: ""` entfernt den Namen → wie GET |
| GET | `/api/storage` | `{sd, sd_total_mb, sd_free_mb, sd_error, archive_on, archive_active, archived, pending, flash_records, flash_capacity, version, build, ota_allowed}` – SD-Karte, Verlaufs-Archiv, Firmware. `build` ändert sich mit jedem Bau (daran erkennt die App ein gelungenes Update) |
| POST | `/api/update` | Rohdaten `opencatfeed.bin` → `{ok, error}`; nur wenn `ota_allowed`. Bei `ok` startet das Board in die neue Version |
| GET | `/api/log` | letzte Hub-Meldungen (Diagnose) |
| POST | `/api/get` | `{type[, sub]}` – den Napf nach einem Nachrichtentyp fragen (Diagnose) |
| GET/POST | `/wifi` | WLAN-Seite (Formular `ssid`, `pass`); speichert und startet neu |
| GET/POST | `/mqtt` | Home-Assistant-Seite (Formular `uri`, `user`, `pass`); das Passwort wird nie angezeigt, leer lassen = unverändert |
| GET | `/` | Web-App; über das Setup-WLAN die WLAN-Seite |

Fehler: `400` mit kurzem Text (z. B. Name zu lang, Foto falsches Format), `500` bei Flash-Fehlern. Zu lange
Formulareingaben werden abgelehnt, nicht abgeschnitten.

Beispiel:
```sh
curl -s http://opencatfeed.local/api/state
curl -s -X POST -d '{"bowl":0,"grams":40}' http://opencatfeed.local/api/target
curl -s --data-binary @firmware/opencatfeed.bin http://opencatfeed.local/api/update
```

## Firmware-Update ohne USB

- **Über WLAN:** Web-App → Napf → Firmware → „Firmware-Datei wählen“, oder `POST /api/update` (siehe oben).
  Abschaltbar mit dem Schalter „Updates über WLAN“ (`ota_allowed`).
- **Über die SD-Karte:** `opencatfeed.bin` ins Hauptverzeichnis der microSD-Karte (FAT32) legen und neu starten. Die
  Datei wird installiert und danach in `opencatfeed.bin.installiert` umbenannt (bei Fehler `.fehler`).
- **Rückfall:** Eine neue Version bestätigt sich selbst, sobald sie 30 s läuft und das WLAN verbunden ist. Schafft
  sie das nicht innerhalb von 5 Minuten oder stürzt sie ab, startet das Board wieder die vorherige Version.

## Home Assistant (MQTT)

Broker unter `http://opencatfeed.local/mqtt` eintragen (`mqtt://host:1883`, ohne TLS). Das Gerät meldet sich über
MQTT-Discovery (`homeassistant/…`) als **OpenCatFeed** an. `<id>` sind die letzten drei Byte der MAC-Adresse.
Napf 1 benutzt die Topics unten (wie vor 1.4.0); Napf 2–4 sind eigene Geräte mit `opencatfeed/<id>/n2/…` usw. und
Kennungen `opencatfeed_<id>_n2_…`. Ein entkoppelter Napf verschwindet aus Home Assistant (leere Konfiguration).

| Topic | Inhalt |
|---|---|
| `opencatfeed/<id>/status` | `online` / `offline` (Last Will), retained |
| `opencatfeed/<id>/state` | JSON, retained, bei Änderung und alle 5 min: `online, left_g, right_g, target_l, target_r, battery_v, lid_open, cat_present`, nach der ersten Mahlzeit auch `last_meal_g, last_meal_secs, last_meal_iso`, mit eingetragenem Futter `kcal_today, kcal_goal_pct, last_meal_kcal` |
| `opencatfeed/<id>/meal` | JSON je Mahlzeit des eigenen Tiers: `t, secs, eaten_g, eaten_l, eaten_r`, dazu `chip`, wenn der Napf eine Chipnummer gemeldet hat, und `kcal`, wenn das Futter beider Schalen bekannt ist |
| `opencatfeed/<id>/cmd/tare` | `PRESS` → Tara |
| `opencatfeed/<id>/cmd/target_l`, `…/target_r` | Zahl 0…500 → Zielgewicht |

Entitäten: Napf links/rechts (g), Batterie (V), Letzte Mahlzeit (g), Fressdauer (s), Zeit der letzten Mahlzeit,
Klappe, Katze am Napf (bei einem Hund: Hund am Napf), Napf verbunden, Tara (Knopf), Zielgewicht links/rechts (Zahl),
Kalorien heute (kcal), Kalorienziel erreicht (%), Kalorien letzte Mahlzeit (kcal).

**Kalorien:** Jede Mahlzeit zählt mit dem Futter, das zu ihrer Zeit in der Schale war (kcal je 100 g × gefressene
Gramm). Tagesziel: von Hand oder 70 × kg^0,75 × Faktor (Ruhebedarf nach NRC 2006). Board und App rechnen gleich
(Test: `tools/test_kcal.sh`).

**Mahlzeit** heißt überall (Display, App, Home Assistant): die Katze hat die Klappe geschlossen (Aktion 1 oder 2)
und aus beiden Schalen zusammen mindestens 1 g gefressen; gezählt wird nur, was weniger geworden ist (bei einer
großen Schale: die Summe beider Wiegezellen). Nachfüllen von Hand ist keine Mahlzeit. Hat ein Chip einen Namen,
zählen Besuche mit anderen Chips nicht mit.

**Lieblingsschale** ist die Schale, die nach dem Befüllen im Schnitt am schnellsten leer gefressen wird (Display,
App und Statistik rechnen gleich, Test: `tools/test_catstats.sh`).

## Speicher im Flash

| Bereich | Inhalt |
|---|---|
| NVS `hub` | Kopplung, letzter Zustand, Tara, Zähler |
| NVS `net` | WLAN-Name/Passwort, Passwort des Setup-WLANs (`setup_pw`, beim ersten Start zufällig erzeugt) |
| NVS `ui` | Bilddrehung, Display-Einstellungen |
| NVS `cat`, `mqtt` | Namen (`name` = Tier 1, `name1`…`name3`) und Versionszähler / MQTT-Broker, Benutzer, Passwort |
| NVS `pets` (`p0`…`p3`) | je Napf: Art, Gewicht, Faktor, Tagesziel, je Schale bis zu 6 Futterwechsel mit Zeit, kcal/100 g und Name |
| NVS `cat`/`chips` | Namen für Chipnummern |
| `otadata` (0x10000), `ota_0` (0x20000, 2,9 MB), `ota_1` (0x310000, 3 MB) | zwei Programmbereiche: einer läuft, der andere nimmt das Update auf |
| Partition `catlog` (0x610000, 1 MB) | Verlauf, Ringspeicher aus 32-Byte-Einträgen mit Prüfsumme, Chipnummer und Napf-Nummer (~32 000 Ereignisse) |
| Partition `photo` (0x710000, 128 KB) | 2 Kopf-Sektoren, je 2 Plätze für das 96×96-Vorschaubild und das JPEG (A/B, stromausfallsicher). Die Größe der JPEG-Plätze richtet sich nach der Partition (128 KB → 40 KB) |
| Flash 0x730000…0x7F0000 (3 × 256 KB) | Fotos von Tier 2–4 (`pet1`…`pet3`), Aufbau wie `photo`. Nicht in der Partitionstabelle: die Firmware meldet die Bereiche beim Start selbst an (`esp_partition_register_external`), damit das Update auf 1.4.0 ohne USB geht |
| microSD (optional, FAT32) | `opencatfeed/history.bin`: Archiv des ganzen Verlaufs, wenn „Verlauf auf SD-Karte sichern“ an ist |

Firmware-Updates (ohne `erase-flash`) lassen NVS, Verlauf und Foto unangetastet. Ein Update über WLAN oder SD-Karte
ändert die Partitionstabelle nie; dafür einmal per USB flashen (siehe README).
