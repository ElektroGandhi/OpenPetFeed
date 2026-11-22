// Host test of main/catinfo.c (name/photo storage) on an in-memory flash with NOR semantics:
// uploads, A/B slots, broken uploads, power cuts during the header switch, removing the photo.
// Build and run: tools/test_catinfo.sh
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/catinfo.c"

uint8_t g_flash[CATINFO_PART_SIZE];
esp_partition_t g_part = {CATINFO_PART_SIZE};
int g_fail_after = -1;
char g_nvs_name[64];
uint32_t g_nvs_ver;
int g_nvs_has_name, g_nvs_has_ver;

static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

static void reboot(void)   // RAM state is lost, flash and NVS stay
{
    s_part = NULL; s_map = NULL; s_up = false; s_ver = 0;
    memset(&s_hdr, 0, sizeof s_hdr);
    g_fail_after = -1;
    catinfo_init();
}

static uint8_t jpg_a[3000], jpg_b[5000], thumb_a[CATINFO_THUMB_BYTES], thumb_b[CATINFO_THUMB_BYTES];

static bool upload(catinfo_kind_t k, const uint8_t *d, size_t n, size_t stop_at)
{
    if (!catinfo_photo_begin(k, n)) return false;
    for (size_t off = 0; off < n; off += 700) {
        if (off >= stop_at) { catinfo_photo_abort(); return false; }
        size_t c = n - off < 700 ? n - off : 700;
        if (!catinfo_photo_write(d + off, c)) { catinfo_photo_abort(); return false; }
    }
    return catinfo_photo_end();
}

static bool same(catinfo_kind_t k, const uint8_t *d, size_t n)
{
    if (catinfo_photo_len(k) != n) return false;
    static uint8_t buf[CATINFO_JPG_MAX];
    if (!catinfo_photo_read(k, 0, buf, n)) return false;
    if (memcmp(buf, d, n)) return false;
    if (k == CATINFO_THUMB && (!catinfo_thumb() || memcmp(catinfo_thumb(), d, n))) return false;
    return true;
}

int main(void)
{
    memset(g_flash, 0xFF, sizeof g_flash);
    srand(7);
    for (size_t i = 0; i < sizeof jpg_a; i++) jpg_a[i] = (uint8_t)rand();
    for (size_t i = 0; i < sizeof jpg_b; i++) jpg_b[i] = (uint8_t)rand();
    for (size_t i = 0; i < sizeof thumb_a; i++) { thumb_a[i] = (uint8_t)rand(); thumb_b[i] = (uint8_t)rand(); }
    jpg_a[0] = jpg_b[0] = 0xFF; jpg_a[1] = jpg_b[1] = 0xD8;   // JPEG start

    catinfo_init();
    CHECK(catinfo_photo_len(CATINFO_JPG) == 0 && catinfo_thumb() == NULL, "leere Partition: kein Foto");
    uint32_t v0 = catinfo_version();
    CHECK(upload(CATINFO_JPG, jpg_a, sizeof jpg_a, SIZE_MAX) && upload(CATINFO_THUMB, thumb_a, sizeof thumb_a, SIZE_MAX), "Foto A hochgeladen");
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a) && same(CATINFO_THUMB, thumb_a, sizeof thumb_a), "Foto A lesbar (JPEG + Vorschaubild)");
    CHECK(catinfo_version() != v0, "Version hat sich geaendert");
    const uint8_t *thumb_ptr = catinfo_thumb();

    CHECK(!upload(CATINFO_JPG, jpg_b, sizeof jpg_b, 2100), "abgebrochener Upload wird abgelehnt");
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a), "nach Abbruch: altes Foto noch da");
    CHECK(g_sem_taken == 0, "Sperre nach Abbruch freigegeben");
    uint8_t bad[100] = {1, 2, 3};
    CHECK(!upload(CATINFO_JPG, bad, sizeof bad, SIZE_MAX) && same(CATINFO_JPG, jpg_a, sizeof jpg_a), "kein JPEG: abgelehnt, altes bleibt");
    CHECK(!catinfo_photo_begin(CATINFO_THUMB, 100) && !catinfo_photo_begin(CATINFO_JPG, CATINFO_JPG_MAX + 1), "falsche Groessen abgelehnt");

    CHECK(upload(CATINFO_THUMB, thumb_b, sizeof thumb_b, SIZE_MAX) && same(CATINFO_THUMB, thumb_b, sizeof thumb_b), "neues Vorschaubild B");
    CHECK(catinfo_thumb() != thumb_ptr && !memcmp(thumb_ptr, thumb_a, sizeof thumb_a),
          "B liegt im anderen Platz, A bleibt bis zum uebernaechsten Upload unberuehrt (Display zeigt nie Halbes)");
    reboot();
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a) && same(CATINFO_THUMB, thumb_b, sizeof thumb_b), "nach Neustart: A-JPEG + B-Vorschau");

    // power cut while the new header is written: every possible point
    int cuts_ok = 0, cuts = 0;
    for (int at = 0; at < 6; at++) {
        bool done;
        g_fail_after = -1;
        if (!catinfo_photo_begin(CATINFO_JPG, sizeof jpg_b)) break;
        catinfo_photo_write(jpg_b, sizeof jpg_b);
        g_fail_after = at;                       // the at-th flash operation from here on fails
        done = catinfo_photo_end();
        reboot();
        cuts++;
        bool old = same(CATINFO_JPG, jpg_a, sizeof jpg_a), neu = same(CATINFO_JPG, jpg_b, sizeof jpg_b);
        if ((done && neu) || (!done && (old || neu))) cuts_ok++;
        if (done) break;
        if (neu) { // switched although reported as failed: fine, but start over from A for the next round
            upload(CATINFO_JPG, jpg_a, sizeof jpg_a, SIZE_MAX);
        }
        if (!same(CATINFO_THUMB, thumb_b, sizeof thumb_b)) cuts_ok = -100;
    }
    CHECK(cuts_ok == cuts, "Stromausfall beim Umschalten: immer altes oder neues Foto, nie kaputt");

    uint32_t v1 = catinfo_version();
    CHECK(catinfo_set_name("Milo") && catinfo_version() != v1, "Name gespeichert, Version neu");
    char n[CATINFO_NAME_MAX];
    catinfo_get_name(n, sizeof n);
    CHECK(!strcmp(n, "Milo"), "Name gelesen");
    CHECK(!catinfo_set_name("zu langer Name 0123456789012345678901234567890123456789") && !catinfo_set_name("a\nb"),
          "zu langer Name / Steuerzeichen abgelehnt");
    uint32_t v2 = catinfo_version();
    reboot();
    CHECK(catinfo_version() == v2, "Version bleibt ueber Neustart (Handys laden nicht unnoetig neu)");
    CHECK(catinfo_photo_clear() && catinfo_photo_len(CATINFO_JPG) == 0 && !catinfo_thumb(), "Foto entfernt");
    reboot();
    CHECK(catinfo_photo_len(CATINFO_JPG) == 0 && catinfo_photo_len(CATINFO_THUMB) == 0, "nach Neustart weiter ohne Foto");
    CHECK(upload(CATINFO_JPG, jpg_b, sizeof jpg_b, SIZE_MAX) && same(CATINFO_JPG, jpg_b, sizeof jpg_b), "danach wieder hochladbar");
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
