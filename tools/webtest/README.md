# Web-App-Tests ohne Board

`mock_board.py` bildet die Board-API von Firmware 1.7.0 nach (`docs/API.md`): Tiere getrennt von den Näpfen
(`/api/cat?pet=N`, `/api/pet/delete`, `/api/chips` mit Tier), Futter je Napf mit Verlauf, Bestandteilen und Mischung
(`/api/food`), „Meine Sorten“ mit Nummer und Packungsangaben (`/api/sorts`, höchstens 16), Standardnamen Aayla/Milow,
`kcal_on`, `med_on`, Gesundheit (`/api/extras`, `/api/meds`, `/api/litter`, `/api/weight`), Tagebuch mit Fotos
(`/api/diary`, nur mit „SD-Karte“), `/api/storage/format`,
jedes Ereignis mit seinem Tier (`pet`, gleiche Regeln wie `main/pets.c`), `/api/state` mit `devs[].pets` und
`pets[]`. Uploads prüft er wie die Firmware (Vorschaubild genau 18432 B, JPEG beginnt mit FF D8, max. 104 KB).
`/__board` zeigt den Mock-Zustand, `/__down` und `/__up` schalten das „Board“ aus und wieder ein, `/__nocard` und
`/__card` ziehen die SD-Karte und stecken sie wieder ein, `/__scenario`
stellt zwei Näpfe mit Milow (Katze) und Aayla (Hund) her, mit einem Futterwechsel an Napf 1 mitten am heutigen Tag.

```sh
tools/webtest/run.sh               # alle Tests
tools/webtest/run.sh docs/app      # dazu die Screenshots für die Doku (Milow, 30 Tage Beispieldaten)
```

| Test | Prüft |
|---|---|
| `test_cat.mjs` | erster Start (Tipp), Profil über Bild/Name, Name > 48 Byte abgelehnt, Name/Foto aufs Board, zweites Handy sieht dieselbe Katze, Foto entfernen |
| `test_migrate.mjs` | Name/Foto, die früher nur im Browser lagen, werden einmal aufs Board übernommen |
| `test_app.mjs` | hell/dunkel bei 320 und 390 px: kein seitliches Scrollen, Kontrast ≥ 4,5:1, Tippflächen ≥ 44 px; Schalter, Zielgewicht, Verhalten ohne Board, `?demo` |
| `test_neu.mjs` | SD-Speicher, Firmware-Update über WLAN, eine große Schale, Chips aus dem Verlauf einem Tier zuordnen |
| `test_tiere.mjs` | Tier anlegen/löschen, Kalorien-Schalter (aus: keine Futterauswahl, keine kcal), Futterwechsel mit Datum und Löschen mit zwei Tipps, „Meine Sorten“ (eintragen, einmal antippen, löschen), Mischung (höchstens 4 Sorten, 100 %, 268,4 kcal), Richtwerte Katze/Hund, Fenster passt auf den Bildschirm, Standardnamen Milow/Aayla, Tagesziel, Hund; mit `/__scenario`: Seite „Alle“ mit Urteil, kcal mit dem Futter des Napfs zur Mahlzeit-Zeit, Chip zuordnen/entfernen; Kontrast und Tippflächen auf allen Seiten in allen drei Looks, hell und dunkel |
| `test_gesundheit.mjs` | Reiter „Tier“ mit Gesundheit: Gewicht von Hand (auch ins Profil), Sorte mit Packungsangaben (kcal aus den Bestandteilen, Zusatzstoff, gleiche Nummer nach Änderung), Nährwerte (7 Tage) gegen FEDIAF, Zusätze extra, Medikamente (Schalter, Plan mit zwei Uhrzeiten, Gabe ins Tagebuch, danach nichts fällig), zwei Klo-Besuche, Tagebuch mit Foto und Löschen mit zwei Tipps, ohne SD-Karte (Hinweis, kein „Gegeben“), SD-Karte formatieren mit zwei Tipps, Spruch ohne Verbindung; Kontrast und Tippflächen der Tier-Seite und der drei Fenster |
| `screenshots.mjs` | Bilder für die Doku: eingebauter Demo-Modus, Milow mit Bild, fester Abend als Uhrzeit; alle Reiter, dazu Tier mit Gesundheit (`*-tier.png`, `*-gesundheit.png`) und Einstellungen (`*-settings.png`); Hund, Katze + Hund (`mix-alle.png`, `mix-futterverlauf.png`) |

Voraussetzungen: Python 3, Node.js und `playwright-core` (`npm i playwright-core` in diesem Ordner oder
`OCF_NODE_MODULES=<Ordner, der node_modules enthält>`), dazu ein Chromium (`CHROME=<pfad>`; ohne Angabe wird
`chrome-headless-shell` aus dem Playwright-Cache gesucht: `npx playwright install chromium-headless-shell`).
