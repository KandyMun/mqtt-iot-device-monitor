//Program-wide state, passed to every MQTT callback as userdata.

#ifndef APP_H
#define APP_H

#include <stdio.h>

#include "config.h"
#include "device.h"

#define RECONNECT_MIN_SEC 1
#define RECONNECT_MAX_SEC 30

struct app {
    struct config cfg;
    struct device_table devices;
    unsigned int reconnect_delay; // seconds to wait before the next attempt
    FILE *log;                    // log file from -o, NULL if not given
};

#endif
