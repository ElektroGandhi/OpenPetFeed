#include "catinfo.h"

#include <stdio.h>
#include <string.h>
#include "catlog.h"
#include "esp_flash.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "catinfo";

// partition layout (per animal): two header sectors, two thumbnail slots, then the rest split into two JPEG slots
// (128 KB partition: 40 KB per JPEG; a larger partition gives larger slots)
#define HDR0_OFF   0x00000   // two header sectors, the valid one with the higher seq counts
#define HDR1_OFF   0x01000
#define THUMB_OFF  0x02000   // two thumbnail slots of 20 KB
#define THUMB_AREA 0x05000
#define JPG_OFF    0x0C000
#define PHOTO_MAGIC 0x32544143u   // "CAT2"
_Static_assert(THUMB_OFF + 2 * THUMB_AREA <= JPG_OFF, "layout");
_Static_assert(CATINFO_THUMB_BYTES <= THUMB_AREA, "layout");
_Static_assert(JPG_OFF + 2 * CATINFO_JPG_MIN <= CATINFO_PART_MIN, "layout");

// Animals 2..4 (since 1.4.0): 256 KB each in the flash behind the last partition of partitions.csv, registered at
// run time so the update works over Wi-Fi (a new partition table would need a USB flash). A partition table
// that already lists "pet1".."pet3" (fresh installs) is used as it is.
#define PET_EXT_OFF  0x730000
#define PET_EXT_SIZE 0x40000

typedef struct {
    uint32_t magic;
    uint32_t seq;          // higher = newer
    uint32_t jpg_len, thumb_len;
    uint8_t jpg_slot, thumb_slot;
    uint16_t jpg_area_4k;  // JPEG slot size / 4 KB of the layout that wrote it (0 = before 1.2.0)
    uint32_t check;        // FNV-1a over the fields above
} hdr_t;

typedef struct {
    const esp_partition_t *part;
    hdr_t hdr;
    int hdr_sector;                  // sector holding hdr (the next header goes into the other one)
    uint32_t jpg_area;               // size of one JPEG slot (from the partition size, 4 KB aligned)
    const uint8_t *map;
    esp_partition_mmap_handle_t map_h;
} photo_t;

static photo_t s_pp[CATINFO_PETS];
static SemaphoreHandle_t s_lock;     // flash writes (upload, name)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;   // hdr for readers in other tasks
static uint32_t s_ver;               // NVS "cat"/"ver"

// upload in progress
static bool s_up;
static int s_up_pet;
static catinfo_kind_t s_up_kind;
static uint8_t s_up_slot;
static size_t s_up_len, s_up_got;
static uint8_t s_up_first[4];

static photo_t *pp(int pet) { return pet >= 0 && pet < CATINFO_PETS && s_pp[pet].part ? &s_pp[pet] : NULL; }

static uint32_t hdr_check(const hdr_t *h)
{
    const uint8_t *b = (const uint8_t *)h;
    uint32_t x = 2166136261u;
    for (size_t i = 0; i < offsetof(hdr_t, check); i++) x = (x ^ b[i]) * 16777619u;
    return x;
}

static bool hdr_valid(const photo_t *P, const hdr_t *h)
{
    return h->magic == PHOTO_MAGIC && h->check == hdr_check(h) && h->jpg_len <= P->jpg_area &&
           (h->thumb_len == 0 || h->thumb_len == CATINFO_THUMB_BYTES) && h->jpg_slot < 2 && h->thumb_slot < 2;
}

static uint32_t slot_off(const photo_t *P, catinfo_kind_t k, int slot)
{
    return k == CATINFO_JPG ? JPG_OFF + (uint32_t)slot * P->jpg_area : THUMB_OFF + (uint32_t)slot * THUMB_AREA;
}

static hdr_t hdr_get(const photo_t *P)
{
    taskENTER_CRITICAL(&s_mux);
    hdr_t h = P->hdr;
    taskEXIT_CRITICAL(&s_mux);
    return h;
}

static void bump_version(void)
{
    s_ver++;
    nvs_handle_t h;
    if (nvs_open("cat", NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, "ver", s_ver);
        nvs_commit(h);
        nvs_close(h);
    }
}

// Writes h (seq+1) into the other header sector; the old header stays valid until this is complete
static bool hdr_commit(photo_t *P, hdr_t h)
{
    h.magic = PHOTO_MAGIC;
    h.seq = P->hdr.seq + 1;
    h.jpg_area_4k = (uint16_t)(P->jpg_area >> 12);
    h.check = hdr_check(&h);
    int sec = P->hdr_sector ^ 1;
    uint32_t off = sec ? HDR1_OFF : HDR0_OFF;
    if (esp_partition_erase_range(P->part, off, 0x1000) != ESP_OK || esp_partition_write(P->part, off, &h, sizeof h) != ESP_OK)
        return false;
    taskENTER_CRITICAL(&s_mux);
    P->hdr = h;
    P->hdr_sector = sec;
    taskEXIT_CRITICAL(&s_mux);
    bump_version();
    return true;
}

static const esp_partition_t *pet_partition(int pet)
{
    if (pet == 0) return esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x41, "photo");
    char label[8];
    snprintf(label, sizeof label, "pet%d", pet);
    const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x41, label);
    if (p) return p;
    uint32_t chip = 0;
    const uint32_t off = PET_EXT_OFF + (uint32_t)(pet - 1) * PET_EXT_SIZE;
    if (esp_flash_get_size(NULL, &chip) != ESP_OK || off + PET_EXT_SIZE > chip) return NULL;
    // register_external refuses an overlap with a partition of the table
    if (esp_partition_register_external(esp_flash_default_chip, off, PET_EXT_SIZE, label, ESP_PARTITION_TYPE_DATA, 0x41, &p) != ESP_OK)
        return NULL;
    return p;
}

static void photo_init(int pet)
{
    photo_t *P = &s_pp[pet];
    memset(P, 0, sizeof *P);
    const esp_partition_t *part = pet_partition(pet);
    if (!part || part->size < CATINFO_PART_MIN) {
        ESP_LOGW(TAG, "animal %d: no photo partition of at least %u KB - photo disabled", pet + 1, CATINFO_PART_MIN / 1024);
        return;
    }
    P->part = part;
    P->jpg_area = ((part->size - JPG_OFF) / 2) & ~0xFFFu;
    hdr_t h[2];
    bool ok[2];
    for (int i = 0; i < 2; i++)
        ok[i] = esp_partition_read(part, i ? HDR1_OFF : HDR0_OFF, &h[i], sizeof h[i]) == ESP_OK && hdr_valid(P, &h[i]);
    P->hdr_sector = 1;   // nothing valid: the first header goes into sector 0
    for (int i = 0; i < 2; i++)
        if (ok[i] && (!ok[i ^ 1] || h[i].seq > h[i ^ 1].seq)) { P->hdr = h[i]; P->hdr_sector = i; }
    // written with another partition size (1.0.0: 256 KB): JPEG slot 1 lies elsewhere now, slot 0 does not move.
    // Drop such a JPEG instead of serving foreign bytes; the thumbnail keeps its place in every layout.
    const uint16_t a4k = (uint16_t)(P->jpg_area >> 12);
    if (P->hdr.jpg_len && (P->hdr.jpg_area_4k ? P->hdr.jpg_area_4k != a4k : P->hdr.jpg_slot != 0)) {
        ESP_LOGW(TAG, "animal %d: photo was stored with another partition layout - JPEG dropped", pet + 1);
        P->hdr.jpg_len = 0;
    }
    // map once: the address stays valid, flash writes refresh the cache themselves
    const void *m = NULL;
    if (esp_partition_mmap(part, 0, JPG_OFF, ESP_PARTITION_MMAP_DATA, &m, &P->map_h) == ESP_OK) P->map = m;   // thumbnails
    ESP_LOGI(TAG, "animal %d: jpg %u B, thumb %u B (seq %u)", pet + 1, (unsigned)P->hdr.jpg_len, (unsigned)P->hdr.thumb_len,
             (unsigned)P->hdr.seq);
}

static void tell_catlog(void);

void catinfo_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    nvs_handle_t nh;
    if (nvs_open("cat", NVS_READONLY, &nh) == ESP_OK) {
        nvs_get_u32(nh, "ver", &s_ver);
        nvs_close(nh);
    }
    for (int i = 0; i < CATINFO_PETS; i++) photo_init(i);
    tell_catlog();   // which chips have a name
}

size_t catinfo_jpg_max(int pet) { photo_t *P = pp(pet); return P ? P->jpg_area : 0; }

static void name_key(int pet, char *k, size_t n)
{
    if (pet == 0) snprintf(k, n, "name");      // animal 1 keeps the key of the single-cat firmware
    else snprintf(k, n, "name%d", pet);
}

void catinfo_get_name(int pet, char *out, size_t n)
{
    if (!n) return;
    out[0] = 0;
    if (pet < 0 || pet >= CATINFO_PETS) return;
    char k[8];
    name_key(pet, k, sizeof k);
    nvs_handle_t h;
    if (nvs_open("cat", NVS_READONLY, &h) != ESP_OK) return;
    size_t len = n;
    if (nvs_get_str(h, k, out, &len) != ESP_OK) out[0] = 0;
    nvs_close(h);
}

bool catinfo_set_name(int pet, const char *name)
{
    if (pet < 0 || pet >= CATINFO_PETS || !name || strlen(name) >= CATINFO_NAME_MAX) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;   // no control characters
    if (!s_lock) return false;
    char k[8];
    name_key(pet, k, sizeof k);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    nvs_handle_t h;
    bool ok = nvs_open("cat", NVS_READWRITE, &h) == ESP_OK;
    if (ok) {
        ok = (name[0] ? nvs_set_str(h, k, name) : (nvs_erase_key(h, k), ESP_OK)) == ESP_OK && nvs_commit(h) == ESP_OK;
        nvs_close(h);
    }
    if (ok) bump_version();
    xSemaphoreGive(s_lock);
    return ok;
}

uint32_t catinfo_version(void) { return s_ver; }

size_t catinfo_photo_len(int pet, catinfo_kind_t kind)
{
    photo_t *P = pp(pet);
    if (!P) return 0;
    hdr_t h = hdr_get(P);
    return kind == CATINFO_JPG ? h.jpg_len : h.thumb_len;
}

bool catinfo_photo_begin(int pet, catinfo_kind_t kind, size_t len)
{
    photo_t *P = pp(pet);
    if (!P) return false;
    if (kind == CATINFO_JPG && (len < 4 || len > P->jpg_area)) return false;
    if (kind == CATINFO_THUMB && len != CATINFO_THUMB_BYTES) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_up) { xSemaphoreGive(s_lock); return false; }
    hdr_t h = hdr_get(P);
    // the free slot: the one that is not shown now (a never used kind starts with slot 0)
    uint8_t cur = kind == CATINFO_JPG ? h.jpg_slot : h.thumb_slot;
    bool have = (kind == CATINFO_JPG ? h.jpg_len : h.thumb_len) > 0;
    uint8_t slot = have ? cur ^ 1 : cur;
    uint32_t er = (uint32_t)((len + 0xFFF) & ~0xFFFu);
    if (esp_partition_erase_range(P->part, slot_off(P, kind, slot), er) != ESP_OK) {
        xSemaphoreGive(s_lock);
        return false;
    }
    s_up = true;
    s_up_pet = pet;
    s_up_kind = kind;
    s_up_slot = slot;
    s_up_len = len;
    s_up_got = 0;
    return true;   // the lock stays taken until end/abort (same task)
}

bool catinfo_photo_write(const void *data, size_t len)
{
    if (!s_up || s_up_got + len > s_up_len) return false;
    photo_t *P = &s_pp[s_up_pet];
    if (s_up_got < 4) {
        size_t n = len < 4 - s_up_got ? len : 4 - s_up_got;
        memcpy(s_up_first + s_up_got, data, n);
    }
    if (esp_partition_write(P->part, slot_off(P, s_up_kind, s_up_slot) + s_up_got, data, len) != ESP_OK) return false;
    s_up_got += len;
    return true;
}

void catinfo_photo_abort(void)
{
    if (!s_up) return;
    s_up = false;   // nothing switched over: the previous photo stays
    xSemaphoreGive(s_lock);
}

bool catinfo_photo_end(void)
{
    if (!s_up) return false;
    photo_t *P = &s_pp[s_up_pet];
    bool ok = s_up_got == s_up_len;
    if (ok && s_up_kind == CATINFO_JPG) ok = s_up_first[0] == 0xFF && s_up_first[1] == 0xD8;   // JPEG SOI
    if (ok) {
        hdr_t h = hdr_get(P);
        if (s_up_kind == CATINFO_JPG) { h.jpg_len = (uint32_t)s_up_len; h.jpg_slot = s_up_slot; }
        else { h.thumb_len = (uint32_t)s_up_len; h.thumb_slot = s_up_slot; }
        ok = hdr_commit(P, h);
    }
    s_up = false;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "animal %d upload %s: %s (%u B)", s_up_pet + 1, s_up_kind == CATINFO_JPG ? "jpg" : "thumb", ok ? "ok" : "rejected",
             (unsigned)s_up_got);
    return ok;
}

bool catinfo_photo_clear(int pet)
{
    photo_t *P = pp(pet);
    if (!P) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = !s_up;
    if (ok) {
        hdr_t h = hdr_get(P);
        h.jpg_len = h.thumb_len = 0;
        ok = hdr_commit(P, h);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

bool catinfo_photo_read(int pet, catinfo_kind_t kind, size_t off, void *buf, size_t len)
{
    photo_t *P = pp(pet);
    if (!P) return false;
    hdr_t h = hdr_get(P);
    size_t have = kind == CATINFO_JPG ? h.jpg_len : h.thumb_len;
    if (off + len > have) return false;
    return esp_partition_read(P->part, slot_off(P, kind, kind == CATINFO_JPG ? h.jpg_slot : h.thumb_slot) + off, buf, len) == ESP_OK;
}

const uint8_t *catinfo_thumb(int pet)
{
    photo_t *P = pp(pet);
    if (!P) return NULL;
    hdr_t h = hdr_get(P);
    if (!P->map || h.thumb_len != CATINFO_THUMB_BYTES) return NULL;
    return P->map + slot_off(P, CATINFO_THUMB, h.thumb_slot);
}

// ---------------------------------------------------------------- chip names
static bool chips_load(catinfo_chip_t c[CATINFO_CHIPS])
{
    memset(c, 0, sizeof(catinfo_chip_t) * CATINFO_CHIPS);
    nvs_handle_t h;
    if (nvs_open("cat", NVS_READONLY, &h) != ESP_OK) return false;
    size_t sz = sizeof(catinfo_chip_t) * CATINFO_CHIPS;
    bool ok = nvs_get_blob(h, "chips", c, &sz) == ESP_OK && sz == sizeof(catinfo_chip_t) * CATINFO_CHIPS;
    nvs_close(h);
    if (!ok) memset(c, 0, sizeof(catinfo_chip_t) * CATINFO_CHIPS);
    return ok;
}

static bool chip_empty(const uint8_t chip[7])
{
    for (int i = 0; i < 7; i++) if (chip[i]) return false;
    return true;
}

int catinfo_chips(catinfo_chip_t out[CATINFO_CHIPS])
{
    catinfo_chip_t c[CATINFO_CHIPS];
    chips_load(c);
    int n = 0;
    for (int i = 0; i < CATINFO_CHIPS; i++)
        if (!chip_empty(c[i].chip) && c[i].name[0]) out[n++] = c[i];
    return n;
}

// The history needs to know which chips have a name (strange cats do not count, see catlog.h)
static void tell_catlog(void)
{
    catinfo_chip_t c[CATINFO_CHIPS];
    uint8_t ids[CATINFO_CHIPS][7];
    int n = catinfo_chips(c);
    for (int i = 0; i < n; i++) memcpy(ids[i], c[i].chip, 7);
    catlog_set_named_chips((const uint8_t (*)[7])ids, n);
}

bool catinfo_chip_set(const uint8_t chip[7], const char *name)
{
    if (chip_empty(chip) || !name || strlen(name) >= CATINFO_CHIP_NAME_MAX) return false;
    catinfo_chip_t c[CATINFO_CHIPS];
    chips_load(c);
    int slot = -1, free_slot = -1;
    for (int i = 0; i < CATINFO_CHIPS; i++) {
        if (!chip_empty(c[i].chip) && !memcmp(c[i].chip, chip, 7)) slot = i;
        if (free_slot < 0 && (chip_empty(c[i].chip) || !c[i].name[0])) free_slot = i;
    }
    if (!name[0]) {
        if (slot < 0) return true;
        memset(&c[slot], 0, sizeof c[slot]);
    } else {
        if (slot < 0) slot = free_slot;
        if (slot < 0) return false;   // full
        memcpy(c[slot].chip, chip, 7);
        memset(c[slot].name, 0, sizeof c[slot].name);
        strcpy(c[slot].name, name);
    }
    nvs_handle_t h;
    if (nvs_open("cat", NVS_READWRITE, &h) != ESP_OK) return false;
    bool ok = nvs_set_blob(h, "chips", c, sizeof c) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
    if (ok) tell_catlog();
    return ok;
}
