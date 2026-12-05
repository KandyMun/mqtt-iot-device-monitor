//Table of known devices and their latest readings.

#ifndef DEVICE_H
#define DEVICE_H

#include <stddef.h>
#include <stdio.h>
#include <time.h>

#include "telemetry.h"

// Upper limit on distinct device ids, so a flood of messages with made-up
// ids cannot make the program use unbounded memory.
#define DEVICE_TABLE_MAX 1000

struct device {
    char id[DEVICE_ID_MAX];
    double temperature;      // °C
    double humidity;         // %
    int battery;             // %
    time_t timestamp;        // timestamp of the latest message
    unsigned long messages;  // number of valid messages received
};

/* Growable array of devices, looked up by id. */
struct device_table {
    struct device *items;
    size_t count;     // devices in use
    size_t capacity;  // devices allocated
};

void device_table_init(struct device_table *table);
void device_table_free(struct device_table *table);

/* Returns the device with this id, or NULL if it is not known yet. */
const struct device *device_table_find(const struct device_table *table, const char *id);

/*
 * Stores the reading t under t->device_id, adding the device if it is new.
 * Returns 1 if the device was added, 0 if an existing one was updated,
 * -1 if it could not be added (table full or out of memory).
 * On success *out (if not NULL) points to the stored device. The pointer is
 * only valid until the next call: adding a device may move the array.
 */
int device_table_update(struct device_table *table, const struct telemetry *t,
                        const struct device **out);

/* Prints a device's latest reading in the human-readable display format. */
void device_print(FILE *f, const struct device *d);

#endif
