/* P4 Home Hub: a small smart-home hub (MQTT broker, device registry, automations)
 * with a touch screen, for the ESPP4-A dev board. */
#include "esp_board_manager_includes.h"
#include "esp_log.h"
#include "esp_lvgl_port.h"
#include "nvs_flash.h"

#include "app.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define LCD_H_RES 480
#define LCD_V_RES 854

static const char *TAG = "hub";

static void display_start(void)
{
    ESP_ERROR_CHECK(esp_board_device_init(ESP_BOARD_DEVICE_NAME_LCD_BRIGHTNESS));
    ESP_ERROR_CHECK(esp_board_device_init(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD));
    ESP_ERROR_CHECK(esp_board_device_init(ESP_BOARD_DEVICE_NAME_LCD_TOUCH));

    dev_display_lcd_handles_t *lcd;
    dev_lcd_touch_handles_t *touch;
    periph_gpio_handle_t *backlight;
    ESP_ERROR_CHECK(esp_board_device_get_handle(ESP_BOARD_DEVICE_NAME_DISPLAY_LCD, (void **)&lcd));
    ESP_ERROR_CHECK(esp_board_device_get_handle(ESP_BOARD_DEVICE_NAME_LCD_TOUCH, (void **)&touch));
    ESP_ERROR_CHECK(esp_board_device_get_handle(ESP_BOARD_DEVICE_NAME_LCD_BRIGHTNESS, (void **)&backlight));
    ESP_ERROR_CHECK(gpio_set_level(backlight->gpio_num, 1));

    lvgl_port_cfg_t lvgl_cfg = ESP_LVGL_PORT_INIT_CONFIG();
    lvgl_cfg.task_stack = 16384;
    ESP_ERROR_CHECK(lvgl_port_init(&lvgl_cfg));

    lvgl_port_display_cfg_t disp_cfg = {
        .io_handle = lcd->io_handle,
        .panel_handle = lcd->panel_handle,
        .buffer_size = LCD_H_RES * 100,
        .double_buffer = true,
        .hres = LCD_H_RES,
        .vres = LCD_V_RES,
        .color_format = LV_COLOR_FORMAT_RGB565,
    };
    lvgl_port_display_dsi_cfg_t dsi_cfg = {0};
    lv_display_t *disp = lvgl_port_add_disp_dsi(&disp_cfg, &dsi_cfg);

    lvgl_port_touch_cfg_t touch_cfg = {
        .disp = disp,
        .handle = touch->touch_handle,
    };
    lvgl_port_add_touch(&touch_cfg);

    lvgl_port_lock(0);
    ui_create();
    lvgl_port_unlock();
}

void app_main(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    display_start();
    ESP_LOGI(TAG, "display ready");

    net_start();            /* brings up the network stack the broker needs */
    hub_start(ui_refresh);
    web_start();
    /* Keep the header and addresses current. */
    for (;;) {
        ui_refresh();
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
