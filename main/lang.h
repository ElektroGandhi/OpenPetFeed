// UI language for the display and the Home Assistant names (since 1.13.0). German is the default and the key:
// T("Kein Napf gekoppelt") returns the text in the current language, or the German text when a table lacks it.
// Format strings are keys too (T("vor %d min")); a translation must keep the same conversions in the same order
// (tools/check_i18n.py checks that). Tables: main/lang_<code>.c, registered in lang.c. The display font has
// ASCII only, so translations must be ASCII.
#pragma once

#include <stdbool.h>

typedef struct { const char *de, *tr; } lang_pair_t;

int lang_get(void);                    // index into lang_codes(): 0 = "de"
const char *lang_code(void);           // "de", "en", ...
bool lang_set_code(const char *code);  // stores it (nvs2 "lang"); false for an unknown code. Applies after a restart.
int lang_count(void);
const char *lang_code_at(int i);
const char *T(const char *de);
#define N_(s) s                // marks a key whose T() call comes later (MQTT names)
