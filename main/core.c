/* See core.h. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "core.h"

#define DISCOVERY_PREFIX "homeassistant/"

static entity_t s_entities[CORE_MAX_ENTITIES];
static int s_entity_count;
static rule_t s_rules[CORE_MAX_RULES];
static int s_rule_count;
static core_publish_fn s_publish;

static void copy(char *dst, size_t size, const char *src)
{
    /* Truncating copy: longer names and topics are cut, never overrun. */
    size_t n = src ? strlen(src) : 0;
    if (n >= size) {
        n = size - 1;
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
}

void core_init(core_publish_fn publish)
{
    s_publish = publish;
    s_entity_count = 0;
    s_rule_count = 0;
}

int core_entity_count(void) { return s_entity_count; }
const entity_t *core_entity(int i) { return i >= 0 && i < s_entity_count ? &s_entities[i] : NULL; }
int core_rule_count(void) { return s_rule_count; }
const rule_t *core_rule(int i) { return i >= 0 && i < s_rule_count ? &s_rules[i] : NULL; }

int core_find(const char *uid)
{
    for (int i = 0; i < s_entity_count; i++) {
        if (strcmp(s_entities[i].uid, uid) == 0) {
            return i;
        }
    }
    return -1;
}

/* ---- discovery ---- */

/* Discovery allows short keys ("stat_t") next to the long ones ("state_topic"). */
static const char *str2(const cJSON *obj, const char *long_key, const char *short_key)
{
    const cJSON *v = cJSON_GetObjectItem(obj, long_key);
    if (!cJSON_IsString(v) && short_key) {
        v = cJSON_GetObjectItem(obj, short_key);
    }
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* Payloads may be JSON booleans (Zigbee2MQTT contact sensors use payload_on: false). */
static const char *payload2(const cJSON *obj, const char *long_key, const char *short_key)
{
    const cJSON *v = cJSON_GetObjectItem(obj, long_key);
    if (!v) {
        v = cJSON_GetObjectItem(obj, short_key);
    }
    if (cJSON_IsBool(v)) {
        return cJSON_IsTrue(v) ? "true" : "false";
    }
    return cJSON_IsString(v) ? v->valuestring : NULL;
}

/* A leading or trailing "~" in a topic stands for the base topic. */
static void expand_topic(char *dst, size_t size, const char *topic, const char *base)
{
    if (!topic) {
        dst[0] = '\0';
    } else if (base && topic[0] == '~') {
        snprintf(dst, size, "%s%s", base, topic + 1);
    } else if (base && topic[0] && topic[strlen(topic) - 1] == '~') {
        snprintf(dst, size, "%.*s%s", (int)strlen(topic) - 1, topic, base);
    } else {
        copy(dst, size, topic);
    }
}

/* Reduce "{{ value_json.a.b | round(1) }}" or "{{ value_json['a'] }}" to "a.b".
 * Templates that do more than pick a field are not supported. */
static void template_path(char *dst, size_t size, const char *tpl)
{
    dst[0] = '\0';
    const char *p = tpl ? strstr(tpl, "value_json") : NULL;
    if (!p) {
        return;
    }
    p += strlen("value_json");
    size_t n = 0;
    while (*p && n + 2 < size) {
        if (*p == '.') {
            p++;
        } else if (*p == '[') {
            p++;
            while (*p == '\'' || *p == '"') {
                p++;
            }
        } else {
            break;
        }
        if (n > 0) {
            dst[n++] = '.';
        }
        size_t start = n;
        while ((isalnum((unsigned char)*p) || *p == '_' || *p == '-') && n + 1 < size) {
            dst[n++] = *p++;
        }
        while (*p == '\'' || *p == '"' || *p == ']') {
            p++;
        }
        if (n == start) {
            break;
        }
    }
    if (n > 0 && dst[n - 1] == '.') {
        n--;
    }
    dst[n] = '\0';
}

static bool parse_component(const char *name, ent_type_t *type)
{
    static const struct { const char *name; ent_type_t type; } map[] = {
        { "switch", ENT_SWITCH }, { "light", ENT_LIGHT },
        { "sensor", ENT_SENSOR }, { "binary_sensor", ENT_BINARY },
    };
    for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) {
        if (strcmp(name, map[i].name) == 0) {
            *type = map[i].type;
            return true;
        }
    }
    return false;
}

static void remove_at(int index)
{
    memmove(&s_entities[index], &s_entities[index + 1],
            (size_t)(s_entity_count - index - 1) * sizeof(entity_t));
    s_entity_count--;
}

bool core_forget(int index)
{
    if (index < 0 || index >= s_entity_count) {
        return false;
    }
    remove_at(index);
    return true;
}

/* topic: homeassistant/<component>/[<node>/]<object>/config */
static bool on_discovery(const char *topic, const char *payload, size_t len)
{
    char buf[128];
    copy(buf, sizeof(buf), topic + strlen(DISCOVERY_PREFIX));
    char *slash = strchr(buf, '/');
    if (!slash) {
        return false;
    }
    *slash = '\0';
    ent_type_t type;
    if (!parse_component(buf, &type)) {
        return false;
    }

    int existing = -1;
    for (int i = 0; i < s_entity_count; i++) {
        if (strcmp(s_entities[i].config_topic, topic) == 0) {
            existing = i;
            break;
        }
    }
    if (len == 0) {             /* an empty config removes the entity */
        if (existing >= 0) {
            remove_at(existing);
            return true;
        }
        return false;
    }

    cJSON *cfg = cJSON_ParseWithLength(payload, len);
    if (!cJSON_IsObject(cfg)) {
        cJSON_Delete(cfg);
        return false;
    }
    const char *base = str2(cfg, "~", NULL);
    const char *state_topic = str2(cfg, "state_topic", "stat_t");
    const char *cmd_topic = str2(cfg, "command_topic", "cmd_t");
    bool controllable = type == ENT_SWITCH || type == ENT_LIGHT;
    if ((controllable && !cmd_topic) || (!controllable && !state_topic)) {
        cJSON_Delete(cfg);
        return false;
    }

    entity_t fresh;
    memset(&fresh, 0, sizeof(fresh));
    entity_t *e = &fresh;
    e->type = type;
    e->available = true;
    copy(e->config_topic, sizeof(e->config_topic), topic);
    expand_topic(e->state_topic, sizeof(e->state_topic), state_topic, base);
    expand_topic(e->cmd_topic, sizeof(e->cmd_topic), cmd_topic, base);

    const char *uid = str2(cfg, "unique_id", "uniq_id");
    if (uid) {
        copy(e->uid, sizeof(e->uid), uid);
    } else {                    /* fall back to the topic without prefix and suffix */
        copy(e->uid, sizeof(e->uid), topic + strlen(DISCOVERY_PREFIX));
        char *tail = strstr(e->uid, "/config");
        if (tail) {
            *tail = '\0';
        }
        for (char *c = e->uid; *c; c++) {
            if (*c == '/') {
                *c = '_';
            }
        }
    }
    const char *name = str2(cfg, "name", NULL);
    const cJSON *device = cJSON_GetObjectItem(cfg, "device");
    if (!device) {
        device = cJSON_GetObjectItem(cfg, "dev");
    }
    const char *dev_name = str2(device, "name", NULL);
    if (name && dev_name && strstr(name, dev_name) == NULL) {
        snprintf(e->name, sizeof(e->name), "%s %s", dev_name, name);
    } else {
        copy(e->name, sizeof(e->name), name ? name : dev_name ? dev_name : e->uid);
    }

    const char *schema = str2(cfg, "schema", NULL);
    e->json_cmd = type == ENT_LIGHT && schema && strcmp(schema, "json") == 0;
    const char *pl_on = payload2(cfg, "payload_on", "pl_on");
    const char *pl_off = payload2(cfg, "payload_off", "pl_off");
    copy(e->pl_on, sizeof(e->pl_on), pl_on ? pl_on : "ON");
    copy(e->pl_off, sizeof(e->pl_off), pl_off ? pl_off : "OFF");
    const char *state_on = str2(cfg, "state_on", "stat_on");
    copy(e->state_on, sizeof(e->state_on), state_on ? state_on : e->pl_on);

    const char *tpl = str2(cfg, "value_template", "val_tpl");
    if (!tpl) {
        tpl = str2(cfg, "state_value_template", "stat_val_tpl");
    }
    template_path(e->value_path, sizeof(e->value_path), tpl);
    if (e->json_cmd && e->value_path[0] == '\0') {
        copy(e->value_path, sizeof(e->value_path), "state");
    }
    copy(e->unit, sizeof(e->unit), str2(cfg, "unit_of_measurement", "unit_of_meas"));
    copy(e->dev_class, sizeof(e->dev_class), str2(cfg, "device_class", "dev_cla"));

    const char *avail = str2(cfg, "availability_topic", "avty_t");
    if (!avail) {               /* newer form: a list of {topic: ...} */
        const cJSON *list = cJSON_GetObjectItem(cfg, "availability");
        if (!list) {
            list = cJSON_GetObjectItem(cfg, "avty");
        }
        const cJSON *first = cJSON_GetArrayItem(list, 0);
        avail = str2(first, "topic", "t");
    }
    expand_topic(e->avail_topic, sizeof(e->avail_topic), avail, base);

    /* The same device may be announced again: keep its last state. */
    int slot = existing >= 0 ? existing : core_find(e->uid);
    if (slot >= 0) {
        const entity_t *old = &s_entities[slot];
        copy(e->state, sizeof(e->state), old->state);
        e->on = old->on;
        e->known = old->known;
        e->available = old->available;
    } else if (s_entity_count < CORE_MAX_ENTITIES) {
        slot = s_entity_count++;
    }
    if (slot >= 0) {
        s_entities[slot] = *e;
    }
    cJSON_Delete(cfg);
    return slot >= 0;
}

/* ---- state ---- */

static void json_value_text(char *dst, size_t size, const cJSON *v)
{
    if (cJSON_IsString(v)) {
        copy(dst, size, v->valuestring);
    } else if (cJSON_IsNumber(v)) {
        snprintf(dst, size, "%.2f", v->valuedouble);
        char *dot = strchr(dst, '.');
        if (dot) {              /* 21.50 -> 21.5, 3.00 -> 3 */
            char *end = dst + strlen(dst) - 1;
            while (end > dot && *end == '0') {
                *end-- = '\0';
            }
            if (end == dot) {
                *end = '\0';
            }
        }
    } else if (cJSON_IsBool(v)) {
        copy(dst, size, cJSON_IsTrue(v) ? "true" : "false");
    } else {
        dst[0] = '\0';
    }
}

/* Extract the entity's value from a payload. Returns false when the payload
 * does not carry this entity's field. */
static bool extract(const entity_t *e, const char *payload, size_t len, char *out, size_t size)
{
    if (e->value_path[0] == '\0') {
        snprintf(out, size, "%.*s", (int)len, payload);
        return true;
    }
    cJSON *root = cJSON_ParseWithLength(payload, len);
    const cJSON *node = root;
    char path[48];
    copy(path, sizeof(path), e->value_path);
    char *save = NULL;
    for (char *key = strtok_r(path, ".", &save); key && node; key = strtok_r(NULL, ".", &save)) {
        node = cJSON_GetObjectItem(node, key);
    }
    bool found = node != NULL && node != root && !cJSON_IsNull(node);
    if (found) {
        json_value_text(out, size, node);
    }
    cJSON_Delete(root);
    return found;
}

static void run_rules(const entity_t *src)
{
    for (int i = 0; i < s_rule_count; i++) {
        rule_t *r = &s_rules[i];
        if (strcmp(r->src, src->uid) != 0) {
            continue;
        }
        bool match;
        switch (r->op) {
        case RULE_ON:    match = src->on; break;
        case RULE_OFF:   match = !src->on; break;
        case RULE_ABOVE: match = atof(src->state) > r->value; break;
        default:         match = atof(src->state) < r->value; break;
        }
        /* Act once when the condition becomes true, not on every report. */
        bool fire = match && !r->matched;
        r->matched = match;
        if (fire) {
            int dst = core_find(r->dst);
            if (dst >= 0) {
                core_command(dst, r->turn_on);
            }
        }
    }
}

static bool on_state(entity_t *e, const char *payload, size_t len)
{
    char value[sizeof(e->state)];
    if (!extract(e, payload, len, value, sizeof(value))) {
        return false;
    }
    /* A bare JSON true also counts as on when the device kept the default "ON". */
    bool on = e->type != ENT_SENSOR &&
              (strcasecmp(value, e->state_on) == 0 ||
               (strcmp(value, "true") == 0 && strcmp(e->state_on, "ON") == 0));
    bool changed = !e->known || on != e->on || strcmp(value, e->state) != 0;
    copy(e->state, sizeof(e->state), value);
    e->on = on;
    e->known = true;
    if (changed) {
        run_rules(e);
    }
    return changed;
}

bool core_on_message(const char *topic, const char *payload, size_t len)
{
    size_t tlen = strlen(topic);
    if (strncmp(topic, DISCOVERY_PREFIX, strlen(DISCOVERY_PREFIX)) == 0 &&
        tlen > 7 && strcmp(topic + tlen - 7, "/config") == 0) {
        return on_discovery(topic, payload, len);
    }
    bool changed = false;
    for (int i = 0; i < s_entity_count; i++) {
        entity_t *e = &s_entities[i];
        if (e->state_topic[0] && strcmp(e->state_topic, topic) == 0) {
            changed |= on_state(e, payload, len);
        }
        if (e->avail_topic[0] && strcmp(e->avail_topic, topic) == 0) {
            /* "online", or JSON such as {"state":"online"} */
            char text[48];
            snprintf(text, sizeof(text), "%.*s", (int)len, payload);
            bool available = strstr(text, "offline") == NULL && strstr(text, "online") != NULL;
            changed |= available != e->available;
            e->available = available;
        }
    }
    return changed;
}

bool core_command(int index, bool on)
{
    if (index < 0 || index >= s_entity_count) {
        return false;
    }
    const entity_t *e = &s_entities[index];
    if (e->cmd_topic[0] == '\0' || !s_publish) {
        return false;
    }
    char payload[48];
    if (e->json_cmd) {
        snprintf(payload, sizeof(payload), "{\"state\":\"%s\"}", on ? "ON" : "OFF");
    } else {
        copy(payload, sizeof(payload), on ? e->pl_on : e->pl_off);
    }
    s_publish(e->cmd_topic, payload, false);
    return true;
}

/* ---- rules and JSON views ---- */

static const char *OP_NAMES[] = { "on", "off", "above", "below" };

bool core_rules_load(const char *json)
{
    cJSON *list = cJSON_Parse(json);
    if (!cJSON_IsArray(list)) {
        cJSON_Delete(list);
        return false;
    }
    rule_t parsed[CORE_MAX_RULES];
    int count = 0;
    const cJSON *item;
    cJSON_ArrayForEach(item, list) {
        const cJSON *src = cJSON_GetObjectItem(item, "when");
        const cJSON *op = cJSON_GetObjectItem(item, "is");
        const cJSON *value = cJSON_GetObjectItem(item, "value");
        const cJSON *dst = cJSON_GetObjectItem(item, "then");
        const cJSON *turn = cJSON_GetObjectItem(item, "turn");
        if (count >= CORE_MAX_RULES || !cJSON_IsString(src) || !cJSON_IsString(op) ||
            !cJSON_IsString(dst) || !cJSON_IsString(turn)) {
            cJSON_Delete(list);
            return false;
        }
        rule_t *r = &parsed[count];
        memset(r, 0, sizeof(*r));
        int found = -1;
        for (int i = 0; i < 4; i++) {
            if (strcmp(op->valuestring, OP_NAMES[i]) == 0) {
                found = i;
            }
        }
        if (found < 0) {
            cJSON_Delete(list);
            return false;
        }
        r->op = (rule_op_t)found;
        copy(r->src, sizeof(r->src), src->valuestring);
        copy(r->dst, sizeof(r->dst), dst->valuestring);
        r->value = cJSON_IsNumber(value) ? value->valuedouble : 0;
        r->turn_on = strcmp(turn->valuestring, "on") == 0;
        count++;
    }
    memcpy(s_rules, parsed, sizeof(rule_t) * (size_t)count);
    s_rule_count = count;
    cJSON_Delete(list);
    return true;
}

char *core_rules_json(void)
{
    cJSON *list = cJSON_CreateArray();
    for (int i = 0; i < s_rule_count; i++) {
        const rule_t *r = &s_rules[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "when", r->src);
        cJSON_AddStringToObject(item, "is", OP_NAMES[r->op]);
        cJSON_AddNumberToObject(item, "value", r->value);
        cJSON_AddStringToObject(item, "then", r->dst);
        cJSON_AddStringToObject(item, "turn", r->turn_on ? "on" : "off");
        cJSON_AddItemToArray(list, item);
    }
    char *text = cJSON_PrintUnformatted(list);
    cJSON_Delete(list);
    return text;
}

char *core_entities_json(void)
{
    static const char *types[] = { "switch", "light", "sensor", "binary_sensor" };
    cJSON *list = cJSON_CreateArray();
    for (int i = 0; i < s_entity_count; i++) {
        const entity_t *e = &s_entities[i];
        cJSON *item = cJSON_CreateObject();
        cJSON_AddStringToObject(item, "id", e->uid);
        cJSON_AddStringToObject(item, "name", e->name);
        cJSON_AddStringToObject(item, "type", types[e->type]);
        cJSON_AddStringToObject(item, "state", e->known ? e->state : "");
        cJSON_AddStringToObject(item, "unit", e->unit);
        cJSON_AddBoolToObject(item, "on", e->on);
        cJSON_AddBoolToObject(item, "available", e->available);
        cJSON_AddBoolToObject(item, "control", e->cmd_topic[0] != '\0');
        cJSON_AddItemToArray(list, item);
    }
    char *text = cJSON_PrintUnformatted(list);
    cJSON_Delete(list);
    return text;
}
