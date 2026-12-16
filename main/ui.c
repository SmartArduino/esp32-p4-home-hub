/* Touch UI: device tiles, sensor tiles, and settings with Wi-Fi setup. */
#include <stdio.h>
#include <string.h>

#include "esp_lvgl_port.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"

#include "app.h"

#define COL_BG       0x0b1220
#define COL_PANEL    0x131c2e
#define COL_TILE     0x1b2740
#define COL_ON       0xf59e0b
#define COL_TEXT     0xe5e9f0
#define COL_DIM      0x8793a8
#define COL_ACCENT   0x38bdf8
#define COL_OK       0x22c55e
#define COL_BAD      0xef4444

#define MAX_APS 20

/* SimSun covers Latin plus common Chinese characters, for names typed by users. */
#define FONT_NAME (&lv_font_simsun_16_cjk)

static hub_view_t s_view;
static uint32_t s_built_layout = UINT32_MAX;
static lv_obj_t *s_values[CORE_MAX_ENTITIES];
static lv_obj_t *s_tiles[CORE_MAX_ENTITIES];
static lv_obj_t *s_status;
static lv_obj_t *s_dot;
static lv_obj_t *s_devices;
static lv_obj_t *s_sensors;
static lv_obj_t *s_info;

/* Wi-Fi setup overlay */
static lv_obj_t *s_wifi;
static lv_obj_t *s_wifi_title;
static lv_obj_t *s_wifi_list;
static lv_obj_t *s_wifi_pass;
static lv_obj_t *s_wifi_kb;
static net_ap_t s_aps[MAX_APS];
static int s_ap_count;
static int s_ap_chosen;

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *button(lv_obj_t *parent, const char *text, lv_event_cb_t cb)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_style_bg_color(b, lv_color_hex(COL_ACCENT), 0);
    lv_obj_set_style_radius(b, 10, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = label(b, &lv_font_montserrat_16, 0x04121f, text);
    lv_obj_center(l);
    return b;
}

/* ---- tiles ---- */

static void on_tile_click(lv_event_t *e)
{
    int i = (int)(intptr_t)lv_event_get_user_data(e);
    if (i < s_view.count) {
        hub_toggle(s_view.items[i].uid);
    }
}

static void hint(lv_obj_t *page, const char *text)
{
    lv_obj_t *l = label(page, &lv_font_montserrat_16, COL_DIM, text);
    lv_obj_set_width(l, lv_pct(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(l, 6, 0);
}

static void build_tiles(void)
{
    lv_obj_clean(s_devices);
    lv_obj_clean(s_sensors);
    memset(s_values, 0, sizeof(s_values));
    memset(s_tiles, 0, sizeof(s_tiles));
    int controls = 0, sensors = 0;

    for (int i = 0; i < s_view.count; i++) {
        const entity_t *e = &s_view.items[i];
        bool control = e->cmd_topic[0] != '\0';
        lv_obj_t *tile = lv_obj_create(control ? s_devices : s_sensors);
        lv_obj_set_size(tile, 222, control ? 112 : 104);
        lv_obj_set_style_radius(tile, 14, 0);
        lv_obj_set_style_border_width(tile, 0, 0);
        lv_obj_set_style_pad_all(tile, 14, 0);
        lv_obj_remove_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t *name = label(tile, FONT_NAME, COL_TEXT, e->name);
        lv_obj_set_width(name, lv_pct(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *value = label(tile, control ? &lv_font_montserrat_20 : &lv_font_montserrat_28, COL_TEXT, "");
        lv_obj_align(value, LV_ALIGN_BOTTOM_LEFT, 0, 0);
        if (control) {
            lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(tile, on_tile_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            lv_obj_set_style_bg_opa(tile, LV_OPA_70, LV_STATE_PRESSED);
            controls++;
        } else {
            sensors++;
        }
        s_tiles[i] = tile;
        s_values[i] = value;
    }
    if (controls == 0) {
        hint(s_devices, "No devices yet.\n\nSet your devices' MQTT server to this hub's address "
                        "(see Settings) and switch on Home Assistant discovery. They appear here by themselves.");
    }
    if (sensors == 0) {
        hint(s_sensors, "No sensors yet.");
    }
    s_built_layout = s_view.layout;
}

static void update_tiles(void)
{
    char buf[64];
    for (int i = 0; i < s_view.count; i++) {
        const entity_t *e = &s_view.items[i];
        if (!s_tiles[i]) {
            continue;
        }
        bool control = e->cmd_topic[0] != '\0';
        bool lit = control && e->on && e->available;
        lv_obj_set_style_bg_color(s_tiles[i], lv_color_hex(lit ? COL_ON : COL_TILE), 0);
        lv_obj_set_style_text_color(s_values[i], lv_color_hex(lit ? 0x1b1300 : e->available ? COL_TEXT : COL_DIM), 0);
        if (!e->available) {
            snprintf(buf, sizeof(buf), "offline");
        } else if (control) {
            snprintf(buf, sizeof(buf), "%s", e->on ? "ON" : "OFF");
        } else if (!e->known) {
            snprintf(buf, sizeof(buf), "-");
        } else if (e->type == ENT_BINARY) {
            snprintf(buf, sizeof(buf), "%s", e->on ? "Yes" : "No");
        } else {
            snprintf(buf, sizeof(buf), "%.14s %s", e->state, e->unit);
        }
        lv_label_set_text(s_values[i], buf);
    }
}

/* ---- Wi-Fi setup ---- */

static void wifi_close(lv_event_t *e)
{
    (void)e;
    if (s_wifi) {
        /* May run inside an event of one of its children. */
        lv_obj_delete_async(s_wifi);
        s_wifi = NULL;
        s_wifi_list = NULL;
    }
}

static void wifi_connect(lv_event_t *e)
{
    (void)e;
    net_join(s_aps[s_ap_chosen].ssid, s_wifi_pass ? lv_textarea_get_text(s_wifi_pass) : "");
    wifi_close(NULL);
}

static void on_ap_click(lv_event_t *e)
{
    s_ap_chosen = (int)(intptr_t)lv_event_get_user_data(e);
    const net_ap_t *ap = &s_aps[s_ap_chosen];
    if (!ap->secure) {
        s_wifi_pass = NULL;
        wifi_connect(NULL);
        return;
    }
    lv_obj_add_flag(s_wifi_list, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text_fmt(s_wifi_title, "Password for %s", ap->ssid);

    s_wifi_pass = lv_textarea_create(s_wifi);
    lv_textarea_set_one_line(s_wifi_pass, true);
    lv_textarea_set_max_length(s_wifi_pass, 63);
    lv_obj_set_width(s_wifi_pass, 448);
    lv_obj_set_pos(s_wifi_pass, 16, 70);
    lv_obj_set_style_text_font(s_wifi_pass, &lv_font_montserrat_20, 0);

    lv_obj_t *go = button(s_wifi, "Connect", wifi_connect);
    lv_obj_set_size(go, 448, 52);
    lv_obj_set_pos(go, 16, 136);

    s_wifi_kb = lv_keyboard_create(s_wifi);
    lv_obj_set_size(s_wifi_kb, lv_pct(100), 330);
    lv_keyboard_set_textarea(s_wifi_kb, s_wifi_pass);
    lv_obj_add_event_cb(s_wifi_kb, wifi_connect, LV_EVENT_READY, NULL);
}

static void scan_task(void *arg)
{
    (void)arg;
    static net_ap_t found[MAX_APS];
    int count = net_scan(found, MAX_APS);
    if (lvgl_port_lock(2000)) {
        if (s_wifi && s_wifi_list) {    /* the overlay may have been closed meanwhile */
            memcpy(s_aps, found, sizeof(found));
            s_ap_count = count;
            lv_obj_clean(s_wifi_list);
            for (int i = 0; i < count; i++) {
                char row[64];
                snprintf(row, sizeof(row), "%.32s   %s  %d dBm", s_aps[i].ssid,
                         s_aps[i].channel > 14 ? "5G" : "2.4G", s_aps[i].rssi);
                lv_obj_t *b = lv_list_add_button(s_wifi_list, s_aps[i].secure ? LV_SYMBOL_WIFI : LV_SYMBOL_EYE_OPEN, row);
                lv_obj_add_event_cb(b, on_ap_click, LV_EVENT_CLICKED, (void *)(intptr_t)i);
            }
            lv_label_set_text(s_wifi_title, count ? "Choose your network" : "No networks found");
        }
        lvgl_port_unlock();
    }
    vTaskDelete(NULL);
}

static void wifi_open(lv_event_t *e)
{
    (void)e;
    if (s_wifi) {
        return;
    }
    s_wifi = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_wifi, lv_pct(100), lv_pct(100));
    lv_obj_set_style_bg_color(s_wifi, lv_color_hex(COL_BG), 0);
    lv_obj_set_style_border_width(s_wifi, 0, 0);
    lv_obj_set_style_radius(s_wifi, 0, 0);
    lv_obj_set_style_pad_all(s_wifi, 0, 0);
    lv_obj_remove_flag(s_wifi, LV_OBJ_FLAG_SCROLLABLE);

    s_wifi_title = label(s_wifi, &lv_font_montserrat_20, COL_TEXT, "Searching 2.4 GHz and 5 GHz...");
    lv_obj_set_pos(s_wifi_title, 16, 22);
    lv_obj_set_width(s_wifi_title, 350);
    lv_label_set_long_mode(s_wifi_title, LV_LABEL_LONG_DOT);

    lv_obj_t *close = button(s_wifi, "Close", wifi_close);
    lv_obj_set_size(close, 88, 44);
    lv_obj_align(close, LV_ALIGN_TOP_RIGHT, -12, 12);

    s_wifi_list = lv_list_create(s_wifi);
    lv_obj_set_pos(s_wifi_list, 0, 70);
    lv_obj_set_size(s_wifi_list, lv_pct(100), lv_obj_get_height(lv_screen_active()) - 70);
    lv_obj_set_style_text_font(s_wifi_list, FONT_NAME, 0);
    s_wifi_pass = NULL;
    s_wifi_kb = NULL;

    xTaskCreate(scan_task, "wifi_scan", 6144, NULL, 4, NULL);
}

/* ---- screen ---- */

static lv_obj_t *tab_page(lv_obj_t *tabview, const char *name)
{
    lv_obj_t *page = lv_tabview_add_tab(tabview, name);
    lv_obj_set_style_pad_all(page, 12, 0);
    lv_obj_set_style_pad_gap(page, 12, 0);
    lv_obj_set_flex_flow(page, LV_FLEX_FLOW_ROW_WRAP);
    return page;
}

void ui_create(void)
{
    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, lv_color_hex(COL_BG), 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = label(scr, &lv_font_montserrat_28, COL_ACCENT, "Home Hub");
    lv_obj_set_pos(title, 16, 14);

    s_dot = lv_obj_create(scr);
    lv_obj_set_size(s_dot, 12, 12);
    lv_obj_set_style_radius(s_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_width(s_dot, 0, 0);
    lv_obj_set_pos(s_dot, 16, 60);
    s_status = label(scr, &lv_font_montserrat_16, COL_TEXT, "Starting...");
    lv_obj_set_pos(s_status, 36, 55);

    lv_obj_t *tv = lv_tabview_create(scr);
    lv_obj_set_pos(tv, 0, 88);
    lv_obj_set_size(tv, lv_pct(100), lv_obj_get_height(scr) - 88);
    lv_tabview_set_tab_bar_size(tv, 52);
    lv_obj_set_style_bg_color(tv, lv_color_hex(COL_BG), 0);
    lv_obj_t *bar = lv_tabview_get_tab_bar(tv);
    lv_obj_set_style_bg_color(bar, lv_color_hex(COL_PANEL), 0);
    lv_obj_set_style_text_color(bar, lv_color_hex(COL_DIM), 0);
    lv_obj_set_style_text_font(bar, &lv_font_montserrat_16, 0);

    s_devices = tab_page(tv, "Devices");
    s_sensors = tab_page(tv, "Sensors");
    lv_obj_t *settings = tab_page(tv, "Settings");
    lv_obj_set_flex_flow(settings, LV_FLEX_FLOW_COLUMN);
    s_info = label(settings, FONT_NAME, COL_TEXT, "");
    lv_obj_set_width(s_info, lv_pct(100));
    lv_label_set_long_mode(s_info, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(s_info, 8, 0);
    lv_obj_t *wifi = button(settings, "Wi-Fi setup", wifi_open);
    lv_obj_set_size(wifi, lv_pct(100), 56);

    build_tiles();
}

void ui_refresh(void)
{
    if (!lvgl_port_lock(1000)) {
        return;
    }
    hub_snapshot(&s_view);
    if (s_view.layout != s_built_layout) {
        build_tiles();
    }
    update_tiles();

    bool online = net_connected();
    lv_obj_set_style_bg_color(s_dot, lv_color_hex(online ? COL_OK : COL_BAD), 0);
    if (online) {
        lv_label_set_text_fmt(s_status, "%d devices  -  %s", s_view.count, net_ip());
        lv_label_set_text_fmt(s_info,
                              "Wi-Fi: %s\n\nMQTT server for your devices\n%s  port 1883\n\n"
                              "Manage devices and automations\nhttp://%s",
                              net_ssid(), net_ip(), net_ip());
    } else if (net_ssid()[0]) {
        lv_label_set_text_fmt(s_status, "Connecting to %s...", net_ssid());
        lv_label_set_text_fmt(s_info, "Wi-Fi: %s (not connected)", net_ssid());
    } else {
        lv_label_set_text(s_status, "No Wi-Fi yet: open Settings");
        lv_label_set_text(s_info, "Choose your Wi-Fi network to get started.");
    }
    lvgl_port_unlock();
}
