// Waveshare ESP32-C6-Touch-LCD-1.47 — pin map taken from Waveshare's factory firmware
#pragma once

#include "esp_err.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch.h"

#define BOARD_LCD_H_RES   172
#define BOARD_LCD_V_RES   320
#define BOARD_LCD_X_GAP   34      // JD9853 RAM is 240 wide, the 172 px glass sits at column 34

#define BOARD_SPI_HOST    SPI2_HOST
#define BOARD_PIN_SCLK    1
#define BOARD_PIN_MOSI    2
#define BOARD_PIN_MISO    3
#define BOARD_PIN_LCD_CS  14
#define BOARD_PIN_LCD_DC  15
#define BOARD_PIN_LCD_RST 22
#define BOARD_PIN_LCD_BL  23
#define BOARD_PIN_SD_CS   4       // microSD slot, same SPI bus as the LCD

#define BOARD_PIN_I2C_SDA 18
#define BOARD_PIN_I2C_SCL 19
#define BOARD_PIN_TP_RST  20
#define BOARD_PIN_TP_INT  21

#define BOARD_PIN_BOOT    9

typedef struct {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    esp_lcd_touch_handle_t touch;   // NULL if the touch controller did not answer
} board_t;

esp_err_t board_init(board_t *out);
void board_set_backlight(uint8_t percent);
