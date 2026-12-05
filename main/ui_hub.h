// OpenCatFeed touch UI (portrait 172x320), four swipe pages: Napf, Ziel, Verlauf, Hub
#pragma once
#include <stdbool.h>

void ui_hub_init(void);                 // call with the LVGL port lock held
void ui_hub_event(const char *line);    // any task; hub event lines (thread-safe)
bool ui_hub_flipped(void);              // display turned by 180 degrees (case mounted the other way)
void ui_hub_set_flipped(bool on);       // any task; applied at the next UI refresh and stored (since 1.10.1)
