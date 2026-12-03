// Host test of main/diary.c (diary on the SD card): the "card" is a folder (storage_card_take returns it or NULL).
// Adding and listing newest first, filter by animal, paging over many entries, deletion (entry and photo gone),
// ids after a restart and after a card swap, broken lines, umlauts, medication doses reaching health.c, photos,
// no card, the card lock, how much of the file is read, and a random run against a model in RAM.
// Build and run: tools/test_diary.sh (twice: normal, and with a pending set of 2 so it overflows all the time).
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static long g_read_bytes;   // everything diary.c reads from the card
static ssize_t t_read(int fd, void *b, size_t n)
{
    ssize_t r = read(fd, b, n);
    if (r > 0) g_read_bytes += r;
    return r;
}
#define read t_read
#include "../main/diary.c"
#undef read

static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

// ---- the card (storage.c) and health.c
static char g_root[300];
static bool g_card = true;
static int g_held, g_nested, g_takes;
const char *storage_card_take(int ms)
{
    (void)ms;
    if (g_held) g_nested++;
    if (!g_card) return NULL;
    g_held++;
    g_takes++;
    return g_root;
}
void storage_card_release(void) { g_held--; }

static int g_med_n, g_med_pet;
static uint32_t g_med_t;
void health_med_given(int pet, uint32_t t) { g_med_n++; g_med_pet = pet; g_med_t = t; }
// nvs2 for the hidden entries of deleted animals ("dfl")
static uint8_t g_dfl[16];
static size_t g_dfl_n;
bool store2_get(const char *k, void *b, size_t *n) { if (strcmp(k, "dfl") || !g_dfl_n || *n < g_dfl_n) return false; memcpy(b, g_dfl, g_dfl_n); *n = g_dfl_n; return true; }
bool store2_set(const char *k, const void *b, size_t n) { if (strcmp(k, "dfl") || n > sizeof g_dfl) return false; memcpy(g_dfl, b, n); g_dfl_n = n; return true; }

static char g_base[200];
static void use_card(const char *name)
{
    snprintf(g_root, sizeof g_root, "%s/%s", g_base, name);
    mkdir(g_root, 0775);
    g_card = true;
}

static void reboot(void)   // RAM is lost, the card stays
{
    if (s_up.fd >= 0) close(s_up.fd);
    if (s_rd.fd >= 0) close(s_rd.fd);
    memset(&s_cur, 0, sizeof s_cur);
    memset(&s_ids, 0, sizeof s_ids);
    s_up.fd = s_rd.fd = -1;
    s_up.id = 0;
    s_err = 0;
}

static bool lock_ok(void) { return g_held == 0 && g_nested == 0; }

static void raw_append(const char *text)
{
    char p[400];
    snprintf(p, sizeof p, "%s/tagebuch.jsonl", g_root);
    FILE *f = fopen(p, "ab");
    fputs(text, f);
    fclose(f);
}

static int count_in_file(const char *needle)
{
    char p[400], line[4096];
    snprintf(p, sizeof p, "%s/tagebuch.jsonl", g_root);
    FILE *f = fopen(p, "rb");
    int n = 0;
    while (f && fgets(line, sizeof line, f)) if (strstr(line, needle)) n++;
    if (f) fclose(f);
    return n;
}

static bool exists(const char *rel)
{
    char p[400];
    struct stat st;
    snprintf(p, sizeof p, "%s/%s", g_root, rel);
    return stat(p, &st) == 0;
}

static long file_size(void)
{
    char p[400];
    struct stat st;
    snprintf(p, sizeof p, "%s/tagebuch.jsonl", g_root);
    return stat(p, &st) == 0 ? (long)st.st_size : -1;
}

static uint32_t add(int pet, int kind, uint32_t t, const char *cat, const char *text, const char *dose)
{
    diary_entry_t e = {.pet = (int8_t)pet, .kind = (uint8_t)kind, .t = t};
    snprintf(e.cat, sizeof e.cat, "%s", cat);
    snprintf(e.text, sizeof e.text, "%s", text);
    snprintf(e.dose, sizeof e.dose, "%s", dose);
    return diary_add(&e) ? e.id : 0;
}

static bool upload(uint32_t id, const uint8_t *d, uint32_t n, uint32_t piece)
{
    if (!diary_photo_begin(id, n)) return false;
    for (uint32_t o = 0; o < n; o += piece)
        if (!diary_photo_write(d + o, n - o < piece ? n - o : piece)) { diary_photo_abort(); return false; }
    return diary_photo_end();
}

// ---- the model: what the diary must contain
typedef struct { uint32_t id; int pet; bool del, photo; } model_t;
static model_t M[3000];
static int MN;
static uint32_t g_rand = 12345;
static uint32_t rnd(uint32_t n) { g_rand = g_rand * 1103515245u + 12345u; return (g_rand >> 8) % n; }

static void model_add(uint32_t id, int pet) { M[MN++] = (model_t){id, pet, false, false}; }

// Pages through the diary (page entries per call) and compares with the model; mode 1: peek between the pages
// (as the web server does), mode 2: forget the cursor before every page (as after a restart)
static int compare_paging(int pet, int page, int mode)
{
    static diary_entry_t buf[64];
    int bad = 0, k = MN - 1;
    uint32_t before = 0;
    for (;;) {
        if (mode == 2) memset(&s_cur, 0, sizeof s_cur);
        int n = diary_list(pet, before, buf, page);
        if (n < 0) return 1000;
        for (int i = 0; i < n; i++) {
            while (k >= 0 && (M[k].del || (pet >= 0 && M[k].pet != pet))) k--;
            if (k < 0 || buf[i].id != M[k].id || buf[i].pet != M[k].pet || buf[i].photo != M[k].photo) bad++;
            k--;
        }
        if (n < page) break;
        before = buf[n - 1].id;
        if (mode == 1) {
            diary_entry_t one;
            int m = diary_list_peek(pet, before, &one, 1);
            int j = k;
            while (j >= 0 && (M[j].del || (pet >= 0 && M[j].pet != pet))) j--;
            if (m != (j >= 0) || (m == 1 && one.id != M[j].id)) bad++;
        }
    }
    while (k >= 0 && (M[k].del || (pet >= 0 && M[k].pet != pet))) k--;
    return bad + (k >= 0);   // entries the listing did not bring
}

int main(int argc, char **argv)
{
    snprintf(g_base, sizeof g_base, "%s", argc > 1 ? argv[1] : "/tmp");
    printf("pending set: %d\n", DIARY_PENDING);
    diary_entry_t out[64];
    const uint8_t JPG[] = {0xFF, 0xD8, 1, 2, 3, 4, 5, 6, 7, 8};

    // ---------------------------------------------------------------- no card
    g_card = false;
    CHECK(!diary_ready(), "ohne Karte: diary_ready() falsch");
    diary_entry_t e = {.pet = 0, .kind = DIARY_MED, .t = 100};
    strcpy(e.cat, "Prednisolon");
    CHECK(!diary_add(&e) && diary_error() == DIARY_E_CARD && g_med_n == 0, "ohne Karte: Eintrag scheitert (Karte), keine Gabe");
    CHECK(diary_list(-1, 0, out, 10) == -1, "ohne Karte: Liste -1");
    CHECK(!diary_delete(1) && diary_error() == DIARY_E_CARD, "ohne Karte: Loeschen scheitert");
    uint32_t sz;
    CHECK(!diary_photo_begin(1, sizeof JPG) && diary_error() == DIARY_E_CARD, "ohne Karte: Foto hochladen scheitert");
    CHECK(!diary_photo_open(1, &sz) && diary_error() == DIARY_E_CARD, "ohne Karte: Foto lesen scheitert");
    char path[300];
    CHECK(!diary_photo_path(1, path, sizeof path), "ohne Karte: kein Fotopfad");
    CHECK(lock_ok(), "ohne Karte: Sperre stimmt");
    snprintf(g_root, sizeof g_root, "%s/gezogen/opencatfeed", g_base);   // "mounted", but the folder is unreadable
    g_card = true;
    CHECK(diary_list(-1, 0, out, 10) == 0, "Ordner fehlt (ENOENT): leeres Tagebuch");
    snprintf(g_root, sizeof g_root, "/proc/version");   // a file as folder: ENOTDIR, like a card that does not answer
    CHECK(diary_list(-1, 0, out, 10) == -1 && diary_error() == DIARY_E_CARD, "Karte antwortet nicht: Liste -1 (nicht leer)");
    CHECK(add(0, DIARY_OBS, 1, "x", "", "") == 0 && diary_error() == DIARY_E_IO, "Karte antwortet nicht: kein Eintrag mit Id 1");

    // ---------------------------------------------------------------- add, list, filter, umlauts, doses
    use_card("a");
    CHECK(diary_ready() && diary_list(-1, 0, out, 10) == 0, "leere Karte: bereit, Liste leer");
    uint32_t i1 = add(0, DIARY_OBS, 1000, "Erbrechen", "nach dem Fressen", "");
    uint32_t i2 = add(1, DIARY_OBS, 2000, "Durchfall", "", "");
    uint32_t i3 = add(0, DIARY_OBS, 3000, "Fell", "glänzt", "");
    CHECK(i1 == 1 && i2 == 2 && i3 == 3, "Ids 1, 2, 3");
    int n = diary_list(-1, 0, out, 10);
    CHECK(n == 3 && out[0].id == 3 && out[1].id == 2 && out[2].id == 1, "neueste zuerst");
    CHECK(n == 3 && out[2].t == 1000 && out[2].pet == 0 && !strcmp(out[2].cat, "Erbrechen") &&
          !strcmp(out[2].text, "nach dem Fressen") && out[2].kind == DIARY_OBS && !out[2].photo, "Felder kommen zurueck");
    n = diary_list(0, 0, out, 10);
    CHECK(n == 2 && out[0].id == 3 && out[1].id == 1, "Filter Tier 0");
    n = diary_list(1, 0, out, 10);
    CHECK(n == 1 && out[0].id == 2, "Filter Tier 1");
    CHECK(diary_list(2, 0, out, 10) == 0, "Filter Tier 2: nichts");
    n = diary_list(-1, 3, out, 10);
    CHECK(n == 2 && out[0].id == 2, "before_id: nur aeltere");

    const char *uml = "Würgt, äöüß ÄÖÜ € – „Zitat“ \"quote\" back\\slash\nzweite Zeile\tTab";
    uint32_t iu = add(2, DIARY_OBS, 4000, "Übelkeit", uml, "");
    n = diary_list(2, 0, out, 1);
    CHECK(n == 1 && out[0].id == iu && !strcmp(out[0].text, uml) && !strcmp(out[0].cat, "Übelkeit"), "Umlaute, Anfuehrungszeichen, Zeilenumbruch bleiben");
    uint32_t ic = add(2, DIARY_OBS, 4001, "x", "a\x01" "b\r\nc\x7f", "");
    n = diary_list(2, 0, out, 1);
    CHECK(n == 1 && out[0].id == ic && !strcmp(out[0].text, "a b\nc "), "Steuerzeichen werden Leerzeichen, CR faellt weg");
    diary_entry_t cut = {.pet = 2, .kind = DIARY_OBS, .t = 5};
    memset(cut.cat, 'a', 18);
    cut.cat[18] = (char)0xC3;   // first half of an "ä": does not fit any more
    cut.cat[19] = 0;
    CHECK(diary_add(&cut) && diary_list(2, 0, out, 1) == 1 && strlen(out[0].cat) == 18, "halbes UTF-8-Zeichen am Ende wird abgeschnitten");
    diary_entry_t full = {.pet = 3, .kind = DIARY_MED, .t = 6};
    memset(full.cat, '"', 19);
    memset(full.text, '"', 239);
    memset(full.dose, '\\', 15);
    CHECK(diary_add(&full) && diary_list(3, 0, out, 1) == 1 && strlen(out[0].text) == 239 && out[0].text[238] == '"' &&
          strlen(out[0].cat) == 19 && strlen(out[0].dose) == 15 && out[0].kind == DIARY_MED, "volle Felder voller Sonderzeichen passen in eine Zeile");

    g_med_n = 0;
    uint32_t im = add(1, DIARY_MED, 7777, "Prednisolon", "mit Leberwurst", "1/2 Tablette");
    CHECK(im && g_med_n == 1 && g_med_pet == 1 && g_med_t == 7777, "Gabe meldet health_med_given(Tier, Zeit)");
    add(1, DIARY_OBS, 7778, "Husten", "", "");
    CHECK(g_med_n == 1, "Beobachtung meldet keine Gabe");
    n = diary_list(1, 0, out, 10);
    CHECK(n >= 2 && out[1].id == im && out[1].kind == DIARY_MED && !strcmp(out[1].dose, "1/2 Tablette"), "Gabe mit Dosis in der Liste");
    uint32_t now = (uint32_t)time(NULL);
    e = (diary_entry_t){.pet = 0, .kind = DIARY_OBS};
    strcpy(e.cat, "jetzt");
    CHECK(diary_add(&e) && e.t >= now - 5 && e.t <= now + 5, "ohne Zeit: jetzt");
    CHECK(diary_photo_path(9, path, sizeof path) && strstr(path, "/fotos/9.jpg"), "Fotopfad");
    char js[700];
    diary_entry_t je = {.id = 5, .t = 6, .pet = 1, .kind = DIARY_MED, .photo = true};
    strcpy(je.cat, "Ä\"");
    strcpy(je.text, "a\nb");
    CHECK(diary_entry_json(&je, js, sizeof js) &&
          !strcmp(js, "{\"id\":5,\"t\":6,\"pet\":1,\"kind\":\"med\",\"cat\":\"Ä\\\"\",\"text\":\"a\\nb\",\"dose\":\"\",\"photo\":true}"), "JSON eines Eintrags");
    CHECK(diary_entry_json(&je, js, 20) == 0, "JSON: zu kleiner Puffer = 0");
    CHECK(lock_ok(), "Sperre: immer freigegeben, nie verschachtelt");

    // ---------------------------------------------------------------- delete, photos
    uint32_t last = add(0, DIARY_OBS, 9000, "Foto", "", "");
    uint8_t pic[5000];
    for (int i = 0; i < (int)sizeof pic; i++) pic[i] = (uint8_t)(i * 7);
    pic[0] = 0xFF;
    pic[1] = 0xD8;
    CHECK(!diary_photo_begin(9999, sizeof pic) && diary_error() == DIARY_E_NOENT, "Foto zu unbekanntem Eintrag: nicht gefunden");
    CHECK(!diary_photo_begin(last, DIARY_PHOTO_MAX + 1) && diary_error() == DIARY_E_ARG, "Foto zu gross");
    CHECK(diary_photo_begin(last, 10) && !diary_photo_write("AB", 2) && diary_error() == DIARY_E_ARG, "kein JPEG (FF D8) abgewiesen");
    diary_photo_abort();
    CHECK(!exists("fotoneu.tmp") && !exists("fotos/" "0.jpg"), "Abbruch: Zwischendatei weg");
    const uint8_t ff[1] = {0xFF}, d8x[2] = {0xD8, 0x00}, bad1[1] = {0x00};
    CHECK(diary_photo_begin(last, 3) && diary_photo_write(ff, 1) && !diary_photo_write(bad1, 1), "FF D8 auch ueber zwei Stuecke geprueft");
    diary_photo_abort();
    CHECK(diary_photo_begin(last, 3) && diary_photo_write(ff, 1) && diary_photo_write(d8x, 2) && !diary_photo_write(bad1, 1) &&
          diary_error() == DIARY_E_ARG, "mehr als angesagt abgewiesen");
    diary_photo_abort();
    CHECK(diary_photo_begin(last, 10) && diary_photo_write(JPG, 4) && !diary_photo_end() && diary_error() == DIARY_E_ARG, "unvollstaendig: Ende scheitert");
    diary_photo_abort();
    CHECK(upload(last, pic, sizeof pic, 1000), "Foto 5000 Byte in Stuecken zu 1000 Byte");
    char rel[40];
    snprintf(rel, sizeof rel, "fotos/%u.jpg", (unsigned)last);
    CHECK(exists(rel) && !exists("fotoneu.tmp"), "Foto liegt unter fotos/<id>.jpg");
    n = diary_list(-1, 0, out, 2);
    CHECK(n == 2 && out[0].id == last && out[0].photo && !out[1].photo, "Liste: photo nur beim Eintrag mit Foto");
    uint8_t back[6000];
    uint32_t got = 0;
    bool rd = diary_photo_open(last, &sz);
    for (int r; rd && (r = diary_photo_read(back + got, 1024)) > 0;) got += (uint32_t)r;
    diary_photo_close();
    CHECK(rd && sz == sizeof pic && got == sizeof pic && !memcmp(back, pic, sizeof pic), "Foto in Stuecken zurueckgelesen");
    pic[100] ^= 0xFF;
    CHECK(upload(last, pic, 3000, 999), "neues Foto ersetzt das alte");
    got = 0;
    rd = diary_photo_open(last, &sz);
    for (int r; rd && (r = diary_photo_read(back + got, 1024)) > 0;) got += (uint32_t)r;
    diary_photo_close();
    snprintf(js, sizeof js, "{\"photo\":%u}", (unsigned)last);
    CHECK(sz == 3000 && got == 3000 && !memcmp(back, pic, 3000) && count_in_file(js) == 1, "ersetzt; Vermerk nur einmal in der Datei");
    CHECK(!diary_photo_open(i1, &sz) && diary_error() == DIARY_E_NOENT, "Eintrag ohne Foto: 404");

    CHECK(diary_delete(last) && !exists(rel), "Loeschen: Foto weg");
    n = diary_list(-1, 0, out, 64);
    bool gone = true;
    for (int i = 0; i < n; i++) if (out[i].id == last) gone = false;
    CHECK(gone && n > 0 && out[0].id == last - 1, "Loeschen: Eintrag weg aus der Liste");
    CHECK(!diary_photo_open(last, &sz), "geloeschtes Foto: 404");
    CHECK(!diary_photo_begin(last, sizeof JPG) && diary_error() == DIARY_E_NOENT, "Foto zu geloeschtem Eintrag abgewiesen");
    CHECK(diary_delete(last), "nochmal loeschen: ok (schon weg)");
    snprintf(js, sizeof js, "{\"del\":%u}", (unsigned)last);
    CHECK(count_in_file(js) == 1, "Loeschvermerk nur einmal");
    CHECK(!diary_delete(9999) && diary_error() == DIARY_E_NOENT, "unbekannte Id loeschen: nicht gefunden");
    CHECK(diary_delete(i2) && diary_list(1, 0, out, 10) >= 0 && out[0].id != i2, "alten Eintrag loeschen");

    // ---------------------------------------------------------------- ids after a restart, deleted last entry
    reboot();
    uint32_t nx = add(0, DIARY_OBS, 9100, "nach Neustart", "", "");
    CHECK(nx == last + 1, "nach Neustart: Id = hoechste (auch geloeschte) + 1");
    diary_delete(nx);
    reboot();
    CHECK(add(0, DIARY_OBS, 9200, "nochmal", "", "") == nx + 1, "geloeschter letzter Eintrag: Id wird nicht wiederverwendet");

    // ---------------------------------------------------------------- broken lines
    uint32_t base = nx + 1;
    raw_append("{kaputt\n\n{\"id\":abc}\nnur Text\n");
    char longline[3100];
    memset(longline, 'x', sizeof longline);
    memcpy(longline, "{\"del\":1,\"x\":\"", 14);
    strcpy(longline + 3000, "\"}\n");
    raw_append(longline);   // longer than the buffer: skipped (it would delete entry 1)
    char hand[300];
    snprintf(hand, sizeof hand, "{ \"id\": %u, \"t\": 1700000000, \"pet\": 1, \"kind\": \"obs\", \"cat\": \"Fell\", \"text\": \"gl\\u00e4nzt\", \"dose\": \"\" }\n",
             (unsigned)base + 1);
    raw_append(hand);
    snprintf(hand, sizeof hand, "{\"id\":%u,\"t\":1700000001,\"pet\":0,\"kind\":\"obs\",\"cat\":\"abgeschn", (unsigned)base + 2);
    raw_append(hand);   // power cut while writing: no line end
    uint32_t after = add(0, DIARY_OBS, 9300, "nach kaputter Zeile", "", "");
    CHECK(after == base + 3, "abgeschnittene Zeile zaehlt fuer die Id (keine doppelte Id)");
    n = diary_list(-1, 0, out, 4);
    printf("     %d: %u %u %u %u (erwartet %u %u %u %u)\n", n, (unsigned)out[0].id, (unsigned)out[1].id, (unsigned)out[2].id,
           (unsigned)out[3].id, (unsigned)after, (unsigned)base + 1, (unsigned)base, (unsigned)last - 1);
    CHECK(n == 4 && out[0].id == after && out[1].id == base + 1 && !strcmp(out[1].text, "glänzt") && out[2].id == base &&
          out[3].id == last - 1, "kaputte Zeilen uebersprungen, Handschrift (\\u00e4) gelesen");
    n = diary_list(-1, 0, out, 64);
    bool has1 = false;
    for (int i = 0; i < n; i++) if (out[i].id == 1) has1 = true;
    CHECK(has1, "ueberlange Zeile wird nicht als Loeschung gelesen");
    CHECK(lock_ok(), "Sperre: immer freigegeben, nie verschachtelt");

    // ---------------------------------------------------------------- card swap
    uint32_t a_next = after + 1;
    use_card("b");
    CHECK(add(3, DIARY_OBS, 1, "B", "", "") == 1, "andere Karte (leer): Id 1");
    add(3, DIARY_OBS, 2, "B", "", "");
    n = diary_list(-1, 0, out, 10);
    CHECK(n == 2 && out[0].id == 2 && !strcmp(out[0].cat, "B"), "andere Karte: ihre Eintraege");
    use_card("a");
    CHECK(add(0, DIARY_OBS, 9400, "A", "", "") == a_next, "Karte A zurueck: Ids gehen dort weiter");
    n = diary_list(-1, a_next, out, 2);
    use_card("b");
    CHECK(diary_list(-1, out[1].id, out, 10) == 0 || out[0].id <= 2, "Karte getauscht mitten im Blaettern: liest die neue Karte");
    // upload started on card A, card B inserted before the end
    use_card("a");
    uint32_t aid = add(0, DIARY_OBS, 9500, "A Foto", "", "");
    CHECK(diary_photo_begin(aid, 10) && diary_photo_write(JPG, 5), "Foto auf Karte A begonnen");
    use_card("b");
    CHECK(diary_photo_write(JPG + 5, 5) && !diary_photo_end(), "Karte gewechselt: Ende scheitert");
    diary_photo_abort();
    use_card("a");
    snprintf(rel, sizeof rel, "fotos/%u.jpg", (unsigned)aid);
    CHECK(!exists(rel), "kein halbes Foto");
    CHECK(lock_ok(), "Sperre: immer freigegeben, nie verschachtelt");

    // ---------------------------------------------------------------- paging over many entries, bytes read
    use_card("c");
    reboot();
    MN = 0;
    char text[200];
    for (int i = 0; i < 2000; i++) {
        snprintf(text, sizeof text, "Eintrag %d mit etwas Text, damit die Zeile wie im Alltag gut 150 Byte lang wird", i);
        uint32_t id = add(i % 3, DIARY_OBS, 100000 + (uint32_t)i, "Beobachtung", text, "");
        if (id) model_add(id, i % 3);
    }
    CHECK(MN == 2000 && M[1999].id == 2000, "2000 Eintraege");
    long fsz = file_size();
    g_read_bytes = 0;
    n = diary_list(-1, 0, out, 20);
    printf("     Datei %ld Byte, erste Seite (20) liest %ld Byte\n", fsz, g_read_bytes);
    CHECK(n == 20 && out[0].id == 2000 && out[19].id == 1981 && g_read_bytes <= 8192, "erste Seite liest nur das Ende der Datei");
    g_read_bytes = 0;
    int bad = compare_paging(-1, 20, 1);
    printf("     ganz durchgeblaettert (20 je Seite, mit Vorschau): %ld Byte gelesen\n", g_read_bytes);
    CHECK(bad == 0 && g_read_bytes < 3 * fsz, "durchblaettern: richtig und die Datei nur gut einmal gelesen");
    CHECK(compare_paging(1, 7, 1) == 0, "Tier 1, 7 je Seite");
    CHECK(compare_paging(2, 30, 2) == 0, "Tier 2, 30 je Seite, ohne gemerkte Position");
    for (int i = 0; i < 2000; i += 13) if (diary_delete(M[i].id)) M[i].del = true;
    for (int i = 5; i < 2000; i += 97) if (!M[i].del && upload(M[i].id, JPG, sizeof JPG, 4)) M[i].photo = true;
    memset(&s_cur, 0, sizeof s_cur);
    g_read_bytes = 0;
    n = diary_list(-1, 0, out, 20);
    printf("     erste Seite nach den Loeschungen: %ld Byte gelesen, Merkzettel uebergelaufen: %s\n", g_read_bytes, s_cur.lost ? "ja" : "nein");
    CHECK(n == 20 && s_cur.lost && g_read_bytes < 32768, "174 Vermerke am Dateiende: Merkzettel laeuft ueber, Nachpruefung liest wenig");
    CHECK(compare_paging(-1, 20, 1) == 0 && compare_paging(0, 9, 0) == 0 && compare_paging(2, 1, 2) == 0,
          "nach 154 Loeschungen und 20 Fotos (alte Eintraege): Seiten stimmen");
    reboot();
    CHECK(add(0, DIARY_OBS, 1, "x", "", "") == 2001, "Neustart: Id 2001 (vom Dateiende, ohne die Datei zu lesen)");
    model_add(2001, 0);
    CHECK(lock_ok(), "Sperre: immer freigegeben, nie verschachtelt");

    // ---------------------------------------------------------------- deleted animal, deep nesting (review 3.0.0)
    {
        use_card("loeschen");
        const uint32_t now = (uint32_t)time(NULL);
        const uint32_t a1 = add(3, DIARY_OBS, now - 100, "Erbrechen", "altes Tier", "");
        diary_forget_pet(3);   // animal 3 deleted; a new animal gets number 3
        const uint32_t a2 = add(3, DIARY_OBS, now + 5, "Appetit", "neues Tier", "");
        diary_entry_t o[8];
        int n = diary_list(3, 0, o, 8);
        CHECK(a1 && a2 && n == 1 && o[0].id == a2, "geloeschtes Tier: alte Eintraege unter der Nummer ausgeblendet, neue sichtbar");
        reboot();
        n = diary_list(-1, 0, o, 8);
        CHECK(n == 1 && o[0].id == a2, "nach Neustart weiter ausgeblendet (nvs2), auch in der Liste aller Tiere");
        raw_append("{\"id\":999,\"t\":5,\"pet\":3,\"kind\":\"obs\",\"cat\":[[[[[[[[[[1]]]]]]]]]]}\n");
        n = diary_list(-1, 0, o, 8);
        CHECK(n == 1 && lock_ok(), "zu tief verschachtelte Zeile: uebersprungen, kein Absturz");
        g_dfl_n = 0; s_floor_loaded = false;   // the runs below start without deleted animals
    }

    // ---------------------------------------------------------------- random run against the model
    use_card("d");
    reboot();
    MN = 0;
    int rbad = 0, runs = 0;
    for (int step = 0; step < 3000; step++) {
        uint32_t r = rnd(100);
        if (r < 45 || MN == 0) {
            const int pet = (int)rnd(4);
            uint32_t id = add(pet, DIARY_OBS, (uint32_t)step + 1, "R", "", "");
            if (id != (MN ? M[MN - 1].id + 1 : 1)) rbad++;
            if (id) model_add(id, pet);
        } else if (r < 65) {
            model_t *m = &M[rnd((uint32_t)MN)];
            if (!diary_delete(m->id)) rbad++;   // also when it is gone already
            m->del = true;
        } else if (r < 80) {
            model_t *m = &M[rnd((uint32_t)MN)];
            bool ok = upload(m->id, JPG, sizeof JPG, 3);
            if (ok == m->del) rbad++;   // photos only for entries that exist
            if (ok) m->photo = true;
        } else if (r < 90) {
            reboot();
        } else {
            int pet = (int)rnd(5) - 1;
            int b = compare_paging(pet, 1 + (int)rnd(10), (int)rnd(3));
            rbad += b;
            runs++;
        }
    }
    printf("     Zufallslauf: %d Eintraege, %d Vergleiche\n", MN, runs);
    CHECK(rbad == 0 && runs > 100, "Zufallslauf (Anlegen, Loeschen, Fotos, Neustarts, Blaettern) = Modell");
    CHECK(compare_paging(-1, 3, 1) == 0 && compare_paging(3, 4, 0) == 0, "Zufallslauf: Endstand");
    CHECK(lock_ok(), "Sperre: immer freigegeben, nie verschachtelt");

    printf("%s: %d Fehler\n", fails ? "FEHLER" : "alles gut", fails);
    return fails ? 1 : 0;
}
