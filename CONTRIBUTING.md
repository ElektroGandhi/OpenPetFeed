# Contributing

Thanks for your interest! OpenCatFeed is a hobby project. Bug reports, measurements on your own feeder and
improvements are welcome. Issues and pull requests can be in English or German.

## Reporting bugs
Please include the firmware version (hub page on the display, or `version` in `/api/state`), the feeder hardware and
firmware (hub page), what happened and what you expected. A serial log helps most:
`tools/capture.sh fehler 120` (writes `captures/fehler.log`). **Check before you attach it:** blank out Wi-Fi names,
passwords and MQTT credentials.

## Changes
1. Build: `idf.py build` must finish without warnings from `main/`.
2. Tests that run without a board: **`tools/run_tests.sh`** (all at once; details in the README, section
   "Tests without a board"). Without LVGL and Chromium: `tools/run_tests.sh schnell`. CI: Gitea runs
   `tools/run_tests.sh ci` on every pull request (radio protocol and docs), GitHub runs all tests except the display
   simulator. Please run the other tests locally.
3. Case: only change it through the generator (`hardware/gehaeuse/generator/`), never edit the STL/3MF files by hand.
   Afterwards run `wall_check.py`, `insertion_test.py` and `bambu/build_all.sh`.
4. The rules for operation and look are in [docs/ENTWICKLUNG.md](docs/ENTWICKLUNG.md) (German). Please follow them
   (large type, never negative grams, colors left turquoise and right orange, and so on).
5. No credentials, and no trademarks, logos or graphics of Sure Petcare.

## Translations

German is the default language and the key for every translation. A new language has three parts. Each part works
on its own, so a pull request for only one of them is fine too.

- **Web app** (`web/index.html`): add a dictionary for your language to `I18N` and the language to `LANGS`. The key is
  the German text, the value is your translation. Placeholders in braces such as `{n}` must be the same in the
  translation.
- **Firmware** (display and the MQTT names in Home Assistant): add a table `main/lang_<code>.c` with
  {German, translation} pairs and register it in `LANGS` in `main/lang.c`. `python3 tools/check_i18n.py --keys`
  prints all German keys to start from. Format strings like `"vor %d min"` are keys
  as well; the translation must keep the same conversions in the same order. The display font only has ASCII
  characters (umlauts are transliterated), so firmware translations must be plain ASCII.
- **Home Assistant integration**: add `custom_components/openpetfeed/translations/<code>.json`, with `en.json` as the
  template.

Then run `python3 tools/check_i18n.py` and `tools/run_tests.sh`.

## More

Security questions: [SECURITY.md](SECURITY.md). How we treat each other: [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md).
Background, requirements and lessons from development (German): [docs/LEARNINGS.md](docs/LEARNINGS.md).

Code is licensed under MIT, models, pictures and docs under CC BY-SA 4.0. By contributing you agree to this.

## Wanted: OpenCatFeed Light

A variant without a display, for a bare ESP32-C6 or ESP32-C5 dev board (8 MB flash), for everyone who only wants the
software. We are not building it ourselves, so a pull request is very welcome. What it should include is described in
[docs/KONZEPT_LIGHT_UND_HA.md](docs/KONZEPT_LIGHT_UND_HA.md), section 3.4 (German).
