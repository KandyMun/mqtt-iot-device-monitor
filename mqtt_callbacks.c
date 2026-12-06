//Mqtt callbacks for mosquitto_loop().

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "alert.h"
#include "app.h"
#include "log.h"
#include "mqtt_callbacks.h"
#include "telemetry.h"

const char *mqtt_strerror(int rc)
{
    // mosquitto_strerror() only says "see errno" for MOSQ_ERR_ERRNO
    return rc == MOSQ_ERR_ERRNO ? strerror(errno) : mosquitto_strerror(rc);
}

static void on_connect(struct mosquitto *mosq, void *userdata, int rc)
{
    struct app *app = userdata;
    const struct config *cfg = &app->cfg;

    if (rc != 0) {
        // The broker answered but said no (bad protocol version, not
        // authorised, ...). It closes the connection, and the main loop
        // retries with an increasing delay.
        fprintf(stderr, "Connection refused by broker: %s\n", mosquitto_connack_string(rc));
        return;
    }
    printf("Connected to %s:%d\n", cfg->host, cfg->port);
    app->reconnect_delay = RECONNECT_MIN_SEC; // healthy again: reset the back-off

    rc = mosquitto_subscribe(mosq, NULL, cfg->topic, 0);
    if (rc != MOSQ_ERR_SUCCESS)
        fprintf(stderr, "Subscribe request failed: %s\n", mqtt_strerror(rc));
}

static void on_subscribe(struct mosquitto *mosq, void *userdata, int mid,
                         int qos_count, const int *granted_qos)
{
    const struct app *app = userdata;
    const struct config *cfg = &app->cfg;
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
        fprintf(stderr, "Connection to broker lost: %s\n", mqtt_strerror(rc));
}

/* Returns 1 if topic is the telemetry topic of device_id, 0 otherwise. */
static int topic_matches_device(const char *topic, const char *device_id)
{
    char expected[128];
    int n = snprintf(expected, sizeof expected, TELEMETRY_TOPIC_FMT, device_id);

    return n > 0 && (size_t)n < sizeof expected && strcmp(topic, expected) == 0;
}

/* Builds the alert JSON, logs it and publishes it to iot/devices/<id>/alert. */
static void publish_alert(struct mosquitto *mosq, FILE *log_file, const struct alert *a,
                          const struct telemetry *t)
{
    char topic[128];
    int n = snprintf(topic, sizeof topic, ALERT_TOPIC_FMT, t->device_id);
    if (n < 0 || (size_t)n >= sizeof topic) {
        fprintf(stderr, "Alert topic for '%s' is too long\n", t->device_id);
        return;
    }

    char *json = alert_to_json(a, t->device_id, t->timestamp);
    if (json == NULL) {
        fprintf(stderr, "Could not build %s alert (out of memory)\n", alert_name(a->type));
        return;
    }

    log_alert(log_file, topic, json);

    // QoS 0, not retained. In our single-threaded setup the packet is queued
    // here and actually sent by the next mosquitto_loop() call.
    int rc = mosquitto_publish(mosq, NULL, topic, (int)strlen(json), json, 0, false);
    if (rc != MOSQ_ERR_SUCCESS)
        fprintf(stderr, "Could not publish alert to %s: %s\n", topic, mqtt_strerror(rc));

    alert_json_free(json);
}

static void on_message(struct mosquitto *mosq, void *userdata,
                       const struct mosquitto_message *msg)
{
    struct app *app = userdata;
    struct telemetry t;
    const struct device *dev;
    struct alert alerts[ALERT_TYPE_COUNT];
    char err[256];

    log_received(app->log, msg->topic, msg->payload, msg->payloadlen);

    if (telemetry_parse(msg->payload, (size_t)msg->payloadlen, &t, err, sizeof err) != 0) {
        fprintf(stderr, "Rejected message on %s: %s\n", msg->topic, err);
        log_rejected(app->log, msg->topic, err);
        return;
    }

    // A message on sensor_01's topic that claims to be from sensor_02 is
    // ambiguous: we would not know which device to update, so reject it.
    if (!topic_matches_device(msg->topic, t.device_id)) {
        snprintf(err, sizeof err, "device_id '%s' does not match topic", t.device_id);
        fprintf(stderr, "Rejected message on %s: %s\n", msg->topic, err);
        log_rejected(app->log, msg->topic, err);
        return;
    }

    int rc = device_table_update(&app->devices, &t, &dev);
    if (rc < 0) {
        snprintf(err, sizeof err, "could not store device '%s' (limit of %d devices "
                                  "reached or out of memory)", t.device_id, DEVICE_TABLE_MAX);
        fprintf(stderr, "Rejected message on %s: %s\n", msg->topic, err);
        log_rejected(app->log, msg->topic, err);
        return;
    }
    if (rc == 1)
        printf("New device: %s (%zu known)\n", dev->id, app->devices.count);

    device_print(stdout, dev);

    size_t n_alerts = alerts_check(&t, &app->cfg.thresholds, alerts);
    for (size_t i = 0; i < n_alerts; i++) {
        alert_print(stdout, &alerts[i]);
        publish_alert(mosq, app->log, &alerts[i], &t);
    }

    printf("\n");
    fflush(stdout);
}

void mqtt_register_callbacks(struct mosquitto *mosq)
{
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_subscribe_callback_set(mosq, on_subscribe);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);
    mosquitto_message_callback_set(mosq, on_message);
}
