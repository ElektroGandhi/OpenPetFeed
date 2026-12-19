<p align="center"><img src="docs/bilder/milow.svg" width="150" alt="Milow, the OpenCatFeed mascot"></p>

<h1 align="center">OpenCatFeed</h1>

<p align="center"><b>Milow's feeder hub: offline, inside a cat, with eyes.</b><br>
The smart part for the SurePet Feeder Connect. No cloud, no €100 hub, and an app on your home screen.</p>

<p align="center">
<img alt="Version" src="https://img.shields.io/badge/Version-3.10.2-e8873a">
<img alt="Status" src="https://img.shields.io/badge/Status-Prototype%2C%20runs%20at%20Milow%27s-c77d1f">
<a href="https://github.com/ElektroGandhi/OpenPetFeed/actions"><img alt="Tests" src="https://github.com/ElektroGandhi/OpenPetFeed/actions/workflows/ci.yml/badge.svg"></a>
<img alt="ESP32-C6" src="https://img.shields.io/badge/ESP32--C6-ESP--IDF%205.5-E7352C">
<img alt="Offline" src="https://img.shields.io/badge/Cloud-none-2fa592">
<img alt="Home Assistant" src="https://img.shields.io/badge/Home%20Assistant-HACS%20%7C%20MQTT-41BDF5">
<img alt="3D printing" src="https://img.shields.io/badge/3D%20print-4%20colors%2C%20Bambu%20P1S-7a4a23">
<img alt="License" src="https://img.shields.io/badge/License-MIT%20%2B%20CC%20BY--SA-blue">
</p>

<p align="center">
<a href="#in-real-life">Photos</a> · <a href="#what-milow-does">Features</a> · <a href="#build-one-in-5-steps">Build</a> · <a href="#flashing-the-firmware">Flash</a> · <a href="#for-tinkerers">Tinkerers</a> · <a href="https://github.com/ElektroGandhi/OpenPetFeed/releases/latest">Download</a> · <a href="README.de.md">🇩🇪 Deutsch</a>
</p>

![Milow with display sunglasses and the app on a phone](docs/bilder/titelbild.png)

> **Project status (December 2026): a prototype that is good enough for us.**
> - **Software:** firmware and app run for Milow every day and do everything we need. New versions come now and then,
>   but without a roadmap.
> - **Case:** a **first draft**. It plugs together, but the mounts do not fit well and break easily; with glue it
>   holds. A real release would need reworked mounts. We most likely won't do that, because our prototype is enough for us.
>   Anyone who wants to improve the case is very welcome ([case README](hardware/gehaeuse/README.md)).

## In real life

Printed, plugged together, set up: Milow on the bedside table. The display is the sunglasses; the eyes run on the board.

<p align="center">
<img src="docs/bilder/foto_portrait.jpg" width="31%" alt="Milow from the front, eyes on the display">
<img src="docs/bilder/foto_tag.jpg" width="31%" alt="Milow in profile, black glasses housing">
<img src="docs/bilder/foto_nacht.jpg" width="31%" alt="Milow in the dark, glowing eyes">
</p>

## The story

This is **Milow**. Milow is a tabby tomcat with a black stripe right along his spine, and he has arthritis. To make
sure his food actually ends up in Milow and not in the dog, we got a **SurePet Feeder Connect**: the lid only opens
for Milow's microchip.

We wanted the smart features too. How much did he eat? When? Is the bowl still full? For that, though, we
would have needed another hub for about €100, plus a cloud account.

My wife looked at it and said: **"Solve this."**

The result is **OpenCatFeed**: a little 3D-printed Milow that sits next to the feeder. His sunglasses are a display,
and his eyes show how full the bowls are. Inside him an ESP32-C6 talks to the feeder directly over the air, with no cloud
at all. For the phone there is a home-screen app that Milow serves himself: no app store, no account, just tap and go.

<p align="center"><img src="docs/bilder/augen.gif" width="560" alt="Milow's eyes: full bowls, blinking, eating, content, half full"></p>
<p align="center"><sub>Full bowls · blink · Milow eats · content "^ ^" · eyes only as open as the bowls are full · refilled.
Rendered with the actual firmware code.</sub></p>

## What Milow does

| | |
|---|---|
| 👀 **Eyes instead of numbers** | Each eye is as open as its bowl is full: left green, right amber. Empty means the eyelid is closed. While Milow eats, the pupils get big and fidgety; afterwards a content "^ ^". If he finds the bowls empty (below 5 g), that moment looks sad instead; from the tenth visit in vain it looks angry, until the bowls are refilled. |
| 📱 **Home-screen app** | Today, history, insights, animal and feeder, with your cat's name and photo. Every phone shows the same cat. Light and dark, small screens too. If the hub cannot be reached, you get a cheeky saying instead of an error message. |
| 🐶 **Cat, dog or both** | Up to 4 animals and 4 feeders on one hub. An animal may use several feeders and several animals one feeder: every meal counts for the animal whose microchip the feeder read. The app looks like a cat app, a dog app, or neutral when both live with you. |
| 👥 **Shared page** | From two animals on, "Heute" (today) switches to "Alle Tiere" (all animals) at the top: who ate how much today, who was at which feeder when, and who eats more or less than recommended on average. |
| 🔥 **Calories and nutrition** (switch, off by default) | Food per bowl: enter your own sorts once from the pack (kcal, constituents and up to 4 additives such as taurine), after that one tap is enough; mixes of up to 4 sorts in percent; without a pack a guide value for dry or wet food. With a history: a food change can be added later, every meal is counted with the food of its time. Compared with the daily goal from the body weight. |
| 🩺 **Animal and health** | The "Tier" (animal) tab: body weight (entered or from the litter box). **History** over up to 6 months: weight with a trend line and the ideal weight ("losing weight as planned?"), calories per day against the daily goal, litter box visits per day. Tap a point for its date and value. Nutrients of the last 7 days, compared with the FEDIAF minimum values, with a traffic light. It is a hint, not a diagnosis. Extras such as joint powder. Litter box visits via Home Assistant. Medication with a plan; Home Assistant reports "Medikament fällig" (dose due). A diary for anything unusual, with photos (needs an SD card). |
| ⚖️ **Ideal weight** | Profile with sex, neutering, age, activity and outdoor access; body condition score 1–9 or, for cats, measured (feline BMI). This gives the ideal weight and a fitting calorie goal, with a gentle weight-loss goal when overweight. Outdoor cats: the app says that food eaten outside is missing. |
| ⚙️ **Settings behind the gear** | Wi-Fi, Home Assistant, feeders, chips, display, night mode, storage and firmware are behind the gear at the top right. The tabs at the bottom stay for everyday use. |
| 📟 **Display without the app** | Grams, target weight, tare, pairing and **learning a chip** all work on the display: the next chip at the feeder belongs to animal 1. Which chips open the lid, the feeder learns itself with its own button. With the "App" switch off, the hub has no Wi-Fi at all. |
| 🔒 **Display lock** | Children's hands and paws change nothing: the menu opens only after holding 5 s, a countdown shows it. Swiping over the eyes switches the feeder and shows the name. |
| 🔌 **No cloud** | No account, no original hub, no internet needed. Everything stays in your own Wi-Fi. |
| 🏠 **Home Assistant** | Own integration **OpenPetFeed** via HACS (no MQTT broker, litter box forwarding built in, [see below](#home-assistant)), or MQTT discovery: weights, last meal, meal duration, lid, animal at the bowl, calories, tare, target weight, dose due, litter box visits. One device per feeder and per animal. Home Assistant can send every litter box visit (weight, duration, urine or feces). |
| ⚖️ **Tare & target weight** | On the display or in the app, with a confirmation step, so nobody changes something by accident. |
| 🌙 **Night mode** | Display off at night, a tap wakes it. Adjustable brightness. |
| 🐾 **Who was it?** | The feeder reports the microchip. Assign it to your animal in the app. Visits of other animals are then left out. |
| ❤️ **Favorite bowl** | The bowl that is eaten empty fastest after a refill. Or keep it simple: one big bowl across both load cells. |
| 🥫 **Favorite food** | The bowl with the favorite food ("Lieblingsfutter") is often empty quickly. Once it is empty, its eye copies the other one, so nobody looks one-eyed all day. |
| 🔄 **Wireless updates** | New firmware over Wi-Fi from the app or from the SD card. If it does not start cleanly, the feeder goes back to the old one by itself. |
| 💾 **SD card** | Optionally the whole history is also kept on a microSD card, so nothing is ever lost. The diary and its photos live only there. |
| 🧹 **Formatting the SD card** | Right from the app (settings → storage, tap twice): FAT32 with the neutral label "OPENCATFEED". |
| 🖨️ **Print your own** | Fine details printed with the AMS at the bottom (muzzle, nose, paws, tail), large single-color plug-in parts above. No print takes longer than 11 h. The plan: everything snaps or plugs together. On the first print a lot had to be glued all the same. The case is a first draft: the mounts do not fit well and break easily (see [honest status](#honest-status)). |

## Languages

The app, the display and the Home Assistant names (MQTT) are available in German and English. Switch in the app
under Settings → Language (Einstellungen → Sprache). The display and the MQTT names change after a restart, which the
hub does by itself. German is the default. The HACS integration follows the language of Home Assistant. More languages
are welcome, see [CONTRIBUTING.md](CONTRIBUTING.md#translations).

## How it works

<p align="center"><img src="docs/bilder/napf.png" width="520" alt="The feeder: flat white tray with gray mat, inclined ring with microchip reader, clear side panels, split bowl with the lid flipped open"></p>
<p align="center"><i>This is the feeder: the cat puts its head through the ring (microchip reader inside), the clear lid flips back and opens the split bowl; load cells underneath weigh the food. Rendered from the manufacturer's dimensions (32 × 23 × 20 cm), without branding.</i></p>

```mermaid
flowchart LR
    N["🥣 Feeder Connect<br/>(the bowl)"] <-- "radio (IEEE 802.15.4)" --> M["🐈 Milow<br/>ESP32-C6 + display"]
    M <-- "Wi-Fi" --> A["📱 home-screen app"]
    M <-. "HTTP: integration OpenPetFeed (HACS), optional" .-> H["🏠 Home Assistant"]
    M -. "or MQTT, optional" .-> H
```

Milow replaces the original hub: he pairs with the feeder, receives lid, weights and battery, sends tare and target
weight and keeps the history (about 32,000 events). The app gets everything directly from him.

## Build one in 5 steps

1. **Print.** Open `hardware/gehaeuse/3mf/Milow_P1S_braun.3mf` (Bambu Lab P1S; four plates: `_braun` with AMS about 11 h, `_schwarz` 2.3 h, `_weiss` 0.6 h, `_beige` 0.2 h) in Bambu Studio and print.
2. **Flash.** Connect the board via USB-C and flash a single file (see [below](#flashing-the-firmware)).
3. **Assemble.** Screw the display into the glasses, pull two wires through the cat, solder the micro-USB socket, snap everything together.
4. **Wi-Fi.** The app is off by default: swipe to the hub page on the display and tap "App: aus" (app: off) twice. Milow restarts and shows the setup network and its own password. Connect your phone, enter your home Wi-Fi.
5. **Pair.** Tap "Koppeln" (pair) on the display, then press Connect on the feeder. Done. Milow is watching.

👉 Step by step (German): **[assembly guide](docs/AUFBAU.md)** · all parts: **[bill of materials](docs/STUECKLISTE.md)**

## Pictures

| Eyes behind the sunglasses | Tap: the numbers | Learning a chip, no app needed |
|:---:|:---:|:---:|
| <img src="docs/display/01_augen.png" width="270" alt="Display: eyes"> | <img src="docs/display/02_napf.png" width="270" alt="Display: bowls"> | <img src="docs/display/30_hub_chip_anlernen.png" width="270" alt="Display: learning a chip"> |
| **Target weight via −/+ only** | **History** | **Setup: big password** |
| <img src="docs/display/04_ziel_200g.png" width="270" alt="Display: target weight"> | <img src="docs/display/06_verlauf.png" width="270" alt="Display: history"> | <img src="docs/display/11_hub_wlan_einrichten.png" width="270" alt="Display: Wi-Fi setup"> |

<p align="center">
<img src="docs/app/light-home.png" width="23%" alt="App: today"> <img src="docs/app/light-timeline.png" width="23%" alt="App: history">
<img src="docs/app/light-insights.png" width="23%" alt="App: insights"> <img src="docs/app/dark-feeder.png" width="23%" alt="App: feeder, dark">
</p>
<p align="center">
<img src="docs/app/hund-home.png" width="23%" alt="App in the dog look"> <img src="docs/app/mix-home.png" width="23%" alt="App with a cat and a dog: neutral look, feeder selection at the top">
<img src="docs/app/light-futter.png" width="23%" alt="App: choosing the food"> <img src="docs/display/21_sperre_countdown.png" width="23%" alt="Display: hold 5 s to use it">
</p>
<p align="center">
<img src="docs/app/light-tier.png" width="23%" alt="App: animal tab with age, signs for sex and neutering, weight, body, daily need, nutrition"> <img src="docs/app/light-tier-bearbeiten.png" width="23%" alt="App: edit the animal: profile, weight from the litter box, automatic daily goal, food, medication"> <img src="docs/app/light-gesundheit.png" width="23%" alt="App: nutrients of the last 7 days against the FEDIAF minimum values, extras">
<img src="docs/app/light-settings.png" width="23%" alt="App: settings behind the gear with chips and display">
</p>
<p align="center"><sub>The app with 30 days of sample data (the screenshots show the German UI): top row as a cat app, middle row as a dog
app, mixed, and choosing the food, on the right the countdown of the display lock; bottom row the animal tab with its
health part and the settings behind the gear. All display pictures come from the simulator running the real UI code.</sub></p>

<p align="center"><img src="hardware/gehaeuse/bilder/explosion.png" width="80%" alt="Case: exploded view"></p>
<p align="center"><sub>Four parts: body, head, glasses (the display) and the USB insert (two half-shells) at the base of the tail.</sub></p>

## Honest status

- ✅ **Tested on a real feeder** (Feeder Connect, hardware 12 / firmware 406, with the prototype): pairing, lid,
  weights, battery, tare, history.
- ✅ **Firmware 1.12.1 (3.7.1) runs on the real board** since 2026-12-05, installed over Wi-Fi (fill targets from the daily goal, web guard; before, 1.9.0: animal page with "Edit", weight from the litter box): Milow's profile,
  conditions and an "as needed" medication entered, all values in Home Assistant; with the SD card about 50 KB of RAM
  free (1.7.0 with the card: lowest 6.7 KB, it hung once; since then smaller display buffers and a restart on hangs). With 1.5.0 (2.1.0) Milow, his chip, weight, food, settings and all 235 history
  entries were taken over. The first
  build froze at start-up (LVGL memory, see docs/LEARNINGS.md); since then the board restarts in such a case and
  rolls back to the previous version by itself.
- ✅ **Firmware 1.4.0 (2.0.0)** ran on the board before; history, pairing and name
  were kept. Several feeders, dogs, calories and the display lock are tested on the PC (simulator, board mock, Home
  Assistant templates, 128 calorie cases board = app). A second feeder has not been paired yet.
- ✅ **Firmware 1.3.1 runs on the real board**, installed over Wi-Fi with automatic rollback. The feeder reports
  Milow's microchip with every meal. Plus many tests without a board (display simulator, web app, MQTT, statistics,
  photo storage, case wall thickness, snap fits, supports in the G-code).
- ✅ **SD card is in the real board** (since 2026-12-04, 59 GB, diary and litter log ready). 🧪 Formatting from the app
  and the big bowl are still untested on the real feeder.
- 🖨️ **The case is a first draft.** Printed and plugged together (1.4.3), but the mounts do not fit well and break
  easily: pins had to be cut off, some parts came out of the printer already broken. With glue it holds. Milow stands anyway and the eyes run (photos above). A real release would need
  reworked mounts; that is not planned. Improvements are very welcome ([case README](hardware/gehaeuse/README.md)).
  Since 1.5.0 the USB insert is two half-shells, since 3.1.1 with a stop behind the board; not printed yet.
- ✅ **The feeder LEDs follow the target weight** (tested on the real feeder in December 2026): they show how full
  each bowl is compared to its target, also with the automatic fill target from the daily goal (since 1.10.0).
  🧪 The lid close delay is sent, but its effect on the feeder has not been checked.
- 🧪 **Home Assistant integration "OpenPetFeed"** (third way next to the web app and MQTT, since 3.8.0): tested on
  the PC against the board mock (Home Assistant tests, hassfest and the HACS check in CI). Not yet installed with
  the real board; there MQTT and a litter box automation still run.

What is tested how, and what comes next (German): [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md).

## Home Assistant

Two ways, one is enough (both together give doubled devices):

**Integration "OpenPetFeed" (HACS, recommended):** HACS → Integrations → ⋮ → Custom repositories →
`https://github.com/ElektroGandhi/OpenPetFeed`, type *Integration* → install **OpenPetFeed**, restart Home Assistant.
The hub shows up under Settings → Devices & services as discovered (DHCP). If not, use *Add integration* →
OpenPetFeed → IP. If access protection is on in the app,
enter the key.
- Per feeder: bowls, target weights, fill target now, battery, lid, connection; button *Tare*.
- Per animal: weight, ideal weight, eaten today, meals, calories today, daily goal, last meal, next dose, medication
  due; button *Medication given*.
- **Litter box:** *Configure* → per animal the entities of your litter box (last use, weight, stay time). Every visit
  and a weight that arrives later go to the hub. If you had your own automation for this, delete it.
- Actions: `openpetfeed.tare`, `set_target`, `fill_target`, `med_given`, `litter_visit`.
- Needs firmware 1.12.0 or newer. Code: `custom_components/openpetfeed`, tests: `tools/hass/test.sh`.

**MQTT:** in the app under Settings → Home Assistant (MQTT) enter a broker; the devices appear via MQTT discovery
(topics in [docs/API.md](docs/API.md)).

## Flashing the firmware

`firmware/` contains the ready-made firmware **1.13.4** (checksums in `SHA256SUMS`). Tool: [esptool](https://github.com/espressif/esptool)
(`pip install esptool`). Port on Windows e.g. `COM5`, on macOS `/dev/cu.usbmodem…`.

**First installation** (single file, resets all settings):
```sh
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash 0x0 firmware/opencatfeed-1.13.4-komplett.bin
```

**From 1.0.0 / 1.1.0 to 1.2.x, once over USB** (new flash layout with two app slots; pairing, Wi-Fi, tare, history
and name are kept, please upload a photo again):
```sh
cd firmware
esptool --chip esp32c6 --port /dev/ttyACM0 -b 921600 write_flash \
  0x0 bootloader.bin 0x8000 partition-table.bin 0x10000 ota_data_initial.bin 0x20000 opencatfeed.bin
```

**From 1.2.0 on, no cable:**
- Web app → gear (settings) → Firmware → "Firmware-Datei wählen" (`opencatfeed.bin`), or
  `curl --data-binary @firmware/opencatfeed.bin http://opencatfeed.local/api/update`
- or put `opencatfeed.bin` into the root folder of the SD card (FAT32) and restart.

A new version confirms itself once it has run for 30 s and joined the Wi-Fi. Otherwise the previous one starts again
after 5 minutes.

## Security

Milow has **no login** by default: anyone on the same Wi-Fi can see the values and change tare, target weight and
settings. An optional access key (Settings → Access protection) protects all changes; reading stays open in the home
network. Either way, only use it in your own home Wi-Fi, not in open networks, and don't forward the port to the internet. Passwords
(Wi-Fi, MQTT) are only stored in the board's flash and never shown again. They are not encrypted: someone holding the board
could read them. If you don't need the app, switch it off on the display (hub page, "App"): then the hub has no
Wi-Fi at all.

## For tinkerers

<details>
<summary><b>Build the firmware yourself</b></summary>

```sh
# once: install ESP-IDF 5.5 (Linux/macOS; Windows: Espressif's ESP-IDF installer)
git clone -b v5.5.6 --recursive https://github.com/espressif/esp-idf.git ~/esp/esp-idf   # tested with 5.5.6
~/esp/esp-idf/install.sh esp32c6

# clone this repo shallow: only the current state (the full history is ~640 MB because of old 3MF/STL versions)
git clone --depth 1 https://github.com/ElektroGandhi/OpenPetFeed.git && cd OpenPetFeed

. ~/esp/esp-idf/export.sh
idf.py build                       # fetches LVGL 8.4, esp_lvgl_port, mdns (versions in dependencies.lock)
idf.py -p /dev/ttyACM0 flash monitor
```
</details>

<details>
<summary><b>Tests without a board</b></summary>

| Command | Checks |
|---|---|
| **`tools/run_tests.sh [schnell]`** | **all C, Python and web tests below at once** (not the eye preview and case checks; `schnell` skips the display simulator and web app); plus `tools/check_docs.py`: dead links, versions, checksums, credentials, guide values |
| `tools/display_sim/run.sh [dir]` | real display UI (LVGL) on the PC: pictures of all pages, no clipped text, LVGL memory budget |
| `python3 tools/augen_gif.py out.gif`, `tools/eye_preview.c` | eye renderer: animation and all states |
| `tools/test_catstats.sh` | statistics on the board = formulas of the web app, also with random histories |
| `tools/test_kcal.sh` | calories: board (`main/kcal.c`) = web app, 128 cases, daily goal, energy formula |
| `tools/test_catinfo.sh` | name/photo/chip storage: A/B slots, aborted upload, power loss, chip → animal, update from 1.4 |
| `tools/test_pets.sh` | animals and food: update from 1.4, food history (sorted, correction, delete), kcal per animal by chip at several feeders, own sorts (save, full at 16, delete, taken over from the feeders), sorts with pack data in `nvs2` and rollback to 1.6.0 |
| `tools/test_health.sh` | health (`main/health.c`, `web_health.c`): days in local time incl. daylight saving changes, extras, medication plans (next dose, due), litter box and weight days, ring of 180 days, `klo.jsonl` on the SD card, HTTP API |
| `tools/test_diary.sh` | diary on the SD card (`main/diary.c`): newest first, per animal, paging, delete incl. photo, card swap, broken lines, doses for the medication, no card |
| `tools/test_memwatch.sh` | memory watch (`main/memwatch.c`): lowest free heap, when, what ran |
| `tools/test_mqtt_ha.sh` | MQTT: discovery JSON, HA templates (Jinja2), commands, health per animal, litter box visits (`klo/set`), client restart |
| `tools/webtest/run.sh` | web app against a board mock: upload, second phone, offline, 320 px, contrast, touch targets, storage, update, big bowl, chips; `test_gesundheit.mjs`: animal tab with health, diary with and without SD card, formatting, saying when offline |
| `python3 tools/test_surepet.py` | radio protocol: decoder/encoder |
| `hardware/gehaeuse/generator/` | `wall_check.py`, `insertion_test.py`, `bambu/support_check.py`: walls, snap fits, supports |

Needs: gcc, zlib, Node.js, Python 3 with `jinja2`, ESP-IDF (cJSON for the MQTT test); for the display simulator run `idf.py build` first (fetches LVGL); for the web tests
`npm install` in `tools/webtest/` and Chromium (`npx playwright install chromium-headless-shell`).
</details>

<details>
<summary><b>What is where</b></summary>

| | |
|---|---|
| `main/` | firmware: radio (`radio.c`, `surepet_proto.c`, `hub.c`), UI and eyes (`ui_hub.c`, `eye_draw.c`), Wi-Fi and app (`net.c`, `web.c`), history and statistics (`catlog.c`, `catstats.c`), name/photo/chips (`catinfo.c`), animals, food, own sorts (`pets.c`, `kcal.c`), health (`health.c`, `web_health.c`), diary (`diary.c`, `web_diary.c`), second NVS area `nvs2` (`store2.c`), settings (`settings.c`), memory watch (`memwatch.c`), MQTT (`mqtt_ha.c`), updates (`ota.c`), SD card (`storage.c`), USB console (`console.c`) |
| `web/` | the app, a single HTML file, embedded in the firmware |
| `hardware/gehaeuse/` | 3MF, STL, pictures and the generator everything is made from ([README](hardware/gehaeuse/README.md)) |
| `docs/` | [assembly](docs/AUFBAU.md), [parts](docs/STUECKLISTE.md), [API](docs/API.md), [radio protocol](docs/PROTOKOLL.md), [development](docs/ENTWICKLUNG.md) (German) |
| `tools/` | flashing, captures, display simulator, tests |
| `firmware/` | ready-made firmware, plus the prototype tested on the real feeder |
</details>

## Thanks

To everyone who decoded the Feeder Connect radio protocol before us:
[mretallack/catfeeder](https://github.com/mretallack/catfeeder) and
[PetHubLocal](https://github.com/PetHubLocal/pethublocal) (Peter Lambrechtsen). Without your work Milow would never
have understood the first word. More in [docs/PROTOKOLL.md](docs/PROTOKOLL.md).

## Legal

OpenCatFeed is an independent hobby project and is **not affiliated with Sure Petcare**. "SurePet", "Sure Petcare"
and "Feeder Connect" are trademarks of their owners and are only mentioned to describe which device the firmware
works with. No logos, graphics or software from Sure Petcare are used; the radio protocol was analyzed for
interoperability. Use at your own risk. Milow does not replace looking into the bowl.

## License

Code (`main/`, `web/`, `tools/`, `custom_components/`, `hardware/gehaeuse/generator/`): [MIT](LICENSE) ·
models, pictures and docs: [CC BY-SA 4.0](LICENSE-CC-BY-SA-4.0.txt) ·
`components/`: third-party code with its own licenses ([NOTICE](components/NOTICE.md)) · overview: [LICENSES.md](LICENSES.md)

<p align="center"><sub>Ideas by BLOTTO, vibed by OPUS</sub></p>

Contributing: [CONTRIBUTING.md](CONTRIBUTING.md) · Changes: [CHANGELOG.md](CHANGELOG.md) · Security: [SECURITY.md](SECURITY.md) · Notes (German): [docs/LEARNINGS.md](docs/LEARNINGS.md)

<p align="center"><sub>Made with 🐾 for Milow, and for every cat that doesn't want to share its bowl.</sub></p>
