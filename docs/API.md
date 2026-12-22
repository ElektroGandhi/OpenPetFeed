# Schnittstellen

Alles läuft lokal im eigenen WLAN, ohne Cloud. **Ab Werk gibt es keine Anmeldung:** wer im selben WLAN ist, kann die
Werte lesen und Tara/Zielgewicht/Einstellungen ändern. Der Zugangsschutz (`/api/token`, seit 1.12.0) verlangt für
jede ändernde Anfrage einen Schlüssel. OpenCatFeed gehört trotzdem nur ins eigene (Heim-)WLAN, nicht in ein offenes
Gäste- oder Firmennetz, und der HTTP-Port darf nicht ins Internet weitergeleitet werden.

**Fremde Webseiten (seit 1.13.6):** Jede ändernde Anfrage (nicht GET), die einen `Origin`-Kopf trägt, muss von der
eigenen Adresse kommen (`Origin` = `http://` + `Host`), sonst 403 „fremde Herkunft“. So kann eine Webseite, die ein
Handy im WLAN öffnet, weder flashen noch WLAN oder MQTT umstellen (CSRF). Die App selbst, Home Assistant und `curl`
sind nicht betroffen: Browser schicken die eigene Adresse, die anderen gar keinen `Origin`.

**Grenzen (seit 1.13.6):** JSON-Körper höchstens 8 Ebenen tief und mit höchstens 192 Werten, sonst 400; ein Körper muss
innerhalb von 30 s vollständig ankommen.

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
Kalorien in App und Home Assistant (das Display zeigt seit 1.7.0 keine Kalorien mehr); Futter und Profile bleiben
gespeichert.
**Bestandteile** (seit Firmware 1.7.0) heißen in Sorten und Futter `p, f, fi, a, m`: Protein, Fett, Faser, Asche und
Feuchte in % mit einer Nachkommastelle, `null` = unbekannt.

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/state?dev=N` | `dev, devs: [{dev, online, pets: [N…]}]` (alle gekoppelten Näpfe mit den Tieren, die dort in den letzten 14 Tagen gefressen haben), `pets: [{pet, name, species, photo, g_today, meals_today, last_t, last_dev}]` (alle Tiere, heute; mit `kcal_on` auch `kcal_today, kcal_known, kcal_goal`), `kcal_on`, `v` (ändert sich bei jeder Änderung von Namen, Fotos, Profilen, Futter, „Meinen Sorten“ oder Chips, seit 1.7.0 auch bei Zusätzen, Medikamentenplänen, Gaben sowie Klo- und Gewichtstagen), `pairing` (Sekunden, 0 = aus), mit `kcal_on` für den Napf `dev`: `kcal_today, kcal_known` (alle eigenen Tiere zusammen; `kcal_known`: Futter aller heutigen Mahlzeiten bekannt), dazu für den Napf `dev`: `paired, online, decoded, need_restart, battery_v, fw` (Napf-Firmware), `bowls` (1/2), `left_g, right_g, target_l, target_r, lid_open, close_delay` (`fast/normal/slow/unknown`), `tare_acks, now, version` (Hub-Firmware), `app` (seit 1.15.0: Kennung der eingebauten Web-App, gleich dem `ETag` von `/`). Bei einer großen Schale (`bowls` 1) steht das Gesamtgewicht in `left_g`, `right_g` ist 0 |
| GET | `/api/events?limit=N` | Verlauf aller Näpfe, neueste zuerst (Standard und Höchstwert 3000; die App holt seit 3.12.0 nur beim ersten Laden alles, danach `?limit=48`): `[{t, dev, pet (Tier nach den Regeln oben, -1 = fremd/unbekannt), action, secs, l_from, l_to, r_from, r_to, chip, big}]` – `action` 1 Katze, 2 fremde Katze, 5 von Hand; `chip` (14 Hex-Ziffern), wenn der Napf eine Chipnummer gemeldet hat (Einträge ab 23.11.2026); `big: 1` im Modus „eine große Schale“ |
| POST | `/api/tare` | `{}` → `{ok, tare_acks}`; erledigt, sobald `tare_acks` in `/api/state` größer ist (der Napf bestätigt beim nächsten Kontakt, ~5–10 s) |
| POST | `/api/target` | `{bowl: 0\|1, grams: 0…500}` → `{ok}` |
| GET | `/api/info` (seit 1.12.0, API v1) | `{api: 1, fw, variant: "milow"\|"light-c5"\|"light-c6", id, name, token_on}` |
| GET/POST | `/api/token` (seit 1.12.0) | Zugangsschutz. GET `{on, token?}` (den Schlüssel nur für eine Anfrage, die ihn schon trägt). POST `{on: true\|false, renew?: true}` → `{on, token}`. Ist er an, braucht jede Anfrage außer GET `Authorization: Bearer <token>` oder den Cookie `ocf_token`, sonst 401; über das Einrichtungs-WLAN immer erlaubt. Zurücksetzen: WLAN-Einrichtung am Display |
| GET/POST | `/api/learn` (seit 1.12.0) | Chip anlernen: POST `{seconds: 1…120 \| 0}` öffnet/schließt das Fenster; GET `{remaining, last?}` |
| POST | `/api/wifi/reset` (seit 1.12.0) | Neustart ins Einrichtungs-WLAN (gespeichertes WLAN bleibt) |
| – | `/api/events` → `refill` (seit 1.10.4) | nur bei Besuchen, in denen bei offener Klappe nachgelegt wurde (Ende ≥ 5 g über dem Anfang): Bits 1 links / 2 rechts nachgelegt, 4 links / 8 rechts gefressene Menge geschätzt (Anfang = Füllziel), sonst unbekannt (0 g). Seit 1.10.4 beginnt jeder Katzenbesuch außerdem höchstens mit dem Rest des vorigen Ereignisses (`catstats_continuity`) |
| GET/POST | `/api/fill?dev=N` (seit 1.10.0) | Füllziel aus dem Tagesziel. POST `{dev?, on?, can_g? (20…500)}`. Antwort `{dev, on, can_g, ok, why?, pet, wet_bowl, goal, wet_g, wet_kcal, dry_g, dry_kcal, wet_now, dry_now, eaten_kcal}` (seit 1.10.5 geht `wet_now`/`dry_now` an den Napf: der Rest des Tages – Dose minus heute nass gefressen, Tagesziel minus heute gefressen minus Rest der Dose; `wet_g`/`dry_g` sind der Tagesplan): Nass-Schale (Einstellung „Lieblingsfutter“) eine Dose, Trocken-Schale (Tagesziel − kcal der Dose) in Gramm, höchstens 500 g (`main/kcal.h` `kcal_fill_split`). Mit `on` schickt der Napf-Hub beides als Zielgewicht an den Napf (bei Änderung, sonst alle 6 h); `ok` false: `why` sagt warum (eine große Schale, beide oder keine Schale nass, kein oder mehrere Tiere am Napf, kein Tagesziel, Futter ohne kcal) |
| GET/POST | `/api/settings` → `display_flip` (seit 1.10.1) | Display um 180° gedreht (bool), wie der Knopf „↻ 180“ am Display; wird gespeichert |
| GET/POST | `/api/settings` → `lang` (seit 1.13.0) | Sprache von Display und Home-Assistant-Namen (MQTT): `"de"` (ab Werk) oder `"en"`. Ändern speichert sie und startet das Board nach ~1,5 s neu (Display und MQTT-Discovery werden mit der Sprache aufgebaut). Topics und `unique_id`s bleiben gleich, Home Assistant benennt nur um. Unbekannte Codes werden ignoriert. Die Web-App folgt der Einstellung sofort |
| POST | `/api/selftest/hang` (seit 1.10.0) | `{secs: 1…300}`: blockiert den Webserver so lange – Prüfung des Web-Wächters am Fehlerfall (über 90 s → Neustart, `reset` nennt den Grund). Nur bei `ota_allowed` |
| POST | `/api/close_delay` | `{mode: "fast"\|"normal"\|"slow"}` → `{ok}` (Klappe schließt sofort / nach 4 s / nach 20 s) |
| POST | `/api/bowls` | `{bowls: 1\|2}` → `{ok}`; 1 = eine große Schale auf beiden Wiegezellen. Danach die leere Schale neu tarieren |
| GET | `/api/settings` | `{brightness 5…100, night_on, night_from "HH:MM", night_to, wet_l, wet_r, sd_archive, ota_allowed, kcal_on, med_on, app_on}` – `wet_l`/`wet_r`: „Lieblingsfutter“ links/rechts (bis 2.2.0 „Nassfutter“): Ist diese Schale leer, macht ihr Auge das andere nach. Seit 1.7.0: `med_on` Schalter Medikamente (ab Werk aus, liegt in `nvs2`), `app_on` App-Schalter am Display (nur lesbar) |
| POST | `/api/settings` | beliebige Teilmenge davon außer `app_on` → alle Einstellungen; kein gültiges JSON (oder über 255 Byte): 400 (seit 1.13.6, vorher 200 ohne Änderung) |
| GET | `/api/cat?pet=N` | Tier: `{pet, name, photo, photo_v (seit 1.15.0: andere Zahl bei jedem neuen Foto, 0 = keins), thumb, v, jpg_max, species ("cat"/"dog"), weight_g, factor_pct, goal_set (0 = berechnet), goal (kcal/Tag), chips: ["14 Hex-Ziffern", …]}`; `v` ändert sich bei jeder Änderung |
| POST | `/api/cat?pet=N` | beliebige Teilmenge: `{name}` (UTF-8, höchstens 48 Byte, keine Steuerzeichen), `{species, weight_g (≤ 65 000), factor_pct (40…250), goal_set (0…9000)}`. `{pet: -1, name, …}` legt ein neues Tier auf dem ersten freien Platz an (400, wenn alle 4 belegt); ohne `name` oder mit leerem `name` heißt ein Hund „Aayla“, eine Katze „Milow“ (ist der Name vergeben: „Milow 2“ usw.; seit 1.6.0) → wie GET |
| GET/POST | `/api/cat?pet=N` (seit 1.8.0) | zusätzlich `sex` ("m"/"f"/null), `neutered` (bool/null), `birth` ("JJJJ-MM"/null), `activity` ("traege"/"normal"/"aktiv"), `outdoor` (bool), `bcs` (1…9/null), `rib_mm`, `leg_mm` (Feline BMI, 0 = nicht gemessen), `conditions` (Erkrankungen, Freitext bis 95 Byte); nur lesen: `details` (Profilangaben gespeichert), `age_m`, `ideal_g`, `fat_pct` (null ohne Messung), `factor_auto` (× 100), `goal_auto`. Mit `details` ist `goal` = `goal_set` oder `goal_auto` (Formeln: `main/kcal.h`). Seit 1.9.0 `weight_auto` (bool, ab Werk `true`): Ein Klo-Besuch der letzten 24 h übernimmt das Gewicht seines Tages ins Profil (`weight_g`), wenn der Tag kein Gewicht von Hand hat und es höchstens 20 % abweicht |
| POST | `/api/pet/delete` | `{pet}` – Tier löschen: Name, Foto, Profil und seine Chips, seit 1.7.0 auch Zusätze, Medikamentenpläne sowie Klo- und Gewichtstage. Der Verlauf bleibt (seine Mahlzeiten zählen dann als fremd). Seine Tagebuch-Einträge bleiben auf der SD-Karte, `/api/diary` blendet sie aber aus (auch für ein neues Tier mit derselben Nummer) → `{ok}` |
| GET | `/api/food?dev=N` | Futter des Napfs: `{dev, v, food: [[links], [rechts]]}` – je Schale bis zu 10 Futterwechsel `{since, kcal (je 100 g), name, p, f, fi, a, m, parts}`, älteste zuerst. Seit 1.7.0: `p, f, fi, a, m` = Bestandteile zur Zeit des Einfüllens (bei einer Mischung gewichtet); `parts: [{id, pct}]` = Sorten einer Mischung (Nummer aus `/api/sorts`, Anteil nach Gewicht in %), leer = eine Sorte ohne Bezug. Vor dem ersten Eintrag gilt das erste Futter |
| POST | `/api/food?dev=N` | `{bowl 0\|1, kcal 0…900, name (≤ 39 Byte), since?, p?, f?, fi?, a?, m?, parts?}` – neues Futter ab `since` (ohne: ab jetzt), wird nach Zeit einsortiert; ein Eintrag innerhalb von 10 min wird ersetzt (Korrektur); voll: der älteste fällt weg. Bestandteile je 0…100 (weggelassen oder `null` = unbekannt; alle fünf bekannt: zusammen höchstens 100,5 %); `parts`: bis zu 4 × `{id 1…255, pct 1…100}`, zusammen 100. `{bowl, delete: since}` entfernt einen falschen Eintrag → wie GET |
| POST | `/api/pair` | `{seconds: 0…600}` (Standard 120) – Koppeln eines weiteren Napfs öffnen → `{ok, pairing}` |
| POST | `/api/forget` | `{dev}` – Napf entkoppeln; sein Futter wird gelöscht, die Tiere und der Verlauf bleiben |
| GET | `/api/sorts` | Liste „Meine Sorten“ (seit 1.6.0): `{v, max: 16, sorts: [{id, name, kcal, p, f, fi, a, m, add: [{n, v, u}]}]}` in der Reihenfolge des Speicherns. Seit 1.7.0: `id` 1…255 bleibt beim Umbenennen; `p, f, fi, a, m` Bestandteile von der Packung; `add` bis zu 4 Zusatzstoffe mit Name `n`, Menge `v` und Einheit `u` (`mg/kg`, `IE/kg`, `µg/kg`, `g/kg`, `%`). Der erste Start von 1.6.0 füllte die Liste aus den Futterlisten der Näpfe (neueste zuerst; ohne Richtwerte, Mischungen und Futter ohne kcal); der erste Start von 1.7.0 übernimmt die Liste von 1.6.0 (Nummern 1…n, Packungsangaben unbekannt) |
| POST | `/api/sorts` | `{id?, name (≤ 39 Byte), kcal 0,1…900, p?, f?, fi?, a?, m?, add?}` speichert: mit `id` diese Sorte (auch unter neuem Namen; unbekannte `id`: 400), sonst die Sorte gleichen Namens, sonst eine neue mit der nächsten Nummer (zählt hoch und beginnt nach 255 von vorn; vergebene werden übersprungen, die Nummer einer gelöschten Sorte kommt also nicht gleich wieder, damit alte Mischungen nicht auf eine fremde Sorte zeigen). **Weggelassene Felder bleiben beim Ändern, wie sie sind** (neue Sorte: unbekannt, keine Zusatzstoffe); `null` = unbekannt bzw. keine Zusatzstoffe; `add` ersetzt die ganze Liste. Bestandteile je 0…100 %, alle fünf bekannt: zusammen höchstens 100,5 %; Zusatzstoff: Name 1…15 Byte, Menge 0…10 000 000. `{delete: id}` löscht (wie 1.6.0 auch `{delete: name}`) → wie GET; 400, wenn ungültig, der Name einer anderen Sorte gehört oder alle 16 Plätze belegt sind. Der Futterverlauf der Näpfe hat eigene Kopien: Ändern oder Löschen einer Sorte wirkt sich nicht auf alte Mahlzeiten aus. Eine Mischung trägt die App als normales Futter ein (`name` „Mix: A 60 % + B 40 %“, kcal nach Gewichtsanteil) |
| GET | `/api/photo?pet=N` | JPEG (404, wenn keins). Seit 1.15.0 mit `&t=<photo_v>` 30 Tage im Browser haltbar. Alle Foto-Aufrufe nehmen `?pet=N` |
| POST | `/api/photo?kind=jpg` | Rohdaten JPEG, höchstens `jpg_max` (40 KB bei 128 KB `photo`) → wie `GET /api/cat` |
| POST | `/api/photo?kind=thumb` | 96×96 RGB565, big-endian, genau 18 432 Byte (Vorschaubild fürs Display) |
| DELETE | `/api/photo` | Foto (JPEG und Vorschaubild) entfernen → wie `GET /api/cat` |
| GET | `/api/chips` | `[{chip, name, pet}]` – bekannte Chips mit ihrem Tier (`name` = Name des Tiers). Sobald ein Chip bekannt ist, zählen Einträge mit anderen Chips als fremdes Tier (nicht in Statistik, „letzte Mahlzeit“, Kalorien und MQTT) |
| POST | `/api/chips` | `{chip: "14 Hex-Ziffern", pet: N}` ordnet den Chip einem Tier zu, `pet: -1` vergisst ihn → wie GET. Alt (vor 1.5.0): `{chip, name}` |
| GET | `/api/storage` | `{sd, sd_total_mb, sd_free_mb, sd_error, archive_on, archive_active, archived, pending, flash_records, flash_capacity, version, build, heap_free, heap_min, heap_block, heap_low, ota_allowed}` – SD-Karte, Verlaufs-Archiv, Firmware. Arbeitsspeicher in Bytes: frei, Tiefstwert seit dem Start, größter freier Block; `heap_low` (seit 1.5.1) = `{min, block, up_s, at, what, below16k, block_min}`: Tiefstwert, Sekunden nach dem Start, Unixzeit (0 = Uhr noch nicht gestellt), was da lief (z. B. `web /api/events, mqtt`; `start` = erste Minute nach dem Start mit WLAN- und MQTT-Aufbau; `-` = WLAN, Funk oder Display), wie oft weniger als 16 KB frei waren (Prüfung alle 100 ms), kleinster größter Block. `build` ändert sich mit jedem Bau (daran erkennt die App ein gelungenes Update). Seit 1.7.0: `nvs_used, nvs_free` (Haupt-NVS, 24 KB) und `nvs2_used, nvs2_free` (`nvs2`, 64 KB), jeweils Einträge zu 32 Byte; `sd` ist wahr, sobald eine lesbare Karte steckt, auch ohne Archiv. Seit 1.13.6: `radio_dropped` (Funkrahmen, die die 16 Plätze tiefe Empfangsschlange verworfen hat; muss 0 bleiben) und `stack_free` = `{main, taskLVGL, httpd, mqtt_ha, storage, guard}`: kleinster freier Stack je Task seit dem Start in Byte |
| POST | `/api/storage/format` | `{"confirm": "FORMATIEREN"}` (seit 1.7.0) – SD-Karte als FAT32 formatieren, Name „OPENCATFEED“ → `{ok, error}`. Alles auf der Karte ist danach weg: Archiv, Tagebuch, Fotos, Klo-Besuche. Geht auch mit einer Karte, die sich nicht lesen lässt. Ohne die Bestätigung: 400 |
| POST | `/api/update` | Rohdaten `opencatfeed.bin` → `{ok, error}`; nur wenn `ota_allowed`. Bei `ok` startet das Board in die neue Version |
| GET | `/api/log` | letzte Hub-Meldungen (Diagnose) |
| POST | `/api/get` | `{type[, sub]}` – den Napf nach einem Nachrichtentyp fragen (Diagnose) |
| GET/POST | `/wifi` | WLAN-Seite (Formular `ssid`, `pass`); speichert und startet neu |
| GET/POST | `/mqtt` | Home-Assistant-Seite (Formular `uri`, `user`, `pass`); das Passwort wird nie angezeigt, leer lassen = unverändert |
| GET | `/` | Web-App; über das Setup-WLAN die WLAN-Seite. Seit 1.15.0 immer gzip (`curl --compressed`), `Cache-Control: max-age=604800` und `ETag` (Kennung der App; `If-None-Match` → 304) |
| GET | `/manifest.webmanifest`, `/icon-180.png`, `/icon-512.png` | Homescreen-App |

### Gesundheit und Tagebuch (seit Firmware 1.7.0)

Tage sind Kalendertage in Ortszeit (Europe/Berlin) als `"JJJJ-MM-TT"`, Uhrzeiten `"HH:MM"`. Das Tier kommt aus
`?pet=N` oder `"pet"` im JSON. Ohne Angabe gilt bei Zusätzen, Plänen und `GET /api/litter` das erste Tier; bei
`POST /api/litter`, `/api/weight` und `POST /api/diary` ist es Pflicht. Gibt es das Tier nicht: 400. Das Tagebuch
liegt nur auf der SD-Karte. Ohne Karte antworten alle Tagebuch-Aufrufe außer `GET /api/diary` mit **409**
„Keine SD-Karte“.

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/extras?pet=N` | Zusätze extra: `{pet, v, extras: [{name, amount, unit, note}]}` – `amount` je Tag, `unit` aus `g`, `mg`, `µg`, `ml`, `Stück`, `Tropfen`, `IE` |
| POST | `/api/extras?pet=N` | `{extras: [...]}` ersetzt die Liste → wie GET. Höchstens 6; `name` 1…23 Byte, `amount` 0…6553,5, `note` höchstens 31 Byte, keine Steuerzeichen. Ein ungültiger Eintrag: nichts wird geändert |
| GET | `/api/meds?pet=N` | Medikamentenpläne: `{pet, v, med_on, next, due, meds: [{name, dose, times: ["08:00", …], every_days, active, start: "JJJJ-MM-TT", end: "JJJJ-MM-TT" oder null}]}` – `next`: nächste geplante Gabe (Unixzeit, 0 = keine), `due`: eine Gabe ist fällig (siehe unten), `end: null` = ohne Ende |
| POST | `/api/meds?pet=N` | `{meds: [...]}` ersetzt die Pläne → wie GET. Höchstens 6; je Plan `name` 1…23 Byte, `dose` höchstens 15 Byte, `times` 1…4 Uhrzeiten (sortiert, doppelte fallen weg), `every_days` 1…255 (Standard 1), `active` (Standard an), `start` (fehlt oder leer: heute; ohne gestellte Uhr 400), `end` (fehlt, leer oder `null`: ohne Ende; nicht vor `start`). Ein Plan mit neuem Namen, der heute beginnt, gilt ab dem Speichern: Frühere Uhrzeiten von heute sind nicht fällig |
| POST | `/api/meds/given` | `{pet, t?}` – eine Gabe ohne Tagebuch (z. B. ohne SD-Karte); `t` fehlt = jetzt → wie `GET /api/meds` |
| GET | `/api/litter?pet=N` | Klo- und Gewichtstage: `{pet, v, check, days: [{day, weight_g, visits, urine, feces, secs, src, flag, counts}]}`, neueste zuerst, höchstens 180 Tage mit Daten. `weight_g`: das letzte Gewicht von Hand, sonst das niedrigste vom Klo, 0 = keins; `secs`: Zeit auf dem Klo, Summe des Tages; `src`: 1 Klo, 2 von Hand, 3 beides. Seit 1.14.0: `flag` `"off"` (von Hand verworfen), `"ok"` (von Hand bestätigt), `"sus"` (die automatische Prüfung hält den Klo-Wert für unplausibel), sonst `""`; `counts`: das Gewicht zählt (Verlauf, Trend, Profil, Home Assistant); `check`: automatische Prüfung an. Regel unter „Welche Gewichte zählen“ |
| POST | `/api/litter` | ein Klo-Besuch `{pet, t?, weight_g? (0…65 000) oder weight_kg? (0…65), secs? (0…65 535), kind? ("urine", "feces", "both" oder 0…3)}` → wie GET. `t` fehlt = jetzt (ohne gestellte Uhr 400); ab 2020, höchstens einen Tag in der Zukunft. Mit SD-Karte zusätzlich eine Zeile in `opencatfeed/klo.jsonl` |
| POST | `/api/weight` | Gewicht von Hand `{pet, weight_g (1…65 000) oder weight_kg, t?}` → wie `GET /api/litter`. Ist es der neueste Tag mit einem Gewicht, das zählt, übernimmt auch das Profil das Gewicht (Tagesziel). Löscht `off`/`ok` dieses Tages |
| POST | `/api/weight/mark` | seit 1.14.0: `{pet, day: "JJJJ-MM-TT", mark: "off" \| "ok" \| "auto"}` – Gewicht eines Tages verwerfen, trotz Prüfung zählen lassen oder wieder der Prüfung überlassen → wie `GET /api/litter`. Danach übernimmt das Profil das neueste Gewicht, das zählt – nur mit `weight_auto` und wenn es höchstens 7 Tage alt ist, aber ohne die 20-%-Grenze der Klo-Werte (ein Tippfehler von Hand lässt sich so zurücknehmen). 400: an dem Tag kein Gewicht |
| POST | `/api/weight/check` | seit 1.14.0: `{on: bool}` – automatische Prüfung der Klo-Gewichte an/aus, für alle Tiere (ab Werk an) → `{ok, check}`. Die Profile folgen wie bei `mark` |
| GET | `/api/diary?pet=N&before=ID&limit=K` | `{ready, entries: [{id, t, pet, kind, cat, text, dose, photo}], more}`, neueste zuerst; `pet` weglassen = alle Tiere; `limit` 1…30 (Standard 20); die nächste Seite mit `before` = `id` des letzten Eintrags. `kind`: `"obs"` Auffälligkeit, `"med"` Gabe; `cat`: Art (z. B. „Erbrechen“), bei einer Gabe der Name des Plans. Ohne Karte `{ready: false, more: false, entries: []}` |
| POST | `/api/diary` | `{pet, kind ("obs" oder "med"), t?, cat (höchstens 23 Byte), text? (höchstens 239 Byte), dose? (höchstens 15 Byte)}` → der Eintrag; `t` fehlt = jetzt. `kind: "med"` zählt als Gabe für die Medikamentenpläne des Tiers |
| POST | `/api/diary/delete` | `{id}` → `{ok}`; das Foto wird mit gelöscht. 404, wenn es den Eintrag nicht gibt |
| GET | `/api/diary/photo?id=ID` | JPEG (404 ohne Foto) |
| POST | `/api/diary/photo?id=ID` | Rohdaten JPEG (beginnt mit FF D8, höchstens 300 KB) → `{ok}`; ersetzt ein vorhandenes Foto. 404 ohne Eintrag, 400 zu groß oder kein JPEG |

**Plan und „fällig“:** Beginn und Ende zählen als ganze Tage in Ortszeit, der Endtag gehört dazu. Ein aktiver Plan
hat an jedem Tag ab dem Beginn, dessen Abstand zum Beginn durch `every_days` teilbar ist, eine Gabe zu jeder seiner
Uhrzeiten. `due` heißt: Die letzte geplante Gabe ist höchstens 12 h her, und seitdem wurde keine eingetragen. Eine
Gabe zählt auch, wenn sie bis zu 1 h vor der geplanten Zeit eingetragen wird. Solange die Uhr nicht gestellt ist,
ist nichts fällig. Eine Gabe kommt über das Tagebuch (`kind: "med"`, mit SD-Karte) oder über `POST /api/meds/given`
(ohne Karte, dann steht sie in keinem Tagebuch). Das Board merkt sich je Tier nur die Zeit der letzten Gabe; sie
zählt für alle Pläne des Tiers.

Fehler: `400` mit kurzem Text (z. B. Name zu lang, Foto falsches Format), `500` bei Flash-Fehlern, beim Tagebuch
`404` (Eintrag unbekannt) und `409` (keine SD-Karte). Zu lange Eingaben werden abgelehnt, nicht abgeschnitten
(JSON kürzer als 256 Byte, bei Sorten, Futter, Zusätzen, Plänen und Tagebuch kürzer als 2 KB, bei Klo und Gewicht
kürzer als 512 Byte). JSON mit mehr als 8 verschachtelten Ebenen wird seit 1.7.0 vor dem Parsen abgelehnt.

Beispiel:
```sh
curl -s http://opencatfeed.local/api/state
curl -s -X POST -d '{"bowl":0,"grams":40}' http://opencatfeed.local/api/target
curl -s --data-binary @firmware/opencatfeed.bin http://opencatfeed.local/api/update
curl -s -X POST -d '{"pet":0,"weight_kg":4.5}' http://opencatfeed.local/api/weight
```

## Firmware-Update ohne USB

- **Über WLAN:** Web-App → Zahnrad (Einstellungen) → Firmware → „Firmware-Datei wählen“, oder `POST /api/update`
  (siehe oben).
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
**Seit 1.8.0** außerdem je Tier „Gewicht“ und „Idealgewicht“ (g, `weight_g`/`ideal_g`), „Profil“ (`profile`, z. B. „Kater, kastriert, träge, Freigänger“), „Erkrankungen“ (`conditions`, „keine“ ohne Eintrag), „Alter“ (`age_y`, Jahre), „Körperzustand“ (`bcs`), „Körperfett“ (`fat_pct`) und mit Medikamenten „Letzte Gabe“ (`med_last_iso`). Pläne können `on_demand` sein (nie fällig, Uhrzeiten optional); `GET /api/meds` meldet `last` (letzte Gabe). **Seit 1.7.0** meldet jedes Tier auch seine Gesundheit: „Gewicht (Klo)“ und „Klo-Besuche heute“ immer, „Medikament
fällig“ und „Nächste Gabe“ nur mit dem Schalter Medikamente (`med_on`); ist er aus, entfernt das Board diese beiden.
**Seit 1.13.6** gehen Discovery und Zustände (retained) mit QoS 0 hinaus, nur Mahlzeiten mit QoS 1: Retained wird
nach jedem Neuverbinden ohnehin neu gesendet, und QoS-1-Kopien warteten bis zu 30 s auf dem Heap (ein WLAN-Abriss im
Discovery-Schwall hielt so rund 30 KB). Befehle (`cmd/…`) mit Retain-Flag werden ignoriert, sonst liefe eine
gespeicherte Tara bei jedem Neuverbinden erneut.

| Topic | Inhalt |
|---|---|
| `opencatfeed/<id>/status` | `online` / `offline` (Last Will), retained |
| `opencatfeed/<id>/state` | JSON, retained, bei Änderung und alle 5 min: `online, left_g, right_g, target_l, target_r, battery_v, lid_open, cat_present`, nach der ersten Mahlzeit auch `last_meal_g, last_meal_secs, last_meal_iso`, mit Kalorien-Tracking und bekanntem Futter `kcal_today` (alle eigenen Tiere an diesem Napf) und `last_meal_kcal` |
| `opencatfeed/<id>/tier<N>/state` | JSON je Tier, retained: `g_today, meals_today, last_meal_iso, last_feeder` (Napf 1…4), mit Kalorien-Tracking `kcal_goal`, bei bekanntem Futter `kcal_today, kcal_goal_pct`. Seit 1.7.0: `litter_weight_g` (Gewicht des neuesten Tages mit Gewicht, vom Klo oder von Hand; seit 1.14.0 nur eines, das zählt), `litter_visits_today` (sobald die Uhr gestellt ist), mit `med_on` auch `med_due` und `med_next_iso` (fehlt ohne geplante Gabe) |
| `opencatfeed/<id>/meal` | JSON je Mahlzeit (kein fremdes Tier): `t, secs, eaten_g, eaten_l, eaten_r`, dazu `chip`, wenn der Napf eine Chipnummer gemeldet hat, `pet` (1…4) und `pet_name`, wenn die Mahlzeit einem Tier gehört, und mit Kalorien-Tracking `kcal`, wenn das Futter beider Schalen bekannt ist |
| `opencatfeed/<id>/cmd/tare` | `PRESS` → Tara |
| `opencatfeed/<id>/cmd/target_l`, `…/target_r` | Zahl 0…500 → Zielgewicht |
| `opencatfeed/<id>/tier<N>/klo/set` | seit 1.7.0: ein Klo-Besuch von Tier N (1…4) als JSON `{t?, weight_g? oder weight_kg?, secs?, kind?}`, Grenzen unten |

Entitäten: Napf links/rechts (g), Batterie (V), Letzte Mahlzeit (g), Fressdauer (s), Zeit der letzten Mahlzeit,
Klappe, Katze am Napf (fressen dort nur Hunde: Hund am Napf), Napf verbunden, Tara (Knopf), Zielgewicht links/rechts
(Zahl), mit Kalorien-Tracking Kalorien heute (kcal) und Kalorien letzte Mahlzeit (kcal). Je Tier: Gefressen heute (g),
Mahlzeiten heute, Letzte Mahlzeit (Zeit), Letzter Napf, mit Kalorien-Tracking Kalorien heute, Tagesziel (kcal),
Kalorienziel erreicht (%). Das Tagesziel gehört seit 1.5.0 zum Tier, nicht mehr zum Napf. Seit 1.7.0 je Tier: Gewicht
(Klo) (g), Klo-Besuche heute, mit Medikamenten-Schalter Medikament fällig (`binary_sensor`, Klasse „Problem“) und
Nächste Gabe (Zeitstempel).

**Welche Gewichte zählen** (seit 1.14.0): Ein Tag mit Gewicht zählt, außer er ist von Hand verworfen (`off`) oder
die automatische Prüfung hält seinen Klo-Wert für unplausibel (`sus`) und er ist nicht bestätigt (`ok`). Unplausibel:
mehr als 5 % neben dem Median von bis zu 7 früheren, nicht verworfenen Gewichten der 14 Tage davor, wenn es mindestens
3 gibt. Frühere unplausible Tage bleiben im Median, damit eine echte, bleibende Änderung nach wenigen Tagen durchkommt.
Gewichte von Hand sind nie unplausibel. Ein neuer Klo-Wert an einem verworfenen Tag fängt den Tag neu an (derselbe Wert
noch einmal bleibt verworfen), ein geänderter Wert verliert die Bestätigung. Nur Gewichte, die zählen, gehen ins Profil
und als `litter_weight_g` an Home Assistant. Die Prüfung rechnet beim Lesen; gespeichert werden nur `off` und `ok`
(Bits 2 und 3 von `src` in `hl<N>`). Ältere Firmware übersieht sie: Dort zählen verworfene Gewichte wieder, und was sie
in der Zeit einträgt, löscht die Marken nicht – nach dem Rückweg auf 1.14.0 die Kurve einmal ansehen.

**Klo-Besuch von Home Assistant** (`…/tier<N>/klo/set`): Eine Nachricht ist ein Besuch und wird gespeichert wie
`POST /api/litter`. Die Grenzen sind enger als bei HTTP:
- nicht „retained“ senden: Solche Nachrichten verwirft das Board, sie kämen nach jedem Neuverbinden noch einmal;
- höchstens 512 Byte, genau ein JSON-Objekt, höchstens 8 Ebenen tief;
- `t` Unixzeit ab 2020 bis höchstens 1 h in der Zukunft; ohne `t` gilt jetzt (nur mit gestellter Uhr);
- `weight_g` 0…30 000 oder `weight_kg` 0…30 (beide da: `weight_g` gilt), `secs` 0…3600;
- `kind` nur als Text `"urine"`, `"feces"`, `"both"` oder `null` (keine Zahlen);
- seit 1.10.3 `visit: false`: nur ein (nachgeliefertes) Gewicht, es zählt keinen Besuch und keine Zeit; ohne Gewicht verworfen.

Ungültige Nachrichten landen nur im Log des Boards. Beispiel:
`mosquitto_pub -t 'opencatfeed/<id>/tier1/klo/set' -m '{"weight_kg": 4.6, "secs": 75, "kind": "urine"}'`

**Kalorien:** Jede Mahlzeit zählt für das Tier ihres Chips mit dem Futter, das zu ihrer Zeit in der Schale **dieses
Napfs** war (kcal je 100 g × gefressene Gramm). Tagesziel: von Hand oder 70 × kg^0,75 × Faktor (Ruhebedarf nach NRC 2006). Board und App rechnen gleich
(Test: `tools/test_kcal.sh`).

**Mahlzeit** heißt überall (Display, App, Home Assistant): die Katze hat die Klappe geschlossen (Aktion 1 oder 2)
und aus beiden Schalen zusammen mindestens 1 g gefressen; gezählt wird nur, was weniger geworden ist (bei einer
großen Schale: die Summe beider Wiegezellen). Nachfüllen von Hand ist keine Mahlzeit. Ist ein Chip bekannt, zählen
Besuche mit unbekannten Chips (fremde Tiere) nicht mit.

**Lieblingsschale** ist die Schale, die nach dem Befüllen im Schnitt am schnellsten leer gefressen wird (Board und App
rechnen gleich, Test: `tools/test_catstats.sh`).

## Speicher im Flash

| Bereich | Inhalt |
|---|---|
| NVS `hub` | Kopplung, letzter Zustand, Tara, Zähler |
| NVS `net` | WLAN-Name/Passwort, Passwort des Setup-WLANs (`setup_pw`, beim ersten Start zufällig erzeugt), Merker `setup` und `offline`; seit 1.7.0 `app`: App-Schalter (1 an, 0 aus; fehlt = an, wenn ein WLAN eingetragen ist; ein neu eingetragenes WLAN, auch über die USB-Konsole, schaltet ihn an) |
| NVS `ui` | Bilddrehung, Display-Einstellungen (seit 1.5.0 unter `set4`; `set` bleibt für einen Rückfall auf 1.4.x) |
| NVS `cat`, `mqtt` | Namen (`name` = Tier 1, `name1`…`name3`) und Versionszähler / MQTT-Broker, Benutzer, Passwort |
| NVS `pets` (`t0`…`t3`, `f0`…`f3`, `sorts`, `m0`…`m3`) | je Tier: Art, Gewicht, Faktor, Tagesziel; je Napf und Schale bis zu 10 Futterwechsel mit Zeit, kcal/100 g und Name; `sorts`: „Meine Sorten“ (seit 1.6.0, 16 × kcal × 10 und Name). Firmware 1.4.x hatte Tier und Futter in `p0`…`p3` (Tier N = Napf N); 1.5.0 übernimmt das beim ersten Start und erneut, wenn 1.4.x es nach einem Rückfall geändert hat (Prüfsumme in `m0`…`m3`), und lässt `p0`…`p3` stehen, damit ein Rückfall auf 1.4.x nichts verliert. Seit 1.7.0 liegen Sorten und Futterverlauf in `nvs2`; `sorts` und `f0`…`f3` schreibt 1.7.0 weiter im Format von 1.6.0 (Zeit, Energie, Name), damit ein Rückfall den aktuellen Stand sieht |
| NVS `cat`/`chips`, `cat`/`chippet` | Chipnummern mit Namen und ihr Tier (1.5.0 ordnet vorhandene Chips beim ersten Start zu: Name = Tiername, sonst das einzige Tier) |
| `otadata` (0x10000), `ota_0` (0x20000, 2,9 MB), `ota_1` (0x310000, 3 MB) | zwei Programmbereiche: einer läuft, der andere nimmt das Update auf |
| Partition `catlog` (0x610000, 1 MB) | Verlauf, Ringspeicher aus 32-Byte-Einträgen mit Prüfsumme, Chipnummer und Napf-Nummer (~32 000 Ereignisse) |
| Partition `photo` (0x710000, 128 KB) | 2 Kopf-Sektoren, je 2 Plätze für das 96×96-Vorschaubild und das JPEG (A/B, stromausfallsicher). Die Größe der JPEG-Plätze richtet sich nach der Partition (128 KB → 40 KB) |
| Flash 0x730000…0x7F0000 (3 × 256 KB) | Fotos von Tier 2–4 (`pet1`…`pet3`), Aufbau wie `photo`. Nicht in der Partitionstabelle: die Firmware meldet die Bereiche beim Start selbst an (`esp_partition_register_external`), damit das Update auf 1.4.0 ohne USB geht |
| Flash 0x7F0000…0x800000 (64 KB), `nvs2` | seit 1.7.0: zweiter NVS-Bereich (Namensraum `ocf`), zur Laufzeit angemeldet wie die Fotobereiche, weil der Haupt-NVS (24 KB) fast voll ist. `sorts2`: „Meine Sorten“ mit Nummer und Packungsangaben; `fd0`…`fd3`: Futterverlauf je Napf mit Bestandteilen und Mischung; je Tier `hx<N>` Zusätze, `hm<N>` Medikamentenpläne, `hg<N>` Zeit der letzten Gabe, `hl<N>` Klo- und Gewichtstage (180); `dfl`: je Tiernummer der Zeitpunkt, bis zu dem Tagebuch-Einträge ausgeblendet sind (Tier gelöscht); dazu `med_on`. `sorts2` und `fd<N>` tragen die Prüfsumme des 1.6.0-Schlüssels, mit dem sie geschrieben wurden: Hat 1.6.0 nach einem Rückfall etwas geändert, übernimmt 1.7.0 das beim nächsten Start |
| nvs2 `px0`…`px3` | seit 1.8.0: Profilangaben je Tier (Geschlecht, kastriert, Geburtsmonat, Aktivität, draußen, BCS, Feline-BMI-Maße); das Profil `t<N>` im Haupt-NVS bleibt für einen Rückfall unverändert |
| microSD (optional, FAT32) | `opencatfeed/history.bin`: Archiv des ganzen Verlaufs, wenn „Verlauf auf SD-Karte sichern“ an ist. Seit 1.7.0: `opencatfeed/tagebuch.jsonl` (Tagebuch, eine JSON-Zeile je Eintrag, Löschen und Fotos als Vermerk `{"del": id}` bzw. `{"photo": id}`), `opencatfeed/fotos/<id>.jpg` (Fotos zum Tagebuch), `opencatfeed/klo.jsonl` (jeder Klo-Besuch: `t, pet, weight_g, secs, kind`). Die Karte wird eingebunden, sobald eine steckt (Prüfung alle 60 s); Formatieren aus der App gibt ihr den Namen „OPENCATFEED“ |

Firmware-Updates (ohne `erase-flash`) lassen NVS, `nvs2`, Verlauf und Fotos unangetastet. Ein Update über WLAN oder SD-Karte
ändert die Partitionstabelle nie; dafür einmal per USB flashen (siehe README).
