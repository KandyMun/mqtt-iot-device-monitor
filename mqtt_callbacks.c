//Mqtt callbacks for mosquitto_loop().

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "mqtt_callbacks.h"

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

static void on_message(struct mosquitto *mosq, void *userdata,
                       const struct mosquitto_message *msg)
{
    (void)mosq;
    (void)userdata;

    // The payload is a byte buffer of payloadlen bytes, not a C string,
    // so print it with an explicit length instead of plain %s.
    printf("[%s] %.*s\n", msg->topic, msg->payloadlen, (const char *)msg->payload);
    fflush(stdout);
}

void mqtt_register_callbacks(struct mosquitto *mosq)
{
    mosquitto_connect_callback_set(mosq, on_connect);
    mosquitto_subscribe_callback_set(mosq, on_subscribe);
    mosquitto_disconnect_callback_set(mosq, on_disconnect);
    mosquitto_message_callback_set(mosq, on_message);
}
