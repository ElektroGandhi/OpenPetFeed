idf_component_register(SRCS "esp_lcd_touch_axs5106.c"
                    INCLUDE_DIRS "include"
                    REQUIRES "esp_lcd" "driver" "espressif__esp_lcd_touch")

# Waveshare code: one unused helper, keep the build output clean
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-unused-function)
