//Program-wide state, passed to every MQTT callback as userdata.

#ifndef APP_H
#define APP_H

#include "config.h"
#include "device.h"

struct app {
    struct config cfg;
    struct device_table devices;
};

#endif
