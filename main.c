#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mosquitto.h>

#include "config.h"
#include "mqtt_callbacks.h"

#define KEEPALIVE_SEC   60
#define LOOP_TIMEOUT_MS 1000 // max time mosquitto_loop() blocks waiting for traffic

/*
 * Set to 0 by the signal handler. volatile sig_atomic_t is the only kind of
 * variable that is safe to write from a signal handler and read elsewhere.
 */
static volatile sig_atomic_t running = 1;

static void handle_signal(int sig)
{
    (void)sig;
    running = 0; // only set a flag: the main loop does the actual shutdown
}

static int install_signal_handlers(void)
{
    struct sigaction sa;

    memset(&sa, 0, sizeof sa);
    sa.sa_handler = handle_signal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; // no SA_RESTART, so a blocking select() wakes up on Ctrl+C

    if (sigaction(SIGINT, &sa, NULL) != 0 || sigaction(SIGTERM, &sa, NULL) != 0) {
        perror("sigaction");
        return -1;
    }
    return 0;
}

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
        default:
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
/* ------------------------------------------------------------------------ */

int main(int argc, char **argv)
{
    //default broker settings
    struct config cfg = {
        .host = DEFAULT_HOST,
        .port = DEFAULT_PORT,
        .topic = DEFAULT_TOPIC,
        .log_path = NULL,
    };
    struct mosquitto *mosq = NULL;
    int exit_code = EXIT_FAILURE;

    int rc = parse_args(argc, argv, &cfg);
    if (rc != 0)
        return rc > 0 ? EXIT_SUCCESS : EXIT_FAILURE;

    if (install_signal_handlers() != 0)
        return EXIT_FAILURE;

    mosquitto_lib_init();

    // NULL id + clean session: the broker gives us a random client id and
    // forgets our subscriptions when we disconnect.
    // &cfg is "userdata": it is passed to every callback.
    mosq = mosquitto_new(NULL, true, &cfg);
    if (mosq == NULL) {
        fprintf(stderr, "mosquitto_new failed: %s\n", strerror(errno));
        goto cleanup;
    }

    //set callbacks
    mqtt_register_callbacks(mosq);

    printf("Connecting to %s:%d ...\n", cfg.host, cfg.port);

    rc = mosquitto_connect(mosq, cfg.host, cfg.port, KEEPALIVE_SEC);
    if (rc != MOSQ_ERR_SUCCESS) {
        fprintf(stderr, "Could not connect to %s:%d: %s\n", cfg.host, cfg.port, mqtt_strerror(rc));
        goto cleanup;
    }

    // Single-threaded network loop: each call sends/receives whatever is
    // pending and runs our callbacks, waiting at most LOOP_TIMEOUT_MS.
    while (running) {
        rc = mosquitto_loop(mosq, LOOP_TIMEOUT_MS, 1);
        if (rc == MOSQ_ERR_SUCCESS)
            continue;
        if (rc == MOSQ_ERR_ERRNO && errno == EINTR)
            continue; // select() was interrupted by a signal; loop re-checks `running`

        fprintf(stderr, "Network loop stopped: %s\n", mqtt_strerror(rc));
        break; // TODO (step 6): reconnect instead of giving up
    }

    printf("Shutting down...\n");
    mosquitto_disconnect(mosq);
    // still running here = we left the loop because of an error, not Ctrl+C
    exit_code = running ? EXIT_FAILURE : EXIT_SUCCESS;

cleanup:
    mosquitto_destroy(mosq); // safe to call with NULL
    mosquitto_lib_cleanup();
    return exit_code;
}
