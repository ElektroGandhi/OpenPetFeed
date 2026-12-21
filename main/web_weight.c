// HTTP API for litter and weight days (docs/API.md), split off web_health.c in 1.14.0:
//   GET /api/litter?pet=N     {pet, v, check, days: [{day, weight_g, visits, urine, feces, secs, src, flag, counts}]}
//   POST /api/litter          one visit {pet, t?, weight_g?, secs?, kind?}              -> like GET /api/litter
//   POST /api/weight          weight by hand {pet, weight_g, t?}, also the profile      -> like GET /api/litter
//   POST /api/weight/mark     {pet, day: "JJJJ-MM-TT", mark: "off"|"ok"|"auto"}          -> like GET /api/litter
//   POST /api/weight/check    {on: bool} automatic check of box weights                  -> {ok, check}
// flag: "off" discarded, "ok" confirmed, "sus" found implausible, "" none; counts: the weight counts (health.h).
#include "web_fields.h"

#include <math.h>
#include <string.h>
#include <time.h>
#include "catinfo.h"
#include "esp_log.h"
#include "health.h"
#include "net.h"
#include "pets.h"
#include "web_util.h"

static esp_err_t send_litter(httpd_req_t *req, int pet)
{
    enum { CHUNK = 15 };
    health_day_t d[CHUNK];
    char ds[11];
    jw_t w;
    jw_begin(&w, req);
    jw_fmt(&w, "{\"pet\":%d,\"v\":%lu,\"check\":%s,\"days\":[", pet, (unsigned long)health_litter_version(),
           health_weight_check() ? "true" : "false");
    int skip = 0, n;
    do {
        n = health_days_from(pet, skip, d, CHUNK);
        for (int i = 0; i < n; i++) {
            health_day_str(d[i].day, ds);
            const unsigned s = d[i].src;
            jw_fmt(&w, "%s{\"day\":\"%s\",\"weight_g\":%u,\"visits\":%u,\"urine\":%u,\"feces\":%u,\"secs\":%u,\"src\":%u,"
                   "\"flag\":\"%s\",\"counts\":%s}", skip + i ? "," : "", ds, d[i].weight_g, d[i].visits, d[i].urine,
                   d[i].feces, d[i].secs, s & 3, s & HEALTH_SRC_OFF ? "off" : s & HEALTH_SRC_OK ? "ok" : s & HEALTH_SRC_SUS ? "sus" : "",
                   health_day_counts(&d[i]) ? "true" : "false");
        }
        skip += n;
    } while (n == CHUNK && !w.err);
    jw_raw(&w, "]}");
    return jw_end(&w);
}

const char *health_litter_json(int pet, const cJSON *in)
{
    if (!cJSON_IsObject(in)) return "JSON-Objekt erwartet";
    uint32_t t;
    const char *err = wf_time(in, &t);
    if (err) return err;
    double wg = 0, kg = -1, secs = 0;
    if (!wf_num(in, "weight_g", 0, 65000, &wg)) return "Gewicht ungueltig (0 bis 65000 g)";
    if (!wf_item(in, "weight_g")) {
        if (!wf_num(in, "weight_kg", 0, 65, &kg)) return "Gewicht ungueltig (0 bis 65 kg)";
        if (kg >= 0) wg = kg * 1000;
    }
    if (!wf_num(in, "secs", 0, 65535, &secs)) return "Dauer ungueltig (0 bis 65535 s)";
    int kind = 0;
    const cJSON *k = wf_item(in, "kind");
    if (cJSON_IsString(k)) {
        const char *s = k->valuestring;
        kind = !s[0] ? 0 : !strcmp(s, "urine") ? 1 : !strcmp(s, "feces") ? 2 : !strcmp(s, "both") ? 3 : -1;
    } else if (k) kind = cJSON_IsNumber(k) && k->valuedouble == (double)k->valueint && k->valueint >= 0 && k->valueint <= 3 ? k->valueint : -1;
    if (kind < 0) return "Art ungueltig (urine, feces, both)";
    const cJSON *vi = wf_item(in, "visit");   // since 1.10.3: {"visit": false} = a late weight of a visit already counted
    if (vi && !cJSON_IsBool(vi)) return "visit ist true oder false";
    if (cJSON_IsFalse(vi)) {
        if (wg < 1) return "Gewicht fehlt";
        if (!health_litter_weight(pet, t, (uint16_t)lround(wg))) return "Nicht gespeichert (Tag zu alt oder Speicher voll)";
        if (wg >= 500 && t + 86400 >= (double)time(NULL)) pets_weight_from_scale(pet, health_scale_weight(pet, (uint32_t)t));
        return NULL;
    }
    if (!health_litter_visit(pet, t, (uint16_t)lround(wg), (uint16_t)lround(secs), (uint8_t)kind))
        return "Nicht gespeichert (Tag zu alt oder Speicher voll)";
    if (wg >= 500 && t + 86400 >= (double)time(NULL)) pets_weight_from_scale(pet, health_scale_weight(pet, (uint32_t)t));   // recent, not by hand
    return NULL;
}

esp_err_t web_litter_get(httpd_req_t *req)
{
    const int pet = wf_pet(req, NULL, false);
    return pet < 0 ? wf_bad(req, "Tier unbekannt") : send_litter(req, pet);
}

esp_err_t web_litter_add(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 512);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, true);
    const char *err = pet < 0 ? "Tier fehlt oder unbekannt" : health_litter_json(pet, in);
    cJSON_Delete(in);
    return err ? wf_bad(req, err) : send_litter(req, pet);
}

esp_err_t web_weight_set(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 512);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, true);
    const char *err = pet < 0 ? "Tier fehlt oder unbekannt" : NULL;
    uint32_t t = 0;
    double wg = -1, kg = -1;
    if (!err) err = wf_time(in, &t);
    if (!err && (!wf_num(in, "weight_g", 1, 65000, &wg) || (!wf_item(in, "weight_g") && !wf_num(in, "weight_kg", 0.001, 65, &kg))))
        err = "Gewicht ungueltig (1 bis 65000 g)";
    if (!err && wg < 0) {
        if (kg < 0) err = "Gewicht fehlt (weight_g)";
        else wg = kg * 1000;
    }
    cJSON_Delete(in);
    if (err) return wf_bad(req, err);
    const uint16_t g = (uint16_t)lround(wg);
    if (!health_weight_manual(pet, t, g)) return wf_bad(req, "Nicht gespeichert (Tag zu alt oder Speicher voll)");
    // the profile (daily goal) follows unless a newer day already has a weight
    uint16_t day;
    if (health_last_weight(pet, &day) && day == health_day_of(t)) {
        pet_t p;
        pets_get(pet, &p);
        if (p.weight_g != g && !pets_set_profile(pet, p.species, g, p.factor_pct, p.goal_kcal))
            ESP_LOGW("web_weight", "profile weight of animal %d not taken", pet);
    }
    return send_litter(req, pet);
}

// After a mark or the switch the profile weight (daily goal) follows the newest weight that counts. A deliberate step,
// so without the 20 % limit of a box reading (a typo by hand must be undone), but only with "weight from the litter
// box" on and only when that weight is at most 7 days old (no old weight over a profile edited by hand).
static void profile_follow(int pet)
{
    uint16_t day;
    const uint16_t w = health_last_weight(pet, &day);
    pet_ext_t x;
    pets_ext_get(pet, &x);
    if (w < 500 || (x.flags & PET_X_WEIGHT_MANUAL) ||
        (net_time_synced() && health_day_of((uint32_t)time(NULL)) - day > 7))
        return;
    pet_t p;
    pets_get(pet, &p);
    if (p.weight_g != w && !pets_set_profile(pet, p.species, w, p.factor_pct, p.goal_kcal))
        ESP_LOGW("web_weight", "profile weight of animal %d not taken", pet);
}

esp_err_t web_weight_mark(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 256);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const int pet = wf_pet(req, in, true);
    const cJSON *dj = wf_item(in, "day"), *mj = wf_item(in, "mark");
    const int day = cJSON_IsString(dj) ? health_day_parse(dj->valuestring) : -1;
    const char *m = cJSON_IsString(mj) ? mj->valuestring : "";
    const int mark = !strcmp(m, "off") ? HEALTH_SRC_OFF : !strcmp(m, "ok") ? HEALTH_SRC_OK : !strcmp(m, "auto") ? 0 : -1;
    cJSON_Delete(in);
    if (pet < 0) return wf_bad(req, "Tier fehlt oder unbekannt");
    if (day < 0) return wf_bad(req, "Tag ungueltig (JJJJ-MM-TT)");
    if (mark < 0) return wf_bad(req, "mark ist off, ok oder auto");
    if (!health_weight_mark(pet, day, (uint8_t)mark)) return wf_bad(req, "An diesem Tag kein Gewicht (oder Speicher voll)");
    profile_follow(pet);
    return send_litter(req, pet);
}

esp_err_t web_weight_check(httpd_req_t *req)
{
    cJSON *in = web_read_json(req, 128);
    if (!in) return wf_bad(req, "JSON ungueltig oder zu lang");
    const cJSON *on = wf_item(in, "on");
    const bool ok = cJSON_IsBool(on), want = cJSON_IsTrue(on);
    cJSON_Delete(in);
    if (!ok) return wf_bad(req, "on ist true oder false");
    if (!health_set_weight_check(want)) return wf_bad(req, "Nicht gespeichert (Speicher)");
    for (int p = 0; p < PETS_MAX; p++) if (catinfo_pet_exists(p)) profile_follow(p);
    cJSON *j = cJSON_CreateObject();
    cJSON_AddBoolToObject(j, "ok", true);
    cJSON_AddBoolToObject(j, "check", health_weight_check());
    return web_send_json(req, j);
}
