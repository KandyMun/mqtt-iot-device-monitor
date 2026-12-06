//Parsing and validation of telemetry JSON messages.

#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stddef.h>
#include <time.h>

#define DEVICE_ID_MAX 64 // including the terminating '\0'

// Default alert thresholds, written to iot_monitor.conf when it is first created.
#define HIGH_TEMPERATURE 30.0
#define HIGH_HUMIDITY    80.0
#define LOW_BATTERY     20

struct telemetry {
    char device_id[DEVICE_ID_MAX];
    double temperature; // °C
    double humidity;    // %
    int battery;        // %
    time_t timestamp;   // Unix time, seconds
};

/*
 * Parses a JSON payload of len bytes (does not need to be NUL-terminated)
 * and checks that every required field is present and has the right type.
 *
 * Returns 0 and fills *out on success. On failure returns -1, leaves *out
 * untouched and writes a human-readable reason into err (errlen bytes).
 */
int telemetry_parse(const char *payload, size_t len, struct telemetry *out,
                    char *err, size_t errlen);

#endif
