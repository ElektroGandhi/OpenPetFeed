// Firmware updates without USB: upload over Wi-Fi (web app, POST /api/update) or a file
// "opencatfeed.bin" on the SD card (installed at boot). The new version goes into the other
// app slot; it must confirm itself (Wi-Fi up, see ota_start) or the bootloader returns to the old one.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct ota_job ota_job_t;

// Write session. begin checks nothing yet; the first bytes are checked to be an OpenCatFeed image.
ota_job_t *ota_begin(size_t total, char *err, size_t errlen);
bool ota_write(ota_job_t *j, const void *data, size_t len, char *err, size_t errlen);
bool ota_finish(ota_job_t *j, char *err, size_t errlen);   // verify + select for the next boot (frees j)
void ota_abort(ota_job_t *j);

void ota_start(void);                 // confirms a freshly updated version once it runs well
void ota_restart_soon(void);          // restart in ~1.5 s (lets the HTTP answer go out)
const char *ota_version(void);        // running version string ("1.2.0")
const char *ota_build_id(void);       // 8 hex digits, different for every build
bool ota_busy(void);
