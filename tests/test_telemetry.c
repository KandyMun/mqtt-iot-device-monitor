//Tests for JSON parsing and validation.

#include "test.h"
#include "telemetry.h"

#define VALID "{\"device_id\":\"sensor_01\",\"temperature\":24.5,\"humidity\":56.2," \
              "\"battery\":85,\"timestamp\":1794301200}"

/* Parses a NUL-terminated string; err receives the reason on failure. */
static int parse(const char *json, struct telemetry *t, char *err, size_t errlen)
{
    return telemetry_parse(json, strlen(json), t, err, errlen);
}

/* Expects json to be rejected with a reason containing expected_reason. */
static void expect_rejected(const char *json, const char *expected_reason)
{
    struct telemetry t;
    char err[256] = "";

    CHECK_INT(parse(json, &t, err, sizeof err), -1);
    CHECK_CONTAINS(err, expected_reason);
}

static void test_valid_message(void)
{
    struct telemetry t;
    char err[256] = "";

    CHECK_INT(parse(VALID, &t, err, sizeof err), 0);
    CHECK_STR(t.device_id, "sensor_01");
    CHECK_DBL(t.temperature, 24.5);
    CHECK_DBL(t.humidity, 56.2);
    CHECK_INT(t.battery, 85);
    CHECK_INT(t.timestamp, 1794301200);
}

static void test_extra_fields_are_ignored(void)
{
    struct telemetry t;
    char err[256];

    CHECK_INT(parse("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3,"
                    "\"timestamp\":4,\"firmware\":\"1.2\",\"rssi\":-60}", &t, err, sizeof err), 0);
    CHECK_STR(t.device_id, "a");
}

static void test_payload_without_terminating_nul(void)
{
    char buf[sizeof VALID + 8];
    memcpy(buf, VALID, strlen(VALID));
    memcpy(buf + strlen(VALID), "garbage", 8);

    struct telemetry t;
    char err[256];
    CHECK_INT(telemetry_parse(buf, strlen(VALID), &t, err, sizeof err), 0);
    CHECK_STR(t.device_id, "sensor_01");
}

static void test_fractional_timestamp_is_truncated(void)
{
    struct telemetry t;
    char err[256];

    CHECK_INT(parse("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3,"
                    "\"timestamp\":1794301200.75}", &t, err, sizeof err), 0);
    CHECK_INT(t.timestamp, 1794301200);
}

static void test_invalid_json(void)
{
    expect_rejected("not json", "invalid JSON");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1", "invalid JSON"); // cut off
    expect_rejected("", "invalid JSON");

    struct telemetry t;
    char err[256];
    CHECK_INT(telemetry_parse(NULL, 0, &t, err, sizeof err), -1); // empty MQTT payload
}

static void test_root_must_be_object(void)
{
    expect_rejected("[1,2,3]", "not an object");
    expect_rejected("42", "not an object");
    expect_rejected("\"text\"", "not an object");
    expect_rejected("null", "not an object");
}

static void test_missing_fields(void)
{
    expect_rejected("{\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "missing field 'device_id'");
    expect_rejected("{\"device_id\":\"a\",\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "missing field 'temperature'");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"battery\":3,\"timestamp\":4}",
                    "missing field 'humidity'");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"timestamp\":4}",
                    "missing field 'battery'");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3}",
                    "missing field 'timestamp'");
}

static void test_wrong_types(void)
{
    expect_rejected("{\"device_id\":7,\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "'device_id' is not a string");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":\"hot\",\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "'temperature' is not a number");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":null,\"battery\":3,\"timestamp\":4}",
                    "'humidity' is not a number");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":true,\"timestamp\":4}",
                    "'battery' is not a number");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":[4]}",
                    "'timestamp' is not a number");
}

static void test_non_finite_numbers(void)
{
    // cJSON turns 1e999 into infinity
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1e999,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "'temperature' is not a finite number");
}

static void test_battery_must_be_whole_number(void)
{
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":85.5,\"timestamp\":4}",
                    "'battery' is not a valid whole number");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":1e20,\"timestamp\":4}",
                    "'battery' is not a valid whole number");

    struct telemetry t;
    char err[256];
    CHECK_INT(parse("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":85.0,"
                    "\"timestamp\":4}", &t, err, sizeof err), 0); // 85.0 is a whole number
    CHECK_INT(t.battery, 85);
}

static void test_timestamp_range(void)
{
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":-1}",
                    "'timestamp' out of range");
    expect_rejected("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4102444801}",
                    "'timestamp' out of range");
}

static void test_device_id_rules(void)
{
    expect_rejected("{\"device_id\":\"\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "'device_id' is empty");
    expect_rejected("{\"device_id\":\"a/b\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "contains '/', '+' or '#'");
    expect_rejected("{\"device_id\":\"a+\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "contains '/', '+' or '#'");
    expect_rejected("{\"device_id\":\"#\",\"temperature\":1,\"humidity\":2,\"battery\":3,\"timestamp\":4}",
                    "contains '/', '+' or '#'");
}

static void test_device_id_length_limit(void)
{
    char id[DEVICE_ID_MAX + 1];
    char json[256];
    struct telemetry t;
    char err[256];

    memset(id, 'x', DEVICE_ID_MAX - 1);
    id[DEVICE_ID_MAX - 1] = '\0';
    snprintf(json, sizeof json, "{\"device_id\":\"%s\",\"temperature\":1,\"humidity\":2,"
                                "\"battery\":3,\"timestamp\":4}", id);
    CHECK_INT(parse(json, &t, err, sizeof err), 0);
    CHECK_STR(t.device_id, id);

    memset(id, 'x', DEVICE_ID_MAX);
    id[DEVICE_ID_MAX] = '\0';
    snprintf(json, sizeof json, "{\"device_id\":\"%s\",\"temperature\":1,\"humidity\":2,"
                                "\"battery\":3,\"timestamp\":4}", id);
    expect_rejected(json, "longer than");
}

static void test_output_untouched_on_failure(void)
{
    struct telemetry t, before;
    char err[256];

    memset(&t, 0xAB, sizeof t);
    before = t;
    CHECK_INT(parse("{\"device_id\":\"a\",\"temperature\":1,\"humidity\":2,\"battery\":3.5,"
                    "\"timestamp\":4}", &t, err, sizeof err), -1);
    CHECK(memcmp(&t, &before, sizeof t) == 0);
}

void run_telemetry_tests(void)
{
    RUN(test_valid_message);
    RUN(test_extra_fields_are_ignored);
    RUN(test_payload_without_terminating_nul);
    RUN(test_fractional_timestamp_is_truncated);
    RUN(test_invalid_json);
    RUN(test_root_must_be_object);
    RUN(test_missing_fields);
    RUN(test_wrong_types);
    RUN(test_non_finite_numbers);
    RUN(test_battery_must_be_whole_number);
    RUN(test_timestamp_range);
    RUN(test_device_id_rules);
    RUN(test_device_id_length_limit);
    RUN(test_output_untouched_on_failure);
}
