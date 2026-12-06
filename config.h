//Default configuration values. Can be overridden by command-line arguments.

#ifndef CONFIG_H
#define CONFIG_H

#define CONF_PATH "iot_monitor.conf"

#define DEFAULT_HOST  "localhost"
#define DEFAULT_PORT  1883
#define DEFAULT_TOPIC "iot/devices/+/telemetry"
#define TELEMETRY_TOPIC_FMT "iot/devices/%s/telemetry"
#define ALERT_TOPIC_FMT     "iot/devices/%s/alert"


#include <stddef.h>

struct thresholds {
    double high_temperature; // °C
    double high_humidity;    // %
    int low_battery;         // %
};

struct config {
    const char *host;
    int port;
    const char *topic;
    const char *log_path;        // NULL = no log file
    const char *thresholds_path; // NULL = use default thresholds
    struct thresholds thresholds;
};

int config_load_thresholds(const char *path, struct thresholds *t,
                           char *err, size_t errlen);
                           
int config_create_default(const char *path, const struct thresholds *t,
                          char *err, size_t errlen);
#endif
