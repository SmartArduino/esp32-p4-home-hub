/* Hub core: the device registry, built from Home Assistant MQTT discovery
 * messages, and the automation rules. Plain C with cJSON only, so it also
 * builds and runs on a PC (see test/).
 *
 * Not thread-safe: the caller serialises all calls. */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define CORE_MAX_ENTITIES   48
#define CORE_MAX_RULES      16

typedef enum { ENT_SWITCH, ENT_LIGHT, ENT_SENSOR, ENT_BINARY } ent_type_t;

typedef struct {
    char uid[64];
    char name[64];
    ent_type_t type;
    char config_topic[128];     /* discovery topic that created the entity */
    char state_topic[128];
    char cmd_topic[128];
    char avail_topic[128];
    char value_path[48];        /* dotted JSON path from value_template, "" = raw payload */
    char pl_on[16];
    char pl_off[16];
    char state_on[16];          /* state value that means "on", defaults to pl_on */
    bool json_cmd;              /* light with schema json: {"state":"ON"} */
    char unit[12];
    char dev_class[24];
    char state[32];
    bool on;
    bool known;                 /* a state has been received */
    bool available;
} entity_t;

typedef enum { RULE_ON, RULE_OFF, RULE_ABOVE, RULE_BELOW } rule_op_t;

typedef struct {
    char src[64];               /* entity uid that triggers */
    rule_op_t op;
    double value;               /* threshold for RULE_ABOVE / RULE_BELOW */
    char dst[64];               /* entity uid to switch */
    bool turn_on;
    bool matched;               /* condition held at the last evaluation */
} rule_t;

typedef void (*core_publish_fn)(const char *topic, const char *payload, bool retain);

void core_init(core_publish_fn publish);

/* Feed every MQTT message. Returns true when something visible changed. */
bool core_on_message(const char *topic, const char *payload, size_t len);

int core_entity_count(void);
const entity_t *core_entity(int index);
int core_find(const char *uid);

/* Switch an entity on or off (toggle: on = !entity->on). */
bool core_command(int index, bool on);
/* Forget an entity until its device announces it again. */
bool core_forget(int index);

int core_rule_count(void);
const rule_t *core_rule(int index);
/* Replace all rules from a JSON array, see README. Returns false on bad input. */
bool core_rules_load(const char *json);
/* Heap-allocated JSON; free with cJSON_free(). */
char *core_rules_json(void);
char *core_entities_json(void);
