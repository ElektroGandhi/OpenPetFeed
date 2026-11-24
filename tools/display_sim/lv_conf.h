// LVGL settings for the PC display simulator - mirrors the firmware's sdkconfig (CONFIG_LV_*).
#pragma once
#define LV_CONF_H
#include <stdlib.h>
#include <stdio.h>
#define LV_ASSERT_HANDLER_INCLUDE <stdlib.h>
#define LV_ASSERT_HANDLER { fprintf(stderr, "LVGL assert (Speicher?)\n"); abort(); }
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0          // the firmware swaps for SPI; the simulator writes plain RGB565
// The firmware uses LVGL's fixed 48 KB pool (CONFIG_LV_MEM_SIZE_KILOBYTES; heap memory made the software
// rotation hang on the real board). The simulator counts every allocation (sim_malloc) and reports the peak,
// which must stay below 48 KB on the C6 (32-bit pointers: less than the 64-bit PC shows)
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE "sim_mem.h"
#define LV_MEM_CUSTOM_ALLOC sim_malloc
#define LV_MEM_CUSTOM_FREE sim_free
#define LV_MEM_CUSTOM_REALLOC sim_realloc
#define LV_DISP_DEF_REFR_PERIOD 30
#define LV_INDEV_DEF_READ_PERIOD 30
#define LV_DPI_DEF 130
#define LV_DRAW_COMPLEX 1
#define LV_SHADOW_CACHE_SIZE 0
#define LV_CIRCLE_CACHE_SIZE 4
#define LV_LAYER_SIMPLE_BUF_SIZE (24 * 1024)
#define LV_IMG_CACHE_DEF_SIZE 0
#define LV_GRADIENT_MAX_STOPS 2
#define LV_TICK_CUSTOM 0
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_SPRINTF_CUSTOM 0
#define LV_SPRINTF_USE_FLOAT 1
#define LV_USE_USER_DATA 1
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_MONTSERRAT_40 1
#define LV_FONT_UNSCII_8 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14
#define LV_USE_FONT_PLACEHOLDER 1
#define LV_TXT_ENC LV_TXT_ENC_UTF8
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 0
#define LV_THEME_DEFAULT_GROW 1
#define LV_THEME_DEFAULT_TRANSITION_TIME 80
#define LV_USE_SNAPSHOT 1
#define LV_BUILD_EXAMPLES 0
