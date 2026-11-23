# Web-App-Tests ohne Board

`mock_board.py` bildet die Board-API nach (inkl. `/api/cat`, `/api/photo` mit DELETE) und prüft Uploads wie die
Firmware (Vorschaubild genau 18432 B, JPEG beginnt mit FF D8, max. 104 KB). `/__board` zeigt den Mock-Zustand,
`/__down` und `/__up` schalten das „Board“ aus und wieder ein.

```sh
tools/webtest/run.sh               # alle Tests
tools/webtest/run.sh docs/app      # dazu die Screenshots für die Doku (Milow, 30 Tage Beispieldaten)
```

| Test | Prüft |
|---|---|
| `test_cat.mjs` | erster Start (Tipp), Profil über Bild/Name, Name > 48 Byte abgelehnt, Name/Foto aufs Board, zweites Handy sieht dieselbe Katze, Foto entfernen |
| `test_migrate.mjs` | Name/Foto, die früher nur im Browser lagen, werden einmal aufs Board übernommen |
| `test_app.mjs` | hell/dunkel bei 320 und 390 px: kein seitliches Scrollen, Kontrast ≥ 4,5:1, Tippflächen ≥ 44 px; Schalter, Zielgewicht, Verhalten ohne Board, `?demo` |
| `screenshots.mjs` | Bilder für die Doku: eingebauter Demo-Modus, Milow mit Bild, fester Abend als Uhrzeit |

Voraussetzungen: Python 3, Node.js und `playwright-core` (`npm i playwright-core` in diesem Ordner oder
`OCF_NODE_MODULES=<Ordner, der node_modules enthält>`), dazu ein Chromium (`CHROME=<pfad>`; ohne Angabe wird
`chrome-headless-shell` aus dem Playwright-Cache gesucht: `npx playwright install chromium-headless-shell`).
