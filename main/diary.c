// Diary on the SD card (diary.h, docs/KONZEPT_TIER_GESUNDHEIT.md).
//
// File "<root>/tagebuch.jsonl" (root from storage_card_take), only ever appended to, one JSON object per line:
//   {"id":7,"t":1764750000,"pet":0,"kind":"obs","cat":"Erbrechen","text":"…","dose":"","photo":false}  an entry
//   {"del":7}      the entry was deleted (its photo "<root>/fotos/7.jpg" is removed at once)
//   {"photo":7}    the entry has a photo (written when an upload is complete; a new upload replaces the file)
// Ids increase with the file (next id = highest id + 1, deleted ones included), so the file is sorted by id and a
// marker always comes after its entry. Lines that do not parse (power cut, hand edits) are skipped.
//
// Listing without loading the file: it is read BACKWARDS from its end in blocks of 1 KB (s_buf). Newest first means
// the first page only reads the tail of the file. A marker is met before its entry, so the markers seen so far are
// kept in a small "pending" set (s_cur.pend) until their entry comes by. If more than DIARY_PENDING markers are
// waiting at once (a lot of old entries deleted or photographed), the set overflows: the entries found after that
// are checked once more against all markers between them and the first marker that did not fit (verify()), so the
// result stays exact, only slower. The scan position and the pending set stay in s_cur, so the next page
// (before_id = last id returned) continues there; any append, other filter or another card starts from the end.
//
// The highest id is taken from the last entry line of the file and cached together with the file's size and mtime;
// a card swap (or any change by someone else) changes them and the tail is read again.
//
// Card lock: storage_card_take()/release() around every file operation, never across network transfers. Photo
// transfers keep their file open between pieces; before each piece the open file is checked (regular file of the
// expected size) because the card may have been unmounted and remounted meanwhile (then the descriptor is dropped).
//
// RAM: s_buf 1 KB (scan, line to write), pending set 4 * DIARY_PENDING bytes, a few dozen bytes of state. cJSON
// parses only the lines that are returned (and lines in an unusual spelling).
#include "diary.h"
#include "store2.h"

static bool shallow(const char *s, int n);   // nesting check before cJSON (below)
#include "health.h"
#include "storage.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "cJSON.h"
#include "esp_log.h"

static const char *TAG = "diary";

#define DIARY_FILE  "tagebuch.jsonl"
#define DIARY_TMP   "fotoneu.tmp"       // upload in progress (in the root folder: few entries, quick to open)
#define TAKE_MS     1000                // waiting for the card lock
#define CLOSE_MS    5000                // closing a photo file: wait longer, an open file must not leak
#ifndef DIARY_PENDING
#define DIARY_PENDING 32                // markers waiting for their entry during a listing
#endif
#define BUF         1024                // longest entry line is ~650 bytes (all fields full of escaped characters)
#define PHOTO_BIT   0x80000000u         // in the pending set: photo marker (else deletion); ids stay below 2^31
#define ID_MAX      0x7FFFFFFFu

static char s_buf[BUF];
static int s_err;

typedef struct {                        // the listing cursor (see the top)
    bool valid;
    int pet;
    uint32_t next_before;               // continues for a call with this before_id
    off_t pos;                          // file position the backward scan continues at
    off_t size;                         // file size and mtime when it stopped (any change: start from the end)
    time_t mtime;
    bool lost;                          // the pending set overflowed: markers before lost_end may be missing
    off_t lost_end;
    int npend;
    uint32_t pend[DIARY_PENDING];
} cursor_t;
static cursor_t s_cur;

static struct { bool valid; off_t size; time_t mtime; uint32_t max; } s_ids;   // highest id of the file
static struct { int fd; uint32_t id, size, len; } s_up = {.fd = -1};         // photo upload
static struct { int fd; uint32_t size, off; } s_rd = {.fd = -1};             // photo download

static bool fail(int e) { s_err = e; return false; }
int diary_error(void) { return s_err; }

static const char *take(int ms)
{
    const char *root = storage_card_take(ms);
    if (!root) s_err = DIARY_E_CARD;
    return root;
}

static const char *file_path(char *b, size_t n, const char *root) { snprintf(b, n, "%s/" DIARY_FILE, root); return b; }
static const char *photo_file(char *b, size_t n, const char *root, uint32_t id)
{
    snprintf(b, n, "%s/fotos/%lu.jpg", root, (unsigned long)id);
    return b;
}

// ---------------------------------------------------------------- reading lines backwards
// s_buf[0..cur) holds the file bytes [start, start + cur) that were not handed out yet; start + cur is the end
// (after its '\n') of the next line to return.
static struct { int fd; off_t start; int cur; } rr;
enum { RR_BOF = -1, RR_ERR = -2 };

static void rr_seek(int fd, off_t pos) { rr.fd = fd; rr.start = pos; rr.cur = 0; }
static off_t rr_pos(void) { return rr.start + rr.cur; }

// Reads up to BUF - keep bytes before rr.start into s_buf, in front of the `keep` bytes held so far
static bool rr_load(int keep)
{
    int n = BUF - keep;
    if ((off_t)n > rr.start) n = (int)rr.start;
    memmove(s_buf + n, s_buf, (size_t)keep);
    rr.start -= n;
    if (lseek(rr.fd, rr.start, SEEK_SET) != rr.start) return false;
    for (int got = 0; got < n;) {
        ssize_t r = read(rr.fd, s_buf + got, (size_t)(n - got));
        if (r <= 0) return false;
        got += (int)r;
    }
    rr.cur = keep + n;
    return true;
}

// The previous line (without its '\n'): length, RR_BOF at the start of the file, RR_ERR on a read error.
// A line longer than the buffer comes back as an empty line (= not valid).
static int rr_prev(const char **line, off_t *at)
{
    if (rr_pos() == 0) return RR_BOF;
    if (rr.cur == 0 && !rr_load(0)) return RR_ERR;
    for (;;) {
        int end = rr.cur;
        if (s_buf[end - 1] == '\n') end--;          // its own line end (missing only on a last line)
        int k = end - 1;
        while (k >= 0 && s_buf[k] != '\n') k--;
        if (k >= 0 || rr.start == 0) {
            *line = s_buf + k + 1;
            *at = rr.start + k + 1;
            rr.cur = k + 1;
            return end - k - 1;
        }
        if (rr.cur < BUF) {                         // the line starts before the buffer: load more in front
            if (!rr_load(rr.cur)) return RR_ERR;
            continue;
        }
        // longer than the buffer: drop it, find the '\n' before it
        for (;;) {
            if (!rr_load(0)) return RR_ERR;
            k = rr.cur - 1;
            while (k >= 0 && s_buf[k] != '\n') k--;
            if (k >= 0 || rr.start == 0) break;
        }
        *line = s_buf;
        *at = rr.start + k + 1;
        rr.cur = k + 1;
        return 0;
    }
}

// ---------------------------------------------------------------- understanding a line
enum { L_BAD, L_ENTRY, L_DEL, L_PHOTO };

static bool starts(const char *s, int n, const char *p)
{
    size_t m = strlen(p);
    return (size_t)n >= m && memcmp(s, p, m) == 0;
}

static bool number(const char **p, const char *end, uint32_t *v)
{
    uint64_t x = 0;
    const char *s = *p;
    while (s < end && *s >= '0' && *s <= '9' && s - *p < 11) x = x * 10 + (uint64_t)(*s++ - '0');
    if (s == *p || x > ID_MAX) return false;
    *v = (uint32_t)x;
    *p = s;
    return true;
}

// Lines in another spelling (written by hand): ask cJSON
static int classify_json(const char *s, int n, uint32_t *id, int *pet)
{
    cJSON *j = shallow(s, n) ? cJSON_ParseWithLength(s, (size_t)n) : NULL;
    int k = L_BAD;
    const cJSON *a;
    if (cJSON_IsObject(j)) {
        if (cJSON_IsNumber(a = cJSON_GetObjectItemCaseSensitive(j, "id")) && a->valuedouble >= 1 && a->valuedouble <= ID_MAX) {
            k = L_ENTRY;
            *id = (uint32_t)a->valuedouble;
            a = cJSON_GetObjectItemCaseSensitive(j, "pet");
            *pet = cJSON_IsNumber(a) ? a->valueint : -1;
        } else if (cJSON_IsNumber(a = cJSON_GetObjectItemCaseSensitive(j, "del")) && a->valuedouble >= 1 && a->valuedouble <= ID_MAX) {
            k = L_DEL;
            *id = (uint32_t)a->valuedouble;
        } else if (cJSON_IsNumber(a = cJSON_GetObjectItemCaseSensitive(j, "photo")) && a->valuedouble >= 1 && a->valuedouble <= ID_MAX) {
            k = L_PHOTO;
            *id = (uint32_t)a->valuedouble;
        }
    }
    cJSON_Delete(j);
    return k;
}

// Kind of a line, its id and (entries) its animal, without parsing it: the module writes "{"id":" first, and the
// key "pet" can not appear inside a string value (every '"' in there is escaped). A cut-off entry line still
// counts as an entry here (its id is not given out again); diary_list parses it fully and skips it then.
static int classify(const char *s, int n, uint32_t *id, int *pet)
{
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == ' ' || s[n - 1] == '\t')) n--;
    if (n < 2 || s[0] != '{') return L_BAD;
    const char *e = s + n, *p;
    *pet = -1;
    if (starts(s, n, "{\"del\":") || starts(s, n, "{\"photo\":")) {
        p = s + (s[2] == 'd' ? 7 : 9);
        if (number(&p, e, id) && *id && p + 1 == e && *p == '}') return s[2] == 'd' ? L_DEL : L_PHOTO;
    } else if (starts(s, n, "{\"id\":")) {
        p = s + 6;
        if (number(&p, e, id) && *id) {
            for (const char *q = p; q + 7 <= e; q++) {
                if (memcmp(q, ",\"pet\":", 7) == 0) {
                    uint32_t v;
                    q += 7;
                    if (number(&q, e, &v) && v < 128) *pet = (int)v;
                    break;
                }
            }
            return L_ENTRY;
        }
    }
    return classify_json(s, n, id, pet);
}

// Cuts a UTF-8 sequence that is not complete at the end of s
static void utf8_trim(char *s)
{
    size_t n = strlen(s), i = n;
    while (i > 0 && ((unsigned char)s[i - 1] & 0xC0) == 0x80 && n - i < 3) i--;
    if (i == 0) return;
    unsigned char c = (unsigned char)s[i - 1];
    size_t need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    if (n - (i - 1) < need) s[i - 1] = 0;
}

static void copy_str(char *dst, size_t n, const cJSON *j)
{
    snprintf(dst, n, "%s", cJSON_IsString(j) ? j->valuestring : "");
    utf8_trim(dst);
}

// A line of the card is parsed recursively by cJSON: refuse nesting deeper than 4 (a hand-edited card could
// otherwise overflow the httpd stack)
static bool shallow(const char *s, int n)
{
    int d = 0;
    bool str = false;
    for (int i = 0; i < n; i++) {
        if (str) { if (s[i] == '\\' && i + 1 < n) i++; else if (s[i] == '"') str = false; continue; }
        if (s[i] == '"') str = true;
        else if (s[i] == '{' || s[i] == '[') { if (++d > 4) return false; }
        else if (s[i] == '}' || s[i] == ']') d--;
    }
    return true;
}

// entries of a deleted animal up to the time of deleting are hidden (diary_forget_pet)
static uint32_t s_floor[4];
static bool s_floor_loaded;
static uint32_t pet_floor(int pet)
{
    if (!s_floor_loaded) { size_t n = sizeof s_floor; if (!store2_get("dfl", s_floor, &n) || n != sizeof s_floor) memset(s_floor, 0, sizeof s_floor); s_floor_loaded = true; }
    return pet >= 0 && pet < 4 ? s_floor[pet] : 0;
}
void diary_forget_pet(int pet)
{
    if (pet < 0 || pet >= 4) return;
    pet_floor(0);
    const uint32_t now = (uint32_t)time(NULL);
    s_floor[pet] = now > s_floor[pet] ? now : s_floor[pet] + 1;
    store2_set("dfl", s_floor, sizeof s_floor);
}

static bool parse_entry(const char *s, int n, diary_entry_t *e)
{
    cJSON *j = shallow(s, n) ? cJSON_ParseWithLength(s, (size_t)n) : NULL;
    const cJSON *id = cJSON_GetObjectItemCaseSensitive(j, "id"), *t = cJSON_GetObjectItemCaseSensitive(j, "t"),
                *pet = cJSON_GetObjectItemCaseSensitive(j, "pet"), *kind = cJSON_GetObjectItemCaseSensitive(j, "kind"),
                *photo = cJSON_GetObjectItemCaseSensitive(j, "photo");
    bool ok = cJSON_IsObject(j) && cJSON_IsNumber(id) && id->valuedouble >= 1 && id->valuedouble <= ID_MAX &&
              cJSON_IsNumber(t) && t->valuedouble >= 0 && t->valuedouble < 4294967296.0 &&
              cJSON_IsNumber(pet) && pet->valueint >= 0 && pet->valueint < 128 && cJSON_IsString(kind) &&
              (!strcmp(kind->valuestring, "obs") || !strcmp(kind->valuestring, "med"));
    if (ok) {
        e->id = (uint32_t)id->valuedouble;
        e->t = (uint32_t)t->valuedouble;
        e->pet = (int8_t)pet->valueint;
        e->kind = strcmp(kind->valuestring, "med") ? DIARY_OBS : DIARY_MED;
        e->photo = cJSON_IsTrue(photo) || (cJSON_IsNumber(photo) && photo->valueint);
        copy_str(e->cat, sizeof e->cat, cJSON_GetObjectItemCaseSensitive(j, "cat"));
        copy_str(e->text, sizeof e->text, cJSON_GetObjectItemCaseSensitive(j, "text"));
        copy_str(e->dose, sizeof e->dose, cJSON_GetObjectItemCaseSensitive(j, "dose"));
    }
    cJSON_Delete(j);
    return ok;
}

// ---------------------------------------------------------------- writing
static size_t put(char *b, size_t n, size_t o, const char *s, size_t len)
{
    if (o >= n || len >= n - o) return n;   // does not fit (one byte stays for the NUL)
    memcpy(b + o, s, len);
    return o + len;
}

static size_t put_str(char *b, size_t n, size_t o, const char *s, size_t max)
{
    o = put(b, n, o, "\"", 1);
    for (size_t i = 0; i < max && s[i]; i++) {
        unsigned char c = (unsigned char)s[i];
        char esc[8];
        if (c == '"' || c == '\\') { esc[0] = '\\'; esc[1] = (char)c; o = put(b, n, o, esc, 2); }
        else if (c == '\n') o = put(b, n, o, "\\n", 2);
        else if (c == '\t') o = put(b, n, o, "\\t", 2);
        else if (c == '\r') o = put(b, n, o, "\\r", 2);
        else if (c < 0x20) { snprintf(esc, sizeof esc, "\\u%04x", c); o = put(b, n, o, esc, 6); }
        else o = put(b, n, o, (const char *)&s[i], 1);
    }
    return put(b, n, o, "\"", 1);
}

size_t diary_entry_json(const diary_entry_t *e, char *b, size_t n)
{
    char head[96];
    int h = snprintf(head, sizeof head, "{\"id\":%lu,\"t\":%lu,\"pet\":%d,\"kind\":\"%s\",\"cat\":", (unsigned long)e->id,
                     (unsigned long)e->t, e->pet, e->kind == DIARY_MED ? "med" : "obs");
    size_t o = put(b, n, 0, head, (size_t)h);
    o = put_str(b, n, o, e->cat, sizeof e->cat);
    o = put(b, n, o, ",\"text\":", 8);
    o = put_str(b, n, o, e->text, sizeof e->text);
    o = put(b, n, o, ",\"dose\":", 8);
    o = put_str(b, n, o, e->dose, sizeof e->dose);
    o = e->photo ? put(b, n, o, ",\"photo\":true}", 14) : put(b, n, o, ",\"photo\":false}", 15);
    if (o >= n) return 0;
    b[o] = 0;
    return o;
}

// Appends one line (ending in '\n'). A last line without its '\n' (power cut) gets one first.
static bool append(const char *root, const char *line, size_t len)
{
    char path[64];
    int fd = open(file_path(path, sizeof path, root), O_RDWR | O_CREAT, 0664);
    if (fd < 0) return false;
    off_t end = lseek(fd, 0, SEEK_END);
    bool ok = end >= 0;
    char c = '\n';
    if (ok && end > 0) ok = lseek(fd, end - 1, SEEK_SET) == end - 1 && read(fd, &c, 1) == 1;
    if (ok && c != '\n') {
        ok = write(fd, "\n", 1) == 1;
        end++;
    }
    if (ok) {
        ssize_t w = write(fd, line, len);
        if (w != (ssize_t)len) {
            ok = false;
            if (w > 0 && ftruncate(fd, end) != 0) ESP_LOGW(TAG, "cut line left in the file");
        }
    }
    if (close(fd) != 0) ok = false;
    if (!ok) ESP_LOGW(TAG, "writing failed (card full or removed?)");
    return ok;
}

// The file changed by our own append: keep the id cache (and drop the listing cursor)
static void appended(const char *root, uint32_t new_max)
{
    char path[64];
    struct stat st;
    s_cur.valid = false;
    if (!s_ids.valid || stat(file_path(path, sizeof path, root), &st) != 0) { s_ids.valid = false; return; }
    s_ids.size = st.st_size;
    s_ids.mtime = st.st_mtime;
    if (new_max > s_ids.max) s_ids.max = new_max;
}

// ---------------------------------------------------------------- ids
static bool next_id(const char *root, uint32_t *out)
{
    char path[64];
    struct stat st;
    bool exists = stat(file_path(path, sizeof path, root), &st) == 0;
    if (!exists && errno != ENOENT) return false;   // card not readable: do not start again at id 1
    off_t size = exists ? st.st_size : -1;
    time_t mtime = exists ? st.st_mtime : 0;
    if (!s_ids.valid || s_ids.size != size || s_ids.mtime != mtime) {
        uint32_t m = 0;
        if (exists && size > 0) {
            int fd = open(path, O_RDONLY);
            if (fd < 0) return false;
            rr_seek(fd, size);
            for (;;) {   // backwards to the last entry line; markers never name a higher id, but who knows
                const char *line;
                off_t at;
                uint32_t id;
                int pet, len = rr_prev(&line, &at);
                if (len == RR_ERR) { close(fd); return false; }
                if (len == RR_BOF) break;
                int k = classify(line, len, &id, &pet);
                if (k != L_BAD && id > m) m = id;
                if (k == L_ENTRY) break;
            }
            close(fd);
        }
        s_ids.valid = true;
        s_ids.size = size;
        s_ids.mtime = mtime;
        s_ids.max = m;
    }
    if (s_ids.max >= ID_MAX) return false;
    *out = s_ids.max + 1;
    return true;
}

// ---------------------------------------------------------------- finding one entry
enum { F_ERR = -1, F_ABSENT, F_DELETED, F_PRESENT, F_PHOTO };

static int find(const char *root, uint32_t id)
{
    char path[64];
    int fd = open(file_path(path, sizeof path, root), O_RDONLY);
    if (fd < 0) return errno == ENOENT ? F_ABSENT : F_ERR;
    off_t size = lseek(fd, 0, SEEK_END);
    if (size < 0) { close(fd); return F_ERR; }
    rr_seek(fd, size);
    bool del = false, photo = false;
    int r = F_ABSENT;
    for (;;) {
        const char *line;
        off_t at;
        uint32_t lid;
        int pet, len = rr_prev(&line, &at);
        if (len == RR_ERR) { r = F_ERR; break; }
        if (len == RR_BOF) break;
        int k = classify(line, len, &lid, &pet);
        if (k == L_DEL && lid == id) del = true;
        else if (k == L_PHOTO && lid == id) photo = true;
        else if (k == L_ENTRY && lid == id) { r = del ? F_DELETED : photo ? F_PHOTO : F_PRESENT; break; }
        else if (k == L_ENTRY && lid < id) break;   // sorted by id: it is not further back
    }
    close(fd);
    return r;
}

// ---------------------------------------------------------------- public: state, add, delete
bool diary_ready(void)
{
    const char *root = take(TAKE_MS);
    if (root) storage_card_release();
    return root != NULL;
}

bool diary_photo_path(uint32_t id, char *path, size_t n)
{
    const char *root = take(TAKE_MS);
    if (!root) return false;
    int w = snprintf(path, n, "%s/fotos/%lu.jpg", root, (unsigned long)id);
    storage_card_release();
    return w > 0 && (size_t)w < n;
}

// Control characters other than line feed and tab become spaces, CR goes; an incomplete UTF-8 tail is cut
static void clean(char *s, size_t n)
{
    s[n - 1] = 0;
    char *w = s;
    for (const char *r = s; *r; r++) {
        unsigned char c = (unsigned char)*r;
        if (c == '\r') continue;
        *w++ = (char)((c < 0x20 && c != '\n' && c != '\t') || c == 0x7F ? ' ' : c);
    }
    *w = 0;
    utf8_trim(s);
}

bool diary_add(diary_entry_t *e)
{
    if (!e || e->pet < 0 || e->kind > DIARY_MED) return fail(DIARY_E_ARG);
    clean(e->cat, sizeof e->cat);
    clean(e->text, sizeof e->text);
    clean(e->dose, sizeof e->dose);
    if (!e->t) e->t = (uint32_t)time(NULL);
    e->photo = false;
    const char *root = take(TAKE_MS);
    if (!root) return false;
    uint32_t id = 0;
    bool ok = next_id(root, &id);
    size_t len = 0;
    if (ok) {
        char path[64];
        e->id = id;
        remove(photo_file(path, sizeof path, root, id));   // a leftover of a diary file deleted by hand
        len = diary_entry_json(e, s_buf, sizeof s_buf - 1);
        ok = len > 0;
    }
    if (ok) {
        s_buf[len++] = '\n';
        ok = append(root, s_buf, len);
    }
    if (ok) appended(root, id);
    else { s_ids.valid = false; s_cur.valid = false; e->id = 0; }
    storage_card_release();
    if (!ok) return fail(DIARY_E_IO);
    if (e->kind == DIARY_MED) health_med_given(e->pet, e->t);
    return true;
}

// true = the entry is gone (deleted now or before); false = no card, no such id, or the card failed
bool diary_delete(uint32_t id)
{
    if (!id || id > ID_MAX) return fail(DIARY_E_NOENT);
    const char *root = take(TAKE_MS);
    if (!root) return false;
    int f = find(root, id);
    bool ok = f == F_DELETED;
    if (f >= F_PRESENT) {
        int n = snprintf(s_buf, sizeof s_buf, "{\"del\":%lu}\n", (unsigned long)id);
        ok = append(root, s_buf, (size_t)n);
        if (ok) appended(root, 0);
    }
    if (ok) {
        char path[64];
        remove(photo_file(path, sizeof path, root, id));
    }
    storage_card_release();
    if (!ok) return fail(f == F_ABSENT ? DIARY_E_NOENT : DIARY_E_IO);
    return true;
}

// ---------------------------------------------------------------- listing
static void pend_add(uint32_t v, off_t line_end)
{
    for (int i = 0; i < s_cur.npend; i++) if (s_cur.pend[i] == v) return;
    if (s_cur.npend < DIARY_PENDING) s_cur.pend[s_cur.npend++] = v;
    else if (!s_cur.lost) { s_cur.lost = true; s_cur.lost_end = line_end; }
}

static void pend_take(uint32_t id, bool *del, bool *photo)
{
    *del = *photo = false;
    for (int i = 0; i < s_cur.npend;) {
        if ((s_cur.pend[i] & ~PHOTO_BIT) == id) {
            if (s_cur.pend[i] & PHOTO_BIT) *photo = true;
            else *del = true;
            s_cur.pend[i] = s_cur.pend[--s_cur.npend];
        } else {
            i++;
        }
    }
}

// The pending set overflowed: apply every marker in [from, to) to the entries e[0..n) (id 0 = deleted)
static bool verify(int fd, off_t from, off_t to, diary_entry_t *e, int n)
{
    rr_seek(fd, to);
    for (;;) {
        const char *line;
        off_t at;
        uint32_t id;
        int pet, len = rr_prev(&line, &at);
        if (len == RR_ERR) return false;
        if (len == RR_BOF || at < from) return true;
        int k = classify(line, len, &id, &pet);
        if (k != L_DEL && k != L_PHOTO) continue;
        for (int i = 0; i < n; i++) {
            if (e[i].id != id) continue;
            if (k == L_DEL) e[i].id = 0;
            else e[i].photo = true;
        }
    }
}

static int list(int pet, uint32_t before_id, diary_entry_t *out, int max)
{
    const char *root = take(TAKE_MS);
    if (!root) return -1;
    char path[64];
    struct stat st;
    if (stat(file_path(path, sizeof path, root), &st) != 0) {
        const bool none = errno == ENOENT;   // no diary yet; anything else: the card is not readable (pulled out?)
        storage_card_release();
        s_cur.valid = false;
        if (none) return 0;
        fail(DIARY_E_CARD);
        return -1;
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        storage_card_release();
        s_cur.valid = false;
        fail(DIARY_E_IO);
        return -1;
    }
    if (!(s_cur.valid && s_cur.pet == pet && s_cur.next_before == before_id && s_cur.size == st.st_size &&
          s_cur.mtime == st.st_mtime)) {
        memset(&s_cur, 0, sizeof s_cur);
        s_cur.pet = pet;
        s_cur.pos = st.st_size;
    }
    s_cur.valid = false;   // until this scan is through
    const uint32_t hi = before_id ? before_id : ID_MAX + 1;
    int n = 0, unsure = -1;
    bool bof = false, err = false;
    rr_seek(fd, s_cur.pos);
    while (n < max && !bof && !err) {
        while (n < max) {
            const off_t end = rr_pos();
            const char *line;
            off_t at;
            uint32_t id;
            int lpet, len = rr_prev(&line, &at);
            if (len == RR_BOF) { bof = true; break; }
            if (len == RR_ERR) { err = true; break; }
            int k = classify(line, len, &id, &lpet);
            if (k == L_DEL || k == L_PHOTO) {
                if (id < hi) pend_add(k == L_PHOTO ? id | PHOTO_BIT : id, end);
                continue;
            }
            if (k != L_ENTRY) continue;
            bool del, photo;
            pend_take(id, &del, &photo);
            if (id >= hi || del || (pet >= 0 && lpet != pet)) continue;
            if (!parse_entry(line, len, &out[n]) || out[n].id != id || (pet >= 0 && out[n].pet != pet)) continue;
            if (out[n].t <= pet_floor(out[n].pet)) continue;   // animal deleted after this entry
            out[n].photo = out[n].photo || photo;
            if (s_cur.lost && unsure < 0) unsure = n;
            n++;
        }
        if (err || unsure < 0) break;
        // entries found after the overflow: check them against the markers that did not fit, then fill up again
        const off_t pos = rr_pos();
        if (!verify(fd, pos, s_cur.lost_end, out + unsure, n - unsure)) { err = true; break; }
        int m = unsure;
        for (int i = unsure; i < n; i++) if (out[i].id) out[m++] = out[i];
        n = m;
        unsure = -1;
        rr_seek(fd, pos);
    }
    close(fd);
    storage_card_release();
    if (err) {
        ESP_LOGW(TAG, "reading failed");
        fail(DIARY_E_IO);
        return -1;
    }
    s_cur.pos = rr_pos();
    s_cur.next_before = n > 0 ? out[n - 1].id : before_id;
    s_cur.size = st.st_size;
    s_cur.mtime = st.st_mtime;
    s_cur.valid = true;
    return n;
}

int diary_list(int pet, uint32_t before_id, diary_entry_t *out, int max)
{
    if (pet < 0) pet = -1;
    if (max < 0) max = 0;
    return list(pet, before_id, out, max);
}

int diary_list_peek(int pet, uint32_t before_id, diary_entry_t *out, int max)
{
    // the cursor is ~170 bytes: on the stack only for this call
    const cursor_t keep = s_cur;
    int n = diary_list(pet, before_id, out, max);
    s_cur = keep;
    return n;
}

// ---------------------------------------------------------------- photos
// Is fd still the file we opened? (the card may have been unmounted and remounted between two pieces: then the
// number belongs to someone else, or to nobody)
static bool fd_same(int fd, uint32_t size)
{
    struct stat st;
    return fstat(fd, &st) == 0 && S_ISREG(st.st_mode) && st.st_size == (off_t)size;
}

// Closes a photo file if it is still ours (with the card locked)
static void fd_drop(int *fd, uint32_t size)
{
    if (*fd >= 0 && fd_same(*fd, size)) close(*fd);
    *fd = -1;
}

void diary_photo_abort(void)
{
    if (s_up.fd < 0 && !s_up.id) return;
    const char *root = take(CLOSE_MS);
    if (root) {
        char path[64];
        fd_drop(&s_up.fd, s_up.len);
        snprintf(path, sizeof path, "%s/" DIARY_TMP, root);
        remove(path);
        storage_card_release();
    }
    s_up.fd = -1;   // without the lock the descriptor can not be checked: dropped (the card is gone anyway)
    s_up.id = 0;
}

bool diary_photo_begin(uint32_t id, uint32_t size)
{
    diary_photo_abort();
    if (size < 2 || size > DIARY_PHOTO_MAX) return fail(DIARY_E_ARG);
    const char *root = take(TAKE_MS);
    if (!root) return false;
    int f = find(root, id);
    int fd = -1;
    if (f >= F_PRESENT) {
        char path[64];
        snprintf(path, sizeof path, "%s/" DIARY_TMP, root);
        fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0664);
    }
    storage_card_release();
    if (f < F_PRESENT) return fail(f == F_ERR ? DIARY_E_IO : DIARY_E_NOENT);
    if (fd < 0) return fail(DIARY_E_IO);
    s_up.fd = fd;
    s_up.id = id;
    s_up.size = size;
    s_up.len = 0;
    return true;
}

bool diary_photo_write(const void *data, size_t n)
{
    const uint8_t *d = data;
    if (s_up.fd < 0 || n > s_up.size - s_up.len) return fail(DIARY_E_ARG);
    for (size_t i = 0; i < n && s_up.len + i < 2; i++)   // JPEG starts with FF D8
        if (d[i] != (s_up.len + i == 0 ? 0xFF : 0xD8)) return fail(DIARY_E_ARG);
    if (!n) return true;
    if (!take(TAKE_MS)) return false;
    bool ok = fd_same(s_up.fd, s_up.len);
    if (!ok) s_up.fd = -1;   // not ours any more (card changed): never write through it
    ok = ok && write(s_up.fd, d, n) == (ssize_t)n;
    storage_card_release();
    if (!ok) return fail(s_up.fd < 0 ? DIARY_E_CARD : DIARY_E_IO);
    s_up.len += (uint32_t)n;
    return true;
}

bool diary_photo_end(void)
{
    if (s_up.fd < 0 || s_up.len != s_up.size) return fail(DIARY_E_ARG);
    const char *root = take(TAKE_MS);
    if (!root) return false;
    char tmp[64], path[64];
    snprintf(tmp, sizeof tmp, "%s/" DIARY_TMP, root);
    bool ok = fd_same(s_up.fd, s_up.len) && close(s_up.fd) == 0;
    s_up.fd = -1;
    struct stat st;
    ok = ok && stat(tmp, &st) == 0 && st.st_size == (off_t)s_up.size;
    int f = ok ? find(root, s_up.id) : F_ERR;
    int e = !ok || f == F_ERR ? DIARY_E_IO : f < F_PRESENT ? DIARY_E_NOENT : DIARY_E_NONE;
    if (!e) {
        snprintf(path, sizeof path, "%s/fotos", root);
        mkdir(path, 0775);
        photo_file(path, sizeof path, root, s_up.id);
        remove(path);   // FAT: rename does not replace
        if (rename(tmp, path) != 0) e = DIARY_E_IO;
    }
    if (!e && f == F_PRESENT) {   // not flagged yet
        int n = snprintf(s_buf, sizeof s_buf, "{\"photo\":%lu}\n", (unsigned long)s_up.id);
        if (append(root, s_buf, (size_t)n)) appended(root, 0);
        else { e = DIARY_E_IO; remove(path); }
    }
    if (e) remove(tmp);
    storage_card_release();
    s_up.id = 0;
    return e ? fail(e) : true;
}

void diary_photo_close(void)
{
    if (s_rd.fd < 0) return;
    if (take(CLOSE_MS)) {
        fd_drop(&s_rd.fd, s_rd.size);
        storage_card_release();
    }
    s_rd.fd = -1;
}

bool diary_photo_open(uint32_t id, uint32_t *size)
{
    diary_photo_close();
    const char *root = take(TAKE_MS);
    if (!root) return false;
    char path[64];
    struct stat st = {0};
    int fd = open(photo_file(path, sizeof path, root, id), O_RDONLY);
    if (fd >= 0 && (fstat(fd, &st) != 0 || st.st_size < 2 || st.st_size > DIARY_PHOTO_MAX)) {
        close(fd);
        fd = -1;
    }
    storage_card_release();
    if (fd < 0) return fail(DIARY_E_NOENT);
    s_rd.fd = fd;
    s_rd.size = (uint32_t)st.st_size;
    s_rd.off = 0;
    *size = s_rd.size;
    return true;
}

int diary_photo_read(void *buf, size_t n)
{
    if (s_rd.fd < 0) { fail(DIARY_E_ARG); return -1; }
    if (s_rd.off >= s_rd.size) return 0;
    if (n > s_rd.size - s_rd.off) n = s_rd.size - s_rd.off;
    if (!take(TAKE_MS)) return -1;
    ssize_t r = -1;
    if (fd_same(s_rd.fd, s_rd.size)) r = read(s_rd.fd, buf, n);
    else s_rd.fd = -1;   // not ours any more
    storage_card_release();
    if (r <= 0) { fail(s_rd.fd < 0 ? DIARY_E_CARD : DIARY_E_IO); return -1; }
    s_rd.off += (uint32_t)r;
    return (int)r;
}
