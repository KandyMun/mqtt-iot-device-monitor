//Mqtt callbacks for mosquitto_loop().

#ifndef MQTT_CALLBACKS_H
#define MQTT_CALLBACKS_H

#include <mosquitto.h>

void mqtt_register_callbacks(struct mosquitto *mosq);

/* Like mosquitto_strerror(), but also explains MOSQ_ERR_ERRNO. */
const char *mqtt_strerror(int rc);

#endif
