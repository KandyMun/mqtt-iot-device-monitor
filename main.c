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


//Set to 0 by the signal handler. The main loop checks it and does the actual shutdown.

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
           "  -h        Show this help and exit\n"
           "\n"
           "Alert thresholds are read from %s in the current directory,\n"
           "which is created with the default values if it does not exist.\n",
           prog, DEFAULT_HOST, DEFAULT_PORT, CONF_PATH);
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
 * Sends DISCONNECT to the broker and keeps the network loop running until the
 * connection is closed, so the packet really goes out and on_disconnect()
 * runs. Network traffic and callbacks only happen inside mosquitto_loop(), so
 * without this the program could exit with the DISCONNECT still queued.
 * Gives up after about a second so a dead connection cannot block shutdown.
 */
static void disconnect_cleanly(struct mosquitto *mosq)
{
    if (mosquitto_disconnect(mosq) != MOSQ_ERR_SUCCESS)
        return; // already disconnected

    for (int i = 0; i < 10; i++) {
        int rc = mosquitto_loop(mosq, 100, 1);
        if (rc == MOSQ_ERR_ERRNO && errno == EINTR)
            continue; // interrupted by another signal; keep going
        if (rc != MOSQ_ERR_SUCCESS)
            break;    // MOSQ_ERR_NO_CONN: the connection is closed
    }
}

/*
 * Keeps the client connected and processes network traffic until interrupted.
 */
static int run_network_loop(struct mosquitto *mosq, struct app *app)
{
    const struct config *cfg = &app->cfg;
    bool connected = false;
    bool first_attempt = true;
    int rc; // return code from mosquitto functions

    while (running) {
        if (!connected) {
            if (first_attempt) {
                printf("Connecting to %s:%d ...\n", cfg->host, cfg->port);
                rc = mosquitto_connect(mosq, cfg->host, cfg->port, KEEPALIVE_SEC);
                first_attempt = false;
            } else {
                printf("Reconnecting to %s:%d ...\n", cfg->host, cfg->port);
                rc = mosquitto_reconnect(mosq);
            }

            if (rc == MOSQ_ERR_SUCCESS) {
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

        // Working loop, handling callbacks
        rc = mosquitto_loop(mosq, LOOP_TIMEOUT_MS, 1);
        if (rc == MOSQ_ERR_SUCCESS)
            continue;
        if (rc == MOSQ_ERR_ERRNO && errno == EINTR)
            continue; // select() was interrupted by a signal; loop re-checks `running`
        if (is_fatal(rc)) {
            fprintf(stderr, "Network loop failed: %s\n", mqtt_strerror(rc));
            return -1;
        }

        //Connection was lost
        connected = false;
        wait_before_retry(app);
    }

    if (connected)
        disconnect_cleanly(mosq);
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

    // Alert thresholds come from iot_monitor.conf in the current directory.
    char err[512];
    bool from_file = true;
    int created = config_create_default(CONF_PATH, &cfg->thresholds, err, sizeof err);

    if (created < 0) {
        fprintf(stderr, "Warning: could not create %s; using built-in default thresholds\n", err);
        from_file = false;
    } else if (created) {
        printf("Created default configuration file %s\n", CONF_PATH);
    }

    if (from_file && config_load_thresholds(CONF_PATH, &cfg->thresholds, err, sizeof err) != 0) {
        fprintf(stderr, "Invalid configuration file: %s\n", err);
        return EXIT_FAILURE;
    }
    printf("Alert thresholds: temperature > %.1f C, humidity > %.1f %%, battery < %d %% (%s)\n",
           cfg->thresholds.high_temperature, cfg->thresholds.high_humidity,
           cfg->thresholds.low_battery, from_file ? CONF_PATH : "built-in defaults");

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
