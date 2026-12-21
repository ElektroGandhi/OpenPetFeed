# Konzept 3.0: Reiter „Tier“ mit Gesundheit, Einstellungen, schlankes Display

Stand 03.12.2026. Entscheidungen des Nutzers (02./03.12.2026), alles kommt als **ein** Release
(App 3.0.0, Firmware 1.7.0, per WLAN installierbar, Partitionstabelle unverändert).

## Entscheidungen

| Thema | Entscheidung |
|---|---|
| Navigation unten | Heute · Verlauf · Einblicke · **Tier** · Napf (höchstens 5 Knöpfe) |
| „Alle“ | wandert in „Heute“: ab zwei Tieren oben ein Umschalter „Napf · Alle Tiere“ |
| Einstellungen | Zahnrad oben rechts: WLAN, Home Assistant (MQTT), Näpfe koppeln/entfernen, Chips, Display + Nachtruhe, App-Aussehen, Speicher + Firmware |
| Reiter „Napf“ | nur noch der Napf: Zustand, Waage auf null, Zielgewicht, Klappe, Schalen, Nassfutter-Napf |
| Reiter „Tier“ | immer sichtbar: Tierwahl, Profil (Foto, Name, Art), darunter **Gesundheit**, die alles abbildet |
| Kalorien | Schalter bleibt (unter Gesundheit), schaltet Ernährung, Futter und Nährwerte ein |
| Futter | „Meine Sorten“ bekommen die Packungsangaben: Bestandteile (Protein, Fett, Faser, Asche, Feuchte) und bis zu 4 Zusatzstoffe (z. B. Taurin, Vitamin D3) |
| Zusätze extra | eigene Liste je Tier (z. B. Gelenkpulver täglich), steht in der Nährwert-Bilanz als Tagesmenge (ohne Umrechnung in Inhaltsstoffe) |
| Nährwerte | Tagesbilanz aus Gramm × Packungsangaben, verglichen mit den FEDIAF-Mindestwerten (Katze/Hund), Ampel, Hinweis „keine Diagnose“ |
| Medikamente | eigener Schalter; Gaben (Mittel, Dosis, Zeit, Notiz) und Pläne (z. B. 2× täglich); Home Assistant bekommt je Tier „Medikament fällig“ |
| Auffälligkeiten | Tagebuch je Tier: Art, Text, optional Foto |
| Tagebücher | **nur mit SD-Karte** (Text und Fotos auf der Karte); ohne Karte ein Hinweis |
| Katzenklo | Schnittstelle für Home Assistant: je Besuch Zeit, Tier, Körpergewicht, Dauer, Art (Urin/Kot, falls bekannt). Die Anbindung des Neakasa M1 an HA ist ein eigener späterer Schritt |
| Display | Statistik-Seiten („Statistik“, „Heute“) fallen weg. Das Gerät soll auch ohne App laufen: Grammzahl, Ziel, Napf koppeln, **Chip anlernen** (der nächste Chip am Napf gehört Tier 1) |
| App-Schalter am Display | „App“ aus = kein WLAN (kein Web, kein Home Assistant), das Board arbeitet nur mit Napf und Display. Ab Werk aus; vorhandene Installationen mit WLAN-Zugang behalten „an“ |

## Speicher auf dem Board

- NVS (24 KB) ist mit Kopplung, WLAN, Tieren und Futterverlauf gut belegt. Neu: zweiter NVS-Bereich **`nvs2`**
  in den freien 64 KB Flash ab `0x7F0000` (hinter den Fotos von Tier 2–4), zur Laufzeit angemeldet
  (`esp_partition_register_external` + `nvs_flash_init_partition`), wie die Fotobereiche. Kein USB nötig.
- `nvs2` enthält: Sorten mit Packungsangaben (`sorts2`), Futterverlauf mit Nährwerten (`fd<N>`), Zusätze, Pläne, letzte Gabe
  und Klo-Tageswerte je Tier (180 Tage), `med_on`, ausgeblendete Tagebuch-Einträge gelöschter Tiere (`dfl`).
  Der App-Schalter liegt im Haupt-NVS (`net`/`app`), weil `net.c` ihn vor allem anderen braucht.
- Alte Schlüssel bleiben stehen, damit ein Rückfall auf 1.6.0 nichts verliert (`sorts`, `f<N>`, `set4`).
- SD-Karte: `opencatfeed/tagebuch.jsonl` (Einträge, Löschungen als Vermerk), `opencatfeed/fotos/<id>.jpg`, `opencatfeed/klo.jsonl`
  (jeder Klo-Besuch).

## Schnittstellen (neu)

- `GET/POST /api/sorts`: zusätzlich `id` (bleibt beim Umbenennen), `p, f, fi, a, m` (% × 10), `add: [{n, v, u}]`.
- `POST /api/food`: zusätzlich `parts: [{id, pct}]` (Mischung) und die Bestandteile der Mischung zur Zeit des Einfüllens.
- `GET/POST /api/extras?pet=N`: Zusätze extra je Tier.
- `GET/POST /api/meds?pet=N`: Medikamentenpläne; Gaben stehen im Tagebuch.
- `GET/POST /api/diary?pet=N`, `GET/POST /api/diary/photo?id=…`: Tagebuch (nur mit SD).
- `GET /api/litter?pet=N`: Klo-Tageswerte; MQTT `…/tierN/klo/set` nimmt einen Besuch von Home Assistant an.
- MQTT je Tier neu: „Medikament fällig“, „Nächste Gabe“, „Gewicht (Klo)“, „Klo-Besuche heute“.

## Display

- Seiten offen: Napf, Tara/Ziel, Verlauf, Hub. Hub: Koppeln, Chip anlernen (Tier 1; gibt es noch kein Tier, entsteht
  „Milow“ als Katze), App an/aus (mit Rückfrage).
- Weniger LVGL-Objekte: der Speicherhaushalt wird lockerer (Budget im Simulator bleibt).

## Prüfung

Host-Tests für jedes neue Modul (am Fehlerfall), Mock-Board und Web-Tests für jede neue Ansicht, Display-Simulator für
die Hub-Seite, Kontrast und Tippflächen in allen Looks. Danach per WLAN aufs Board, Milows Daten prüfen.

## API-Vertrag (verbindlich für Firmware, Mock und App)

Einheiten: Gewicht in g, Energie in kcal, Bestandteile in % mit einer Nachkommastelle (`null` = unbekannt), Zeiten als
Unixzeit (Sekunden), Uhrzeiten als `"HH:MM"`, Tage als `"JJJJ-MM-TT"` (Ortszeit). Fehler: HTTP 400 mit Klartext,
ohne SD-Karte HTTP 409 „Keine SD-Karte“.

| Methode | Pfad | Inhalt |
|---|---|---|
| GET | `/api/sorts` | `{v, max: 16, sorts: [{id, name, kcal, p, f, fi, a, m, add: [{n, v, u}]}]}` – `id` 1…255 bleibt beim Umbenennen; `add`: bis zu 4 Zusatzstoffe, `u` aus `mg/kg`, `IE/kg`, `µg/kg`, `g/kg`, `%` |
| POST | `/api/sorts` | `{id?, name, kcal, p?, f?, fi?, a?, m?, add?}`: mit `id` ändern (auch Name), sonst gleicher Name = ändern, sonst neu; `{delete: id}` → wie GET |
| GET | `/api/food?dev=N` | je Eintrag zusätzlich `p, f, fi, a, m` (Bestandteile zur Zeit des Einfüllens, bei einer Mischung gewichtet) und `parts: [{id, pct}]` (leer = eine Sorte ohne Bezug) |
| POST | `/api/food?dev=N` | zusätzlich `p?, f?, fi?, a?, m?, parts?` |
| GET | `/api/extras?pet=N` | `{pet, v, extras: [{name, amount, unit, note}]}` – `amount` je Tag, `unit` aus `g`, `mg`, `µg`, `ml`, `Stück`, `Tropfen`, `IE`; höchstens 6 |
| POST | `/api/extras?pet=N` | `{extras: [...]}` ersetzt die Liste → wie GET |
| GET | `/api/meds?pet=N` | `{pet, v, med_on, next, due, meds: [{name, dose, times: ["08:00"], every_days, active, start, end}]}` – höchstens 6 Pläne, je 4 Uhrzeiten; `next` nächste Gabe (0 = keine), `due` eine Gabe ist überfällig |
| POST | `/api/meds?pet=N` | `{meds: [...]}` ersetzt die Pläne → wie GET |
| GET | `/api/litter?pet=N` | `{pet, v, check, days: [{day, weight_g, visits, urine, feces, secs, src, flag, counts}]}`, neueste zuerst, höchstens 180; `src`: 1 Klo, 2 von Hand, 3 beides; seit 1.14.0 `flag`/`counts`/`check` (Ausreißer, `docs/API.md`) |
| POST | `/api/litter` | ein Klo-Besuch `{pet, t?, weight_g?, secs?, kind?}` (`kind` aus `urine`, `feces`, `both`) → wie GET (dasselbe nimmt MQTT an) |
| POST | `/api/weight` | `{pet, weight_g, t?}` Gewicht von Hand: Tageswert und Profil (Tagesziel) → wie `GET /api/litter` |
| POST | `/api/weight/mark`, `/api/weight/check` | seit 1.14.0: Gewicht eines Tages verwerfen/bestätigen, automatische Prüfung an/aus (`docs/API.md`) |
| GET | `/api/diary?pet=N&before=ID&limit=K` | `{ready, more, entries: [{id, t, pet, kind ("obs"/"med"), cat, text, dose, photo}]}`, neueste zuerst; `pet` weglassen = alle Tiere; ohne Karte `ready: false` |
| POST | `/api/diary` | `{pet, kind, t?, cat, text, dose?}` → der Eintrag; `kind: "med"` zählt als Gabe für alle Pläne des Tiers (eine Gabe bis 1 h vor der geplanten Zeit zählt mit); ohne SD-Karte: `POST /api/meds/given {pet, t?}` |
| POST | `/api/diary/delete` | `{id}` → `{ok}` (Foto wird mit gelöscht) |
| GET | `/api/diary/photo?id=ID` | JPEG (404 ohne Foto) |
| POST | `/api/diary/photo?id=ID` | Rohdaten JPEG, höchstens 300 KB → `{ok}` |
| GET/POST | `/api/settings` | zusätzlich `med_on`, `app_on` (nur lesen) |
| GET | `/api/storage` | zusätzlich `nvs_used, nvs_free, nvs2_used, nvs2_free` (Einträge zu 32 Byte) |

MQTT je Tier (Gerät „Milow“, Basis `opencatfeed/<id>/tierN`):
- neu: `binary_sensor` „Medikament fällig“ und `sensor` „Nächste Gabe“ (Zeitstempel), nur mit `med_on`;
  `sensor` „Gewicht (Klo)“ (g, neuester Tageswert, der zählt), „Klo-Besuche heute“.
- Befehl `…/tierN/klo/set` ← JSON wie `POST /api/litter` (ohne `pet`); `weight_kg` wird auch angenommen. MQTT prüft enger
  (Gewicht bis 30 kg, Dauer bis 3600 s, Zeit höchstens 1 h voraus, `kind` nur als Text, retained wird ignoriert).

## Nachtrag 3.1.0: Idealgewicht und Kalorienziel aus dem Profil

Entscheidungen des Nutzers vom 04.12.2026: Idealgewicht über BCS und optional Feline BMI; Profil mit Geschlecht,
Kastration, Alter, Aktivität und Freigang; Kalorienziel automatisch (Ziel von Hand hat Vorrang); alles als 3.1.0.

Formeln (`main/kcal.c`, identisch in `web/index.html`, KCAL-Block; `tools/test_kcal.sh` vergleicht):
- Feline BMI (Hawthorne und Butterwick 2000): Körperfett % = ((Brustumfang / 0,7062) − Unterschenkel) / 0,9156 −
  Unterschenkel (cm); gültig 3–70 %. Idealgewicht = Gewicht × (100 − Fett) / 80 (Magermasse bei 20 % Fett).
- Sonst BCS: Idealgewicht = Gewicht × 100 / (100 + (BCS − 5) × 10). Ohne beides: das Gewicht selbst.
- Faktor: Katze kastriert 1,2 / nicht 1,4, Hund 1,6 / 1,8; Senior (Katze ab 11, Hund ab 8 Jahren) −0,1 / −0,2; träge −0,2,
  aktiv +0,2 (Hund +0,4); Katze draußen +0,1; unter einem Jahr 2,5. Ab 5 % über dem Idealgewicht: Katze 0,8, Hund 1,0.
  Grenzen 0,8…2,5.
- Ziel = 70 × Idealgewicht(kg)^0,75 × Faktor.
- Freigänger: kcal am Napf und Klo-Besuche sind eine Untergrenze; die App sagt das bei Ernährung und Katzenklo.
