#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <mosquitto.h>

#include "app.h"
#include "log.h"
#include "mqtt_callbacks.h"

#define KEEPALIVE_SEC   60  
#define LOOP_TIMEOUT_MS 1000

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
    printf("Usage: %s [-H HOST] [-P PORT] [-o FILE] [-c FILE] [-h]\n"
           "\n"
           "  -H HOST   MQTT broker hostname or IP (default: %s)\n"
           "  -P PORT   MQTT broker port (default: %d)\n"
           "  -o FILE   Log received messages and alerts to FILE\n"
           "  -c FILE   Read alert thresholds from FILE\n"
           "  -h        Show this help and exit\n",
           prog, DEFAULT_HOST, DEFAULT_PORT);
}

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

static int parse_args(int argc, char **argv, struct config *cfg)
{
    int opt;

    while ((opt = getopt(argc, argv, "H:P:o:c:h")) != -1) {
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
        case 'c':
            cfg->thresholds_path = optarg;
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

/*
 * Waits before the next connection attempt, then doubles the delay for the
 * attempt after that (exponential back-off), up to RECONNECT_MAX_SEC.
 * Returns early if Ctrl+C is pressed: nanosleep() is interrupted by signals.
 */
static void wait_before_retry(struct app *app)
{
    unsigned int delay = app->reconnect_delay;
    struct timespec ts = { .tv_sec = delay, .tv_nsec = 0 };

    printf("Retrying in %u s (Ctrl+C to quit)\n", delay);
    fflush(stdout);
    nanosleep(&ts, NULL);

    app->reconnect_delay = delay * 2 > RECONNECT_MAX_SEC ? RECONNECT_MAX_SEC : delay * 2;
}

/* Errors that reconnecting cannot fix. */
static bool is_fatal(int rc)
{
    return rc == MOSQ_ERR_NOMEM || rc == MOSQ_ERR_INVAL;
}

/*
 * Keeps the client connected and processes network traffic until Ctrl+C.
 * Whenever the connection is down it reconnects, waiting longer after each
 * failed attempt. Returns 0 after Ctrl+C, -1 on an unrecoverable error.
 */
static int run_network_loop(struct mosquitto *mosq, struct app *app)
{
    const struct config *cfg = &app->cfg;
    bool connected = false;
    bool first_attempt = true;
    int rc;

    while (running) {
        if (!connected) {
            // mosquitto_connect() stores host/port/keepalive; afterwards
            // mosquitto_reconnect() reuses them.
            if (first_attempt) {
                printf("Connecting to %s:%d ...\n", cfg->host, cfg->port);
                rc = mosquitto_connect(mosq, cfg->host, cfg->port, KEEPALIVE_SEC);
                first_attempt = false;
            } else {
                printf("Reconnecting to %s:%d ...\n", cfg->host, cfg->port);
                rc = mosquitto_reconnect(mosq);
            }

            if (rc == MOSQ_ERR_SUCCESS) {
                // The TCP connection is open. The broker's answer (CONNACK)
                // arrives through mosquitto_loop() and on_connect().
                connected = true;
                continue;
            }
            fprintf(stderr, "Could not connect to %s:%d: %s\n",
                    cfg->host, cfg->port, mqtt_strerror(rc));
            if (is_fatal(rc))
                return -1;
            wait_before_retry(app);
            continue;
        }

        // Sends/receives whatever is pending and runs our callbacks,
        // waiting at most LOOP_TIMEOUT_MS.
        rc = mosquitto_loop(mosq, LOOP_TIMEOUT_MS, 1);
        if (rc == MOSQ_ERR_SUCCESS)
            continue;
        if (rc == MOSQ_ERR_ERRNO && errno == EINTR)
            continue; // select() was interrupted by a signal; loop re-checks `running`
        if (is_fatal(rc)) {
            fprintf(stderr, "Network loop failed: %s\n", mqtt_strerror(rc));
            return -1;
        }

        // Anything else means the connection is gone: broker stopped,
        // network down, keepalive timed out, connection refused...
        // on_disconnect() has already reported why.
        connected = false;
        wait_before_retry(app);
    }

    if (connected)
        mosquitto_disconnect(mosq);
    return 0;
}

int main(int argc, char **argv)
{
    struct app app = {
        //default broker settings
        .cfg = {
            .host = DEFAULT_HOST,
            .port = DEFAULT_PORT,
            .topic = DEFAULT_TOPIC,
            .log_path = NULL,
            .thresholds_path = NULL,
            .thresholds = {
                .high_temperature = HIGH_TEMPERATURE,
                .high_humidity = HIGH_HUMIDITY,
                .low_battery = LOW_BATTERY,
            },
        },
        .reconnect_delay = RECONNECT_MIN_SEC,
        .log = NULL,
    };
    struct config *cfg = &app.cfg;
    struct mosquitto *mosq = NULL;
    int exit_code = EXIT_FAILURE;

    int rc = parse_args(argc, argv, cfg);
    if (rc != 0)
        return rc > 0 ? EXIT_SUCCESS : EXIT_FAILURE;

    if (install_signal_handlers() != 0)
        return EXIT_FAILURE;

    if (cfg->thresholds_path != NULL) {
        char err[512];
        if (config_load_thresholds(cfg->thresholds_path, &cfg->thresholds, err, sizeof err) != 0) {
            fprintf(stderr, "Invalid configuration file: %s\n", err);
            return EXIT_FAILURE;
        }
    }
    printf("Alert thresholds: temperature > %.1f C, humidity > %.1f %%, battery < %d %%%s\n",
           cfg->thresholds.high_temperature, cfg->thresholds.high_humidity,
           cfg->thresholds.low_battery, cfg->thresholds_path != NULL ? "" : " (defaults)");

    if (cfg->log_path != NULL) {
        app.log = log_open(cfg->log_path);
        if (app.log == NULL) {
            fprintf(stderr, "Could not open log file '%s': %s\n", cfg->log_path, strerror(errno));
            return EXIT_FAILURE;
        }
        printf("Logging to %s\n", cfg->log_path);
    }

    device_table_init(&app.devices);
    mosquitto_lib_init();

    mosq = mosquitto_new(NULL, true, &app);
    if (mosq == NULL) {
        fprintf(stderr, "mosquitto_new failed: %s\n", strerror(errno));
        goto cleanup;
    }

    //set callbacks
    mqtt_register_callbacks(mosq);

    rc = run_network_loop(mosq, &app);
    printf("Shutting down...\n");
    exit_code = rc == 0 ? EXIT_SUCCESS : EXIT_FAILURE;

//program exit
cleanup:
    mosquitto_destroy(mosq);
    mosquitto_lib_cleanup();
    device_table_free(&app.devices);
    if (log_close(app.log) != 0) {
        fprintf(stderr, "Error while writing log file '%s'\n", cfg->log_path);
        exit_code = EXIT_FAILURE;
    }
    return exit_code;
}
