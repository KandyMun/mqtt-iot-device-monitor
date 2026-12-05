#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#define DEFAULT_HOST  "localhost"
#define DEFAULT_PORT  1883
#define DEFAULT_TOPIC "iot/devices/+/telemetry"

struct config {
    const char *host;
    int port;
    const char *topic;
    const char *log_path; // NULL = no log file
};

static void print_usage(const char *prog)
{
    printf("Usage: %s [-H HOST] [-P PORT] [-o FILE] [-h]\n"
           "\n"
           "  -H HOST   MQTT broker hostname or IP (default: %s)\n"
           "  -P PORT   MQTT broker port (default: %d)\n"
           "  -o FILE   Log received messages and alerts to FILE\n"
           "  -h        Show this help and exit\n",
           prog, DEFAULT_HOST, DEFAULT_PORT);
}

/* Converts a string to a port number. Returns 0 on success, -1 if invalid. */
static int parse_port(const char *s, int *out)
{
    char *end;
    long v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v < 1 || v > 65535)
        return -1;
    *out = (int)v;
    return 0;
}

/*
 * Fills cfg from argv.
 * Returns 0 to continue, 1 if the program should exit successfully (-h),
 * -1 on a usage error.
 */
static int parse_args(int argc, char **argv, struct config *cfg)
{
    int opt;

    while ((opt = getopt(argc, argv, "H:P:o:h")) != -1) {
        switch (opt) {
        case 'H':
            cfg->host = optarg;
            break;
        case 'P':
            if (parse_port(optarg, &cfg->port) != 0) {
                fprintf(stderr, "Invalid port: '%s' (expected 1-65535)\n", optarg);
                return -1;
            }
            break;
        case 'o':
            cfg->log_path = optarg;
            break;
        case 'h':
            print_usage(argv[0]);
            return 1;
        default: /* getopt already printed an error message */
            print_usage(argv[0]);
            return -1;
        }
    }

    if (optind < argc) {
        fprintf(stderr, "Unexpected argument: '%s'\n", argv[optind]);
        print_usage(argv[0]);
        return -1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    //default broker settings
    struct config cfg = {
        .host = DEFAULT_HOST,
        .port = DEFAULT_PORT,
        .topic = DEFAULT_TOPIC,
        .log_path = NULL,
    };

    int rc = parse_args(argc, argv, &cfg);
    if (rc != 0)
        return rc > 0 ? EXIT_SUCCESS : EXIT_FAILURE;

    printf("Broker: %s:%d\n", cfg.host, cfg.port);
    printf("Topic:  %s\n", cfg.topic);
    printf("Log:    %s\n", cfg.log_path ? cfg.log_path : "(none)");

    return EXIT_SUCCESS;
}
