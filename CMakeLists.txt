cmake_minimum_required(VERSION 3.16)
# Firmware version (shown on the display's hub page, in the web app and in /api/state).
# Every build also has its own build id (start of the ELF SHA-256, /api/storage "build"): the web app
# uses it to tell that an update arrived, even for a rebuild of the same version.
set(PROJECT_VER "1.10.3")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# for every component (LVGL included): main/lvgl_cfg/lv_assert_reset.h, see CONFIG_LV_ASSERT_HANDLER_INCLUDE
idf_build_set_property(INCLUDE_DIRECTORIES "${CMAKE_CURRENT_LIST_DIR}/main/lvgl_cfg" APPEND)
project(opencatfeed)
