/*
 * can_comm_main.c -- C conversion of Pi_CAN_Comm.py + wwr_backend (SocketCAN + MQTT)
 *
 * Reads ECU CAN frames from SocketCAN (can0), applies environmental corrections,
 * publishes JSON payloads every 100 ms to MQTT (topic "sensor/speeduino_data"),
 * logs readings every 1 s, and optionally sends diagnostic command 0x01 when
 * CAN_COMMAND_INTERVAL_SEC > 0.
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void sleep_ms(int ms) { Sleep((DWORD)ms); }
#else
#include <unistd.h>
static void sleep_ms(int ms)
{
    struct timespec ts = {
        .tv_sec = ms / 1000,
        .tv_nsec = (long)(ms % 1000) * 1000000L
    };
    nanosleep(&ts, NULL);
}
#endif

#include "wwr/can_bus.h"
#include "config.h"
#include "wwr/mqtt_client.h"

static volatile sig_atomic_t g_running = 1;

static void handle_sig(int sig)
{
    (void)sig;
    g_running = 0;
}

static double monotonic_sec(void)
{
#ifdef _WIN32
    return (double)GetTickCount64() / 1000.0;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}

int main(int argc, char *argv[])
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    signal(SIGINT, handle_sig);
    signal(SIGTERM, handle_sig);

    const char *env_iface = getenv("CAN_INTERFACE");
    const char *env_host = getenv("MQTT_BROKER");
    const char *env_port = getenv("MQTT_PORT");
    const char *env_topic = getenv("MQTT_TOPIC");
    const char *env_user = getenv("MQTT_USERNAME");
    const char *env_pass = getenv("MQTT_PASSWORD");
    const char *env_cmd_iv = getenv("CAN_COMMAND_INTERVAL_SEC");

    const char *can_iface = (env_iface && env_iface[0]) ? env_iface : "can0";
    const char *mqtt_host = (env_host && env_host[0]) ? env_host : MQTT_DEFAULT_BROKER;
    int mqtt_port = (env_port && env_port[0]) ? atoi(env_port) : MQTT_DEFAULT_PORT;
    const char *mqtt_topic = (env_topic && env_topic[0]) ? env_topic : MQTT_DEFAULT_TOPIC;
    const char *mqtt_user = (env_user && env_user[0]) ? env_user : NULL;
    const char *mqtt_pass = (env_pass && env_pass[0]) ? env_pass : NULL;
    double cmd_interval_sec = (env_cmd_iv && env_cmd_iv[0]) ? atof(env_cmd_iv) : 0.0;
    bool use_mqtt = true;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--iface") == 0 && i + 1 < argc) {
            can_iface = argv[++i];
        } else if (strcmp(argv[i], "--mqtt-host") == 0 && i + 1 < argc) {
            mqtt_host = argv[++i];
        } else if (strcmp(argv[i], "--mqtt-port") == 0 && i + 1 < argc) {
            mqtt_port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--mqtt-topic") == 0 && i + 1 < argc) {
            mqtt_topic = argv[++i];
        } else if (strcmp(argv[i], "--cmd-interval") == 0 && i + 1 < argc) {
            cmd_interval_sec = atof(argv[++i]);
        } else if (strcmp(argv[i], "--no-mqtt") == 0) {
            use_mqtt = false;
        }
    }

    printf("Starting Raspberry Pi CAN communication loop. Press Ctrl+C to exit.\n");
    printf("Checking CAN interface status...\n");

    CanBus bus;
    if (!can_bus_open(&bus, can_iface)) {
        return 1;
    }

    MqttClient mqtt;
    memset(&mqtt, 0, sizeof(mqtt));
    mqtt.sock_fd = -1;
    if (use_mqtt) {
        if (!mqtt_client_connect(&mqtt, mqtt_host, mqtt_port,
                                 "RaspberryPiPublisher", mqtt_user, mqtt_pass)) {
            fprintf(stderr, "Warning: Continuing without MQTT broker (will retry every 5s).\n");
        }
    }

    CanSensorData sensor_data;
    can_sensor_data_init(&sensor_data);

    double last_pub_time = monotonic_sec();
    double last_cmd_time = monotonic_sec();
    double last_disp_time = monotonic_sec();
    double last_mqtt_retry = monotonic_sec();

    while (g_running) {
        for (int burst = 0; burst < 16; ++burst) {
            uint8_t cmd_code = 0;
            bool got_cmd = false;
            if (can_bus_poll(&bus, &sensor_data, &cmd_code, &got_cmd) <= 0) {
                break;
            }
        }

        double now = monotonic_sec();

        if (use_mqtt) {
            if (mqtt.connected) {
                mqtt_client_poll(&mqtt, (uint32_t)(now * 1000.0), NULL, NULL);
                if (now - last_pub_time >= 0.1) {
                    CanSensorData adj = sensor_data;
                    can_adjust_for_environment(&adj);
                    char json[256];
                    can_sensor_to_json(&adj, json, sizeof(json));
                    mqtt_client_publish(&mqtt, mqtt_topic, json, 1);
                    last_pub_time = now;
                }
            } else if (now - last_mqtt_retry >= 5.0) {
                mqtt_client_connect(&mqtt, mqtt_host, mqtt_port,
                                    "RaspberryPiPublisher", mqtt_user, mqtt_pass);
                last_mqtt_retry = now;
            }
        }

        if (now - last_disp_time >= 1.0) {
            CanSensorData adj = sensor_data;
            can_adjust_for_environment(&adj);
            can_display_sensor_data(&adj);
            last_disp_time = now;
        }

        if (cmd_interval_sec > 0.0 && (now - last_cmd_time >= cmd_interval_sec)) {
            can_bus_send_command(&bus, 0x01);
            last_cmd_time = now;
        }

        sleep_ms(5);
    }

    printf("\nStopping CAN communication.\n");
    mqtt_client_disconnect(&mqtt);
    can_bus_close(&bus);
    return 0;
}
