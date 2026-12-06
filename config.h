//Default configuration values. Can be overridden by command-line arguments.

#ifndef CONFIG_H
#define CONFIG_H

#define DEFAULT_HOST  "localhost"
#define DEFAULT_PORT  1883
#define DEFAULT_TOPIC "iot/devices/+/telemetry"

// Topic a given device publishes to; the device id fills in the %s
#define TELEMETRY_TOPIC_FMT "iot/devices/%s/telemetry"
// Topic alerts for a device are published to
#define ALERT_TOPIC_FMT     "iot/devices/%s/alert"

#include <stddef.h>

// Alert thresholds: a reading above high_* or below low_* raises an alert.
// Defaults are HIGH_TEMPERATURE, HIGH_HUMIDITY and LOW_BATTERY in telemetry.h.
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

/*
 * Reads thresholds from a file of "name = value" lines, e.g.
 *     high_temperature = 35
 *     low_battery = 15
 * Lines starting with # are comments. Settings not in the file keep their
 * current value. Returns 0 on success. On any error (file missing, unknown
 * name, bad value) returns -1, leaves *t unchanged and writes the reason,
 * with the line number, into err.
 */
int config_load_thresholds(const char *path, struct thresholds *t,
                           char *err, size_t errlen);

#endif
