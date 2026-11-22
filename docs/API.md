# Schnittstellen

Alles läuft lokal im eigenen WLAN, ohne Cloud. **Es gibt keine Anmeldung:** wer im selben WLAN ist, kann die
Werte lesen und Tara/Zielgewicht/Einstellungen ändern. OpenCatFeed gehört deshalb nur ins eigene (Heim-)WLAN,
nicht in ein offenes Gäste- oder Firmennetz, und der HTTP-Port darf nicht ins Internet weitergeleitet werden.

Adresse: `http://opencatfeed.local` (mDNS) oder die IP-Adresse, die das Display auf der Hub-Seite zeigt.

## HTTP

Antworten sind JSON (`Cache-Control: no-store`), Gewichte in Gramm mit einer Nachkommastelle, nach der Tara,
nie negativ. Zeiten sind Unix-Sekunden (UTC).

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/state` | `paired, online, decoded, need_restart, battery_v, fw` (Napf-Firmware), `bowls` (1/2), `left_g, right_g, target_l, target_r, lid_open, close_delay` (`fast/normal/slow/unknown`), `tare_acks, now, version` (Hub-Firmware) |
| GET | `/api/events?limit=N` | Verlauf, neueste zuerst (Standard 3000): `[{t, action, secs, l_from, l_to, r_from, r_to}]` – `action` 1 Katze, 2 fremde Katze, 5 von Hand |
| POST | `/api/tare` | `{}` → `{ok, tare_acks}`; erledigt, sobald `tare_acks` in `/api/state` größer ist (der Napf bestätigt beim nächsten Kontakt, ~5–10 s) |
| POST | `/api/target` | `{bowl: 0\|1, grams: 0…500}` → `{ok}` |
| POST | `/api/close_delay` | `{mode: "fast"\|"normal"\|"slow"}` → `{ok}` (Klappe schließt sofort / nach 4 s / nach 20 s) |
| GET | `/api/settings` | `{brightness 5…100, night_on, night_from "HH:MM", night_to, wet_l, wet_r}` |
| POST | `/api/settings` | beliebige Teilmenge davon → alle Einstellungen |
| GET | `/api/cat` | `{name, photo, thumb, v}` – `v` ändert sich bei jeder Änderung von Name oder Foto (bleibt über Neustarts) |
| POST | `/api/cat` | `{name}` (UTF-8, höchstens 48 Byte, keine Steuerzeichen) → wie GET |
| GET | `/api/photo` | JPEG (404, wenn keins) |
| POST | `/api/photo?kind=jpg` | Rohdaten JPEG, höchstens 104 KB → wie `GET /api/cat` |
| POST | `/api/photo?kind=thumb` | 96×96 RGB565, big-endian, genau 18 432 Byte (Vorschaubild fürs Display) |
| DELETE | `/api/photo` | Foto (JPEG und Vorschaubild) entfernen → wie `GET /api/cat` |
| GET/POST | `/wifi` | WLAN-Seite (Formular `ssid`, `pass`); speichert und startet neu |
| GET/POST | `/mqtt` | Home-Assistant-Seite (Formular `uri`, `user`, `pass`); das Passwort wird nie angezeigt, leer lassen = unverändert |
| GET | `/` | Web-App; über das Setup-WLAN die WLAN-Seite |

Fehler: `400` mit kurzem Text (z. B. Name zu lang, Foto falsches Format), `500` bei Flash-Fehlern. Zu lange
Formulareingaben werden abgelehnt, nicht abgeschnitten.

Beispiel:
```sh
curl -s http://opencatfeed.local/api/state
curl -s -X POST -d '{"bowl":0,"grams":40}' http://opencatfeed.local/api/target
```

## Home Assistant (MQTT)

Broker unter `http://opencatfeed.local/mqtt` eintragen (`mqtt://host:1883`, ohne TLS). Das Gerät meldet sich über
MQTT-Discovery (`homeassistant/…`) als **OpenCatFeed** an. `<id>` sind die letzten drei Byte der MAC-Adresse.

| Topic | Inhalt |
|---|---|
| `opencatfeed/<id>/status` | `online` / `offline` (Last Will), retained |
| `opencatfeed/<id>/state` | JSON, retained, bei Änderung und alle 5 min: `online, left_g, right_g, target_l, target_r, battery_v, lid_open, cat_present`, nach der ersten Mahlzeit auch `last_meal_g, last_meal_secs, last_meal_iso` |
| `opencatfeed/<id>/meal` | JSON je Mahlzeit: `t, secs, eaten_g, eaten_l, eaten_r` |
| `opencatfeed/<id>/cmd/tare` | `PRESS` → Tara |
| `opencatfeed/<id>/cmd/target_l`, `…/target_r` | Zahl 0…500 → Zielgewicht |

Entitäten: Napf links/rechts (g), Batterie (V), Letzte Mahlzeit (g), Fressdauer (s), Zeit der letzten Mahlzeit,
Klappe, Katze am Napf, Napf verbunden, Tara (Knopf), Zielgewicht links/rechts (Zahl).

**Mahlzeit** heißt überall (Display, App, Home Assistant): die Katze hat die Klappe geschlossen (Aktion 1 oder 2)
und aus beiden Schalen zusammen mindestens 1 g gefressen; gezählt wird nur, was weniger geworden ist.
Nachfüllen von Hand ist keine Mahlzeit.

## Speicher im Flash

| Bereich | Inhalt |
|---|---|
| NVS `hub` | Kopplung, letzter Zustand, Tara, Zähler |
| NVS `net` | WLAN-Name/Passwort, Passwort des Setup-WLANs (`setup_pw`, beim ersten Start zufällig erzeugt) |
| NVS `ui` | Bilddrehung, Display-Einstellungen |
| NVS `cat`, `mqtt` | Name und Versionszähler der Katze / MQTT-Broker, Benutzer, Passwort |
| Partition `catlog` (0x610000, 1 MB) | Verlauf, Ringspeicher aus 32-Byte-Einträgen mit Prüfsumme (~32 000 Ereignisse) |
| Partition `photo` (0x710000, 256 KB) | 2 Kopf-Sektoren, je 2 Plätze für das 96×96-Vorschaubild und das JPEG (A/B, stromausfallsicher) |

Firmware-Updates (ohne `erase-flash`) lassen NVS, Verlauf und Foto unangetastet.
