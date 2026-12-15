// See lang.h. The language is read once at boot: display labels and MQTT discovery are built with it, so a change
// takes effect after the restart the web API triggers.
#include "lang.h"

#include <string.h>

#include "store2.h"

extern const lang_pair_t LANG_EN[];

static const struct { const char *code; const lang_pair_t *tab; } LANGS[] = {
    {"de", NULL},   // German is the key
    {"en", LANG_EN},
    // add more here: {"fr", LANG_FR}, with main/lang_fr.c
};
#define N_LANGS ((int)(sizeof LANGS / sizeof LANGS[0]))

static int s_lang = -1;

int lang_get(void)
{
    if (s_lang < 0) {
        uint8_t v = 0;
        store2_get_u8("lang", &v);
        s_lang = v < N_LANGS ? v : 0;
    }
    return s_lang;
}

const char *lang_code(void) { return LANGS[lang_get()].code; }
int lang_count(void) { return N_LANGS; }
const char *lang_code_at(int i) { return i >= 0 && i < N_LANGS ? LANGS[i].code : NULL; }

bool lang_set_code(const char *code)
{
    for (int i = 0; i < N_LANGS; i++)
        if (!strcmp(code, LANGS[i].code)) return store2_set_u8("lang", (uint8_t)i);   // s_lang stays until restart
    return false;
}

const char *T(const char *de)
{
    const lang_pair_t *t = LANGS[lang_get()].tab;
    if (!t || !de) return de;
    for (; t->de; t++)
        if (t->de == de || !strcmp(t->de, de)) return t->tr;
    return de;
}
