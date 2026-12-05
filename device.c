//Table of known devices and their latest readings.

#include <stdlib.h>
#include <string.h>

#include "device.h"

#define INITIAL_CAPACITY 8

void device_table_init(struct device_table *table)
{
    table->items = NULL;
    table->count = 0;
    table->capacity = 0;
}

void device_table_free(struct device_table *table)
{
    free(table->items);
    device_table_init(table); // leave it in a valid, empty state
}

/* Linear search: fine for the handful of devices this program sees. */
static struct device *find(const struct device_table *table, const char *id)
{
    for (size_t i = 0; i < table->count; i++) {
        if (strcmp(table->items[i].id, id) == 0)
            return &table->items[i];
    }
    return NULL;
}

const struct device *device_table_find(const struct device_table *table, const char *id)
{
    return find(table, id);
}

/* Makes room for one more device. Returns 0 on success, -1 on failure. */
static int grow(struct device_table *table)
{
    if (table->count < table->capacity)
        return 0;
    if (table->capacity >= DEVICE_TABLE_MAX)
        return -1;

    size_t new_capacity = table->capacity == 0 ? INITIAL_CAPACITY : table->capacity * 2;
    if (new_capacity > DEVICE_TABLE_MAX)
        new_capacity = DEVICE_TABLE_MAX;

    // realloc into a temporary: on failure it returns NULL but the old block
    // is still allocated, and assigning NULL straight to items would leak it.
    struct device *items = realloc(table->items, new_capacity * sizeof *items);
    if (items == NULL)
        return -1;

    table->items = items;
    table->capacity = new_capacity;
    return 0;
}

int device_table_update(struct device_table *table, const struct telemetry *t,
                        const struct device **out)
{
    int added = 0;
    struct device *d = find(table, t->device_id);

    if (d == NULL) {
        if (grow(table) != 0)
            return -1;
        d = &table->items[table->count++];
        memset(d, 0, sizeof *d);
        // Both arrays are DEVICE_ID_MAX long and the source is NUL-terminated.
        memcpy(d->id, t->device_id, sizeof d->id);
        added = 1;
    }

    d->temperature = t->temperature;
    d->humidity = t->humidity;
    d->battery = t->battery;
    d->timestamp = t->timestamp;
    d->messages++;

    if (out != NULL)
        *out = d;
    return added;
}

void device_print(FILE *f, const struct device *d)
{
    char when[16];
    struct tm tm;

    // Timestamp of the reading, shown in the computer's local time zone.
    if (localtime_r(&d->timestamp, &tm) == NULL ||
        strftime(when, sizeof when, "%H:%M:%S", &tm) == 0)
        snprintf(when, sizeof when, "??:??:??");

    fprintf(f, "[%s] Device: %s\n"
               "Temperature: %.1f C\n"
               "Humidity: %.1f %%\n"
               "Battery: %d %%\n",
            when, d->id, d->temperature, d->humidity, d->battery);
}
