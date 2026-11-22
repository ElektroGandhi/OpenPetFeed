#pragma once

#include <stdbool.h>
#include "radio.h"

void ui_sniffer_init(void);                 // call with the LVGL port lock held
void ui_sniffer_add_frame(const radio_frame_t *f, const mac_hdr_t *h);   // any task, thread-safe
bool ui_sniffer_paused(void);
void ui_sniffer_toggle_pause(void);
