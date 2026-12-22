# Web app tests without a board

`mock_board.py` imitates the board API of firmware 1.7.0 (`docs/API.md`): animals separate from the feeders
(`/api/cat?pet=N`, `/api/pet/delete`, `/api/chips` with animal), food per feeder with history, constituents and mix
(`/api/food`), own sorts ("Meine Sorten") with number and pack data (`/api/sorts`, at most 16), default names
Aayla/Milow, `kcal_on`, `med_on`, health (`/api/extras`, `/api/meds`, `/api/litter`, `/api/weight`; which weights count,
`/api/weight/mark` and `/api/weight/check` in `mock_weight.py`, same rule as firmware 1.14.0), diary with photos
(`/api/diary`, only with an "SD card"), `/api/storage/format`, every event with its animal (`pet`, same rules as
`main/pets.c`), `/api/state` with `devs[].pets` and `pets[]`. It checks uploads like the firmware does (preview image
exactly 18432 B, JPEG starts with FF D8, at most 104 KB).
`/__board` shows the mock state, `/__down` and `/__up` switch the "board" off and on again, `/__nocard` and `/__card`
pull the SD card and put it back in, `/__scenario` sets up two feeders with Milow (cat) and Aayla (dog), with a food
change at feeder 1 in the middle of today.

```sh
tools/webtest/run.sh               # all tests
tools/webtest/run.sh docs/app      # plus the screenshots for the docs (Milow, 30 days of sample data)
```

| Test | Checks |
|---|---|
| `test_cat.mjs` | first start (hint), profile via picture/name, name > 48 bytes rejected, name/photo to the board, a second phone sees the same cat, remove photo |
| `test_migrate.mjs` | name/photo that used to live only in the browser are moved to the board once |
| `test_app.mjs` | light/dark at 320 and 390 px: no horizontal scrolling, contrast ≥ 4.5:1, touch targets ≥ 44 px; switches, target weight, behavior without a board, `?demo` |
| `test_neu.mjs` | SD storage, firmware update over Wi-Fi, one big bowl, assigning chips from the history to an animal |
| `test_tiere.mjs` | add/delete an animal, calorie switch (off: no food choice, no kcal), food change with a date and deleting with two taps, own sorts (enter, one tap, delete), mix (at most 4 sorts, 100 %, 268.4 kcal), guide values cat/dog, dialog fits the screen, default names Milow/Aayla, daily goal, dog; with `/__scenario`: page "Alle" (all) with verdict, kcal with the food that was in the feeder at meal time, assign/remove a chip; contrast and touch targets on all pages in all three looks, light and dark |
| `test_gesundheit.mjs` | "Tier" (animal) tab with health: weight by hand (also into the profile), sort with pack data (kcal from the constituents, additive, same number after a change), nutrients (7 days) against FEDIAF, extras, medication (switch, plan with two times, dose into the diary, then nothing due), two litter box visits, diary with photo and deleting with two taps, without SD card (hint, no "Gegeben" (given)), formatting the SD card with two taps, saying when offline; contrast and touch targets of the animal page and the three dialogs |
| `test_sprache.mjs` | language switch: English stored on the board, `<html lang>` follows, restart note; 31 views and sheets without German text (pet and food names excluded as data); back to German, also after a reload |
| `test_verlauf.mjs` | history: weight trend (tap: sheet of the day), calories per day, litter visits; dated records in insights |
| `test_nachgelegt.mjs` | refills: what went in per bowl with kcal, what the animal had eaten by then, "Refilled n× today" against the daily goal |
| `test_abruf.mjs` | load on the board (3.12.0): full history only at the start, then `?limit=48` merged without duplicates; chips, settings, fill, storage and token not on every poll; no requests while the tab is hidden; `esc()` masks `'`; photo delete without a key opens the key dialog; the mock serves nothing outside `web/` |
| `test_ausreisser.mjs` | weight outliers (3.13, board 1.14.0): a litter box value 12 % off the days before is a hollow ring, not in the line or the trend; tapping the chart opens a sheet (date, value, source, % off); "Wert verwerfen", "Wieder zählen", "Trotzdem zählen", "Wieder automatisch prüfen" send `POST /api/weight/mark`; the switch under "Bearbeiten" sends `POST /api/weight/check`; ring ≥ 3:1, sheet text ≥ 4.5:1 and buttons ≥ 44 px light and dark; English |
| `test_start.mjs` | quick start (3.14, board 1.15.0): placeholders, content before the full history; second start with a silent board shows the last values with their age and blocks changes; values of yesterday are not today's; a broken snapshot does not stop the app; app file from the browser cache, renewed once after a firmware update; grouped sniffing, empty bowl |
| `../check_i18n_web.mjs` | runs first: every `t('…')` key and every fill-target reason from `main/fill.c` has an English entry with the same `{placeholders}`; unused entries are warnings |
| `screenshots.mjs` | pictures for the docs: built-in demo mode, Milow with picture, a fixed evening as the time; all tabs, plus animal with health (`*-tier.png`, `*-gesundheit.png`) and settings (`*-settings.png`); dog, cat + dog (`mix-alle.png`, `mix-futterverlauf.png`) |

Requirements: Python 3, Node.js and `playwright-core` (`npm i playwright-core` in this folder, or
`OCF_NODE_MODULES=<folder that contains node_modules>`), plus a Chromium (`CHROME=<path>`; if not set,
`chrome-headless-shell` is looked up in the Playwright cache: `npx playwright install chromium-headless-shell`).
