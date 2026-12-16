/* Runs the MQTT broker, connects the hub to it as an ordinary client, and
 * feeds every message to the core. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mosq_broker.h"
#include "mqtt_client.h"
#include "nvs.h"

#include "app.h"

#define MQTT_PORT 1883

static const char *TAG = "hub";

static SemaphoreHandle_t s_lock;
static esp_mqtt_client_handle_t s_client;
static void (*s_on_update)(void);

static void publish(const char *topic, const char *payload, bool retain)
{
    /* Called with the lock held, possibly from the MQTT task: queue, never block. */
    esp_mqtt_client_enqueue(s_client, topic, payload, 0, 0, retain, true);
    ESP_LOGI(TAG, "-> %s %s", topic, payload);
}

void hub_snapshot(hub_view_t *out)
{
    uint32_t hash = 2166136261u;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    out->count = core_entity_count();
    for (int i = 0; i < out->count; i++) {
        out->items[i] = *core_entity(i);
        for (const char *c = out->items[i].uid; *c; c++) {
            hash = (hash ^ (uint8_t)*c) * 16777619u;
        }
        for (const char *c = out->items[i].name; *c; c++) {
            hash = (hash ^ (uint8_t)*c) * 16777619u;
        }
    }
    xSemaphoreGive(s_lock);
    out->layout = hash + (uint32_t)out->count;
}

bool hub_toggle(const char *uid)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int i = core_find(uid);
    bool ok = i >= 0 && core_command(i, !core_entity(i)->on);
    xSemaphoreGive(s_lock);
    return ok;
}

bool hub_forget(const char *uid)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = core_forget(core_find(uid));
    xSemaphoreGive(s_lock);
    if (ok && s_on_update) {
        s_on_update();
    }
    return ok;
}

bool hub_set_rules(const char *json)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    bool ok = core_rules_load(json);
    char *stored = ok ? core_rules_json() : NULL;
    xSemaphoreGive(s_lock);
    if (stored) {
        nvs_handle_t nvs;
        if (nvs_open("hub", NVS_READWRITE, &nvs) == ESP_OK) {
            nvs_set_str(nvs, "rules", stored);
            nvs_commit(nvs);
            nvs_close(nvs);
        }
        cJSON_free(stored);
    }
    return ok;
}

char *hub_state_json(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    char *entities = core_entities_json();
    char *rules = core_rules_json();
    xSemaphoreGive(s_lock);
    char *out = NULL;
    if (entities && rules) {
        size_t size = strlen(entities) + strlen(rules) + 160;
        out = malloc(size);
        if (out) {
            snprintf(out, size, "{\"ip\":\"%s\",\"wifi\":\"%s\",\"mqtt_port\":%d,\"entities\":%s,\"rules\":%s}",
                     net_ip(), net_ssid(), MQTT_PORT, entities, rules);
        }
    }
    cJSON_free(entities);
    cJSON_free(rules);
    return out;
}

static void on_mqtt(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)base;
    esp_mqtt_event_handle_t e = data;
    if (id == MQTT_EVENT_CONNECTED) {
        esp_mqtt_client_subscribe(s_client, "#", 0);
        /* Devices that follow Home Assistant's convention announce themselves
         * again when they see this birth message. */
        esp_mqtt_client_enqueue(s_client, "homeassistant/status", "online", 0, 0, 1, true);
        ESP_LOGI(TAG, "hub client connected to the broker");
    } else if (id == MQTT_EVENT_DATA) {
        if (e->current_data_offset != 0 || e->data_len != e->total_data_len || e->topic_len >= 128) {
            return;         /* larger than the buffer: not something the hub understands */
        }
        char topic[128];
        memcpy(topic, e->topic, e->topic_len);
        topic[e->topic_len] = '\0';
        xSemaphoreTake(s_lock, portMAX_DELAY);
        bool changed = core_on_message(topic, e->data, e->data_len);
        xSemaphoreGive(s_lock);
        if (changed && s_on_update) {
            s_on_update();
        }
    }
}

static void broker_task(void *arg)
{
    (void)arg;
    struct mosq_broker_config cfg = { .host = "0.0.0.0", .port = MQTT_PORT };
    ESP_LOGI(TAG, "MQTT broker listening on port %d", MQTT_PORT);
    int rc = mosq_broker_run(&cfg);
    ESP_LOGE(TAG, "broker stopped (%d)", rc);
    vTaskDelete(NULL);
}

void hub_start(void (*on_update)(void))
{
    s_on_update = on_update;
    s_lock = xSemaphoreCreateMutex();
    core_init(publish);

    nvs_handle_t nvs;
    if (nvs_open("hub", NVS_READONLY, &nvs) == ESP_OK) {
        size_t n = 0;
        if (nvs_get_str(nvs, "rules", NULL, &n) == ESP_OK && n > 0) {
            char *json = malloc(n);
            if (json && nvs_get_str(nvs, "rules", json, &n) == ESP_OK) {
                core_rules_load(json);
                ESP_LOGI(TAG, "%d rules loaded", core_rule_count());
            }
            free(json);
        }
        nvs_close(nvs);
    }

    xTaskCreate(broker_task, "broker", 12288, NULL, 5, NULL);

    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = "mqtt://127.0.0.1",
        .broker.address.port = MQTT_PORT,
        .credentials.client_id = "p4-home-hub",
        .buffer.size = 8192,
        .network.reconnect_timeout_ms = 2000,
        .task.stack_size = 8192,
    };
    s_client = esp_mqtt_client_init(&cfg);
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, on_mqtt, NULL);
    esp_mqtt_client_start(s_client);
}
