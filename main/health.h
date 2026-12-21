// Health of the animals (since 1.7.0, docs/KONZEPT_TIER_GESUNDHEIT.md): extras given every day, medication plans,
// litter-box days. Stored in nvs2 (store2.h); single litter visits also go to the SD card ("klo.jsonl").
// nvs2 keys per animal N (0..3): "hx<N>" extras, "hm<N>" medication plans, "hg<N>" last dose noted (u32 blob),
// "hl<N>" litter/weight days. Every function may be called from any task (web server, MQTT, diary): one mutex.
// HTTP API: web_health.c. Host test: tools/test_health.sh.
#pragma once
#include <stdbool.h>
#include <stdint.h>

void health_init(void);   // after store2_init() and catinfo_init()

// ---- extras given on top of the food (e.g. joint powder every day), per animal
#define HEALTH_EXTRAS 6
enum { HU_G, HU_MG, HU_UG, HU_ML, HU_PIECE, HU_DROP, HU_IE, HU_N };   // unit of an extra / an additive
typedef struct {
    char name[24];                 // UTF-8, "" = unused
    uint16_t amount10;             // amount per day * 10 (in `unit`)
    uint8_t unit;                  // HU_*
    uint8_t pad;
    char note[32];                 // e.g. "500 mg Glucosamin je g"
} health_extra_t;
int health_extras_get(int pet, health_extra_t out[HEALTH_EXTRAS]);          // number in use
// Replaces the list (n <= HEALTH_EXTRAS, 0 = empty). Each entry: name 1..23 bytes, note 0..31 bytes (NUL-terminated
// in its field, no control characters), unit < HU_N. One invalid entry = nothing changes, false.
bool health_extras_set(int pet, const health_extra_t *in, int n);
uint32_t health_extras_version(void);          // changes with every list saved

// ---- medication plans, per animal. Doses given are diary entries (diary.h, kind DIARY_MED) and need the SD card.
#define HEALTH_MEDS 6
typedef struct {
    char name[24];                 // "" = unused
    char dose[16];                 // free text, e.g. "1/2 Tablette"
    uint16_t times[4];             // minutes of the day of each dose, 0xFFFF = unused (times per day = used ones)
    uint8_t every_days;            // 1 = daily, 2 = every other day ...
    uint8_t active;
    uint16_t flags;                // bit 0: only when needed (no schedule, never due; times are a hint)
    uint32_t start, end;           // unix time, end 0 = open-ended
} health_med_t;
int health_meds_get(int pet, health_med_t out[HEALTH_MEDS]);
// Replaces the plans (n <= HEALTH_MEDS). Each plan: name 1..23 bytes, dose 0..15 bytes, at least one time 0..1439
// (stored sorted, duplicates dropped), every_days 1..255, active 0/1, start a time in 2020 or later, end 0 or on/after
// the day of start. One invalid plan = nothing changes, false.
bool health_meds_set(int pet, const health_med_t *in, int n);
// Schedule (all in local time, Europe/Berlin):
//  - start and end count as whole local days (the time of day is ignored; the end day is included). The web API
//    sends dates ("JJJJ-MM-TT") and stores their local midnight.
//  - a plan with `active` and a name doses on every day d with day(start) <= d <= day(end) (end 0 = open) and
//    (d - day(start)) % every_days == 0, at each used time of `times`.
// Next planned dose of any active plan (unix time > now, 0 = none). *due: the latest planned dose at or before now
// that is at most HEALTH_MED_DUE_WINDOW old was not noted, i.e. the last dose noted (health_med_given) is older than
// that planned time minus HEALTH_MED_EARLY. A dose counts for any plan of the animal (doses carry no plan id here).
// A missed dose is reported for HEALTH_MED_DUE_WINDOW, then no longer (until the next planned time passes).
uint32_t health_med_next(int pet, bool *due);
#define HEALTH_MED_DUE_WINDOW (12u * 3600u)   // a planned dose older than this is no longer due
#define HEALTH_MED_EARLY (60u * 60u)          // a dose noted up to 1 h before a planned time counts for it
uint32_t health_med_next_at(int pet, uint32_t now, bool *due);   // the same for a given time (tests, MQTT)
// A dose was noted in the diary at time t (0 = now). Keeps the newest time per animal (nvs2 "hg<N>").
void health_med_given(int pet, uint32_t t);
#define HEALTH_MED_ON_DEMAND 1u
uint32_t health_med_given_last(int pet);       // newest dose noted (0 = none)
uint32_t health_med_version(void);             // changes with plans or doses (MQTT republish)

// ---- litter box (values from Home Assistant over MQTT) and weight, one record per animal and local day
#define HEALTH_DAYS 180
typedef struct {
    uint16_t day;                  // days since 2020-01-01 (local)
    uint16_t weight_g;             // lowest body weight of the day (litter box or entered), 0 = none
    uint8_t visits, urine, feces;  // litter visits; urine/feces when the box tells (else 0)
    uint8_t src;                   // HEALTH_SRC_*: where the weight came from and whether it counts
    uint16_t secs;                 // time in the box, sum of the day
} health_day_t;
#define HEALTH_SRC_BOX 1    // weight from the litter box
#define HEALTH_SRC_HAND 2   // weight entered by hand
#define HEALTH_SRC_OFF 4    // since 1.14.0: discarded by hand - the weight does not count
#define HEALTH_SRC_OK 8     // since 1.14.0: confirmed by hand - counts although the check finds it implausible
#define HEALTH_SRC_SUS 16   // never stored, only set in the copies of health_days*(): the automatic check finds the
                            // box weight implausible (more than 5 % off the median of up to 7 earlier weights of the
                            // 14 days before that are not discarded, when there are at least 3)
// one visit: weight 0 = unknown; kind 0 unknown, 1 urine, 2 feces, 3 both. Also appended to the SD card if present.
// Adds to the record of the local day of t: visits+1, urine/feces by kind, secs summed (counters saturate).
// Weight of a day: a weight entered by hand (health_weight_manual) wins; the last one entered that day counts.
// Without one, the lowest non-zero weight the box reported that day. src tells which sources delivered one.
// The newest HEALTH_DAYS records (days with data) are kept; a new day beyond that drops the oldest one.
// false: invalid (pet, kind, t before 2020 or more than a day ahead of a set clock), the day is older than all
// kept ones while the list is full, or nvs2 failed. Each visit stored (true) is appended as one JSON line
// {"t","pet","weight_g","secs","kind"} to "<card>/klo.jsonl" when a card is inserted (kind: "urine", "feces",
// "both" or null; weight_g 0 = unknown).
bool health_litter_visit(int pet, uint32_t t, uint16_t weight_g, uint16_t secs, uint8_t kind);
// since 1.10.3: a weight that arrives after its visit (the litter box cloud weighs later) - same weight rule as a
// visit, but no visit is counted and no time is added. false: weight 0 or the day is out of range.
bool health_litter_weight(int pet, uint32_t t, uint16_t weight_g);
bool health_weight_manual(int pet, uint32_t t, uint16_t weight_g);   // weight_g 1..65000
int health_days(int pet, health_day_t *out, int max);    // newest first
int health_days_from(int pet, int skip, health_day_t *out, int max);   // newest first, from the skip-th record on
uint16_t health_last_weight(int pet, uint16_t *day);    // weight of the newest day whose weight counts (0 = none)
// since 1.9.0: the litter box weight of the local day of t for the profile, 0 if that day has none or a weight by hand
uint16_t health_scale_weight(int pet, uint32_t t);
uint32_t health_litter_version(void);
// since 1.14.0 (health_weight.c): a weight counts (curve, trend, profile, Home Assistant) unless discarded, or found
// implausible while the check is on and not confirmed. The functions above that return a weight only return one
// that counts. A new box weight on a discarded day starts the day afresh (also over a discarded weight by hand);
// a changed one drops the confirmation; a weight by hand clears both marks.
bool health_day_counts(const health_day_t *d);              // d: a copy from health_days*()
bool health_weight_mark(int pet, int day, uint8_t mark);    // 0 automatic, HEALTH_SRC_OFF or HEALTH_SRC_OK; false:
                                                            // no weight that day, invalid mark/animal, nvs2 failed
bool health_weight_check(void);                             // automatic check on (nvs2 "wchk", default on)
bool health_set_weight_check(bool on);                      // false: nvs2 failed, nothing changed

void health_clear(int pet);   // animal deleted: extras, plans, dose time and litter days go

// ---- local days (days since 2020-01-01 in local time; TZ is set by net.c)
int health_day_of(uint32_t t);                    // -1: before 2020-01-01 (clock not set) or beyond 65534
uint32_t health_day_time(int day, int minute);    // unix time of minute 0..1439 of a local day
void health_day_str(int day, char out[11]);       // "JJJJ-MM-TT"
int health_day_parse(const char *s);              // "JJJJ-MM-TT" -> day, -1 = invalid

// One litter visit from JSON as POST /api/litter and MQTT ".../tierN/klo/set" take it:
// {t?, weight_g? | weight_kg?, secs?, kind? ("urine", "feces", "both" or 0..3)}; t missing = now.
// Returns NULL when stored, else a short German error text. Defined in web_health.c (needs cJSON).
struct cJSON;
const char *health_litter_json(int pet, const struct cJSON *in);
