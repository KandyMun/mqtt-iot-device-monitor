//Parsing and validation of telemetry JSON messages.

#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stddef.h>
#include <time.h>

#define DEVICE_ID_MAX 64 // including the terminating '\0'

// Accepted value ranges. Anything outside is treated as an invalid reading.
#define TEMPERATURE_MIN (-50.0)
#define TEMPERATURE_MAX 100.0
#define HUMIDITY_MIN    0.0
#define HUMIDITY_MAX    100.0
#define BATTERY_MIN     0
#define BATTERY_MAX     100

struct telemetry {
    char device_id[DEVICE_ID_MAX];
    double temperature; // °C
    double humidity;    // %
    int battery;        // %
    time_t timestamp;   // Unix time, seconds
};

/*
 * Parses a JSON payload of len bytes (does not need to be NUL-terminated)
 * and checks that every required field is present, has the right type and
 * is within range.
 *
 * Returns 0 and fills *out on success. On failure returns -1, leaves *out
 * untouched and writes a human-readable reason into err (errlen bytes).
 */
int telemetry_parse(const char *payload, size_t len, struct telemetry *out,
                    char *err, size_t errlen);

#endif
