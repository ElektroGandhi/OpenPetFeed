// Host test of main/catinfo.c (name/photo storage) on an in-memory flash with NOR semantics:
// uploads, A/B slots, broken uploads, power cuts during the header switch, removing the photo.
// Build and run: tools/test_catinfo.sh
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../main/catinfo.c"

#define FLASH_MAX 0x40000
uint8_t g_flash[FLASH_MAX];
esp_partition_t g_part = {CATINFO_PART_MIN, g_flash};   // the board's partition table: 128 KB
host_reg_t g_host_reg[4];
const esp_partition_t *host_find_registered(const char *label)   // a table that lists pet1..3 would be found here
{
    (void)label;
    return NULL;   // the board's table does not: catinfo registers them itself
}
int g_named_chips = -1;
void catlog_set_named_chips(const uint8_t (*chips)[7], int n) { (void)chips; g_named_chips = n; }
int g_fail_after = -1;
char g_nvs_name[4][64];
uint32_t g_nvs_ver;
int g_nvs_has_name[4], g_nvs_has_ver;

static int fails;
#define CHECK(c, msg) do { if (c) printf("OK   %s\n", msg); else { printf("FEHL %s\n", msg); fails++; } } while (0)

static void reboot(void)   // RAM state is lost, flash and NVS stay
{
    memset(s_pp, 0, sizeof s_pp); s_up = false; s_ver = 0; s_pet_mask = 0;
    g_fail_after = -1;
    catinfo_init();
}

static uint8_t jpg_a[3000], jpg_b[5000], thumb_a[CATINFO_THUMB_BYTES], thumb_b[CATINFO_THUMB_BYTES];

static bool upload(catinfo_kind_t k, const uint8_t *d, size_t n, size_t stop_at)
{
    if (!catinfo_photo_begin(0, k, n)) return false;
    for (size_t off = 0; off < n; off += 700) {
        if (off >= stop_at) { catinfo_photo_abort(); return false; }
        size_t c = n - off < 700 ? n - off : 700;
        if (!catinfo_photo_write(d + off, c)) { catinfo_photo_abort(); return false; }
    }
    return catinfo_photo_end();
}

static bool same(catinfo_kind_t k, const uint8_t *d, size_t n)
{
    if (catinfo_photo_len(0, k) != n) return false;
    static uint8_t buf[FLASH_MAX];
    if (!catinfo_photo_read(0, k, 0, buf, n)) return false;
    if (memcmp(buf, d, n)) return false;
    if (k == CATINFO_THUMB && (!catinfo_thumb(0) || memcmp(catinfo_thumb(0), d, n))) return false;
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
    CHECK(catinfo_photo_len(0, CATINFO_JPG) == 0 && catinfo_thumb(0) == NULL, "leere Partition: kein Foto");
    CHECK(catinfo_jpg_max(0) == CATINFO_JPG_MIN, "128-KB-Partition: JPEG bis 40 KB");
    CHECK(g_named_chips == 0, "Start: Chipnamen an den Verlauf gemeldet (keine)");
    uint32_t v0 = catinfo_version();
    CHECK(upload(CATINFO_JPG, jpg_a, sizeof jpg_a, SIZE_MAX) && upload(CATINFO_THUMB, thumb_a, sizeof thumb_a, SIZE_MAX), "Foto A hochgeladen");
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a) && same(CATINFO_THUMB, thumb_a, sizeof thumb_a), "Foto A lesbar (JPEG + Vorschaubild)");
    CHECK(catinfo_version() != v0, "Version hat sich geaendert");
    const uint8_t *thumb_ptr = catinfo_thumb(0);

    CHECK(!upload(CATINFO_JPG, jpg_b, sizeof jpg_b, 2100), "abgebrochener Upload wird abgelehnt");
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a), "nach Abbruch: altes Foto noch da");
    CHECK(g_sem_taken == 0, "Sperre nach Abbruch freigegeben");
    uint8_t bad[100] = {1, 2, 3};
    CHECK(!upload(CATINFO_JPG, bad, sizeof bad, SIZE_MAX) && same(CATINFO_JPG, jpg_a, sizeof jpg_a), "kein JPEG: abgelehnt, altes bleibt");
    CHECK(!catinfo_photo_begin(0, CATINFO_THUMB, 100) && !catinfo_photo_begin(0, CATINFO_JPG, catinfo_jpg_max(0) + 1), "falsche Groessen abgelehnt");

    CHECK(upload(CATINFO_THUMB, thumb_b, sizeof thumb_b, SIZE_MAX) && same(CATINFO_THUMB, thumb_b, sizeof thumb_b), "neues Vorschaubild B");
    CHECK(catinfo_thumb(0) != thumb_ptr && !memcmp(thumb_ptr, thumb_a, sizeof thumb_a),
          "B liegt im anderen Platz, A bleibt bis zum uebernaechsten Upload unberuehrt (Display zeigt nie Halbes)");
    reboot();
    CHECK(same(CATINFO_JPG, jpg_a, sizeof jpg_a) && same(CATINFO_THUMB, thumb_b, sizeof thumb_b), "nach Neustart: A-JPEG + B-Vorschau");

    // power cut while the new header is written: every possible point
    int cuts_ok = 0, cuts = 0;
    for (int at = 0; at < 6; at++) {
        bool done;
        g_fail_after = -1;
        if (!catinfo_photo_begin(0, CATINFO_JPG, sizeof jpg_b)) break;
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
    CHECK(catinfo_set_name(0, "Milo") && catinfo_version() != v1, "Name gespeichert, Version neu");
    char n[CATINFO_NAME_MAX];
    catinfo_get_name(0, n, sizeof n);
    CHECK(!strcmp(n, "Milo"), "Name gelesen");
    CHECK(!catinfo_set_name(0, "zu langer Name 0123456789012345678901234567890123456789") && !catinfo_set_name(0, "a\nb"),
          "zu langer Name / Steuerzeichen abgelehnt");
    uint32_t v2 = catinfo_version();
    reboot();
    CHECK(catinfo_version() == v2, "Version bleibt ueber Neustart (Handys laden nicht unnoetig neu)");
    CHECK(catinfo_photo_clear(0) && catinfo_photo_len(0, CATINFO_JPG) == 0 && !catinfo_thumb(0), "Foto entfernt");
    reboot();
    CHECK(catinfo_photo_len(0, CATINFO_JPG) == 0 && catinfo_photo_len(0, CATINFO_THUMB) == 0, "nach Neustart weiter ohne Foto");
    CHECK(upload(CATINFO_JPG, jpg_b, sizeof jpg_b, SIZE_MAX) && same(CATINFO_JPG, jpg_b, sizeof jpg_b), "danach wieder hochladbar");
    static uint8_t jpg_max[CATINFO_JPG_MIN];
    memcpy(jpg_max, jpg_a, sizeof jpg_a);
    CHECK(upload(CATINFO_JPG, jpg_max, sizeof jpg_max, SIZE_MAX) && upload(CATINFO_JPG, jpg_max, sizeof jpg_max, SIZE_MAX) &&
          same(CATINFO_JPG, jpg_max, sizeof jpg_max), "groesstes JPEG (40 KB) passt in beide Plaetze");

    uint8_t chip[7] = {1, 2, 3, 4, 5, 0xe8, 0xc1}, chip2[7] = {7, 7, 7, 7, 7, 7, 7}, strange[7] = {9, 9, 9, 9, 9, 9, 9};
    CHECK(catinfo_chip_set(chip, "Milow") && g_named_chips == 0, "Chip nur benannt (alte API), ohne Tier: zaehlt nicht als eigenes Tier");
    CHECK(catinfo_chip_set(chip, "") && g_named_chips == 0, "Name entfernt: Verlauf kennt keinen mehr");

    // 1.5.0: chips belong to animals. Firmware 1.4.x had only a name per chip: the update assigns it
    catinfo_chip_set(chip, "Milo");          // the animal 1 is called "Milo" (set above)
    nvs_blob_drop("chippet");                // as written by 1.4.x: no assignment yet
    reboot();
    catinfo_chip_t c[CATINFO_CHIPS];
    int n_c = catinfo_chips(c);
    CHECK(n_c == 1 && c[0].pet == 0 && catinfo_chip_pet(chip) == 0 && catinfo_pet_exists(0) && !catinfo_pet_exists(1),
          "Update von 1.4.x: Chip mit dem Namen des Tiers gehoert zu Tier 1");
    CHECK(catinfo_chip_pet(strange) == -1 && catinfo_chip_pet((uint8_t[7]){0}) == -1, "unbekannter Chip und kein Chip: kein Tier");
    catinfo_chip_set(chip, "Kater");         // name differs, but there is only one animal: it is hers
    nvs_blob_drop("chippet");
    reboot();
    CHECK(catinfo_chip_pet(chip) == 0, "Update von 1.4.x: Name passt nicht, aber nur ein Tier: Chip gehoert ihm");
    CHECK(catinfo_set_name(1, "Aayla") && catinfo_pet_exists(1) && catinfo_chip_assign(chip2, 1) && catinfo_chip_pet(chip2) == 1 &&
          g_named_chips == 2, "zweites Tier, Chip zugeordnet: Verlauf kennt 2 Chips");
    n_c = catinfo_chips(c);
    CHECK(n_c == 2 && !strcmp(c[1].name, "Aayla") && c[1].pet == 1, "Chip traegt den Namen seines Tiers");
    CHECK(catinfo_set_name(1, "Aylani") && (catinfo_chips(c), !strcmp(c[1].name, "Aylani")), "Tier umbenannt: Chipname folgt");
    reboot();
    CHECK(catinfo_chip_pet(chip2) == 1 && catinfo_chip_pet(chip) == 0, "Zuordnung bleibt ueber Neustart");
    CHECK(!catinfo_chip_assign(chip2, 4) && catinfo_chip_assign(chip2, 0) && catinfo_chip_pet(chip2) == 0, "Chip umgehaengt; Tier 5 gibt es nicht");
    catinfo_chips_drop_pet(0);
    CHECK(catinfo_chip_pet(chip) == -1 && catinfo_chip_pet(chip2) == -1 && g_named_chips == 0, "Tier geloescht: seine Chips sind vergessen");
    CHECK(catinfo_chip_assign(chip, 0) && catinfo_chip_assign(chip, -1) && catinfo_chip_pet(chip) == -1, "Chip vergessen (pet -1)");
    CHECK(catinfo_set_name(1, ""), "Tier 2 wieder weg");

    // animals 2..4: own 256 KB each behind the partition table, own names; animal 1 stays untouched
    CHECK(catinfo_jpg_max(1) == 0x1A000 && catinfo_photo_len(1, CATINFO_JPG) == 0 && !catinfo_thumb(1),
          "Tier 2: eigener Speicher (256 KB), leer");
    CHECK(catinfo_photo_begin(1, CATINFO_THUMB, sizeof thumb_b) && catinfo_photo_write(thumb_b, sizeof thumb_b) && catinfo_photo_end() &&
          catinfo_thumb(1) && !memcmp(catinfo_thumb(1), thumb_b, sizeof thumb_b), "Tier 2: Vorschaubild hochgeladen");
    CHECK(same(CATINFO_JPG, jpg_max, sizeof jpg_max) && catinfo_photo_len(0, CATINFO_THUMB) == 0, "Tier 1 bleibt unveraendert");
    CHECK(catinfo_set_name(3, "Aayla") && catinfo_set_name(0, "Milow"), "Namen fuer Tier 1 und 4");
    reboot();
    char n1[CATINFO_NAME_MAX], n4[CATINFO_NAME_MAX], n2[CATINFO_NAME_MAX];
    catinfo_get_name(0, n1, sizeof n1); catinfo_get_name(3, n4, sizeof n4); catinfo_get_name(1, n2, sizeof n2);
    CHECK(!strcmp(n1, "Milow") && !strcmp(n4, "Aayla") && !n2[0] && catinfo_thumb(1) && !memcmp(catinfo_thumb(1), thumb_b, sizeof thumb_b),
          "nach Neustart: Namen und Foto je Tier getrennt");
    CHECK(catinfo_set_name(3, "") && (catinfo_get_name(3, n4, sizeof n4), !n4[0]) && catinfo_photo_clear(1) && !catinfo_thumb(1),
          "Napf vergessen: Name und Foto von Tier 4/2 geloescht");
    CHECK(!catinfo_photo_begin(4, CATINFO_THUMB, sizeof thumb_b) && !catinfo_set_name(-1, "x"), "ungueltige Tiernummer abgelehnt");

    // larger partition (256 KB): larger JPEG slots; too small (64 KB): photo off, name still works
    memset(g_flash, 0xFF, sizeof g_flash);
    g_part.size = 0x40000;
    reboot();
    CHECK(catinfo_jpg_max(0) == 0x1A000 && upload(CATINFO_JPG, jpg_b, sizeof jpg_b, SIZE_MAX) && same(CATINFO_JPG, jpg_b, sizeof jpg_b),
          "256-KB-Partition: JPEG bis 104 KB");
    // switching the partition table from 1.0.0 (256 KB) to 1.2.0 (128 KB): the thumbnail stays, a JPEG of the other
    // layout is dropped; a JPEG of an old header (before 1.2.0) survives only in slot 0, which never moves
    CHECK(upload(CATINFO_THUMB, thumb_a, sizeof thumb_a, SIZE_MAX), "256-KB-Partition: Vorschaubild dazu");
    g_part.size = CATINFO_PART_MIN;
    reboot();
    CHECK(catinfo_photo_len(0, CATINFO_JPG) == 0 && catinfo_photo_len(0, CATINFO_THUMB) == sizeof thumb_a,
          "Wechsel 256 -> 128 KB: fremdes JPEG verworfen, Vorschaubild bleibt");
    for (int slot = 0; slot < 2; slot++) {   // pretend the newest header came from 1.0.0 (no layout stored)
        hdr_t h;
        memcpy(&h, g_flash + s_pp[0].hdr_sector * 0x1000, sizeof h);
        h.jpg_len = sizeof jpg_a; h.jpg_slot = (uint8_t)slot; h.jpg_area_4k = 0; h.check = hdr_check(&h);
        memcpy(g_flash + JPG_OFF, jpg_a, sizeof jpg_a);   // slot 0 sits at the same place in both layouts
        memcpy(g_flash + s_pp[0].hdr_sector * 0x1000, &h, sizeof h);
        reboot();
        CHECK(slot == 0 ? same(CATINFO_JPG, jpg_a, sizeof jpg_a) : catinfo_photo_len(0, CATINFO_JPG) == 0,
              slot == 0 ? "alter Kopf, JPEG in Platz 0: bleibt lesbar" : "alter Kopf, JPEG in Platz 1: verworfen");
    }
    g_part.size = 0x10000;
    reboot();
    CHECK(catinfo_jpg_max(0) == 0 && !catinfo_photo_begin(0, CATINFO_JPG, sizeof jpg_a) && catinfo_set_name(0, "Milow"),
          "zu kleine Partition: kein Foto, Name geht trotzdem");
    printf(fails ? "%d Fehler\n" : "alles ok\n", fails);
    return fails ? 1 : 0;
}
