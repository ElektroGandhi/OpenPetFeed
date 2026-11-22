#include "catinfo.h"

#include <string.h>
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "catinfo";

// partition layout (CATINFO_PART_SIZE = 256 KB)
#define HDR0_OFF   0x00000   // two header sectors, the valid one with the higher seq counts
#define HDR1_OFF   0x01000
#define THUMB_OFF  0x02000   // two thumbnail slots of 20 KB
#define THUMB_AREA 0x05000
#define JPG_OFF    0x0C000   // two JPEG slots of 104 KB
#define JPG_AREA   0x1A000
#define PHOTO_MAGIC 0x32544143u   // "CAT2"
_Static_assert(JPG_OFF + 2 * JPG_AREA == CATINFO_PART_SIZE, "layout");
_Static_assert(THUMB_OFF + 2 * THUMB_AREA <= JPG_OFF, "layout");
_Static_assert(CATINFO_JPG_MAX <= JPG_AREA && CATINFO_THUMB_BYTES <= THUMB_AREA, "layout");

typedef struct {
    uint32_t magic;
    uint32_t seq;          // higher = newer
    uint32_t jpg_len, thumb_len;
    uint8_t jpg_slot, thumb_slot;
    uint16_t reserved;
    uint32_t check;        // FNV-1a over the fields above
} hdr_t;

static const esp_partition_t *s_part;
static SemaphoreHandle_t s_lock;     // flash writes (upload, name)
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;   // s_hdr for readers in other tasks
static hdr_t s_hdr;
static int s_hdr_sector;             // sector holding s_hdr (the next header goes into the other one)
static uint32_t s_ver;               // NVS "cat"/"ver"
static const uint8_t *s_map;
static esp_partition_mmap_handle_t s_map_h;

// upload in progress
static bool s_up;
static catinfo_kind_t s_up_kind;
static uint8_t s_up_slot;
static size_t s_up_len, s_up_got;
static uint8_t s_up_first[4];

static uint32_t hdr_check(const hdr_t *h)
{
    const uint8_t *b = (const uint8_t *)h;
    uint32_t x = 2166136261u;
    for (size_t i = 0; i < offsetof(hdr_t, check); i++) x = (x ^ b[i]) * 16777619u;
    return x;
}

static bool hdr_valid(const hdr_t *h)
{
    return h->magic == PHOTO_MAGIC && h->check == hdr_check(h) && h->jpg_len <= CATINFO_JPG_MAX &&
           (h->thumb_len == 0 || h->thumb_len == CATINFO_THUMB_BYTES) && h->jpg_slot < 2 && h->thumb_slot < 2;
}

static uint32_t slot_off(catinfo_kind_t k, int slot)
{
    return k == CATINFO_JPG ? JPG_OFF + slot * JPG_AREA : THUMB_OFF + slot * THUMB_AREA;
}

static hdr_t hdr_get(void)
{
    taskENTER_CRITICAL(&s_mux);
    hdr_t h = s_hdr;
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
static bool hdr_commit(hdr_t h)
{
    h.magic = PHOTO_MAGIC;
    h.seq = s_hdr.seq + 1;
    h.reserved = 0;
    h.check = hdr_check(&h);
    int sec = s_hdr_sector ^ 1;
    uint32_t off = sec ? HDR1_OFF : HDR0_OFF;
    if (esp_partition_erase_range(s_part, off, 0x1000) != ESP_OK || esp_partition_write(s_part, off, &h, sizeof h) != ESP_OK)
        return false;
    taskENTER_CRITICAL(&s_mux);
    s_hdr = h;
    s_hdr_sector = sec;
    taskEXIT_CRITICAL(&s_mux);
    bump_version();
    return true;
}

void catinfo_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    nvs_handle_t nh;
    if (nvs_open("cat", NVS_READONLY, &nh) == ESP_OK) {
        nvs_get_u32(nh, "ver", &s_ver);
        nvs_close(nh);
    }
    s_part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, 0x41, "photo");
    if (!s_part || s_part->size < CATINFO_PART_SIZE) {
        ESP_LOGW(TAG, "no 'photo' partition of %u KB - photo disabled (flash the partition table)", CATINFO_PART_SIZE / 1024);
        s_part = NULL;
        return;
    }
    hdr_t h[2];
    bool ok[2];
    for (int i = 0; i < 2; i++) {
        ok[i] = esp_partition_read(s_part, i ? HDR1_OFF : HDR0_OFF, &h[i], sizeof h[i]) == ESP_OK && hdr_valid(&h[i]);
    }
    memset(&s_hdr, 0, sizeof s_hdr);
    s_hdr_sector = 1;   // nothing valid: the first header goes into sector 0
    for (int i = 0; i < 2; i++)
        if (ok[i] && (!ok[i ^ 1] || h[i].seq > h[i ^ 1].seq)) { s_hdr = h[i]; s_hdr_sector = i; }
    // map once: the address stays valid, flash writes refresh the cache themselves
    const void *m = NULL;
    if (esp_partition_mmap(s_part, 0, CATINFO_PART_SIZE, ESP_PARTITION_MMAP_DATA, &m, &s_map_h) == ESP_OK) s_map = m;
    ESP_LOGI(TAG, "photo: jpg %u B, thumb %u B (seq %u)", (unsigned)s_hdr.jpg_len, (unsigned)s_hdr.thumb_len, (unsigned)s_hdr.seq);
}

void catinfo_get_name(char *out, size_t n)
{
    if (!n) return;
    out[0] = 0;
    nvs_handle_t h;
    if (nvs_open("cat", NVS_READONLY, &h) != ESP_OK) return;
    size_t len = n;
    if (nvs_get_str(h, "name", out, &len) != ESP_OK) out[0] = 0;
    nvs_close(h);
}

bool catinfo_set_name(const char *name)
{
    if (!name || strlen(name) >= CATINFO_NAME_MAX) return false;
    for (const unsigned char *c = (const unsigned char *)name; *c; c++)
        if (*c < 0x20 || *c == 0x7f) return false;   // no control characters
    if (!s_lock) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    nvs_handle_t h;
    bool ok = nvs_open("cat", NVS_READWRITE, &h) == ESP_OK;
    if (ok) {
        ok = nvs_set_str(h, "name", name) == ESP_OK && nvs_commit(h) == ESP_OK;
        nvs_close(h);
    }
    if (ok) bump_version();
    xSemaphoreGive(s_lock);
    return ok;
}

uint32_t catinfo_version(void) { return s_ver; }

size_t catinfo_photo_len(catinfo_kind_t kind)
{
    hdr_t h = hdr_get();
    return kind == CATINFO_JPG ? h.jpg_len : h.thumb_len;
}

bool catinfo_photo_begin(catinfo_kind_t kind, size_t len)
{
    if (!s_part) return false;
    if (kind == CATINFO_JPG && (len < 4 || len > CATINFO_JPG_MAX)) return false;
    if (kind == CATINFO_THUMB && len != CATINFO_THUMB_BYTES) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (s_up) { xSemaphoreGive(s_lock); return false; }
    hdr_t h = hdr_get();
    // the free slot: the one that is not shown now (a never used kind starts with slot 0)
    uint8_t cur = kind == CATINFO_JPG ? h.jpg_slot : h.thumb_slot;
    bool have = (kind == CATINFO_JPG ? h.jpg_len : h.thumb_len) > 0;
    uint8_t slot = have ? cur ^ 1 : cur;
    uint32_t er = (uint32_t)((len + 0xFFF) & ~0xFFFu);
    if (esp_partition_erase_range(s_part, slot_off(kind, slot), er) != ESP_OK) {
        xSemaphoreGive(s_lock);
        return false;
    }
    s_up = true;
    s_up_kind = kind;
    s_up_slot = slot;
    s_up_len = len;
    s_up_got = 0;
    return true;   // the lock stays taken until end/abort (same task)
}

bool catinfo_photo_write(const void *data, size_t len)
{
    if (!s_up || s_up_got + len > s_up_len) return false;
    if (s_up_got < 4) {
        size_t n = len < 4 - s_up_got ? len : 4 - s_up_got;
        memcpy(s_up_first + s_up_got, data, n);
    }
    if (esp_partition_write(s_part, slot_off(s_up_kind, s_up_slot) + s_up_got, data, len) != ESP_OK) return false;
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
    bool ok = s_up_got == s_up_len;
    if (ok && s_up_kind == CATINFO_JPG) ok = s_up_first[0] == 0xFF && s_up_first[1] == 0xD8;   // JPEG SOI
    if (ok) {
        hdr_t h = hdr_get();
        if (s_up_kind == CATINFO_JPG) { h.jpg_len = (uint32_t)s_up_len; h.jpg_slot = s_up_slot; }
        else { h.thumb_len = (uint32_t)s_up_len; h.thumb_slot = s_up_slot; }
        ok = hdr_commit(h);
    }
    s_up = false;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "upload %s: %s (%u B)", s_up_kind == CATINFO_JPG ? "jpg" : "thumb", ok ? "ok" : "rejected", (unsigned)s_up_got);
    return ok;
}

bool catinfo_photo_clear(void)
{
    if (!s_part) return false;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = !s_up;
    if (ok) {
        hdr_t h = hdr_get();
        h.jpg_len = h.thumb_len = 0;
        ok = hdr_commit(h);
    }
    xSemaphoreGive(s_lock);
    return ok;
}

bool catinfo_photo_read(catinfo_kind_t kind, size_t off, void *buf, size_t len)
{
    if (!s_part) return false;
    hdr_t h = hdr_get();
    size_t have = kind == CATINFO_JPG ? h.jpg_len : h.thumb_len;
    if (off + len > have) return false;
    return esp_partition_read(s_part, slot_off(kind, kind == CATINFO_JPG ? h.jpg_slot : h.thumb_slot) + off, buf, len) == ESP_OK;
}

const uint8_t *catinfo_thumb(void)
{
    hdr_t h = hdr_get();
    if (!s_map || h.thumb_len != CATINFO_THUMB_BYTES) return NULL;
    return s_map + slot_off(CATINFO_THUMB, h.thumb_slot);
}
