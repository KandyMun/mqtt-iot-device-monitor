//Threshold checks on telemetry readings and alert message building.

#ifndef ALERT_H
#define ALERT_H

#include <stddef.h>
#include <stdio.h>
#include <time.h>

#include "config.h"
#include "telemetry.h"

// The ALERT_ prefix keeps these apart from the HIGH_*/LOW_* default
// threshold macros in telemetry.h. alert_name() gives the spec's names.
enum alert_type {
    ALERT_HIGH_TEMPERATURE,
    ALERT_HIGH_HUMIDITY,
    ALERT_LOW_BATTERY,
};
#define ALERT_TYPE_COUNT 3 // a single reading can trigger at most this many

struct alert {
    enum alert_type type;
    double value;     // the reading that crossed the threshold
    double threshold; // the threshold it crossed
};

/*
 * Compares t against the thresholds th and writes one entry to out[] per
 * threshold crossed. Returns how many were written (0 if none).
 */
size_t alerts_check(const struct telemetry *t, const struct thresholds *th,
                    struct alert out[ALERT_TYPE_COUNT]);

/* Alert name as used in the JSON payload, e.g. "HIGH_TEMPERATURE". */
const char *alert_name(enum alert_type type);

/* Prints a one-line human-readable warning for a. */
void alert_print(FILE *f, const struct alert *a);

/*
 * Builds the JSON payload published to the alert topic:
 *   {"device_id":"...","alert":"LOW_BATTERY","value":15,"timestamp":...}
 * Returns a newly allocated string to be released with alert_json_free(),
 * or NULL if out of memory.
 */
char *alert_to_json(const struct alert *a, const char *device_id, time_t timestamp);
void alert_json_free(char *json);

#endif
