//Loading alert thresholds from a configuration file.

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

#define LINE_MAX_LEN 256

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;

    char *end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return s;
}

static int parse_number(const char *s, double *out)
{
    char *end;

    errno = 0;
    double v = strtod(s, &end);
    if (end == s || *end != '\0' || errno == ERANGE || !isfinite(v))
        return -1;
    *out = v;
    return 0;
}

static int set_threshold(struct thresholds *t, const char *key, double value,
                         char *err, size_t errlen)
{
    if (strcmp(key, "high_temperature") == 0) {
        t->high_temperature = value;
    } else if (strcmp(key, "high_humidity") == 0) {
        if (value < 0 || value > 100) {
            snprintf(err, errlen, "high_humidity must be between 0 and 100");
            return -1;
        }
        t->high_humidity = value;
    } else if (strcmp(key, "low_battery") == 0) {
        if (value < 0 || value > 100 || value != (int)value) {
            snprintf(err, errlen, "low_battery must be a whole number between 0 and 100");
            return -1;
        }
        t->low_battery = (int)value;
    } else {
        snprintf(err, errlen, "unknown setting '%s'", key);
        return -1;
    }
    return 0;
}

static int parse_line(char *line, struct thresholds *t, char *reason, size_t len)
{
    char *comment = strchr(line, '#');
    if (comment != NULL)
        *comment = '\0';

    char *s = trim(line);
    if (*s == '\0')
        return 0; // empty line or comment only

    char *eq = strchr(s, '=');
    if (eq == NULL) {
        snprintf(reason, len, "expected 'name = value'");
        return -1;
    }
    *eq = '\0';
    char *key = trim(s);
    char *value_str = trim(eq + 1);

    double value;
    if (parse_number(value_str, &value) != 0) {
        snprintf(reason, len, "'%s' is not a valid number", value_str);
        return -1;
    }
    return set_threshold(t, key, value, reason, len);
}

int config_load_thresholds(const char *path, struct thresholds *t,
                           char *err, size_t errlen)
{
    char line[LINE_MAX_LEN];
    char reason[LINE_MAX_LEN + 64];
    struct thresholds tmp = *t; // start from the current values (the defaults)
    int line_no = 0;
    int rc = 0;

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        snprintf(err, errlen, "%s: %s", path, strerror(errno));
        return -1;
    }

    while (rc == 0 && fgets(line, sizeof line, f) != NULL) {
        line_no++;

        // fgets stops when the buffer is full: no newline (and not at the
        // end of the file) means the line was cut off.
        if (strchr(line, '\n') == NULL && !feof(f)) {
            snprintf(err, errlen, "%s:%d: line is too long", path, line_no);
            rc = -1;
        } else if (parse_line(line, &tmp, reason, sizeof reason) != 0) {
            snprintf(err, errlen, "%s:%d: %s", path, line_no, reason);
            rc = -1;
        }
    }

    if (rc == 0 && ferror(f)) {
        snprintf(err, errlen, "%s: read error", path);
        rc = -1;
    }
    fclose(f);

    if (rc == 0)
        *t = tmp; // apply the file only if all of it was valid
    return rc;
}

int config_create_default(const char *path, const struct thresholds *t,
                          char *err, size_t errlen)
{
    FILE *f = fopen(path, "wx");
    if (f == NULL) {
        if (errno == EEXIST)
            return 0;
        snprintf(err, errlen, "%s: %s", path, strerror(errno));
        return -1;
    }

    fprintf(f, "high_temperature = %.10g\n"
               "high_humidity    = %.10g\n"
               "low_battery      = %d",
            t->high_temperature, t->high_humidity, t->low_battery);

    int failed = ferror(f);
    if (fclose(f) != 0)
        failed = 1;
    if (failed) {
        remove(path); // do not leave an unfinished file
        snprintf(err, errlen, "%s: could not create default configuration", path);
        return -1;
    }
    return 1;
}
