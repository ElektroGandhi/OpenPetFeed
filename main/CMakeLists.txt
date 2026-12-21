idf_component_register(SRCS "main.c" "board.c" "lang.c" "lang_en.c" "radio.c" "surepet_proto.c" "hub.c" "ui_hub.c" "ui_sniffer.c"
                            "net.c" "web.c" "catlog.c" "settings.c" "console.c" "eye_draw.c" "catinfo.c" "catstats.c" "mqtt_ha.c" "storage.c" "ota.c" "pets.c" "kcal.c" "memwatch.c" "store2.c" "health.c" "health_weight.c" "diary.c" "web_health.c" "web_fields.c" "web_weight.c" "web_diary.c" "fill.c" "guard.c"
                       INCLUDE_DIRS "."
                       REQUIRES spi_flash esp_lcd driver esp_timer nvs_flash ieee802154 esp_hw_support
                                esp_wifi esp_netif esp_event esp_http_server esp_coex json esp_partition mqtt esp_app_format
                                app_update fatfs sdmmc esp_driver_sdspi
                                esp_lcd_jd9853 esp_lcd_touch_axs5106
                       EMBED_FILES "../web/index.html" "../web/manifest.webmanifest"
                                   "../web/icon-180.png" "../web/icon-512.png")

# since 1.10.2: the web app also gzip-compressed (185 KB -> about 45 KB over Wi-Fi); "/" sends it to browsers that
# accept gzip (all do), the plain copy stays for anything else.
set(INDEX_GZ "${CMAKE_CURRENT_BINARY_DIR}/index.html.gz")
add_custom_command(OUTPUT "${INDEX_GZ}"
    COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_SOURCE_DIR}/../web/index.html" "${CMAKE_CURRENT_BINARY_DIR}/index.html"
    COMMAND gzip -9 -n -f "${CMAKE_CURRENT_BINARY_DIR}/index.html"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../web/index.html"
    VERBATIM)
add_custom_target(index_gz DEPENDS "${INDEX_GZ}")
target_add_binary_data(${COMPONENT_LIB} "${INDEX_GZ}" BINARY DEPENDS index_gz)

# The eye renderer runs per pixel on a CPU without FPU: always optimise it for speed,
# also in debug builds (-Og would make it ~3x slower and the animation choppy).
set_source_files_properties(eye_draw.c PROPERTIES COMPILE_OPTIONS "-O2")
