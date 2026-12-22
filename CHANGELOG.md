# Änderungen

Versionen nach [Semantic Versioning](https://semver.org/lang/de/). Die Firmware-Version steht auf der Hub-Seite des
Displays, in der Web-App (Napf; Einstellungen → Firmware) und in `/api/state` (`version`).

## 3.14.0 – 2026-12-22
Firmware 1.15.0. **The app opens at once** – before, about 4 s on a good day and much longer with a weak Wi-Fi signal.
- **Last values first:** the app keeps its last values in the browser and shows them right away, with their age ("Stand
  von …") until the board has answered. Changes wait for the fresh values, so an old copy never overwrites a newer one.
- **App file from the browser cache:** the 90 KB no longer travel at every start (one week, `ETag`/304 on reload). After a
  firmware update the app notices the new tag (`app` in `/api/state`) and renews itself, once and never while a window is open.
- **Order of loading:** state and the newest 48 entries first, the full history (100 KB and more) last. The first visit
  ever shows placeholders and has content after a few small requests.
- **Animal photo:** kept in the browser (`photo_v` in `/api/cat`, `/api/photo?pet=N&t=…`).
- **Smaller firmware:** the uncompressed copy of the app is gone (−280 KB), updates over Wi-Fi are quicker.
- **Look:** an empty bowl is drawn empty; sniffing several times in a row is one line in the history (tap = one by one);
  filters in one row; axis numbers beside the charts instead of on the bars, weekdays below the litter bars; the active
  tab is marked; soft transitions (off with "reduce motion").

## 3.13.0 – 2026-12-21
Firmware 1.14.0. **Weight outliers** – a crooked litter box no longer bends the weight curve.
- **Discard a weight:** tap a point in the weight chart → "Wert verwerfen" (and back with "Wieder zählen"). Stored on
  the hub (`POST /api/weight/mark`), so the curve, the trend, the profile weight (daily goal) and the Home Assistant
  sensor "Gewicht (Klo)" all leave it out.
- **Automatic check (Settings, on by default):** a litter box weight more than 5 % off the median of up to 7 earlier
  weights of the 14 days before (at least 3) does not count until confirmed ("Trotzdem zählen"). Weights by hand are
  never flagged; earlier flagged days stay in the median, so a real lasting change gets through after a few days.
  Before, one wrong reading of 8.2 kg after 7.6 kg went straight into the profile and raised the daily goal.
- **API:** `GET /api/litter` adds `flag` (`off`/`ok`/`sus`), `counts` and `check`; new `POST /api/weight/mark` and
  `POST /api/weight/check`. The marks are two spare bits of the stored day, older firmware ignores them.
- **Less RAM in the MQTT task:** the state no longer copies all 180 litter days (1.8 KB) to find the newest weight.
- **Code:** `health.c` and `web_health.c` split (`health_weight.c`, `web_fields.c`, `web_weight.c`), the shared test
  bench in `tools/host_stubs/health/test_board.h`; new `tools/test_weight.sh` replays the real December data.

## 3.12.0 – 2026-12-20
Firmware 1.13.6. **Hardening and RAM** – after a review against the project's secure-coding rules (16 reviewers).
- **Foreign web pages can no longer change the hub (CSRF):** every write request that carries an `Origin` header must
  come from the hub's own address, otherwise 403. Before, a page opened on any phone in the Wi-Fi could flash firmware
  or change Wi-Fi/MQTT. The app, Home Assistant and curl are unaffected.
- **MQTT:** the stored broker password is only kept for the same broker and user (it was sent to any new broker);
  retained commands (`cmd/…` with the retain flag) are ignored; discovery and states go out with QoS 0 and the outbox
  is capped at 8 KB – a Wi-Fi drop during the discovery burst held ~30 KB of RAM (likely the 7 KB heap minimum).
- **More free RAM:** about 21.7 KB less static RAM (`/api/events` streams through the shared 1 KB buffer, boot-only
  buffers freed, setup scan list only while scanning, MQTT state as a hash), radio queue 16 instead of 48 frames,
  802.15.4 receive buffers 20 instead of 40, single display buffer (rotation draws and sends one after the other
  anyway). Measured on the board a minute after the start: free 41.6 → 76 KB, lowest 7.1 → 45–51 KB, largest block
  14.8 → 56 KB (1.13.5 after 21 h vs. 1.13.6; the lowest value is to be watched over days).
- **MQTT task stack 4 → 5 KB:** the new `stack_free` showed 284 bytes left in `mqtt_ha`. A first 1.13.6 build with
  `-Os` crashed after the update and the board went back to 1.13.5 by itself (rollback); likely this stack. `-Os`
  (13 KB less IRAM) stays off until the stacks are measured with it.
- **App load on the board:** the full history (up to 3000 entries, ~0.5 MB) is only fetched at the start, after a
  change or every 10 min, otherwise the newest 48; chips, settings, fill targets, SD and token info no longer on every
  10 s poll; no polling while the tab is hidden. Firmware upload: the progress stays visible, the wait ends after 3 min.
- **Fixes:** `/api/events` returned only 16 entries with the SD archive on; with a damaged archive entry it repeated
  entries. A meal stamped before the clock was set hid the earlier meals of the day. A dose time in the future switched
  medication reminders off for good. Two identical lid openings before the clock was set were merged at boot. A read
  error on the SD card could reset and overwrite the archive. The backlight stayed at 80 % after a restart (also at
  night). The eye animation turned jerky after about a week of uptime. "Zielgewicht ändern" with a fill plan crashed.
- **Input checks:** JSON bodies at most 192 values (a flat 2 KB array took ~48 KB heap), a body must arrive within
  30 s, invalid `/api/settings` gives 400 instead of "saved", chip ids only hex, `%00` in forms no longer cuts a value,
  a 64-character Wi-Fi key must be hex. Stored Wi-Fi data the driver refuses opens the setup instead of a boot loop.
- **Diagnosis:** `/api/storage` reports `radio_dropped` and `stack_free` per task.
- **Home Assistant integration:** a reply that is not JSON or lacks `id` is an error, not a crash; a 401 on a sent
  litter visit, tare or dose starts re-authentication; host names starting with "http" work.
- **CI and tools:** actions pinned to commit SHAs, `permissions: contents: read`, cJSON commit checked;
  `check_docs.py` also finds token prefixes, `Bearer` tokens and bidi/zero-width characters; `gitea.py` keeps the old
  release file until the new one is uploaded; `sniff.py` survives garbled lines; the test mock serves nothing outside
  `web/`. Tests: `test_abruf.mjs`, MQTT QoS/retain, future dose, meal stamped before NTP.

## 3.11.0 – 2026-12-19
Firmware 1.13.5 (app only). **Several portions a day.**
- **Refill in the history:** shows what went in per bowl ("L +94 g · R +27 g ≈ 202 kcal"), "+121 g" on the right, the
  amount in the bowls afterwards, and what the animal had eaten that day by then ("Milow had eaten 40 kcal of 226 kcal
  by then"). Food taken out is shown as such; opening the lid by hand without adding food says "nothing added" instead
  of "Napf aufgefüllt" with 0 g.
- **Home → calories:** "Refilled 2× today: 180 g ≈ 230 kcal (102 % of the daily goal)" next to what was eaten, and
  "To the daily goal: 50 kcal left" (one animal at the feeder with a daily goal).
- **History tab:** the day line says what was eaten that day against the goal ("Heute · 176 von 226 kcal · 3× Klo").
- Test: `tools/webtest/test_nachgelegt.mjs`.

## 3.10.2 – 2026-12-19
Firmware 1.13.4 (app only). **Symmetry.**
- Charts (history lanes, food per day): the same margin on the left and the right; the axis labels sit inside the
  plot with a halo, so the curves are centred in their card. Day labels of the food chart spread evenly from the first
  to the last day (before: the last label stopped short).
- Animal head: four tiles stand 2 × 2 instead of 3 + 1.
- Feeder → target weight: no separator line and gap above the fill target when it is the first thing in the card.

## 3.10.1 – 2026-12-18
Firmware 1.13.3 (app only).
- **The app waits longer before it says "not connected":** the hint comes only after 3 failed loads in a row and
  30 s without an answer; each request may take 20 s (before: one failed load and 8 s). Until then the last values
  stay on screen. Measured on the real board (Wi-Fi −80 dBm, channel 1, antenna shared with the feeder radio):
  accepting a connection took 0.04 to 25 s, the answer itself milliseconds. Nothing changed on the radio.

## 3.10.0 – 2026-12-18
Firmware 1.13.2 (the app is built into the firmware; nothing else changed on the board). **History.**
- **Animal page → History:** 2 weeks, a month, 3 or 6 months. Three lanes on the same day axis:
  - **Weight** from the litter box (dots) and by hand (squares), the ideal weight as a dashed line, a trend line
    (least squares, at least 3 values over a week) with grams and percent per week and a verdict: losing weight as
    planned (about 1 % per week, with the weeks left to the ideal weight), too fast (more than about 2 %, ask your vet),
    keeps the weight, gains; for animals that need not lose weight: stable, losing, gaining.
  - **Calories per day** of this animal from the meals of all feeders, against today's daily goal; average and days on
    target (±10 %) count finished days only; pale bars: the food of a meal is unknown.
  - **Litter box visits per day** with the average time per visit.
  Tap a point or a bar for its date and value. Only data the board already keeps (`/api/litter`, `/api/events`).
- **Insights:** biggest and smallest meal and the longest feast say on which day; new tiles "History since",
  litter visits per day and time per visit, and a bar chart of litter visits per day.
- **History tab:** the day line says how often the animals of this feeder used the litter box (e.g. "Heute · 3× Klo").
- Test: `tools/webtest/test_verlauf.mjs` (30 days of litter data, all three lanes, tapping, English).

## 3.9.1 – 2026-12-16
Firmware 1.13.1.
- **Sad and angry eyes only at the bowl:** the mood no longer stays on the display between visits. It replaces the
  big fidgety pupils only while Milow is at empty bowls (below 5 g): sad from the first visit in vain (pupils search
  the bowl slowly, the eyes droop), angry from the tenth (narrow slits, trembling). Without a cat the eyes look as
  usual; a refill (10 g or more) resets the count. Display simulator checks all steps.

## 3.9.0 – 2026-12-16
Firmware 1.13.0. **German and English.** From this version on, changelog entries are written in English; older
entries stay German.
- **Language switch:** Settings → Language (Sprache) in the app. German stays the default. The app switches at once;
  the display and the Home Assistant names (MQTT) follow after a restart the hub does by itself (~20 s). Topics and
  `unique_id`s stay the same, so Home Assistant only renames the entities. API: `lang` in `/api/settings`.
- **Translations are tables:** web app `I18N` in `web/index.html`, firmware `main/lang_<code>.c`, the German text is
  the key. More languages are welcome, see CONTRIBUTING → Translations. Checks: `tools/check_i18n.py` (firmware),
  `tools/check_i18n_web.mjs` (app), an English MQTT run that may only change names, and `test_sprache.mjs`
  (31 views without German text).
- **Repo in English:** README (German in `README.de.md`), CONTRIBUTING, SECURITY, CODE_OF_CONDUCT, LICENSES and the
  case README. `docs/` stay German.
- **Status corrected:** the feeder LEDs follow the target weight (tested on the real feeder); the integration
  OpenPetFeed is the third way to Home Assistant, tested on the PC, not yet installed with the real board. SECURITY
  and README mention the optional access key instead of "no login".
- Small fixes: "1 Mahlzeit" and "1 Jahr" instead of plurals; the age unit in Home Assistant follows the language.
  Web app: +18 KB gzipped.

## 3.8.1 – 2026-12-15
- `LICENSE` ist jetzt der reine MIT-Text; welcher Teil des Repos unter welcher Lizenz steht, steht in `LICENSES.md`
  (vorher am Ende von `LICENSE`). Damit erkennt GitHub die Lizenz, und die HACS-Prüfung besteht. An der Lizenzierung
  ändert sich nichts; `custom_components/` (Integration OpenPetFeed) ist ausdrücklich MIT.

## 3.8.0 – 2026-12-15
Firmware unverändert (1.12.1). **Home-Assistant-Integration „OpenPetFeed“ (HACS)** im selben Repo.
- `custom_components/openpetfeed` + `hacs.json`: Einrichtung per Klick (DHCP `opencatfeed*` oder IP, Zugangsschlüssel
  bei aktivem Zugangsschutz), Sensoren je Napf und Tier, Knöpfe *Waage auf null* und *Medikament gegeben*, Aktionen
  `tare`, `set_target`, `fill_target`, `med_given`, `litter_visit`, Diagnose ohne Schlüssel, Deutsch und Englisch.
- **Katzenklo-Anbindung als Option** je Tier: Besuch beim Wechsel von „letzte Benutzung“ (mit Dauer und Gewicht, wenn
  frisch), ein später nachgeliefertes Gewicht als `{"visit": false}` – wie die bisherige Automation, für jedes Klo.
- Tests gegen Home Assistant (`tools/hass/test.sh`, in `run_tests.sh`, wenn die Testumgebung da ist); GitHub-CI prüft
  zusätzlich mit hassfest und der HACS-Prüfung.

## 3.7.1 – 2026-12-15
Firmware 1.12.1 (per WLAN installierbar).
- **Traurige/wütende Augen:** „leer“ heißt jetzt **unter 5 g** (an der Schale kleben Reste, ein verschobener Napf zeigt
  ein paar Gramm). Als nachgefüllt gilt erst **ab 10 g** – die Lücke verhindert, dass die Stimmung um 5 g hin und her
  springt; dazwischen gibt es keine Stimmung, der Zähler bleibt.
- Konzept: Light (ESP32-C5/C6 ohne Display) ist eine **offene Aufgabe für Beiträge** – was ein PR mitbringen sollte, steht
  in `docs/KONZEPT_LIGHT_UND_HA.md` Abschnitt 3.4.

## 3.7.0 – 2026-12-15
Firmware 1.12.0 (per WLAN installierbar). **API v1 – Grundlage für die Light-Variante und die Home-Assistant-Integration
„OpenPetFeed“** (Konzept: `docs/KONZEPT_LIGHT_UND_HA.md`).
- `GET /api/info`: API-Version, Firmware, Variante, Geräte-ID.
- **Zugangsschutz** (ab Werk aus): Einstellungen → Zugangsschutz. Ist er an, braucht jede Änderung den Schlüssel (32
  Zeichen) als `Authorization: Bearer …` oder Cookie; Lesen bleibt im Heimnetz offen. Ein weiteres Handy fragt einmal
  nach dem Schlüssel. Vergessen? WLAN-Einrichtung am Display setzt ihn zurück.
- **Chip anlernen aus der App** (Einstellungen → Chips, 60 s) über `POST /api/learn`.
- **WLAN neu einrichten** aus der App (zweimal tippen) über `POST /api/wifi/reset`.
- **WLAN-Diagnose:** `/api/storage` meldet `wifi_rssi`, `wifi_channel` und `wifi_drops` (Verbindungsabbrüche seit dem
  Start). Anlass (15.12.): Verbindungen zum Napf-Hub dauerten 3 s oder scheiterten – gemessen mit 1.12.0 **und** 1.11.0,
  also die Funkstrecke, nicht die Firmware.
- **mDNS** war auf dem Napf-Hub nie aktiv (startet nach der IP-Vergabe und verpasst sie; `opencatfeed.local` beantwortet
  der Router). Es bleibt vorerst so; Home Assistant findet den Napf-Hub über DHCP (Integration „OpenPetFeed“).

## 3.6.0 – 2026-12-15
Firmware 1.11.0 (per WLAN installierbar). **Milows Augen zeigen, wenn er vor leeren Näpfen steht.**
- Öffnet Milow die Klappe, frisst nichts und die Schalen sind leer (zusammen unter 2 g), guckt er **traurig**: Oberlid
  fällt nach außen, große dunkle Pupillen. Nach **10 vergeblichen Besuchen** wird er **wütend**: Oberlid fällt zur
  Nase, schmale Schlitze. Bis nachgefüllt ist (5 g oder mehr in den Schalen) – dann ist alles vergessen.
- Augen-Renderer: schräges Oberlid (`eyed_state_t.brow`, `.nose`), Vorschau in `tools/eye_preview.c`, geprüft im
  Display-Simulator (traurig nach 1, wütend nach 10 Besuchen, vergessen nach dem Nachfüllen).

## 3.5.1 – 2026-12-11
Firmware 1.10.6 (per WLAN installierbar).
- **Display und App zeigen den festen Tagesplan**, solange das Füllziel aus dem Tagesziel an ist: „/ 45“ neben dem
  Gewicht am Display, „Tagesplan 45 g“ an den Schalen in der App; Füllbalken und Augen messen daran. Nur die LEDs am
  Napf bekommen den Rest des Tages (seit 3.5.0). Kein „Ziel ok“ mehr bei jeder automatischen Änderung.

## 3.5.0 – 2026-12-10
Firmware 1.10.5 (per WLAN installierbar). **Die LEDs fordern nur noch auf, was vom Tag fehlt.**
- Bisher bekam der Napf das ganze Tagesziel als Zielgewicht: Hatte Milow schon gefressen, forderten die LEDs trotzdem
  wieder bis zum vollen Tagesziel auf.
- Jetzt bekommt er, was **jetzt** in die Schalen gehört: Nass = was von der heutigen Dose noch übrig ist, Trocken = der
  Rest des Tagesziels (Tagesziel − heute gefressen − Rest der Dose) in Gramm. Hat Milow sein Tagessoll gefressen, ist
  das Ziel 0 und die LEDs fordern nichts mehr. Um Mitternacht gilt wieder der ganze Tag. Neu gesendet wird ab 2 g
  Änderung (`kcal_fill_now`, Board = App in 360 weiteren Fällen).
- App: Füllziel-Karte mit „Jetzt in den Schalen“, „Heute gefressen“ und dem Tagesplan; die Tier-Seite sagt
  „Jetzt nachlegen: … g nass + … g trocken“ oder „nichts – genug in den Schalen“.

## 3.4.4 – 2026-12-09
Firmware 1.10.4 (per WLAN installierbar). **Gefressene Menge zählt nicht mehr zu viel.**
- Ursache (09.12.): Der Napf misst das Gewicht beim Öffnen der Klappe, wenn die Katze schon auf die Schale drückt. Bei
  jedem Besuch zählten so 1–4 g zu viel, und eine leere Schale, die beim Öffnen 2,2–2,5 g zeigte, zählte jedes Mal als
  „gefressen“. Milow kam so auf 91 g, obwohl die Schalen rund 78 g verloren hatten.
- Jetzt: Ein Besuch beginnt höchstens mit dem, was nach dem letzten Ereignis übrig war. Nur Auffüllen von Hand fügt
  Futter hinzu; nach einer Tara und nach einem Neustart gilt das letzte gespeicherte Ereignis als Grundlage
  (`catstats_continuity`). Display, Kalorien, MQTT und App rechnen damit; ältere Einträge bleiben, wie sie sind.
- **Nachlegen bei offener Klappe:** Der Napf wiegt nur beim Öffnen und Schließen. Endet ein Katzenbesuch mit
  mindestens 5 g mehr, als er begann, wurde dazwischen nachgelegt. Geschätzt wird „bis zum Füllziel nachgelegt“
  (gefressen = Füllziel − Endgewicht); ohne Füllziel bleibt die Menge unbekannt (0 g). Der Verlauf markiert den
  Besuch („nachgelegt während des Besuchs – Menge geschätzt“ bzw. „unbekannt“), die Tier-Seite weist darauf hin.
  `/api/events` → `refill` (1 links, 2 rechts nachgelegt; 4/8: geschätzt).

## 3.4.3 – 2026-12-05
Firmware 1.10.3 (per WLAN installierbar). **Klo-Gewicht, das nach dem Besuch kommt.**
- Die Neakasa-Cloud meldet den Besuch sofort, die Wiegung oft erst später. Neu: `{"visit": false, "weight_kg": …}` an
  `…/tier<N>/klo/set` (oder `POST /api/litter`) trägt nur das Gewicht ein – kein zweiter Besuch, keine Zeit dazu.
  Gleiche Regel wie sonst: das leichteste Gewicht des Tages, ein Gewicht von Hand hat Vorrang, ins Profil nur bei
  höchstens 20 % Abweichung.

## 3.4.2 – 2026-12-05
Firmware 1.10.2 (per WLAN installierbar). **Kein weißer Bildschirm mehr beim Öffnen der App.**
- Ursache (05.12.): Die App zeichnete erst nach der ersten Antwort des Boards, Anfragen hatten kein Zeitlimit, und alle
  10 s begann ein neuer Ladevorgang, auch wenn der alte noch hing. Das Board beantwortet eine Anfrage nach der anderen
  (höchstens 5 Verbindungen): Ein hängendes Handy staute so den Webserver.
- Jetzt: sofort „Verbinde mit dem Napf …“, jede Anfrage höchstens 8 s (Schreiben 20 s), danach die Seite „Napf nicht
  erreichbar“; immer nur ein Ladevorgang, ein weiterer folgt direkt danach.
- Board: die App geht gzip-komprimiert übers WLAN (58 statt 185 KB).

## 3.4.1 – 2026-12-05
Firmware 1.10.1 (per WLAN installierbar).
- **Display drehen aus der App:** Einstellungen → Display am Napf → „Display um 180° drehen“ (wie der Knopf „↻ 180“ auf
  der Hub-Seite des Displays, gespeichert am Board; `/api/settings` → `display_flip`).
- Web-Wächter am Fehlerfall geprüft (05.12.2026): 120 s blockiert → Neustart nach 102 s, `reset` „Web hing 102s bei
  /api/selftest/hang“.

## 3.4.0 – 2026-12-05
Firmware 1.10.0 (per WLAN installierbar). **Füllziel aus dem Tagesziel, Web-Wächter.**
- **Füllziel aus dem Tagesziel** (je Napf, Napf-Seite und „Bearbeiten“ beim Futter): Die Nassfutter-Schale bekommt
  eine Dose (Gewicht einstellbar, ab Werk 70 g), die Trocken-Schale den Rest des Tagesziels in Gramm. Der Napf-Hub
  schickt beides als Zielgewicht an den Napf, damit die LEDs den Füllstand gemessen am Ziel zeigen, und rechnet neu,
  sobald sich Tagesziel oder Futter ändern. Für eine Diät in Stufen das Tagesziel von Hand setzen. Geht nur mit zwei
  Schalen (eine als Nassfutter markiert) und einem Tier am Napf; sonst sagt die App, was fehlt. Die Tier-Seite zeigt
  „Heute einfüllen: 1 Dose + … g trocken“.
- **Web-Wächter:** Am 04.12. liefen Augen und MQTT, aber die App war bis zum Stromziehen nicht erreichbar. Jetzt startet
  der Napf-Hub neu, wenn eine Web-Anfrage länger als 90 s hängt (Uploads 10 min) oder der Webserver dreimal hintereinander
  nicht auf eine Probe über 127.0.0.1 antwortet; `/api/storage` → `reset` nennt danach den Grund und die Anfrage.
  Prüfen am Fehlerfall: `POST /api/selftest/hang {"secs": 120}` (nur mit erlaubten Updates).
- Webserver höchstens 5 gleichzeitige Verbindungen (vorher 7 – mit MQTT und Zeitabgleich reichten die 10 Sockets knapp).
- **Tier-Seite ruhiger:** „Kater, kastriert“ als Text statt Kreis-Symbolen, Erkrankungen als Textzeile.

## 3.3.0 – 2026-12-04
Firmware 1.9.0 (per WLAN installierbar). **Tier-Seite zum Anschauen, alles Einstellbare unter „Bearbeiten“.**
- **Anzeige:** oben Name und „Bearbeiten“; darunter Foto, Geschlecht und Kastration als Zeichen (♂/♀, ✂), Alter mit
  Stufe (Jungtier, erwachsen, Senior), Geburtstagsmonat, Erkrankungen und drei Kacheln: Gewicht (vom Katzenklo oder von
  Hand), Körper (BCS bzw. Körperfett, Idealgewicht, Abweichung) und Tagesbedarf. Ohne Einschätzung führt die Kachel
  zum **Körper-Check**. Nährwerte und Klo-Verlauf sind aufklappbar. Keine Eingabefelder mehr auf der Anzeige.
- **Bearbeiten** (eigene Seite, ein Reiter je Tier, „+ Tier“): Steckbrief, Gewicht, Körper-Check, Kalorien und
  Medikamente an/aus, Tagesziel, Zusätze, Futter je Napf, Medikamentenpläne, Tier löschen.
- **Gewicht automatisch vom Katzenklo** (je Tier, ab Werk an): Ein Klo-Besuch der letzten 24 h übernimmt das Gewicht
  des Tages ins Profil, wenn es höchstens 20 % vom bisherigen abweicht. Ein Gewicht von Hand hat an seinem Tag Vorrang.
  Aus: Das Gewicht kommt nur von Hand.
- **Tagesziel automatisch** (ab Werk an) oder von Hand: Ausschalten übernimmt das aktuelle Ziel als Startwert.
- **Medikamentenpläne hochkant:** ein Plan untereinander, Uhrzeiten zwei nebeneinander; leere Pläne erst nach
  „Weiterer Plan“.
- **Kleinere Schrift** (16 statt 18 px Grundgröße) und dichtere Karten; Tippflächen bleiben mindestens 44 px.
- Board: Profilangaben aus 1.8.x werden weiter gelesen (neues Feld `flags` am Ende).

## 3.2.0 – 2026-12-04
Firmware 1.8.1 (per WLAN installierbar; nur die eingebaute App ist neu). **Tier-Seite: Gesundheitsprofil statt Formular.**
- Die Profilkarte zeigt das Tier als **Gesundheitsprofil auf einen Blick**: „Kater · kastriert · 13 Jahre (Senior) ·
  träge · geht nach draußen“, Erkrankungen, Körperzustand, Idealgewicht mit Abweichung und Tagesbedarf.
- Tierart, Geschlecht, Kastration, Aktivität, Freigang, Erkrankungen, Geburtsmonat und „löschen“ liegen hinter
  **Bearbeiten** („Profil ausfüllen“, solange nichts eingetragen ist); „Fertig“ klappt sie wieder zu.
- Die Karte Körperzustand zeigt das Ergebnis; BCS-Auswahl und Messen (Feline BMI) öffnet **Einschätzen** bzw.
  **Neu einschätzen**.

## 3.1.1 – 2026-12-04
Nur Gehäuse (Firmware bleibt 1.8.0).
- **USB-Halbschalen: Anschlag hinter der Platine.** Die Kabelkammer war breiter als die Platine und schnitt das hintere
  Ende der Nut weg: Beim Einstecken eines Micro-USB-Steckers rutschte die Platine nach innen (Rückmeldung nach dem
  Druck). Jetzt hat jede Hälfte eine Schulter 1,5 mm tief neben dem Kabelabgang; die Platinenkanten liegen je 1 mm an.
  Nachgemessen: in Ruhelage keine Überschneidung, 0,3 mm weiter innen steht die Platine an (vorher frei bis über 3 mm).
  Neu drucken: nur `3mf/Milow_P1S_schwarz_usb.3mf` (0,3 h, 4 g).

## 3.1.0 – 2026-12-04
Firmware 1.8.0 (per WLAN installierbar). **Idealgewicht und ein Kalorienziel, das zum Tier passt.**
- **Profil:** Geschlecht, kastriert, Geburtsmonat (Alter, ab 11 Jahren bei Katzen bzw. 8 bei Hunden „Senior“),
  Aktivität (träge, normal, aktiv) und „geht auch nach draußen“.
- **Körperzustand (BCS 1–9)** mit kurzer Tastbeschreibung; jeder Punkt über 5 bedeutet etwa 10 % Übergewicht. Bei
  Katzen optional **messen (Feline BMI):** Brustumfang und Unterschenkel ergeben den Körperfettanteil, das Idealgewicht
  ist dann die Magermasse bei 20 % Fett.
- **Kalorienziel automatisch:** Ruhebedarf beim Idealgewicht (70 × kg^0,75) × Faktor aus Kastration, Alter, Aktivität und
  Freigang (Katze kastriert 1,2, nicht kastriert 1,4; Hund 1,6/1,8; Senior −0,1/−0,2; träge −0,2; aktiv +0,2/+0,4;
  draußen +0,1; unter einem Jahr 2,5). Ab 5 % über dem Idealgewicht ein langsames Abnehmziel (Katze 0,8, Hund 1,0 ×
  Ruhebedarf beim Idealgewicht). Die App zeigt die Rechnung; ein Ziel von Hand hat weiter Vorrang. Tiere ohne
  Profilangaben rechnen wie bisher.
- **Freigänger:** Die App sagt, dass die kcal am Napf eine Untergrenze sind und Klo-Besuche draußen fehlen.
- **Erkrankungen** als Feld im Profil (z. B. „Arthrose, Nierenschwäche“).
- **Medikament „nur bei Bedarf“:** ein Plan ohne feste Zeiten (z. B. ein Schmerzmittel, das nicht dauerhaft gegeben
  werden soll). Er wird nie fällig, jede Gabe wird vermerkt; die App zeigt die letzte Gabe.
- Home Assistant: je Tier neu „Gewicht“, „Idealgewicht“, „Profil“, „Erkrankungen“, „Alter“, „Körperzustand“,
  „Körperfett“ und (mit Medikamenten) „Letzte Gabe“.
- **Mehr freier Arbeitsspeicher:** Die Zeichenpuffer des Displays fassen 20 statt 40 Zeilen (rund 20 KB mehr frei;
  das Display zeichnet in kleineren Stücken, etwas träger). Mit eingelegter SD-Karte war es zuletzt knapp.
- **Hänger:** Der Watchdog startet das Board nach 20 s Stillstand der Funk-Schleife neu, statt es hängen zu lassen
  (am 04.12. blieb 1.7.0 einmal stehen). `/api/storage` meldet den Grund des letzten Neustarts (`reset`) und `uptime_s`.
- Technik: Formeln in `main/kcal.c` und identisch in der App, `tools/test_kcal.sh` vergleicht 11 520 Profile;
  Profilangaben in nvs2 `px<N>` (das Profil von 1.7.0 bleibt unverändert, ein Rückfall verliert nichts).

## 3.0.0 – 2026-12-03
Firmware 1.7.0 (per WLAN installierbar, die Partitionstabelle bleibt gleich). **Reiter „Tier“ mit Gesundheit,
Einstellungen hinter dem Zahnrad, ein schlankes Display, das auch ohne App läuft.** Tiere, Chips, Verlauf und
Einstellungen bleiben; „Meine Sorten“ und der Futterverlauf ziehen beim ersten Start in den neuen Speicher `nvs2` um.
Am echten Board noch nicht installiert (Stand 03.12.2026).

**In der App**
- **Neue Navigation:** unten Heute · Verlauf · Einblicke · Tier · Napf. Die Seite „Alle“ steckt jetzt in „Heute“: Ab
  zwei Tieren schaltet oben ein Umschalter zwischen „Napf“ und „Alle Tiere“.
- **Einstellungen hinter dem Zahnrad** oben rechts: WLAN, Home Assistant (MQTT), Näpfe koppeln und entfernen, Chips,
  Display und Nachtruhe, Aussehen der App, Speicher und Firmware. Der Reiter „Napf“ zeigt nur noch den Napf: Zustand,
  Waage auf null, Zielgewicht, Klappe, Schalen, Lieblingsfutter.
- **Reiter „Tier“** (immer sichtbar): Tierwahl, Profil mit Foto, Name und Art, darunter **Gesundheit**:
  - zwei Schalter, beide ab Werk aus: „Kalorien und Ernährung“ (bisher „Kalorien zählen“) und „Medikamente“;
  - **Gewicht:** von Hand oder vom Katzenklo, mit Verlauf und Veränderung seit 4 Wochen. Das Gewicht von Hand gilt
    auch für das Tagesziel;
  - **Ernährung** (mit Kalorien-Schalter): Tagesziel, Aktivität, das Futter je Napf;
  - **Nährwerte (7 Tage):** gefressene Gramm × Packungsangaben, je 1000 kcal verglichen mit den Mindestwerten der
    FEDIAF für erwachsene Katzen oder Hunde. Protein und Fett mit Ampel („reicht“, „knapp“ ab 90 %, „zu wenig“), dazu
    Faser, Wasser aus dem Futter und die Zusatzstoffe je Tag. Hinweis, keine Diagnose;
  - **Zusätze extra** (mit Kalorien-Schalter): bis zu 6 je Tier (z. B. Gelenkpulver) mit Menge je Tag; sie stehen
    bei den Nährwerten mit;
  - **Katzenklo:** Besuche heute, Ø am Tag, Urin und Kot, Gewicht. Die Werte schickt Home Assistant (siehe unten);
  - **Medikamente:** bis zu 6 Pläne je Tier mit bis zu 4 Uhrzeiten (täglich, alle 2 oder 3 Tage, wöchentlich, mit
    Enddatum). Die App zeigt die nächste oder eine fällige Gabe. „Gegeben“ trägt die Gabe ins Tagebuch ein; ohne
    SD-Karte zählt sie nur für den Plan. Ein Plan, der heute neu angelegt wird, gilt ab jetzt: Die Gabe vom Morgen
    ist dann nicht fällig;
  - **Tagebuch:** Auffälligkeiten (Art, Text, Zeitpunkt, auf Wunsch ein Foto) und Gaben. **Nur mit SD-Karte** im Hub;
    ohne Karte steht dort ein Hinweis. Wird ein Tier gelöscht, werden seine Einträge ausgeblendet; auf der
    Karte bleiben sie stehen.
- **„Meine Sorten“ mit Packungsangaben:** Bestandteile (Protein, Fett, Faser, Asche, Feuchte) und bis zu 4
  Zusatzstoffe (z. B. Taurin in mg/kg). Jede Sorte hat eine feste Nummer, Umbenennen behält sie; die Nummer einer
  gelöschten Sorte wird nicht gleich wieder vergeben. Ein Futterwechsel speichert die Bestandteile zur Zeit des
  Einfüllens, bei einer Mischung auch ihre Sorten und Anteile.
- **„Nassfutter“ heißt jetzt „Lieblingsfutter“:** Ist diese Schale leer, macht ihr Auge das andere nach.
- **SD-Karte formatieren:** Einstellungen → Speicher, zweimal tippen. FAT32 mit dem neutralen Namen „OPENCATFEED“;
  alles auf der Karte ist danach weg.
- **Ohne Verbindung** (z. B. unterwegs) erscheint statt einer Fehlermeldung ein frecher Spruch mit dem Namen des Tiers.

**Am Display**
- **4 statt 6 Seiten:** Napf, Tara/Ziel, Verlauf, Hub. Die Seiten „Statistik“ und „Heute“ fallen weg; die Zahlen
  stehen in der App.
- **Chip anlernen** (Hub-Seite): 120 s lang gehört der nächste Chip, den ein Napf meldet, Tier 1. Gibt es noch kein
  Tier, entsteht die Katze „Milow“. Welche Chips die Klappe öffnen, lernt der Napf weiter selbst mit seiner Taste.
- **App an/aus** (Hub-Seite, zweimal tippen, Neustart): Aus heißt kein WLAN, also keine App und kein Home Assistant;
  Napf und Display laufen weiter. Ab Werk aus: Ein neues Board öffnet das Setup-WLAN erst, wenn die App an ist.
  Boards mit eingetragenem WLAN behalten „an“.
- Damit läuft der Hub auch ganz ohne App: Grammzahl, Zielgewicht, Tara, Koppeln und Chip anlernen gehen am Display.

**In Home Assistant**
- Je Tier neu: „Medikament fällig“ und „Nächste Gabe“ (nur mit Medikamenten-Schalter), „Gewicht (Klo)“ und
  „Klo-Besuche heute“.
- Neuer Befehl `opencatfeed/<id>/tier<N>/klo/set`: ein Klo-Besuch als JSON (Zeit, Gewicht, Dauer, Urin oder Kot).
  Grenzen in docs/API.md. Die Anbindung eines Katzenklos (z. B. Neakasa M1) an Home Assistant ist ein eigener,
  späterer Schritt.

**Technisch**
- **Zweiter NVS-Bereich `nvs2`:** 64 KB ab 0x7F0000, hinter den Fotos von Tier 2–4, zur Laufzeit angemeldet wie die
  Fotobereiche. Der Haupt-NVS (24 KB) war mit Kopplung, WLAN, Tieren und Futterverlauf fast voll. In `nvs2` liegen
  Sorten, Futterverlauf, Zusätze, Pläne, Klo- und Gewichtstage (180 je Tier) und `med_on`. `/api/storage` meldet die
  Belegung beider Bereiche.
- **Rückfall bleibt sicher:** 1.7.0 schreibt Sorten und Futterverlauf weiter auch im Format von 1.6.0 (`sorts`,
  `f<N>`). Ein Rückfall auf 1.6.0 sieht also den aktuellen Stand. Ändert 1.6.0 danach etwas, übernimmt 1.7.0 das beim
  nächsten Start; Sorten gleichen Namens behalten Nummer und Packungsangaben.
- **SD-Karte immer eingebunden,** sobald eine steckt (Prüfung alle 60 s), nicht nur mit Verlaufs-Archiv. Eine
  gezogene Karte erkennt das Board beim nächsten Zugriff. Neue Dateien: `opencatfeed/tagebuch.jsonl`,
  `opencatfeed/fotos/<id>.jpg`, `opencatfeed/klo.jsonl`.
- **JSON-Tiefe begrenzt:** cJSON liest rekursiv; ein tief verschachtelter Text hätte den Stack des Webservers (6 KB)
  oder der MQTT-Aufgabe überlaufen lassen. Mehr als 8 Ebenen werden vor dem Parsen abgelehnt.
- Neue Schnittstellen: `/api/extras`, `/api/meds` (mit `/given`), `/api/litter`, `/api/weight`, `/api/diary` (mit
  `/delete` und `/photo`), `/api/storage/format`. `/api/sorts` und `/api/food` tragen die Bestandteile,
  `/api/settings` hat `med_on` und `app_on`. Lange Antworten gehen in Stücken hinaus, nicht als Baum im
  Arbeitsspeicher. Details: docs/API.md.
- Display: weniger LVGL-Objekte. Spitze im Simulator 43 784 B statt 53 508 B (1.6.0), Budget jetzt 45 300 B.
- Tests: `tools/run_tests.sh` hat jetzt 12 Gruppen. Neu sind `tools/test_health.sh` (Tage in Ortszeit samt
  Zeitumstellung, Pläne, Klo- und Gewichtstage, Ring von 180 Tagen, HTTP) und `tools/test_diary.sh` (Tagebuch auf
  einer Ordner-„Karte“: Blättern, Löschen, Fotos, Kartenwechsel), dazu der Web-Test `test_gesundheit.mjs`.
  `test_pets.sh` prüft `sorts2`, `fd<N>` und den Rückfall, `test_mqtt_ha.sh` die neuen Entitäten und `klo/set`, der
  Display-Simulator „Chip anlernen“ und den App-Schalter.

**Gehäuse:** unverändert 1.4.3 – und ehrlich gesagt ein Provisorium. Beim Zusammenbau mussten Stifte abgeschnitten und
vieles geklebt werden, einige Teile kamen schon gebrochen aus dem Drucker. Wer es verbessern möchte, ist herzlich
willkommen (hardware/gehaeuse/README.md).

## 2.2.0 – 2026-12-02
Firmware 1.6.0 (per WLAN installierbar). **Eigene Sorten statt Futterdatenbank, Mischungen, Standardnamen.**
- **Futterdatenbank entfernt** (`web/futter.json`, `tools/futter/`): Im Alltag füllt man fast immer dasselbe Futter ein.
  Geblieben sind die Richtwerte für trocken und nass (Katze 375/77, Hund 347/90 kcal je 100 g).
- **Meine Sorten:** Eine Sorte wird einmal von der Packung eingetragen (kcal oder Bestandteile) und liegt danach auf dem
  Board (bis zu 16, alle Handys sehen sie); einmal Antippen füllt sie ein. Der erste Start von 1.6.0 übernimmt die Sorten,
  die schon in den Näpfen eingetragen sind. Neu: `/api/sorts`.
- **Mischung:** bis zu 4 Sorten je Schale, Anteil nach Gewicht in Prozent (zusammen 100 %); die App rechnet die kcal
  je 100 g und trägt die Mischung als „Mix: Huhn 60 % + Lachs 40 %“ in den Futterverlauf ein.
- **Futter-Fenster neu geordnet:** Meine Sorten oben, darunter Name und kcal einer neuen Sorte direkt über „Speichern“,
  der frühere Zeitpunkt eingeklappt. Fehler behoben: ein hohes Fenster ragte über den oberen Bildschirmrand, das
  Namensfeld war dann nicht erreichbar; Fenster scrollen jetzt innen.
- **Tier ohne Namen:** Ein Hund heißt Aayla, eine Katze Milow (vergeben: „Milow 2“ …), in der App und am Board.
- Tests: Sortenliste in `tools/test_pets.sh`, Futter-Fenster, Mischung und Standardnamen in `tools/webtest/test_tiere.mjs`;
  `tools/check_docs.py` prüft die Richtwerte statt der Datenbank.

## 2.1.1 – 2026-12-02
Firmware 1.5.1 (per WLAN installierbar). **Mehr freier Arbeitsspeicher und ein Speicherwächter.**
- **WLAN-Code aus dem Arbeitsspeicher in den Flash:** 46,5 KB mehr frei (IRAM 138 → 91 KB). Dazu 16 statt 32
  WLAN-Sendepuffer und keine Sende-Bündelung (AMPDU): kleinere Spitzen, wenn App und Home Assistant gleichzeitig
  fragen. Das WLAN wird dadurch etwas langsamer; bei den kleinen Datenmengen des Boards merkt man das nicht.
- **Speicherwächter:** Das Board merkt sich, wann der freie Speicher am tiefsten war und was da lief (Web-Anfrage mit
  Pfad, MQTT, Statistik, SD-Karte; „-“ = nichts davon, also WLAN, Funk oder Display). `/api/storage` meldet es unter
  `heap_low`, dazu den größten freien Block. Test: `tools/test_memwatch.sh`.
- **Der Beispielhund heißt Aayla** (vorher falsch „Ayla“): Demo, Tests und Bilder.

## 2.1.0 – 2026-12-02
**Tiere nach Chipnummer, gemeinsame Seite, Kalorien-Schalter.** Firmware 1.5.0 (per WLAN installierbar, die
Partitionstabelle bleibt gleich). Milow, ihr Chip, Profil, Futter und Verlauf werden beim ersten Start übernommen.
- **Tier und Napf getrennt:** Ein Tier kann mehrere Näpfe haben, an einem Napf können mehrere Tiere fressen. Jede
  Mahlzeit gehört dem Tier ihres Chips, egal an welchem Napf. Tiere anlegen, löschen und Chips zuordnen in der App.
- **Gemeinsame Seite** ab zwei Tieren: wer heute wie viel frisst, wer wann an welchem Napf war, wer im Schnitt der
  letzten 7 Tage mehr oder weniger als empfohlen frisst, gemeinsame Zahlen. Am Display die neue Seite „Heute“
  (je Tier ein Balken, rot über 110 % des Ziels). In Home Assistant ist jedes Tier ein eigenes Gerät.
- **Futterverlauf je Napf und Schale:** bis zu 10 Wechsel mit Datum, ein Wechsel lässt sich nachtragen (wird nach
  Zeit einsortiert) oder löschen; jede Mahlzeit rechnet mit dem Futter, das damals in der Schale dieses Napfs war.
- **Kalorien-Tracking ist ein Schalter** (Einstellungen, ab Werk aus). Aus: keine Futterauswahl, keine Kalorien in
  App, Display und Home Assistant (die Entitäten verschwinden).
- Home Assistant: das Tagesziel gehört jetzt zum Tier (Entität „Kalorienziel erreicht“ am Napf entfällt),
  `meal` meldet `pet` und `pet_name`. `/api/storage` meldet den freien Arbeitsspeicher.
- Sicherheit beim Update: läuft der LVGL-Speicher über, startet das Board neu, statt stehen zu bleiben (der
  automatische Rückfall greift); die Daten von 1.4.x bleiben für einen Rückfall erhalten. Display-Simulator mit
  Speicherbudget.
- Tests: neu `tools/test_pets.sh` (Übernahme 1.4, Futterverlauf, kcal je Tier nach Chip), Chip-Zuordnung in
  `tools/test_catinfo.sh`, Tiere und Schalter in `tools/test_mqtt_ha.sh`, Display-Szenen 22c und 26–29 (auch vier Tiere).

## 2.0.1 – 2026-12-02
Firmware 1.4.1: nur die eingebettete Web-App ist neu, sonst wie 1.4.0 (per WLAN installierbar).
- **Beispielhund Aayla:** Der Hund in Demo, Tests und Bildern heißt jetzt Aayla (vorher „Bello“; in 2.0.1 bis 2.1.0 falsch „Ayla“ geschrieben) und ist einem echten Hund
  nachgezeichnet: Stehohren, gestromtes Fell, weiße gesprenkelte Blesse, rotes Halsband. Gilt für das Logo im
  Hunde-Look, die Stimmungsgesichter und den schlafenden Hund. Demo-Gewicht 18 kg statt 12 kg.

## 2.0.0 – 2026-12-02
**Mehrere Näpfe, Hund und Katze, Kalorien, Display-Sperre.** Firmware 1.4.0 (per WLAN installierbar, die
Partitionstabelle bleibt gleich). Verlauf, Kopplung, Name und Foto bleiben erhalten; der bisherige Napf ist Napf 1.
- **Bis zu 4 Näpfe** an einem Board, je ein Tier mit Name, Foto, Art (Katze/Hund), Gewicht und Aktivität. Verlauf,
  Statistik, Tara und letzte Mahlzeit je Napf (die Napf-Nummer steht im bisher freien Byte jedes Eintrags, alte
  Einträge gehören zu Napf 1). Fotos von Tier 2–4 liegen im bisher ungenutzten Flash hinter den Partitionen.
- **Kalorien:** Futter je Schale aus der neuen Datenbank `web/futter.json` (103 geprüfte Sorten Hund und Katze aus Open
  Pet Food Facts, ODbL, Energie nach FEDIAF aus den Bestandteilen nachgerechnet, dazu Richtwerte) oder von der Packung
  (kcal oder analytische Bestandteile). Jede Mahlzeit zählt mit dem Futter, das damals in der Schale war. Tagesziel
  70 × kg^0,75 × Faktor oder von Hand. App: Kalorien heute mit Ziel, kcal je Mahlzeit, Ø kcal pro Tag. Display:
  „Kalorien heute“ und „Tagesziel“ auf der Statistik-Seite.
- **App-Aussehen nach Tier:** Katzen-Look wie bisher, Hunde-Look (Blau, Hundelogo, Hundegesicht, „Wuff!“), gemischt
  ein neutraler Look mit Pfote und Napf-Auswahl oben. Die Schalenfarben bleiben überall links türkis, rechts orange.
- **Display-Sperre:** Bedienen erst nach 5 s Drücken (Countdown ab der ersten Sekunde), 15 s ohne Berührung sperren
  wieder. Gesperrt wechselt Wischen über die Augen den Napf und zeigt kurz den Namen. Das Display bleibt im
  Katzen-Look. Ohne gekoppelten Napf oder beim WLAN-Einrichten gibt es keine Sperre.
- **Home Assistant:** Napf 1 behält alle Entitäten und Topics; Napf 2–4 sind eigene Geräte (`…/n2/…`). Neu je Napf:
  Kalorien heute, Kalorienziel erreicht, Kalorien letzte Mahlzeit; „Hund am Napf“ statt „Katze am Napf“.
- API: `?dev=N` bzw. `"dev"` in allen Napf-Befehlen, `devs` in `/api/state`, Tierprofil und Futter in `/api/cat`,
  neu `/api/pair`, `/api/forget`, `/futter.json` (siehe docs/API.md).
- Tests: `tools/test_kcal.sh` (Board = App, 128 Fälle, am Fehlerfall geprüft), Web-Test `test_tiere.mjs` (Futter,
  Ziel, Hund, Kontrast in allen Looks), MQTT mit zwei Näpfen, Fotos je Tier, Display-Simulator mit Sperre und
  zweitem Napf. Am echten Board noch nicht installiert; ein zweiter Napf war noch nicht gekoppelt.

### Gehäuse: neuer USB-Einsatz aus zwei Halbschalen An der alten Kassette brachen alle Stege: Sie lag beim Druck mit der
Deckplatte auf dem Bett, Schienen, Niederhalter und Haken standen senkrecht und hatten nur kleine Schichtflächen.
- Zwei Halbschalen, jede liegt beim Druck auf ihrer Trennfläche; Nut, Kammern und Rastarme liegen in den Schichten.
- Für die Micro-USB-Platine 15 × 14 mm (vorher 13,5 × 16). Die Platinenkante liegt in der Nut beider Hälften und
  richtet sie aus; der Tunnel im Körper hält sie zusammen.
- Hinter der Platine eine Kabelkammer (1,0 cm³) für 5–10 cm Reserve von 4 Kabeln, Ausgang geteilt (Kabel nur
  einlegen, nicht einfädeln).
- Halt im Körper: vier Rastarme (oben und unten je Hälfte), 0,45 mm Überdeckung, Dehnung 1,35 %; Lösen wie bisher
  mit dem Schraubendreher an der Hebelkerbe.
- **Körper, Kopf und alle anderen Teile sind unverändert** (STLs Byte für Byte gleich). Zum Nachdrucken genügt
  `Milow_P1S_schwarz_usb.3mf` (0,3 h, 4 g); die schwarze Gesamtplatte enthält jetzt die Halbschalen.
- Prüfungen: Einsteck-Simulation (Hälften schließen ohne Kontakt, Endlage spannungsfrei), Kollision mit dem Körper
  0 mm³, alle Platten gesliced. **Noch nicht gedruckt.**

Dazu Werkzeuge und Doku seit 1.4.3:
- **Projektabschluss:** 1.4.3 ist gedruckt und läuft (Fotos im README). Weiterarbeit nur in einer neuen Sitzung.
- README: Navigation, Status- und CI-Abzeichen, Fotos quadratisch auf den Kater zugeschnitten; Abzeichen „5 Farben“
  korrigiert (es sind 4: braun, schwarz, weiß, beige).
- CI läuft jetzt auf dem Runner der Instanz (`self-hosted`, ohne gcc): Funkprotokoll und Doku; die C-, Display- und
  Web-Tests bleiben lokal (`tools/run_tests.sh`). Vorher wartete jeder Lauf ewig auf einen `ubuntu-latest`-Runner.
- `tools/check_docs.py` prüft auch `<img>`-Pfade.
- Öffentlicher Spiegel auf GitHub (`ElektroGandhi/OpenPetFeed`); die Historie ist dafür von persönlichen Daten befreit.
  GitHub-CI fährt alle Tests außer dem Display-Simulator. `tools/gitea.py` liest Server und Repo aus der Umgebung.
Firmware unverändert 1.3.1.
- `tools/run_tests.sh` führt alle Tests ohne Board in einem Lauf aus; `tools/check_docs.py` prüft Links, Versionen,
  Prüfsummen und sucht Zugangsdaten.
- Fehler behoben: `tools/display_sim/run.sh` brach bei Pfaden mit Leerzeichen ab.
- `tools/webtest/package.json` legt `playwright-core` fest (`npm install` genügt).
- Neu: `SECURITY.md`, `CODE_OF_CONDUCT.md`, Vorlagen für Issues und Pull-Requests, CI-Workflow (Gitea Actions),
  `.editorconfig`, `docs/LEARNINGS.md` (Vorgaben, Lehren, Testliste für den ersten Druck, Verdrahtung).

## 1.4.3 – 2026-11-26
**Das ganze Brillengehäuse ist schwarz.** Bis 1.4.2 hatte der braune Kopf vorn einen Kasten um den Steckschacht; die
Steckbrille verdeckte ihn nur mit einer dünnen Manschette, gedruckt war er braun.
- Der Kopf hat keinen Kasten mehr, nur den Steckschacht mit den Rastnuten (Wand weiter ≥ 1,71 mm).
- Die Steckbrille ist das ganze Gehäuse: Front, Display-Träger und der Ring bis an die Haut, alles schwarz (12,7 cm³).
- Nur noch Bambu Lab P1S, wieder eine Platte je Farbe (der Druck nacheinander aus 1.4.2 entfällt): braun mit AMS
  10,5 h (251 Farbwechsel), schwarz 2,3 h, weiß 0,6 h, beige 0,2 h.
- `Milow_Standard.3mf` (für andere Slicer) ist wieder aktuell; in 1.4.2 lag versehentlich noch die Fassung 1.4.1 bei.
- Firmware unverändert 1.3.1.

## 1.4.2 – 2026-11-25
**Die Brillenbügel brechen nicht mehr ab.** In 1.4.1 waren sie Teil der Kopfkappe und nur 1,6 mm dünn. Beim Aufsetzen
griffen sie um den Kopf (Messung: bis 12 mm Weg in Kollision) und mussten auffedern, dabei brachen sie.
- Die Bügel sind zwei eigene schwarze Steckteile, 3,2 mm dick, von der Seite eingesteckt (je ein Stift in der Mitte).
  Sie lassen sich frei aufsetzen, nichts federt.
- Die Kopfkappe wird von hinten aufgesetzt statt von hinten oben: frei nach etwa 6 mm Weg statt nach über 10 mm,
  Hinterschnitt 11,5 % statt 16,7 % (drei Stifte). Sie liegt beim Drucken weiter auf ihrem Rand.
- **Drei Platten statt vier.** Die Steckteil-Platte druckt Rückendecke, Brille, Bügel, USB-Einsatz, Blässe und
  Innenohren mit dem AMS nacheinander, jedes Teil fertig in seiner Farbe (Druckreihenfolge „nach Objekt“, drei
  Farbwechsel, kein Spülabfall): P1S/X1C 2,1 h, A1 2,4 h. Die 50 mm hohe Kopfkappe ist dafür zu hoch und hat eine
  eigene schwarze Platte (1,1 h, A1 1,3 h). Braun mit AMS unverändert 10,6 h (A1 10,7 h).
- Firmware 1.3.1:
  - Die Augen öffnen sich nur noch nach einer Befüllung von Hand („Hand zu“). Bisher galt jeder Anstieg über 2 g als
    Befüllung, auch während die Katze fraß (Messrauschen, Kinn am Napf). Dann war ein fast leerer Napf der neue
    Bezug, und die Augen standen weit offen.
  - Die Pupille bleibt beim Schließen sichtbar, bis zum schmalsten Schlitz; in sehr schmalen Augen wird sie ein
    runder Punkt. Bisher verschwand sie unter 28 % Öffnung.

## 1.4.1 – 2026-11-25
**Die Sonnenbrille ist wieder ganz schwarz.** In 1.3.0 und 1.4.0 sah Milow aus, als trüge er eine braune Brille mit
braunen Bügeln: Der Kasten um den Steckschacht und die Bügelbänder gehörten zum braunen Kopf.
- Die Steckbrille hat jetzt eine 1,2 mm dünne schwarze Manschette. Sie gleitet beim Einstecken über den Kasten und
  endet am Gesicht; die Front deckt den ganzen Kasten ab.
- Die Bügel beginnen hinter der Manschette und sind Teil der schwarzen Kopfkappe (vier Stifte, Hinterschnitt 16,7 %).
  Die Kopfkappe hält 2 mm Abstand zum Kasten, damit die Wand über den Rastnuten der Brille dick genug bleibt
  (`wall_check.py`: ≥ 1,71 mm).
- Neu: beige Innenohren, je ein Steckteil mit einem Stift Ø 1,8 mm, auf einer eigenen Platte (0,2 h).
- Vier Platten: braun mit AMS (P1S/X1C 10,6 h, A1 10,7 h, 250 Farbwechsel), schwarz 2,2 h (A1 2,6 h), weiß 0,6 h,
  beige 0,2 h.
- Bambu-Pipeline: Auf der Mischplatte liegen kleine Teile in einer zweiten Reihe (der Reinigungsturm bleibt auf dem
  Bett). Einteilige Objekte behalten dort ihren AMS-Slot.
- Firmware unverändert 1.3.0.

## 1.4.0 – 2026-11-25
**Mischdruck: unten Details per AMS, oben Steckteile.** Die filigranen Pfoten-Steckteile fallen weg.
- Kopf und Körper sind in den unteren 22,4 mm mehrfarbig gedruckt (Körper ab dem Bett, Kopf ab der Halsnaht bis knapp
  über die Nase), nach Fotos des echten Milow: beige Schnurrhaarpolster mit dunklen Punktreihen, beige Nase mit dunklem
  Rand, dunkler Strich zum Mund und Mundlinie, weißes Kinn mit Unterlippe und Kehle, dunkle Wangenstreifen, weiße
  Socken an den Pfoten, Bein- und Keulenstreifen, Schwanz mit neun schmalen Ringen und dunkler Spitze. Der Schwanz
  liegt flacher und bleibt ganz in dieser Zone.
- Darüber einfarbig dunkelbraun mit drei Steckteilen: Rückendecke, Kopfkappe mit Ohren (beide ab 0,2 mm über der Zone)
  und Blässe (bis ganz unten, damit Weiß nicht in jeder Schicht steht).
- Drei Platten: braun mit AMS (P1S/X1C 10,8 h, A1 11,0 h, 252 Farbwechsel), schwarz 2,0 h, weiß 0,6 h. Die beige
  Platte entfällt.
- Bambu-Pipeline: Mischplatte mit vier Filamenten, jedes Teil auf seinem AMS-Slot, Reinigungsturm fest rechts neben
  den Teilen. Stiftbohrungen halten jetzt 1,6 mm Wand zu jedem Hohlraum (`wall_check.py`: ≥ 1,68 mm).
- README: der Napf als 3D-Render nach Herstellermaßen und Produktfotos, ohne Marke (`docs/bilder/napf.png`, Quelle
  `docs/bilder/quelle/napf_render.py`, Blender).
- Firmware unverändert 1.3.0.

## 1.3.0 – 2026-11-25
**Milow aus großen Steckteilen – ohne Farbwechsel.** Statt eines 28-Stunden-AMS-Drucks vier kurze Drucke, je eine Farbe.
- Grundkörper (Körper und Kopf) in Matte Dark Brown. Farbflächen als eigene, einfarbige Steckteile nach Fotos des
  echten Milow: schwarze Rückendecke mit Tigerzacken an den Flanken, schwarze Kopfkappe mit Ohren und drei
  Stirnstreifen, weiße Blässe (Kehle bis Bauch), weißes Kinn mit heller Schnauze, weiße Pfoten, beige Nase.
- Steckteile sitzen in 0,15 mm weiten Taschen und halten mit Stiften (Ø 3 mm, drei Quetschrippen) in Bohrungen;
  Stiftsockel unter dünnen Schalen. Schalen 2,4 mm (Körper), 1,6 mm (Kopf), 1,2 mm im Nacken; Kopfteile erst 3 mm
  über der Halsnaht – Wand um die Halsbuchse und über dem Steckerhohlraum ≥ 1,68 mm.
- Bambu-Projekte je Drucker und Farbe (`Milow_<Drucker>_<farbe>.3mf`): P1S/X1C braun 3,0 h, schwarz 2,3 h, weiß
  1,0 h, beige 0,1 h (A1 zusammen ≈ 7,5 h); keine Stützen in Hohlräumen. Teile mit festen Plätzen (14 mm Abstand,
  außerhalb der Sperrzone vorn links).
- App-Icon, Logo, Stimmungsgesichter und Maskottchen in den Farben des neuen Drucks.
- Werkzeuge: `farbwechsel.py` (schätzt Farbwechsel und Druckzeit aus dem Modell), Schnitte zeigen Taschen und Stifte.
- Firmware 1.3.0: Web-App mit den neuen Icons, sonst wie 1.2.x.
- README: eigene Zeichnung des Napfs (`docs/bilder/napf.svg`), damit man ihn wiedererkennt.

## 1.2.3 – 2026-11-24
Das Repo zeigt Milow in den Farben des gedruckten Gehäuses (die vier Filamente im AMS).
- Maskottchen `docs/bilder/milow.svg`, App-Icon, Logo und Stimmungsgesichter in der App: Karamell-Fell, schwarze
  Streifen und Nase, beige Backen und Innenohren, weißes Kinn. Titelbild und App-Screenshots neu.
- Firmware 1.2.3 (enthält die Web-App mit den neuen Icons, sonst wie 1.2.0); am echten Board per WLAN installiert.
- README: ehrlicher Stand aktualisiert (Firmware läuft am Board, Chipnummer im Betrieb gemeldet).

## 1.2.2 – 2026-11-24
Nur das Gehäuse, die Firmware bleibt 1.2.0. Gedruckt wird jetzt mit **vier** Filamenten, die im AMS stecken
(Dunkelbraun gibt es nicht mehr):
- Fell Matte Caramel, Streifen Matte Charcoal, helle Partien Basic Beige (Bauchband, Backen, Innenohren),
  Matte Ivory White (Kinn, Kehle, Latz, Pfoten); Nase schwarz.
- Karamell nur als 2-mm-Haut, der ganze Kern ist schwarz (spart das Fell-Filament, Spülmengen landen im
  schwarzen Inneren); der Halszapfen gehört zum schwarzen Kern.
- Kopfstreifen 20 % breiter (kräftigeres „M“ auf der Stirn), feineres Ausfransen der Streifen (keine
  Einzelpunkte auf dem hellen Fell).
- Bambu-Projekte: Kopf und Körper haben Schwarz als Objekt-Filament (Bambu druckt die Füllung damit).
- `bambu/build_all.sh` erzeugt die Filament-Profile bei jedem Lauf neu und löscht alte: vorher wären die
  Profile eines früheren Farbschemas still weiterverwendet worden.
- `bambu/support_check.py` schließt die Teile vor der Prüfung (`merge`): Bambu legt beim Speichern sehr nahe
  Eckpunkte zusammen, der große schwarze Körperteil war dadurch für die Prüfung „nicht geschlossen“.
- Verbrauch (X1C/P1S, mit Spülung): Karamell ≈ 173 g, Schwarz ≈ 105 g, Beige ≈ 84 g, Weiß ≈ 45 g; ca. 28 h.

## 1.2.1 – 2026-11-24
Nur das Gehäuse, die Firmware bleibt 1.2.0.
- USB-Klappe (Einsatz mit der Micro-USB-Buchse am Schwanzansatz) in Schwarz wie Milows Rücken statt Dunkelbraun;
  Bambu-Projekte, STL und Standard-3MF neu erzeugt.

## 1.2.0 – 2026-11-23
Die Arbeit am echten Board aus der Übergabe vom 23.11. ist mit 1.1.0 zusammengeführt.

**Neu**
- **Updates ohne Kabel:** über WLAN aus der Web-App (`POST /api/update`) oder als `opencatfeed.bin` auf der SD-Karte.
  Eine neue Version bestätigt sich nach 30 s im WLAN selbst, sonst nach 5 min Rückfall auf die alte. Abschaltbar.
  Neue Partitionstabelle mit zwei Programmbereichen (einmal per USB flashen, siehe README).
- **SD-Karte (optional):** ganzer Verlauf zusätzlich in `opencatfeed/history.bin`, dann wird nichts überschrieben.
- **Chipnummer** in jedem Verlaufseintrag und in `/api/events`; Namen je Chip (`/api/chips`, Web-App → Napf).
  Ist ein Chip benannt, zählen fremde Katzen nicht in Statistik, „letzte Mahlzeit“ und MQTT. MQTT-`meal` mit `chip`.
- **Eine große Schale** über beide Wiegezellen (`/api/bowls`, Web-App → Napf → Schalen).
- **Lieblingsschale** = die nach dem Befüllen am schnellsten leer gefressene (Display-Kachel „Liebling, leer in“);
  Statistik mit Nettogewichten nach Tara, gleiche Rechnung in Firmware und App (Paritätstest mit Zufallsverläufen).
- Web-App: Abschnitte Speicher, Firmware, Schalen, Katzen am Napf; Diagramme gestapelt je Schale.
- Diagnose: `/api/log`, `/api/get`, USB-Konsole (`status`); Napf-Firmware wird beim Napf erfragt.

**Behoben / robuster**
- WLAN-Wächter: hängt ein Verbindungsversuch 45 s, wird er neu gestartet.
- RAM: WLAN-Puffer verkleinert. LVGL behält seinen festen 48-KB-Speicher: Mit Speicher aus dem allgemeinen Heap
  (Versuch aus 1.1.0) blieb am echten Board die Bilddrehung hängen (Watchdog, danach kein WLAN).
- Foto: Die Größe der JPEG-Plätze richtet sich nach der Partition (128 KB → 40 KB); die App verkleinert die Qualität,
  bis das Foto passt. Ein Foto aus einer anderen Speicheraufteilung wird verworfen statt falsch angezeigt.

**Milow in seinen echten Farben** (nach Fotos des echten Katers, damit die Idee ihn überdauert)
- Gehäuse in den fünf Bambu-PLA-Spulen aus dem AMS: Matte Dark Brown `#7D6556` (Grundfell), Matte Charcoal
  (Streifen), Matte Caramel `#AE835B` (Backen, Bauch), Matte Ivory White (Kinn, Kehle, Latz, Pfoten), Basic Beige
  `#F7E6DE` (Nase, Innenohren).
- Mehr Schwarz wie beim echten Milow: Streifen 20 % breiter, Rückenstreifen 25 % breiter, Rücken fast schwarz.
- Weiche Übergänge: alle Farbgrenzen fransen fellartig aus statt glatter Kanten.
- Weißes Kinn als kleiner Fleck unter dem Mund, Kehle und V-Latz durchgehend weiß; der Latz folgt der Kopfneigung.
- Karamell als warmes Band an Bauch und unteren Flanken, die Streifen laufen darüber.
- Filamente heißen dunkelbraun, schwarz, karamell, weiß, beige (Dateinamen der STLs entsprechend).
- App-Icon und Logo in der App zeigen Milows Gesicht mit der Display-Brille (statt Napf bzw. Silhouette);
  Maskottchen `docs/bilder/milow.svg` in denselben Farben.

**Version:** weiter semantisch (1.2.0); ein Update erkennt die App an der Build-Kennung in `/api/storage`.

## 1.1.0 – 2026-11-23
Milow bekommt seinen Auftritt. Die Firmware bleibt 1.0.0 (unverändert).

**Gehäuse „Milow“**
- Rückenstreifen wie beim echten Milow: ein schwarzer Streifen genau auf der Wirbelsäule – am Kopf schmal, über dem
  Rücken breit, zum Schwanz wieder schmal und oben auf dem Schwanz entlang.
- 40 % mehr schwarze Streifen (77 statt 55: Rumpf, Brust, Keulen, Vorderbeine, Schwanzringe, Stirn, Kopfseiten),
  etwas schmaler, damit sie einzeln erkennbar bleiben.
- Druckdateien heißen jetzt `Milow_X1C.3mf`, `Milow_P1S.3mf`, `Milow_A1.3mf`, `Milow_Standard.3mf`.

**Repo**
- Maskottchen Milow (`docs/bilder/milow.svg`), die Geschichte hinter dem Projekt, Titelbild, animierte Augen
  (gerendert mit dem Firmware-Code, `tools/augen_gif.py`), Bildergalerie.
- README auf Deutsch, dazu `README.en.md` auf Englisch.
- App-Screenshots mit Milow und 30 Tagen Beispieldaten (`tools/webtest/screenshots.mjs`).

## 1.0.0 – 2026-11-22
Erste vollständige Ausgabe: Firmware, Web-App, Gehäuse, Doku.

**Firmware**
- Augen neu gezeichnet (Iris füllt das Auge, Fasern, Schlitzpupille, Glanzpunkte), ans Gehäuse angepasst; alle
  Funktionen des Prototyps (Füllstand, Solidarität, Farben, Brillenglas, Aufregung, Nachtruhe); neu: geschlossenes
  Lid bei leerem Napf, „^ ^“ nach einer Mahlzeit. Renderer in reinem C, schnell genug für den C6
  (nur 32-Bit-Rechnung, ein Auge pro Takt), Funkschleife mit Vorrang vor der Oberfläche.
- Statistik-Seite am Display (mit Name und Foto der Katze); Hub-Seite als Kartenliste, beim ersten Start sichtbar.
- Name und Foto der Katze auf dem Board (Partition `photo`, A/B-Plätze, stromausfallsicher; Foto entfernen).
- Home Assistant: MQTT mit Discovery, Einrichtung unter `/mqtt`.
- Setup-WLAN mit eigenem, zufälligem Passwort je Gerät (statt eines festen Passworts); öffnet sich wieder, wenn
  das Heim-WLAN nicht erreichbar ist; WLAN-Liste auf der Setup-Seite.
- WLAN- und MQTT-Seite im Design der App; zu lange Eingaben werden abgelehnt statt abgeschnitten.
- LVGL nutzt den normalen Heap (der feste 48-KB-Topf konnte volllaufen).

**Web-App**
- Keine Demo-Daten mehr am echten Board – ohne Verbindung ein Hinweis mit „Nochmal versuchen“.
- Kontraste ≥ 4,5:1, Tippflächen ≥ 44 px, 320 px Breite; Schalter statt An/Aus-Knöpfen; Farben wie am Display
  (links türkis, rechts orange); Profil über Bild/Name; Links zu WLAN und Home Assistant.

**Gehäuse „Milow“**
- Sitzender Tigerkater, Display als Sonnenbrille, 4 Druckteile, alles rastet. Bambu-Projekte für X1C/P1S/A1
  (5 Filamente, gesliced), Standard-3MF, STLs.
- Gegenüber dem ersten Entwurf: M2-Langlöcher in der richtigen Richtung, mehr Wand um Brillenschacht und
  Halszapfen, flachere Abzieh-Rampe an der Brille, größerer USB-C-Schlitz, USB-Einsatz mit gerader Rastfläche und
  Hebelkerbe, Innenraum des Körpers mit selbsttragendem Dach; keine Stützen in geschlossenen Räumen (im G-Code geprüft).

**Werkzeuge und Tests**
- Display-Simulator (`tools/display_sim`), Tests für Foto-Speicher, MQTT, Web-App (Layout, Kontrast, Offline),
  Wandstärken und Stützen; `bambu/build_all.sh` baut und prüft die Bambu-Projekte.

## 0.1.0 – 2026-11-22 – Prototyp
- Hub-Ersatz am echten Feeder Connect geprüft: Koppeln, Klappe, Chip, Gewichte, Tara, Batterie, Verlauf im Flash.
- Display mit Katzenaugen (Füllstand), Web-App, WLAN-Einrichtung, NTP. Firmware in `firmware/prototyp-2026-11-22/`.
