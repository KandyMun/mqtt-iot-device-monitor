//Mqtt callbacks for mosquitto_loop().

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "mqtt_callbacks.h"
#include "telemetry.h"

const char *mqtt_strerror(int rc)
{
    // mosquitto_strerror() only says "see errno" for MOSQ_ERR_ERRNO
    return rc == MOSQ_ERR_ERRNO ? strerror(errno) : mosquitto_strerror(rc);
}

static void on_connect(struct mosquitto *mosq, void *userdata, int rc)
{
    const struct config *cfg = userdata;

    if (rc != 0) {
        fprintf(stderr, "Connection refused by broker: %s\n", mosquitto_connack_string(rc));
        return;
    }
    printf("Connected to %s:%d\n", cfg->host, cfg->port);

    rc = mosquitto_subscribe(mosq, NULL, cfg->topic, 0);
    if (rc != MOSQ_ERR_SUCCESS)
        fprintf(stderr, "Subscribe request failed: %s\n", mqtt_strerror(rc));
}

static void on_subscribe(struct mosquitto *mosq, void *userdata, int mid,
                         int qos_count, const int *granted_qos)
{
    const struct config *cfg = userdata;
    (void)mosq;
    (void)mid;

    for (int i = 0; i < qos_count; i++) {
        if (granted_qos[i] == 0x80) { // 0x80 = broker rejected the subscription
            fprintf(stderr, "Broker rejected subscription to '%s'\n", cfg->topic);
            return;
        }
    }
    printf("Subscribed to %s\n", cfg->topic);
}

static void on_disconnect(struct mosquitto *mosq, void *userdata, int rc)
{
    (void)mosq;
    (void)userdata;

    if (rc == 0)
        printf("Disconnected from broker\n");
    else
        fprintf(stderr, "Connection to broker lost (rc=%d)\n", rc);
}

/* Returns 1 if topic is the telemetry topic of device_id, 0 otherwise. */
static int topic_matches_device(const char *topic, const char *device_id)
{
    char expected[128];
    int n = snprintf(expected, sizeof expected, TELEMETRY_TOPIC_FMT, device_id);

    return n > 0 && (size_t)n < sizeof expected && strcmp(topic, expected) == 0;
}

static void on_message(struct mosquitto *mosq, void *userdata,
                       const struct mosquitto_message *msg)
{
    struct telemetry t;
    char err[128];
    (void)mosq;
    (void)userdata;

    if (telemetry_parse(msg->payload, (size_t)msg->payloadlen, &t, err, sizeof err) != 0) {
        fprintf(stderr, "Rejected message on %s: %s\n", msg->topic, err);
        return;
    }

    // A message on sensor_01's topic that claims to be from sensor_02 is
    // ambiguous: we would not know which device to update, so reject it.
    if (!topic_matches_device(msg->topic, t.device_id)) {
        fprintf(stderr, "Rejected message on %s: device_id '%s' does not match topic\n",
                msg->topic, t.device_id);
        return;
    }

    // Temporary output; step 4 replaces this with the device table display.
    printf("%s: temperature=%.1f humidity=%.1f battery=%d timestamp=%lld\n",
           t.device_id, t.temperature, t.humidity, t.battery, (long long)t.timestamp);
    fflush(stdout);
}

void mqtt_register_callbacks(struct mosquitto *mosq)
{
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_subscribe_callback_set(mosq, on_subscribe);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);
    mosquitto_message_callback_set(mosq, on_message);
}
