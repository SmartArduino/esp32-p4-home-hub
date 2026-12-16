/* PC-side tests for the hub core. Run with test/run.sh. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "core.h"

static char last_topic[128];
static char last_payload[128];
static int publishes;

static void publish(const char *topic, const char *payload, bool retain)
{
    (void)retain;
    snprintf(last_topic, sizeof(last_topic), "%s", topic);
    snprintf(last_payload, sizeof(last_payload), "%s", payload);
    publishes++;
}

static bool msg(const char *topic, const char *payload)
{
    return core_on_message(topic, payload, strlen(payload));
}

#define CHECK(cond) do { if (!(cond)) { printf("FAIL line %d: %s\n", __LINE__, #cond); exit(1); } } while (0)

int main(void)
{
    core_init(publish);

    /* Plain switch with short keys and a base topic, as ESPHome and Tasmota send. */
    CHECK(msg("homeassistant/switch/plug1/relay/config",
              "{\"name\":\"Relay\",\"uniq_id\":\"plug1_relay\",\"~\":\"plug1\",\"stat_t\":\"~/state\","
              "\"cmd_t\":\"~/set\",\"avty_t\":\"~/status\",\"dev\":{\"name\":\"Plug\"}}"));
    CHECK(core_entity_count() == 1);
    const entity_t *plug = core_entity(0);
    CHECK(strcmp(plug->uid, "plug1_relay") == 0);
    CHECK(strcmp(plug->name, "Plug Relay") == 0);
    CHECK(strcmp(plug->state_topic, "plug1/state") == 0);
    CHECK(strcmp(plug->cmd_topic, "plug1/set") == 0);
    CHECK(msg("plug1/state", "ON") && plug->on && plug->known);
    CHECK(!msg("plug1/state", "ON"));                 /* same state: nothing changed */
    CHECK(msg("plug1/state", "OFF") && !plug->on);
    CHECK(msg("plug1/status", "offline") && !plug->available);
    CHECK(msg("plug1/status", "online") && plug->available);
    CHECK(core_command(0, true));
    CHECK(strcmp(last_topic, "plug1/set") == 0 && strcmp(last_payload, "ON") == 0);

    /* Zigbee2MQTT: one JSON state topic shared by several entities. */
    CHECK(msg("homeassistant/sensor/0x01/temperature/config",
              "{\"name\":\"Temperature\",\"unique_id\":\"0x01_temperature\",\"state_topic\":\"zigbee2mqtt/bedroom\","
              "\"value_template\":\"{{ value_json.temperature }}\",\"unit_of_measurement\":\"\\u00b0C\","
              "\"device_class\":\"temperature\",\"device\":{\"name\":\"Bedroom\"},"
              "\"availability\":[{\"topic\":\"zigbee2mqtt/bridge/state\",\"value_template\":\"{{ value_json.state }}\"}]}"));
    CHECK(msg("homeassistant/binary_sensor/0x02/contact/config",
              "{\"name\":\"Door\",\"unique_id\":\"0x02_contact\",\"state_topic\":\"zigbee2mqtt/door\","
              "\"value_template\":\"{{ value_json['contact'] }}\",\"payload_on\":false,\"payload_off\":true}") == true);
    CHECK(msg("homeassistant/light/0x03/light/config",
              "{\"name\":\"Lamp\",\"unique_id\":\"0x03_light\",\"schema\":\"json\","
              "\"state_topic\":\"zigbee2mqtt/lamp\",\"command_topic\":\"zigbee2mqtt/lamp/set\"}"));
    CHECK(core_entity_count() == 4);
    int door = core_find("0x02_contact");
    CHECK(msg("zigbee2mqtt/door", "{\"contact\":false}") && core_entity(door)->on);     /* open */
    CHECK(msg("zigbee2mqtt/door", "{\"contact\":true}") && !core_entity(door)->on);     /* closed */
    int temp = core_find("0x01_temperature");
    int lamp = core_find("0x03_light");
    CHECK(temp >= 0 && lamp >= 0);
    CHECK(strcmp(core_entity(temp)->value_path, "temperature") == 0);
    CHECK(strcmp(core_entity(temp)->name, "Bedroom Temperature") == 0);
    CHECK(msg("zigbee2mqtt/bedroom", "{\"temperature\":21.50,\"humidity\":40,\"linkquality\":90}"));
    CHECK(strcmp(core_entity(temp)->state, "21.5") == 0);
    CHECK(!msg("zigbee2mqtt/bedroom", "{\"humidity\":41}"));    /* no temperature field */
    CHECK(msg("zigbee2mqtt/bridge/state", "{\"state\":\"offline\"}") && !core_entity(temp)->available);
    CHECK(msg("zigbee2mqtt/bridge/state", "{\"state\":\"online\"}") && core_entity(temp)->available);
    CHECK(msg("zigbee2mqtt/lamp", "{\"state\":\"ON\",\"brightness\":200}") && core_entity(lamp)->on);
    CHECK(core_command(lamp, false));
    CHECK(strcmp(last_topic, "zigbee2mqtt/lamp/set") == 0 && strcmp(last_payload, "{\"state\":\"OFF\"}") == 0);

    /* Nested path and a filter in the template. */
    CHECK(msg("homeassistant/sensor/meter/power/config",
              "{\"name\":\"Power\",\"state_topic\":\"meter/tele\",\"val_tpl\":\"{{ value_json.ENERGY.Power | round(1) }}\"}"));
    int power = core_find("sensor_meter_power");
    CHECK(power >= 0 && strcmp(core_entity(power)->value_path, "ENERGY.Power") == 0);
    CHECK(msg("meter/tele", "{\"ENERGY\":{\"Power\":312}}") && strcmp(core_entity(power)->state, "312") == 0);

    /* Rules: act once when the condition becomes true. */
    CHECK(core_rules_load("[{\"when\":\"0x01_temperature\",\"is\":\"above\",\"value\":26,\"then\":\"plug1_relay\",\"turn\":\"on\"},"
                          "{\"when\":\"0x03_light\",\"is\":\"off\",\"then\":\"plug1_relay\",\"turn\":\"off\"}]"));
    CHECK(core_rule_count() == 2);
    publishes = 0;
    msg("zigbee2mqtt/bedroom", "{\"temperature\":25}");
    CHECK(publishes == 0);
    msg("zigbee2mqtt/bedroom", "{\"temperature\":27}");
    CHECK(publishes == 1 && strcmp(last_topic, "plug1/set") == 0 && strcmp(last_payload, "ON") == 0);
    msg("zigbee2mqtt/bedroom", "{\"temperature\":28}");
    CHECK(publishes == 1);                               /* still above: no repeat */
    msg("zigbee2mqtt/bedroom", "{\"temperature\":24}");
    msg("zigbee2mqtt/bedroom", "{\"temperature\":27}");
    CHECK(publishes == 2);                               /* crossed again */
    msg("zigbee2mqtt/lamp", "{\"state\":\"OFF\"}");
    CHECK(publishes == 3 && strcmp(last_payload, "OFF") == 0);
    CHECK(!core_rules_load("{\"not\":\"a list\"}") && core_rule_count() == 2);
    CHECK(!core_rules_load("[{\"when\":\"a\",\"is\":\"sideways\",\"then\":\"b\",\"turn\":\"on\"}]"));
    char *json = core_rules_json();
    CHECK(json && strstr(json, "\"is\":\"above\""));
    cJSON_free(json);

    /* Re-announcing keeps the state; an empty config removes the entity. */
    CHECK(msg("homeassistant/light/0x03/light/config",
              "{\"name\":\"Lamp 2\",\"unique_id\":\"0x03_light\",\"schema\":\"json\","
              "\"state_topic\":\"zigbee2mqtt/lamp\",\"command_topic\":\"zigbee2mqtt/lamp/set\"}"));
    CHECK(core_entity_count() == 5 && core_entity(core_find("0x03_light"))->known);
    CHECK(strcmp(core_entity(core_find("0x03_light"))->name, "Lamp 2") == 0);
    CHECK(msg("homeassistant/light/0x03/light/config", ""));
    CHECK(core_entity_count() == 4 && core_find("0x03_light") < 0);

    /* Things that must be ignored. */
    CHECK(!msg("homeassistant/climate/x/config", "{\"name\":\"AC\"}"));
    CHECK(!msg("homeassistant/switch/bad/config", "not json"));
    CHECK(!msg("homeassistant/switch/nocmd/config", "{\"name\":\"x\",\"state_topic\":\"a\"}"));
    CHECK(!msg("some/other/topic", "hello"));
    CHECK(core_entity_count() == 4);

    /* The registry is bounded. */
    for (int i = 0; i < 80; i++) {
        char topic[64], cfg[128];
        snprintf(topic, sizeof(topic), "homeassistant/sensor/many/s%d/config", i);
        snprintf(cfg, sizeof(cfg), "{\"name\":\"S%d\",\"state_topic\":\"many/%d\"}", i, i);
        msg(topic, cfg);
    }
    CHECK(core_entity_count() == CORE_MAX_ENTITIES);
    char *all = core_entities_json();
    CHECK(all && strlen(all) > 100);
    cJSON_free(all);

    printf("all core tests passed\n");
    return 0;
}
