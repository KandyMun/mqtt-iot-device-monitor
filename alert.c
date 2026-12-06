//Threshold checks on telemetry readings and alert message building.

#include <cJSON.h>

#include "alert.h"

size_t alerts_check(const struct telemetry *t, const struct thresholds *th,
                    struct alert out[ALERT_TYPE_COUNT])
{
    size_t n = 0;

    // Strict comparisons: the spec says "above 30", "above 80", "below 20",
    // so a reading exactly at the threshold does not raise an alert.
    if (t->temperature > th->high_temperature)
        out[n++] = (struct alert){ ALERT_HIGH_TEMPERATURE, t->temperature, th->high_temperature };
    if (t->humidity > th->high_humidity)
        out[n++] = (struct alert){ ALERT_HIGH_HUMIDITY, t->humidity, th->high_humidity };
    if (t->battery < th->low_battery)
        out[n++] = (struct alert){ ALERT_LOW_BATTERY, t->battery, th->low_battery };

    return n;
}

const char *alert_name(enum alert_type type)
{
    switch (type) {
    case ALERT_HIGH_TEMPERATURE: return "HIGH_TEMPERATURE";
    case ALERT_HIGH_HUMIDITY:    return "HIGH_HUMIDITY";
    case ALERT_LOW_BATTERY:      return "LOW_BATTERY";
    }
    return "UNKNOWN"; // not reachable with a valid enum value
}

void alert_print(FILE *f, const struct alert *a)
{
    const char *unit = a->type == ALERT_HIGH_TEMPERATURE ? "C" : "%";
    const char *dir = a->type == ALERT_LOW_BATTERY ? "below" : "above";
    int decimals = a->type == ALERT_LOW_BATTERY ? 0 : 1; // battery is a whole number

    fprintf(f, "WARNING %s: %.*f %s (%s %.*f %s)\n", alert_name(a->type),
            decimals, a->value, unit, dir, decimals, a->threshold, unit);
}

char *alert_to_json(const struct alert *a, const char *device_id, time_t timestamp)
{
    char *json = NULL;
    cJSON *root = cJSON_CreateObject();

    // The Add functions return NULL if they run out of memory.
    if (root != NULL &&
        cJSON_AddStringToObject(root, "device_id", device_id) != NULL &&
        cJSON_AddStringToObject(root, "alert", alert_name(a->type)) != NULL &&
        cJSON_AddNumberToObject(root, "value", a->value) != NULL &&
        cJSON_AddNumberToObject(root, "timestamp", (double)timestamp) != NULL)
        json = cJSON_PrintUnformatted(root);

    cJSON_Delete(root); // NULL-safe; json is a separate allocation and survives
    return json;
}

void alert_json_free(char *json)
{
    cJSON_free(json); // memory from cJSON must be released through cJSON
}
