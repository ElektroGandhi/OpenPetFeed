// microSD card (FAT32, slot on the LCD's SPI bus): history archive and firmware updates.
// Archive (setting "sd_archive"): every history record is copied to /sdcard/opencatfeed/history.bin
// (32-byte records, oldest first, same format as flash). The flash ring stays the buffer: records
// written while no card is inserted are copied when it comes back, as long as they are still in flash.
// With the archive active, history and statistics are read from the card (nothing old is lost).
// Update: a file "opencatfeed.bin" in the card's root is installed at boot, then renamed.
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "catlog.h"

typedef struct {
    bool mounted;
    bool archive_on;          // setting
    bool archive_active;      // setting on and card usable
    uint64_t total_bytes, free_bytes;
    uint32_t archived;        // records on the card
    uint32_t pending;         // records in flash not on the card yet
    uint32_t flash_records;
    char error[48];           // last problem ("" = none)
} storage_info_t;

void storage_start(void);     // after catlog_init and hub_init: mount, SD update, archive task
void storage_info(storage_info_t *out);
// History newest first (card when the archive is active, else flash)
int storage_read(catlog_entry_t *out, int max, uint32_t skip, uint32_t *used);   // used: places consumed (next skip)
void storage_settings_changed(void);   // archive switched on/off
// The card for other modules (since 1.7.0: diary, litter visits). Returns the folder "/sdcard/opencatfeed" with the
// card locked, or NULL (no card, or busy longer than timeout_ms). Every non-NULL return needs storage_card_release().
// The card is mounted whenever one is inserted (checked every 60 s), not only with the archive switched on.
const char *storage_card_take(int timeout_ms);
void storage_card_release(void);
// Format the inserted card as FAT32 with the label "OPENCATFEED" (since 1.7.0, from the app with confirmation).
// Everything on the card is gone: archive, diary, photos, litter visits. err gets a German reason on failure.
bool storage_format(char *err, size_t n);
