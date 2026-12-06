//Log file handling for received messages and alerts (-o FILE).

#ifndef LOG_H
#define LOG_H

#include <stdio.h>

FILE *log_open(const char *path);

int log_close(FILE *f);


void log_received(FILE *f, const char *topic, const void *payload, int len);

void log_rejected(FILE *f, const char *topic, const char *reason);

void log_alert(FILE *f, const char *topic, const char *json);

#endif
