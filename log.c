//Log file handling for received messages and alerts.

#include <string.h>
#include <time.h>

#include "log.h"

FILE *log_open(const char *path)
{
    FILE *f = fopen(path, "a");
    if (f == NULL)
        return NULL;
    setvbuf(f, NULL, _IOLBF, 0);
    return f;
}

int log_close(FILE *f)
{
    if (f == NULL)
        return 0;

    int failed = ferror(f); // remembers whether any earlier write failed
    if (fclose(f) != 0)     // in case fclose fails
        failed = 1;
    return failed ? -1 : 0;
}

static void write_time(FILE *f)
{
    char buf[32];
    struct tm tm;
    time_t now = time(NULL);

    if (localtime_r(&now, &tm) != NULL && strftime(buf, sizeof buf, "%Y-%m-%d %H:%M:%S", &tm) > 0)
        fputs(buf, f);
    else
        fputs("(unknown time)", f);
}


static void write_sanitized(FILE *f, const char *s, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)s[i];
        fputc(c < 0x20 || c == 0x7f ? '?' : c, f);
    }
}

static void write_line(FILE *f, const char *kind, const char *topic,
                       const char *text, size_t len)
{
    write_time(f);
    fprintf(f, " %-8s ", kind);
    write_sanitized(f, topic, strlen(topic));
    fputc(' ', f);
    write_sanitized(f, text, len);
    fputc('\n', f);
}

void log_received(FILE *f, const char *topic, const void *payload, int len)
{
    if (f != NULL)
        write_line(f, "RECEIVED", topic, payload != NULL ? payload : "",
                   payload != NULL && len > 0 ? (size_t)len : 0);
}

void log_rejected(FILE *f, const char *topic, const char *reason)
{
    if (f != NULL)
        write_line(f, "REJECTED", topic, reason, strlen(reason));
}

void log_alert(FILE *f, const char *topic, const char *json)
{
    if (f != NULL)
        write_line(f, "ALERT", topic, json, strlen(json));
}
