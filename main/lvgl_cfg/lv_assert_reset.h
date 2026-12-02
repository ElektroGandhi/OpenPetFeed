// LVGL assert handler for the board (CONFIG_LV_ASSERT_HANDLER_INCLUDE): LVGL's default is "while(1);", which
// froze the board with a white display when the 48 KB LVGL pool ran out during start-up (firmware 1.5.0 test,
// 02.12.2026). A trap instead makes it a panic: the board restarts, and a freshly installed version that cannot
// start is rolled back to the previous one by the bootloader - no one has to pull the plug.
#pragma once
#include <assert.h>
#undef LV_ASSERT_HANDLER
#define LV_ASSERT_HANDLER __builtin_trap();
