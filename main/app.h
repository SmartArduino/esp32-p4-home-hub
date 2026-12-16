/* Interfaces between the hub's modules. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core.h"

/* ---- net.c: Wi-Fi, set up from the touch screen and remembered ---- */

typedef struct {
    char ssid[33];
    int8_t rssi;
    uint8_t channel;
    bool secure;
} net_ap_t;

bool net_start(void);               /* false: the wireless module did not start */
bool net_connected(void);
const char *net_ip(void);           /* "" while offline */
const char *net_ssid(void);         /* remembered network, "" when none */
int net_scan(net_ap_t *out, int max);   /* blocks for a few seconds */
void net_join(const char *ssid, const char *password);

/* ---- hub.c: MQTT broker, the hub's own client, rule storage ---- */

typedef struct {
    entity_t items[CORE_MAX_ENTITIES];
    int count;
    uint32_t layout;                /* changes when the set of entities or a name changes */
} hub_view_t;

void hub_start(void (*on_update)(void));
void hub_snapshot(hub_view_t *out);
bool hub_toggle(const char *uid);
bool hub_forget(const char *uid);
bool hub_set_rules(const char *json);   /* validates, applies and stores */
char *hub_state_json(void);             /* free() the result */

/* ---- web.c ---- */

void web_start(void);

/* ---- ui.c ---- */

void ui_create(void);       /* call with the LVGL lock held */
void ui_refresh(void);      /* takes the LVGL lock itself */
