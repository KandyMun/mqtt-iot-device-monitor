//Default configuration values. Can be overridden by command-line arguments.

#ifndef CONFIG_H
#define CONFIG_H

#define DEFAULT_HOST  "localhost"
#define DEFAULT_PORT  1883
#define DEFAULT_TOPIC "iot/devices/+/telemetry"

struct config {
    const char *host;
    int port;
    const char *topic;
    const char *log_path; // NULL = no log file
};

#endif
