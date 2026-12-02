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

**Tiere und Näpfe getrennt (seit Firmware 1.5.0):** bis zu 4 Tiere, Nummer `pet` 0…3 (0 = das bisherige Tier); ein
Tier gibt es, sobald es einen Namen hat. Jedes Tier hat seine Chipnummer(n). Eine Mahlzeit gehört dem Tier ihres
Chips, egal an welchem Napf. Ohne Chip (Einträge vor dem 23.11.2026, Chip nicht gelesen) gehört sie dem einzigen
Tier, wenn es genau eins gibt, sonst niemandem; ein Chip ohne Tier ist ein fremdes Tier. Das Futter hängt an der
Schale eines Napfs (mehrere Tiere können am selben Napf fressen) und hat einen Verlauf mit Zeit, damit jede
Mahlzeit mit dem Futter zählt, das damals in der Schale war.
**Kalorien-Tracking** ist ein Schalter (`kcal_on` in `/api/settings`, ab Werk aus). Aus: keine Futterauswahl, keine
Kalorien in App, Display und Home Assistant; Futter und Profile bleiben gespeichert.

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/state?dev=N` | `dev, devs: [{dev, online, pets: [N…]}]` (alle gekoppelten Näpfe mit den Tieren, die dort in den letzten 14 Tagen gefressen haben), `pets: [{pet, name, species, photo, g_today, meals_today, last_t, last_dev}]` (alle Tiere, heute; mit `kcal_on` auch `kcal_today, kcal_known, kcal_goal`), `kcal_on`, `v` (ändert sich bei jeder Änderung von Namen, Fotos, Profilen, Futter, „Meinen Sorten“ oder Chips), `pairing` (Sekunden, 0 = aus), mit `kcal_on` für den Napf `dev`: `kcal_today, kcal_known` (alle eigenen Tiere zusammen; `kcal_known`: Futter aller heutigen Mahlzeiten bekannt), dazu für den Napf `dev`: `paired, online, decoded, need_restart, battery_v, fw` (Napf-Firmware), `bowls` (1/2), `left_g, right_g, target_l, target_r, lid_open, close_delay` (`fast/normal/slow/unknown`), `tare_acks, now, version` (Hub-Firmware). Bei einer großen Schale (`bowls` 1) steht das Gesamtgewicht in `left_g`, `right_g` ist 0 |
| GET | `/api/events?limit=N` | Verlauf aller Näpfe, neueste zuerst (Standard 3000): `[{t, dev, pet (Tier nach den Regeln oben, -1 = fremd/unbekannt), action, secs, l_from, l_to, r_from, r_to, chip, big}]` – `action` 1 Katze, 2 fremde Katze, 5 von Hand; `chip` (14 Hex-Ziffern), wenn der Napf eine Chipnummer gemeldet hat (Einträge ab 23.11.2026); `big: 1` im Modus „eine große Schale“ |
| POST | `/api/tare` | `{}` → `{ok, tare_acks}`; erledigt, sobald `tare_acks` in `/api/state` größer ist (der Napf bestätigt beim nächsten Kontakt, ~5–10 s) |
| POST | `/api/target` | `{bowl: 0\|1, grams: 0…500}` → `{ok}` |
| POST | `/api/close_delay` | `{mode: "fast"\|"normal"\|"slow"}` → `{ok}` (Klappe schließt sofort / nach 4 s / nach 20 s) |
| POST | `/api/bowls` | `{bowls: 1\|2}` → `{ok}`; 1 = eine große Schale auf beiden Wiegezellen. Danach die leere Schale neu tarieren |
| GET | `/api/settings` | `{brightness 5…100, night_on, night_from "HH:MM", night_to, wet_l, wet_r, sd_archive, ota_allowed, kcal_on}` |
| POST | `/api/settings` | beliebige Teilmenge davon → alle Einstellungen |
| GET | `/api/cat?pet=N` | Tier: `{pet, name, photo, thumb, v, jpg_max, species ("cat"/"dog"), weight_g, factor_pct, goal_set (0 = berechnet), goal (kcal/Tag), chips: ["14 Hex-Ziffern", …]}`; `v` ändert sich bei jeder Änderung |
| POST | `/api/cat?pet=N` | beliebige Teilmenge: `{name}` (UTF-8, höchstens 48 Byte, keine Steuerzeichen), `{species, weight_g (≤ 65 000), factor_pct (40…250), goal_set (0…9000)}`. `{pet: -1, name, …}` legt ein neues Tier auf dem ersten freien Platz an (400, wenn alle 4 belegt); ohne `name` oder mit leerem `name` heißt ein Hund „Aayla“, eine Katze „Milow“ (ist der Name vergeben: „Milow 2“ usw.; seit 1.6.0) → wie GET |
| POST | `/api/pet/delete` | `{pet}` – Tier löschen: Name, Foto, Profil und seine Chips; der Verlauf bleibt (seine Mahlzeiten zählen dann als fremd) → `{ok}` |
| GET | `/api/food?dev=N` | Futter des Napfs: `{dev, v, food: [[links], [rechts]]}` – je Schale bis zu 10 Futterwechsel `{since, kcal (je 100 g), name}`, älteste zuerst. Vor dem ersten Eintrag gilt das erste Futter |
| POST | `/api/food?dev=N` | `{bowl 0\|1, kcal 0…900, name (≤ 39 Byte), since?}` – neues Futter ab `since` (ohne: ab jetzt), wird nach Zeit einsortiert; ein Eintrag innerhalb von 10 min wird ersetzt (Korrektur); voll: der älteste fällt weg. `{bowl, delete: since}` entfernt einen falschen Eintrag → wie GET |
| POST | `/api/pair` | `{seconds: 0…600}` (Standard 120) – Koppeln eines weiteren Napfs öffnen → `{ok, pairing}` |
| POST | `/api/forget` | `{dev}` – Napf entkoppeln; sein Futter wird gelöscht, die Tiere und der Verlauf bleiben |
| GET | `/api/sorts` | Liste „Meine Sorten“ (seit 1.6.0): `{v, max: 16, sorts: [{name, kcal}]}` in der Reihenfolge des Speicherns. Der erste Start von 1.6.0 füllt die Liste aus den Futterlisten der Näpfe (neueste zuerst; ohne Richtwerte, Mischungen und Futter ohne kcal) |
| POST | `/api/sorts` | `{name (≤ 39 Byte), kcal 0,1…900}` speichert (gleicher Name: neue kcal), `{delete: name}` löscht → wie GET; 400, wenn ungültig oder alle 16 Plätze belegt. Der Futterverlauf der Näpfe hat eigene Kopien: Ändern oder Löschen einer Sorte wirkt sich nicht auf alte Mahlzeiten aus. Eine Mischung trägt die App als normales Futter ein (`name` „Mix: A 60 % + B 40 %“, kcal nach Gewichtsanteil) |
| GET | `/api/photo?pet=N` | JPEG (404, wenn keins). Alle Foto-Aufrufe nehmen `?pet=N` |
| POST | `/api/photo?kind=jpg` | Rohdaten JPEG, höchstens `jpg_max` (40 KB bei 128 KB `photo`) → wie `GET /api/cat` |
| POST | `/api/photo?kind=thumb` | 96×96 RGB565, big-endian, genau 18 432 Byte (Vorschaubild fürs Display) |
| DELETE | `/api/photo` | Foto (JPEG und Vorschaubild) entfernen → wie `GET /api/cat` |
| GET | `/api/chips` | `[{chip, name, pet}]` – bekannte Chips mit ihrem Tier (`name` = Name des Tiers). Sobald ein Chip bekannt ist, zählen Einträge mit anderen Chips als fremdes Tier (nicht in Statistik, „letzte Mahlzeit“, Kalorien und MQTT) |
| POST | `/api/chips` | `{chip: "14 Hex-Ziffern", pet: N}` ordnet den Chip einem Tier zu, `pet: -1` vergisst ihn → wie GET. Alt (vor 1.5.0): `{chip, name}` |
| GET | `/api/storage` | `{sd, sd_total_mb, sd_free_mb, sd_error, archive_on, archive_active, archived, pending, flash_records, flash_capacity, version, build, heap_free, heap_min, heap_block, heap_low, ota_allowed}` – SD-Karte, Verlaufs-Archiv, Firmware. Arbeitsspeicher in Bytes: frei, Tiefstwert seit dem Start, größter freier Block; `heap_low` (seit 1.5.1) = `{min, block, up_s, at, what, below16k, block_min}`: Tiefstwert, Sekunden nach dem Start, Unixzeit (0 = Uhr noch nicht gestellt), was da lief (z. B. `web /api/events, mqtt`; `start` = erste Minute nach dem Start mit WLAN- und MQTT-Aufbau; `-` = WLAN, Funk oder Display), wie oft weniger als 16 KB frei waren (Prüfung alle 100 ms), kleinster größter Block. `build` ändert sich mit jedem Bau (daran erkennt die App ein gelungenes Update) |
| POST | `/api/update` | Rohdaten `opencatfeed.bin` → `{ok, error}`; nur wenn `ota_allowed`. Bei `ok` startet das Board in die neue Version |
| GET | `/api/log` | letzte Hub-Meldungen (Diagnose) |
| POST | `/api/get` | `{type[, sub]}` – den Napf nach einem Nachrichtentyp fragen (Diagnose) |
| GET/POST | `/wifi` | WLAN-Seite (Formular `ssid`, `pass`); speichert und startet neu |
| GET/POST | `/mqtt` | Home-Assistant-Seite (Formular `uri`, `user`, `pass`); das Passwort wird nie angezeigt, leer lassen = unverändert |
| GET | `/` | Web-App; über das Setup-WLAN die WLAN-Seite |
| GET | `/manifest.webmanifest`, `/icon-180.png`, `/icon-512.png` | Homescreen-App |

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
**Seit 1.5.0 ist jedes Tier ein eigenes Gerät**, benannt wie das Tier (Entitäten z. B. `sensor.milow_kalorien_heute`),
Topic `opencatfeed/<id>/tier1/state` usw., Kennungen `opencatfeed_<id>_tier1_…`. Ein gelöschtes Tier verschwindet.
Ist das Kalorien-Tracking aus, entfernt das Board alle Kalorien-Entitäten (leere Konfiguration) und meldet keine kcal.

| Topic | Inhalt |
|---|---|
| `opencatfeed/<id>/status` | `online` / `offline` (Last Will), retained |
| `opencatfeed/<id>/state` | JSON, retained, bei Änderung und alle 5 min: `online, left_g, right_g, target_l, target_r, battery_v, lid_open, cat_present`, nach der ersten Mahlzeit auch `last_meal_g, last_meal_secs, last_meal_iso`, mit Kalorien-Tracking und bekanntem Futter `kcal_today` (alle eigenen Tiere an diesem Napf) und `last_meal_kcal` |
| `opencatfeed/<id>/tier<N>/state` | JSON je Tier, retained: `g_today, meals_today, last_meal_iso, last_feeder` (Napf 1…4), mit Kalorien-Tracking `kcal_goal`, bei bekanntem Futter `kcal_today, kcal_goal_pct` |
| `opencatfeed/<id>/meal` | JSON je Mahlzeit (kein fremdes Tier): `t, secs, eaten_g, eaten_l, eaten_r`, dazu `chip`, wenn der Napf eine Chipnummer gemeldet hat, `pet` (1…4) und `pet_name`, wenn die Mahlzeit einem Tier gehört, und mit Kalorien-Tracking `kcal`, wenn das Futter beider Schalen bekannt ist |
| `opencatfeed/<id>/cmd/tare` | `PRESS` → Tara |
| `opencatfeed/<id>/cmd/target_l`, `…/target_r` | Zahl 0…500 → Zielgewicht |

Entitäten: Napf links/rechts (g), Batterie (V), Letzte Mahlzeit (g), Fressdauer (s), Zeit der letzten Mahlzeit,
Klappe, Katze am Napf (fressen dort nur Hunde: Hund am Napf), Napf verbunden, Tara (Knopf), Zielgewicht links/rechts
(Zahl), mit Kalorien-Tracking Kalorien heute (kcal) und Kalorien letzte Mahlzeit (kcal). Je Tier: Gefressen heute (g),
Mahlzeiten heute, Letzte Mahlzeit (Zeit), Letzter Napf, mit Kalorien-Tracking Kalorien heute, Tagesziel (kcal),
Kalorienziel erreicht (%). Das Tagesziel gehört seit 1.5.0 zum Tier, nicht mehr zum Napf.

**Kalorien:** Jede Mahlzeit zählt für das Tier ihres Chips mit dem Futter, das zu ihrer Zeit in der Schale **dieses
Napfs** war (kcal je 100 g × gefressene Gramm). Tagesziel: von Hand oder 70 × kg^0,75 × Faktor (Ruhebedarf nach NRC 2006). Board und App rechnen gleich
(Test: `tools/test_kcal.sh`).

**Mahlzeit** heißt überall (Display, App, Home Assistant): die Katze hat die Klappe geschlossen (Aktion 1 oder 2)
und aus beiden Schalen zusammen mindestens 1 g gefressen; gezählt wird nur, was weniger geworden ist (bei einer
großen Schale: die Summe beider Wiegezellen). Nachfüllen von Hand ist keine Mahlzeit. Ist ein Chip bekannt, zählen
Besuche mit unbekannten Chips (fremde Tiere) nicht mit.

**Lieblingsschale** ist die Schale, die nach dem Befüllen im Schnitt am schnellsten leer gefressen wird (Display,
App und Statistik rechnen gleich, Test: `tools/test_catstats.sh`).

## Speicher im Flash

| Bereich | Inhalt |
|---|---|
| NVS `hub` | Kopplung, letzter Zustand, Tara, Zähler |
| NVS `net` | WLAN-Name/Passwort, Passwort des Setup-WLANs (`setup_pw`, beim ersten Start zufällig erzeugt), Merker `setup` und `offline` |
| NVS `ui` | Bilddrehung, Display-Einstellungen (seit 1.5.0 unter `set4`; `set` bleibt für einen Rückfall auf 1.4.x) |
| NVS `cat`, `mqtt` | Namen (`name` = Tier 1, `name1`…`name3`) und Versionszähler / MQTT-Broker, Benutzer, Passwort |
| NVS `pets` (`t0`…`t3`, `f0`…`f3`, `sorts`, `m0`…`m3`) | je Tier: Art, Gewicht, Faktor, Tagesziel; je Napf und Schale bis zu 10 Futterwechsel mit Zeit, kcal/100 g und Name; `sorts`: „Meine Sorten“ (seit 1.6.0, 16 × kcal × 10 und Name). Firmware 1.4.x hatte Tier und Futter in `p0`…`p3` (Tier N = Napf N); 1.5.0 übernimmt das beim ersten Start und erneut, wenn 1.4.x es nach einem Rückfall geändert hat (Prüfsumme in `m0`…`m3`), und lässt `p0`…`p3` stehen, damit ein Rückfall auf 1.4.x nichts verliert |
| NVS `cat`/`chips`, `cat`/`chippet` | Chipnummern mit Namen und ihr Tier (1.5.0 ordnet vorhandene Chips beim ersten Start zu: Name = Tiername, sonst das einzige Tier) |
| `otadata` (0x10000), `ota_0` (0x20000, 2,9 MB), `ota_1` (0x310000, 3 MB) | zwei Programmbereiche: einer läuft, der andere nimmt das Update auf |
| Partition `catlog` (0x610000, 1 MB) | Verlauf, Ringspeicher aus 32-Byte-Einträgen mit Prüfsumme, Chipnummer und Napf-Nummer (~32 000 Ereignisse) |
| Partition `photo` (0x710000, 128 KB) | 2 Kopf-Sektoren, je 2 Plätze für das 96×96-Vorschaubild und das JPEG (A/B, stromausfallsicher). Die Größe der JPEG-Plätze richtet sich nach der Partition (128 KB → 40 KB) |
| Flash 0x730000…0x7F0000 (3 × 256 KB) | Fotos von Tier 2–4 (`pet1`…`pet3`), Aufbau wie `photo`. Nicht in der Partitionstabelle: die Firmware meldet die Bereiche beim Start selbst an (`esp_partition_register_external`), damit das Update auf 1.4.0 ohne USB geht |
| microSD (optional, FAT32) | `opencatfeed/history.bin`: Archiv des ganzen Verlaufs, wenn „Verlauf auf SD-Karte sichern“ an ist |

Firmware-Updates (ohne `erase-flash`) lassen NVS, Verlauf und Foto unangetastet. Ein Update über WLAN oder SD-Karte
ändert die Partitionstabelle nie; dafür einmal per USB flashen (siehe README).
