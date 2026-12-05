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

struct config {
    const char *host;
    int port;
    const char *topic;
    const char *log_path; // NULL = no log file
};

#endif
