//Parsing and validation of telemetry JSON messages.

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <cJSON.h>

#include "telemetry.h"

// Safeguard for abnormal time values
#define TIMESTAMP_MAX 4102444800

/*
 * Looks up a numeric field and checks that it is a real number.
 * Returns 0 on success, -1 (with err filled in) otherwise.
 */
static int get_number(const cJSON *root, const char *name, double *out,
                      char *err, size_t errlen)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, name);

    if (item == NULL) {
        snprintf(err, errlen, "missing field '%s'", name);
        return -1;
    }
    if (!cJSON_IsNumber(item)) {
        snprintf(err, errlen, "field '%s' is not a number", name);
        return -1;
    }
    // cJSON turns e.g. 1e999 into infinity, which is not a usable reading.
    if (!isfinite(item->valuedouble)) {
        snprintf(err, errlen, "field '%s' is not a finite number", name);
        return -1;
    }

    *out = item->valuedouble;
    return 0;
}

static int get_device_id(const cJSON *root, char *out, size_t outlen,
                         char *err, size_t errlen)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, "device_id");

    if (item == NULL) {
        snprintf(err, errlen, "missing field 'device_id'");
        return -1;
    }
    if (!cJSON_IsString(item) || item->valuestring == NULL) {
        snprintf(err, errlen, "field 'device_id' is not a string");
        return -1;
    }

    const char *id = item->valuestring;
    size_t n = strlen(id);

    if (n == 0) {
        snprintf(err, errlen, "field 'device_id' is empty");
        return -1;
    }
    if (n >= outlen) {
        snprintf(err, errlen, "field 'device_id' is longer than %zu characters", outlen - 1);
        return -1;
    }
    // The id becomes part of the alert topic, so it must not contain
    // MQTT topic separators or wildcards.
    if (strpbrk(id, "/+#") != NULL) {
        snprintf(err, errlen, "field 'device_id' contains '/', '+' or '#'");
        return -1;
    }

    memcpy(out, id, n + 1);
    return 0;
}

/*
 * Checks that root is an object with every required field, of the right type
 * and within range, and fills *t with the values.
 * Returns 0 on success with telemetry filled in, -1 with err
 */
static int validate_json_object(const cJSON *root, struct telemetry *t,
                                char *err, size_t errlen)
{
    double battery, timestamp;

    if (!cJSON_IsObject(root)) {
        snprintf(err, errlen, "JSON root is not an object");
        return -1;
    }

    if (get_device_id(root, t->device_id, sizeof t->device_id, err, errlen) != 0)
        return -1;
    if (get_number(root, "temperature", &t->temperature, err, errlen) != 0)
        return -1;
    if (get_number(root, "humidity", &t->humidity, err, errlen) != 0)
        return -1;

    if (get_number(root, "battery", &battery, err, errlen) != 0)
        return -1;
    // Also guards the cast below: converting a double outside int's range
    // to int is undefined behaviour.
    if (battery < INT_MIN || battery > INT_MAX || battery != (int)battery) {
        snprintf(err, errlen, "field 'battery' is not a valid whole number: %g", battery);
        return -1;
    }
    t->battery = (int)battery;

    // A fractional timestamp is accepted and truncated to whole seconds.
    if (get_number(root, "timestamp", &timestamp, err, errlen) != 0)
        return -1;
    if (timestamp < 0 || timestamp > TIMESTAMP_MAX) {
        snprintf(err, errlen, "field 'timestamp' out of range: %.10g", timestamp);
        return -1;
    }
    t->timestamp = (time_t)timestamp;

    return 0;
}

int telemetry_parse(const char *payload, size_t len, struct telemetry *out,
                    char *err, size_t errlen)
{
    struct telemetry t;

    // MQTT payloads are not NUL-terminated strings.
    cJSON *root = cJSON_ParseWithLength(payload, len);
    if (root == NULL) {
        const char *at = cJSON_GetErrorPtr();
        if (at != NULL && payload != NULL && at >= payload && at <= payload + len)
            snprintf(err, errlen, "invalid JSON (error at byte %td)", at - payload);
        else
            snprintf(err, errlen, "invalid JSON");
        return -1;
    }

    int rc = validate_json_object(root, &t, err, errlen);
    cJSON_Delete(root);

    if (rc == 0)
        *out = t;
    return rc;
}
