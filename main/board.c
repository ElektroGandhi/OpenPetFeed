#include "board.h"

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_lcd_jd9853.h"
#include "esp_lcd_touch_axs5106.h"

static const char *TAG = "board";

void board_set_backlight(uint8_t percent)
{
    if (percent > 100) percent = 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (percent * 1023) / 100);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}

static void backlight_init(void)
{
    const ledc_timer_config_t t = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = LEDC_TIMER_0,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&t));
    const ledc_channel_config_t c = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .gpio_num = BOARD_PIN_LCD_BL,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&c));
}

esp_err_t board_init(board_t *out)
{
    *out = (board_t){0};

    // The microSD card shares SCLK/MOSI with the LCD: keep its chip select high so the card
    // ignores the display traffic (also when no card driver is running)
    const gpio_config_t sd_cs = {.pin_bit_mask = 1ULL << BOARD_PIN_SD_CS, .mode = GPIO_MODE_OUTPUT, .pull_up_en = GPIO_PULLUP_ENABLE};
    gpio_config(&sd_cs);
    gpio_set_level(BOARD_PIN_SD_CS, 1);

    // SPI bus + JD9853 panel
    const spi_bus_config_t bus = {
        .sclk_io_num = BOARD_PIN_SCLK,
        .mosi_io_num = BOARD_PIN_MOSI,
        .miso_io_num = BOARD_PIN_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = BOARD_LCD_H_RES * 40 * 2,
    };
    ESP_RETURN_ON_ERROR(spi_bus_initialize(BOARD_SPI_HOST, &bus, SPI_DMA_CH_AUTO), TAG, "spi bus");

    esp_lcd_panel_io_spi_config_t io_cfg = JD9853_PANEL_IO_SPI_CONFIG(BOARD_PIN_LCD_CS, BOARD_PIN_LCD_DC, NULL, NULL);
    io_cfg.pclk_hz = 80 * 1000 * 1000;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)BOARD_SPI_HOST, &io_cfg, &out->io), TAG, "panel io");

    const esp_lcd_panel_dev_config_t panel_cfg = {
        .reset_gpio_num = BOARD_PIN_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_jd9853(out->io, &panel_cfg, &out->panel), TAG, "panel");
    ESP_ERROR_CHECK(esp_lcd_panel_reset(out->panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(out->panel));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(out->panel, true));
    ESP_ERROR_CHECK(esp_lcd_panel_set_gap(out->panel, BOARD_LCD_X_GAP, 0));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(out->panel, true));

    backlight_init();

    // I2C bus + AXS5106L touch. A missing touch is not fatal: the sniffer still works.
    i2c_master_bus_handle_t i2c;
    const i2c_master_bus_config_t i2c_cfg = {
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .i2c_port = 0,
        .scl_io_num = BOARD_PIN_I2C_SCL,
        .sda_io_num = BOARD_PIN_I2C_SDA,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = 1,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&i2c_cfg, &i2c), TAG, "i2c bus");

    i2c_master_dev_handle_t tp_dev;
    const i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = ESP_LCD_TOUCH_IO_I2C_AXS5106_ADDRESS,
        .scl_speed_hz = 400000,
    };
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(i2c, &dev_cfg, &tp_dev), TAG, "touch dev");

    esp_lcd_touch_config_t tp_cfg = {
        .x_max = BOARD_LCD_H_RES,
        .y_max = BOARD_LCD_V_RES,
        .rst_gpio_num = BOARD_PIN_TP_RST,
        .int_gpio_num = BOARD_PIN_TP_INT,
        .flags = { .swap_xy = 0, .mirror_x = 1, .mirror_y = 0 },   // portrait, as in Waveshare's rotation 0
    };
    if (esp_lcd_touch_new_i2c_axs5106(tp_dev, &tp_cfg, &out->touch) != ESP_OK) {
        ESP_LOGW(TAG, "touch controller not found, continuing without touch");
        out->touch = NULL;
    }
    return ESP_OK;
}
