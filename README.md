# MQTT IoT Device Monitor

A command-line application in C that receives telemetry from IoT devices over MQTT.

It connects to a Mosquitto broker, subscribes to `iot/devices/+/telemetry`, parses and
validates each JSON message with cJSON, displays it, and publishes an alert to
`iot/devices/<device_id>/alert` if high temperature, high humidity or low battery are detected.
If the broker goes away it keeps retrying until it can reconnect.

## Contents

- [Features](#features)
- [Project structure](#project-structure)
- [Dependencies](#dependencies)
- [Building](#building)
- [Setting up Mosquitto](#setting-up-mosquitto)
- [Running](#running)
- [Configuring alert thresholds](#configuring-alert-thresholds)
- [MQTT topics and message formats](#mqtt-topics-and-message-formats)
- [How it works](#how-it-works)
- [Testing](#testing)
- [Known limitations](#known-limitations)

## Features

- Connects to any MQTT broker; host and port set with `-H` / `-P`.
- Subscribes to all devices with the wildcard topic `iot/devices/+/telemetry`.
- Asynchronous message handling through libmosquitto callbacks.
- JSON parsing and validation with cJSON; malformed or incomplete messages are
  rejected with a reason.
- Keeps the latest reading of every device, identified by its `device_id`.
- Alerts: `HIGH_TEMPERATURE`, `HIGH_HUMIDITY`, `LOW_BATTERY`,
  shown as a warning and published as JSON to the device's alert topic.
- Automatic reconnection with exponential back-off (1, 2, 4 … up to 30 s).
- Optional output log file (`-o FILE`) of every received message, rejected message and alert.
- Alert thresholds read from a configuration file (`iot_monitor.conf`), created with the
  default values if it does not exist.
- Graceful shutdown on Ctrl+C (SIGINT) or SIGTERM: disconnects, closes the log file
  and frees all memory.

## Project structure

| File | Purpose |
|---|---|
| `main.c` | Command-line arguments, signal handling, connect/reconnect loop, startup and cleanup |
| `mqtt_callbacks.c/.h` | libmosquitto callbacks: connect, subscribe, disconnect, message; publishing alerts |
| `telemetry.c/.h` | Parsing and validating telemetry JSON (cJSON); alert thresholds |
| `device.c/.h` | Table of known devices and their latest readings; display format |
| `alert.c/.h` | Threshold checks, warning text and alert JSON |
| `log.c/.h` | Optional log file (`-o`) |
| `app.h` | Program-wide state passed to every callback |
| `config.h/.c` | Default host, port and topics; loading thresholds from a configuration file |
| `iot_monitor.conf` | Threshold configuration file (generated with the defaults if missing) |
| `tests/` | Unit tests (`make test`) |
| `Makefile` | Build (`all`, `test`, `clean`) |

## Dependencies

| Dependency | Used for |
|---|---|
| C compiler (gcc or clang), `make`, `pkg-config` | Building |
| libmosquitto | MQTT client library |
| cJSON | JSON parsing and generation |
| Mosquitto broker and clients | Broker and testing |
| Python 3 | Running the telemetry simulator |

**Arch Linux**

```bash
sudo pacman -S --needed base-devel mosquitto cjson python
```

The `mosquitto` package contains the broker, the client library and the
`mosquitto_sub` / `mosquitto_pub` tools.

**Debian / Ubuntu**

```bash
sudo apt update
sudo apt install build-essential pkg-config libmosquitto-dev libcjson-dev \
                 mosquitto mosquitto-clients python3
```

## Building

```bash
git clone https://github.com/KandyMun/mqtt-iot-device-monitor.git
cd mqtt-iot-device-monitor
make            # builds ./iot_monitor
make test       # builds and runs the unit tests
make clean      # removes the binaries, object and dependency files
```

The code is compiled as C11 with `-Wall -Wextra -Werror`. Compiler and linker flags for libmosquitto and cJSON come from `pkg-config`.

## Setting up Mosquitto

Start the broker and start it:

```bash
sudo systemctl start mosquitto
```

Optionally, you can start the broker on boot:

```bash
sudo systemctl enable --now mosquitto
```

Check that it is running and listening on port 1883:

```bash
systemctl status mosquitto
ss -ltn | grep 1883
```

Instead of the service, the broker can also be run in a terminal with verbose output,
which shows every client that connects and every message it receives:

```bash
mosquitto -v
```

Quick check that publishing and subscribing work (two terminals):

```bash
mosquitto_sub -v -t 'test/#'               # terminal 1
mosquitto_pub -t test/hello -m 'hi'        # terminal 2 → terminal 1 prints "test/hello hi"
```

## Running

### 1. Starting the Python simulator

In the Python simulator script directory, set up a virtual environment, then activate it:
```bash
python3 -m venv venv
source venv/bin/activate
```
After activation, your terminal prompt should display (venv).

When inside the environment, install the paho-mqtt library:
```bash
pip install "paho-mqtt>=2.0"
```
Then run the script:
```bash
python mqtt_simulator.py
```

If you get an ErrorConnectionRefused error (Errno 111), that means the Mosquitto broker is not running [and needs to be started](#setting-up-mosquitto).

When the Mosquitto broker is running, the simulator publishes a reading for each simulated device every few seconds to
`iot/devices/<device_id>/telemetry`.

### 2. Starting

```text
Usage: ./iot_monitor [-H HOST] [-P PORT] [-o FILE] [-h]

  -H HOST   MQTT broker hostname or IP (default: localhost)
  -P PORT   MQTT broker port (default: 1883)
  -o FILE   Log received messages and alerts to FILE
  -h        Show this help and exit

Alert thresholds are read from iot_monitor.conf in the current directory,
which is created with the default values if it does not exist.
```

Examples:

```bash
./iot_monitor                                         # localhost:1883 by default
./iot_monitor -H localhost -P 1883
./iot_monitor -H 192.168.1.100 -P 1883 -o monitor.log
./iot_monitor -h
```

Press Ctrl+C to stop. Exit status is `0` after Ctrl+C and `1` after an invalid
argument, an invalid configuration file, a log file that cannot be opened or an
unrecoverable error.

### 3. Watching the alerts

```bash
mosquitto_sub -v -t 'iot/devices/+/alert'
```

`mosquitto_sub -v -t 'iot/devices/#'` shows all telemetry and alert traffic at once.

## Configuring alert thresholds

The alert thresholds are read at startup from `iot_monitor.conf` in the current
directory. If the file does not exist, it
is created with the default values:

```text
high_temperature = 30
high_humidity    = 80
low_battery      = 20
```

Edit the file and restart the monitor to change the thresholds. An existing file is
never overwritten. If the file cannot be created, a warning is printed and the built-in defaults are used.

The file has one `name = value` setting per line. Text after `#` is a comment, and
blank lines are ignored. Settings that are left out keep their default value. The
default config file looks like this:

```ini
high_temperature = 30
high_humidity    = 80
low_battery      = 20
```

| Setting | Default | Allowed values |
|---|---|---|
| `high_temperature` | 30.0 | Any number |
| `high_humidity` | 80.0 | Number from 0 to 100 |
| `low_battery` | 20 | Whole number from 0 to 100 |

The thresholds in use, and where they came from, are printed at startup:

```text
Alert thresholds: temperature > 35.0 C, humidity > 80.0 %, battery < 15 % (iot_monitor.conf)
```

If the file cannot be read or contains an unknown setting or an invalid value, the
program does not start and reports the problem, with the line number where it applies:

```text
Invalid configuration file: iot_monitor.conf:1: unknown setting 'high_temprature'
Invalid configuration file: iot_monitor.conf:3: low_battery must be a whole number between 0 and 100
```

## MQTT topics and message formats

| Topic | Direction | Content |
|---|---|---|
| `iot/devices/<device_id>/telemetry` | simulator → monitor | Telemetry reading |
| `iot/devices/<device_id>/alert` | monitor → broker | Alert raised for that device |

The monitor subscribes to `iot/devices/+/telemetry`; `+` matches exactly one topic
level, i.e. any device id. Messages use QoS 0.

### Telemetry message

```json
{
    "device_id": "sensor_01",
    "temperature": 24.5,
    "humidity": 56.2,
    "battery": 85,
    "timestamp": 1794301200
}
```

A message is accepted only if all of the following hold, otherwise it is rejected and
the reason is printed (and logged with `-o`):

| Field | Rule |
|---|---|
| (whole payload) | Valid JSON, and a JSON object |
| `device_id` | String, 1–63 characters, no `/`, `+` or `#`, equal to the id in the topic |
| `temperature` | Number (finite) |
| `humidity` | Number (finite) |
| `battery` | Whole number |
| `timestamp` | Number of Unix seconds from 0 up to year 2100; a fractional part is dropped |

Extra fields are ignored.

### Alert message

Published to `iot/devices/<device_id>/alert`:

```json
{"device_id":"sensor_01","alert":"LOW_BATTERY","value":15,"timestamp":1794301200}
```

| Alert | Condition (default threshold) |
|---|---|
| `HIGH_TEMPERATURE` | temperature > 30.0 °C |
| `HIGH_HUMIDITY` | humidity > 80.0 % |
| `LOW_BATTERY` | battery < 20 % |

`value` is the reading that crossed the threshold and `timestamp` is copied from the
telemetry message. One reading can raise several alerts. A value exactly at the
threshold raises none. The defaults are defined in `telemetry.h` and can be changed
with a [configuration file](#configuring-alert-thresholds).

### Console output

Each accepted message is shown as a block; the time in brackets is the message's
`timestamp` in local time. Warnings follow the reading they belong to.

```text
New device: sensor_02 (2 known)
[11:00:02] Device: sensor_02
Temperature: 31.2 C
Humidity: 42.1 %
Battery: 18 %
WARNING HIGH_TEMPERATURE: 31.2 C (above 30.0 C)
WARNING LOW_BATTERY: 18 % (below 20 %)
```

Rejected messages and connection problems are printed to standard error.

### Log file (`-o FILE`)

One line per event, appended to the file, with the local time it happened:

```text
2026-12-06 19:12:51 RECEIVED iot/devices/sensor_02/telemetry {"device_id":"sensor_02","temperature":31.2,...}
2026-12-06 19:12:51 ALERT    iot/devices/sensor_02/alert {"device_id":"sensor_02","alert":"HIGH_TEMPERATURE","value":31.2,"timestamp":1794301202}
2026-12-06 19:12:51 RECEIVED iot/devices/sensor_01/telemetry not json {{
2026-12-06 19:12:51 REJECTED iot/devices/sensor_01/telemetry invalid JSON (error at byte 0)
```

Control characters in payloads (such as newlines) are written as `?`, so every event
stays on one line.

## How it works

- **Single-threaded event loop.** `main.c` calls `mosquitto_loop()` repeatedly. Each
  call waits up to one second for network traffic, sends and receives MQTT packets and
  runs the callbacks in `mqtt_callbacks.c`. All network communication is done by
  libmosquitto; nothing in this program reads or writes sockets directly.
- **Subscribing in `on_connect`.** The subscription is made each time the broker
  accepts a connection, so it is renewed automatically after every reconnect. Whether
  the broker accepted it is checked in `on_subscribe`.
- **Reconnection.** When the connection is lost or cannot be made, the loop waits and
  calls `mosquitto_reconnect()`. The wait doubles after every failed attempt (1, 2, 4,
  8, 16, 30, 30 … seconds) and goes back to 1 s once the broker accepts the
  connection. The device table is kept across reconnects.
- **Signal handling.** The SIGINT/SIGTERM handler only sets a `volatile sig_atomic_t`
  flag. The main loop notices it, disconnects from the broker, and the cleanup code
  destroys the MQTT client, calls `mosquitto_lib_cleanup()`, frees the device table and
  closes the log file. Without `SA_RESTART`, Ctrl+C also cuts short any wait in
  progress, so the program stops immediately.
- **Memory.** Each parsed JSON tree is freed right after validation, and each alert
  JSON string right after publishing. The device table grows by doubling, up to 1000
  devices.

## Testing

### Unit tests

```bash
make test
```

The unit tests cover JSON parsing and telemetry validation: `telemetry_parse()` in
`telemetry.c`, which turns an incoming payload into a reading or rejects it, and
`alert_to_json()` in `alert.c`, which builds the alert payload. A running broker is not necessary as preset inputs are used.

The tests use no external framework: `tests/test.h` defines a few `CHECK` macros, and
`tests/test_main.c` runs both suites and counts the results. Every test prints `PASS`
or `FAIL` with the number of checks it made; above a `FAIL`, each failed check is
listed with its file, line and the actual and expected value. `make test` exits with
an error if any check failed.

```text
telemetry
  PASS  test_valid_message (6 checks)
  PASS  test_extra_fields_are_ignored (2 checks)
  ...
  PASS  test_output_untouched_on_failure (2 checks)
alert JSON
  PASS  test_alert_json (7 checks)
  PASS  test_alert_json_fractional_value (2 checks)
  PASS  test_alert_json_all_types (6 checks)

17 of 17 tests passed (88 checks, 0 failed)
ALL TESTS PASSED
```

A failing test looks like this:

```text
      check failed at tests/test_telemetry.c:21: parse(json, &t, err, sizeof err) is 0, expected -1
      check failed at tests/test_telemetry.c:22: "" does not contain "longer than"
  FAIL  test_device_id_length_limit (2 of 4 checks failed)
```

After compiling, the tests can be re-ran from the base directory using:

```bash
./tests/run_tests
```

| Suite | What is checked |
|---|---|
| telemetry | Valid messages; extra fields ignored; payloads without a terminating `\0`; fractional timestamps; invalid JSON, empty payloads and non-object roots; every missing field and wrong type; infinity; fractional and huge battery values; timestamp range; device id rules and length limit; the output is left untouched on failure |
| alert JSON | The payload matches the spec's example exactly; it is valid JSON with the right field types; fractional values; the name of every alert type |

### Setup

Use four terminals:

```bash
mosquitto -v                                  # 1: broker (or: sudo systemctl (start | enable) mosquitto)
./iot_monitor -o monitor.log                  # 2: monitor
mosquitto_sub -v -t 'iot/devices/+/alert'     # 3: watch published alerts
# 4: run the simulator, or send messages by hand with mosquitto_pub:
mosquitto_pub -t iot/devices/sensor_01/telemetry \
  -m '{"device_id":"sensor_01","temperature":24.5,"humidity":56.2,"battery":85,"timestamp":1794301200}'
```

### Scenarios and results

The results below were recorded on Linux with Mosquitto 2.0 and the monitor run as
`./iot_monitor -o monitor.log`, with messages sent by `mosquitto_pub`.

| # | Scenario | How to test | Result |
|---|---|---|---|
| 1 | Connect to a running broker | Start the broker, then `./iot_monitor` | `Connected to localhost:1883`, `Subscribed to iot/devices/+/telemetry` |
| 2 | Telemetry from multiple devices | Messages from `sensor_01`, `sensor_02`, `sensor_03`, then `sensor_01` again | Three devices added (`New device: … (3 known)`); the second `sensor_01` message updated the existing device |
| 3 | Parse and display JSON | Example telemetry message | Displayed as in [Console output](#console-output) |
| 4 | High temperature | `"temperature":31.2` | `WARNING HIGH_TEMPERATURE: 31.2 C (above 30.0 C)` |
| 5 | High humidity | `"humidity":86.5` | `WARNING HIGH_HUMIDITY: 86.5 % (above 80.0 %)` |
| 6 | Low battery | `"battery":18` | `WARNING LOW_BATTERY: 18 % (below 20 %)` |
| 7 | Alerts published to the right topics | `mosquitto_sub -v -t 'iot/devices/+/alert'` | Every alert received on `iot/devices/<id>/alert` with the expected JSON (see below) |
| 8 | Malformed JSON | Not JSON, missing field, wrong type, empty payload, id not matching the topic | Each rejected with a reason, program keeps running (see below) |
| 9 | Broker disconnection and reconnection | Stop the broker while the monitor runs, start it again after a few seconds | Loss detected, retries after 1, 2, 4 s, reconnected and re-subscribed; the next message and its alerts were processed normally |
| 10 | Graceful termination | Ctrl+C | `Disconnected from broker`, `Shutting down...`, exit status 0, log file complete |

Thresholds are strict: a reading of exactly 30.0 °C / 80.0 % / 20 % raises no alert
(also tested).

**Configuration file.** With `high_temperature = 35` and `low_battery = 15`, a reading
of 31.2 °C / 18 % raised no alerts, and 36 °C / 85 % / 14 % raised all three, also on the alert topic. Files with a
misspelled setting, a non-numeric value, humidity 150, a fractional battery
threshold, a line without `=`, a missing value or an over-long line were each refused
with the file name and line number.

**Default configuration file.** Started in an empty directory, the monitor created
`iot_monitor.conf` with the default values and used it; on the next start the existing
file was used and not overwritten, and edits to it took effect. In a directory without
write permission it printed `Warning: could not create iot_monitor.conf: Permission
denied; using built-in default thresholds` and ran with the defaults.

**Scenario 7: alerts received by `mosquitto_sub`**

```text
iot/devices/sensor_02/alert {"device_id":"sensor_02","alert":"HIGH_TEMPERATURE","value":31.2,"timestamp":1794301202}
iot/devices/sensor_02/alert {"device_id":"sensor_02","alert":"LOW_BATTERY","value":18,"timestamp":1794301202}
iot/devices/sensor_03/alert {"device_id":"sensor_03","alert":"HIGH_HUMIDITY","value":86.5,"timestamp":1794301203}
iot/devices/sensor_02/alert {"device_id":"sensor_02","alert":"HIGH_TEMPERATURE","value":30.4,"timestamp":1794301230}
iot/devices/sensor_02/alert {"device_id":"sensor_02","alert":"LOW_BATTERY","value":17,"timestamp":1794301230}
```

The last two were raised after the reconnect in scenario 9.

**Scenario 8: malformed messages**

```bash
mosquitto_pub -t iot/devices/sensor_01/telemetry -m 'not json {{'
mosquitto_pub -t iot/devices/sensor_01/telemetry -m '{"device_id":"sensor_01","temperature":24.5}'
mosquitto_pub -t iot/devices/sensor_01/telemetry -m '{"device_id":"sensor_01","temperature":"hot","humidity":50,"battery":80,"timestamp":1794301206}'
mosquitto_pub -t iot/devices/sensor_01/telemetry -n
mosquitto_pub -t iot/devices/sensor_01/telemetry -m '{"device_id":"sensor_02","temperature":20,"humidity":50,"battery":80,"timestamp":1794301207}'
```

```text
Rejected message on iot/devices/sensor_01/telemetry: invalid JSON (error at byte 0)
Rejected message on iot/devices/sensor_01/telemetry: missing field 'humidity'
Rejected message on iot/devices/sensor_01/telemetry: field 'temperature' is not a number
Rejected message on iot/devices/sensor_01/telemetry: invalid JSON
Rejected message on iot/devices/sensor_01/telemetry: device_id 'sensor_02' does not match topic
```

Also tested: an array instead of an object, `null` values, `1e999` (infinity), a
fractional battery value, a negative timestamp, a 70-character device id, a 100 KB
payload and random binary data. All were rejected without a crash.

**Scenario 9: broker stopped and restarted**

```text
Connection to broker lost: The connection was lost.
Retrying in 1 s (Ctrl+C to quit)
Reconnecting to localhost:1883 ...
Could not connect to localhost:1883: Connection refused
Retrying in 2 s (Ctrl+C to quit)
Reconnecting to localhost:1883 ...
Could not connect to localhost:1883: Connection refused
Retrying in 4 s (Ctrl+C to quit)
Reconnecting to localhost:1883 ...
Connected to localhost:1883
Subscribed to iot/devices/+/telemetry
```

Starting the monitor before the broker works the same way: it keeps retrying until the
broker is up.

**Scenario 10: Ctrl+C**

```text
^C
Disconnected from broker
Shutting down...
```
## Known limitations

- **Values are not checked for physical plausibility.** Temperature, humidity and
  battery values are not checked whether they are possible in the real world, meaning a battery
  level of −5 or humidity of 150% is accepted and only raises general alerts.
- **Alerts repeat.** An alert is raised and published for every message while the
  value stays past its threshold, not only when it first crosses it.
- **Messages sent during an outage are lost.** The client uses a clean session and
  QoS 0, so the broker does not keep messages for it while it is disconnected.
- **Silent network failures are detected slowly.** A stopped broker is noticed
  immediately, but a network that disappears without closing the connection is only
  detected by the MQTT keepalive.
- **Reconnection never gives up**, also when the host name is wrong. The program
  keeps retrying until it is interrupted manually.
- **A rejected subscription is only reported.** If the broker refuses the subscription
  (e.g. because of access rules), the program keeps running without receiving
  telemetry.
- **Out-of-order messages** overwrite newer data: the last message received wins,
  even if its timestamp is older.
- **Device table limit.** At most 1000 different device ids are tracked; messages from
  further devices are rejected.
- **Single-threaded.** While one message is being handled nothing else is processed.
- **Thresholds are read once at startup.** After editing the configuration file the
  program has to be restarted. They cannot be set per device.
