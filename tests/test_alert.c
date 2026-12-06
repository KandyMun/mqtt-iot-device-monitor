//Tests for building the alert JSON payload.

#include <cJSON.h>

#include "test.h"
#include "alert.h"

static void test_alert_json(void)
{
    struct alert a = { ALERT_LOW_BATTERY, 15, 20 };
    char *json = alert_to_json(&a, "sensor_01", 1794301200);

    CHECK(json != NULL);
    if (json == NULL)
        return;

    // The exact text the spec example would produce
    CHECK_STR(json, "{\"device_id\":\"sensor_01\",\"alert\":\"LOW_BATTERY\","
                    "\"value\":15,\"timestamp\":1794301200}");

    cJSON *root = cJSON_Parse(json);
    CHECK(root != NULL);
    CHECK(cJSON_IsString(cJSON_GetObjectItem(root, "device_id")));
    CHECK(cJSON_IsString(cJSON_GetObjectItem(root, "alert")));
    CHECK(cJSON_IsNumber(cJSON_GetObjectItem(root, "value")));
    CHECK(cJSON_IsNumber(cJSON_GetObjectItem(root, "timestamp")));
    cJSON_Delete(root);
    alert_json_free(json);
}

static void test_alert_json_fractional_value(void)
{
    struct alert a = { ALERT_HIGH_TEMPERATURE, 31.2, 30 };
    char *json = alert_to_json(&a, "sensor_02", 1794301201);

    CHECK_CONTAINS(json, "\"value\":31.2,");
    CHECK_CONTAINS(json, "\"alert\":\"HIGH_TEMPERATURE\"");
    alert_json_free(json);
}

static void test_alert_json_all_types(void)
{
    struct alert alerts[] = {
        { ALERT_HIGH_TEMPERATURE, 31, 30 },
        { ALERT_HIGH_HUMIDITY, 85, 80 },
        { ALERT_LOW_BATTERY, 10, 20 },
    };
    const char *names[] = { "HIGH_TEMPERATURE", "HIGH_HUMIDITY", "LOW_BATTERY" };

    for (int i = 0; i < 3; i++) {
        char *json = alert_to_json(&alerts[i], "s", 1);
        cJSON *root = cJSON_Parse(json);
        CHECK(root != NULL);
        CHECK_STR(cJSON_GetStringValue(cJSON_GetObjectItem(root, "alert")), names[i]);
        cJSON_Delete(root);
        alert_json_free(json);
    }
}

void run_alert_tests(void)
{
    RUN(test_alert_json);
    RUN(test_alert_json_fractional_value);
    RUN(test_alert_json_all_types);
}
