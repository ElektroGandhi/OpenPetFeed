// OpenCatFeed touch UI (portrait 172x320), four swipe pages: Napf, Ziel, Verlauf, Hub
#pragma once

void ui_hub_init(void);                 // call with the LVGL port lock held
void ui_hub_event(const char *line);    // any task; hub event lines (thread-safe)
