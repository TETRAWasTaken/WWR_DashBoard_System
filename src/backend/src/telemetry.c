#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "wwr/telemetry.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

static void format_gear_int(int gear_num, char *out, size_t out_sz)
{
    if (gear_num <= 0) {
        snprintf(out, out_sz, "N");
    } else {
        snprintf(out, out_sz, "%d", gear_num);
    }
}

/* Matches sanitize_telemetry_payload + get_latest_message in telemetry_client.py */
static void on_mqtt_telemetry(const char *topic, const char *payload,
                              int payload_len, void *user_data)
{
    (void)topic;
    (void)payload_len;
    TelemetryContext *ctx = (TelemetryContext *)user_data;
    if (!ctx || !payload) return;

    TelemetryData *d = &ctx->latest_mqtt;
    double v = 0.0;
    bool any = false;

    if (json_extract_double(payload, "rpm", &v) && isfinite(v)) {
        d->has_rpm = true; d->rpm_raw = v; any = true;
    }
    if (json_extract_double(payload, "fuel", &v) && isfinite(v)) {
        d->has_fuel = true; d->fuel_pct = v; any = true;
    }
    if (json_extract_double(payload, "coolant", &v) && isfinite(v)) {
        d->has_coolant = true; d->coolant_c = v; any = true;
    }
    if (json_extract_double(payload, "exhaust_temp", &v) ||
        json_extract_double(payload, "exhaust", &v)) {
        d->has_exhaust_temp = true; d->exhaust_c = v; any = true;
    }
    if (json_extract_double(payload, "lambda", &v) && isfinite(v)) {
        d->has_lambda = true; d->lambda_val = v; any = true;
    }
    if (json_extract_double(payload, "throttle", &v) && isfinite(v)) {
        d->has_throttle = true; d->throttle = v; any = true;
    }
    if (json_extract_double(payload, "oil_level", &v) && isfinite(v)) {
        d->has_oil_level = true; d->oil_level = v; any = true;
    }

    char gstr[16];
    if (json_extract_string(payload, "gear", gstr, sizeof(gstr))) {
        d->has_gear = true;
        snprintf(d->gear, sizeof(d->gear), "%.*s", (int)(sizeof(d->gear) - 1), gstr);
        any = true;
    } else if (json_extract_double(payload, "gear", &v) && isfinite(v)) {
        d->has_gear = true;
        format_gear_int((int)llround(v), d->gear, sizeof(d->gear));
        any = true;
    }

    if (any) {
        d->valid = true;
        ctx->mqtt_dirty = true;
    }
}

void telemetry_init(TelemetryContext *ctx, const TelemetryConfig *cfg)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->udp_fd = -1;
    ctx->can_bus.sock_fd = -1;
    ctx->mqtt.sock_fd = -1;

    if (!cfg) {
        ctx->mode = TELEMETRY_MQTT;
        return;
    }

    ctx->mode = cfg->mode;
    can_sensor_data_init(&ctx->can_data);

    if (ctx->mode == TELEMETRY_CAN) {
        const char *iface = (cfg->can_iface && cfg->can_iface[0]) ? cfg->can_iface : "can0";
        snprintf(ctx->can_iface, sizeof(ctx->can_iface), "%s", iface);
        can_bus_open(&ctx->can_bus, ctx->can_iface);
    } else if (ctx->mode == TELEMETRY_MQTT) {
        const char *host = (cfg->mqtt_host && cfg->mqtt_host[0]) ? cfg->mqtt_host : MQTT_DEFAULT_BROKER;
        const char *topic = (cfg->mqtt_topic && cfg->mqtt_topic[0]) ? cfg->mqtt_topic : MQTT_DEFAULT_TOPIC;
        snprintf(ctx->mqtt_host, sizeof(ctx->mqtt_host), "%s", host);
        snprintf(ctx->mqtt_topic, sizeof(ctx->mqtt_topic), "%s", topic);
        ctx->mqtt_port = (cfg->mqtt_port > 0) ? cfg->mqtt_port : MQTT_DEFAULT_PORT;

        const char *user = getenv("MQTT_USERNAME");
        const char *pass = getenv("MQTT_PASSWORD");
        if (mqtt_client_connect(&ctx->mqtt, ctx->mqtt_host, ctx->mqtt_port,
                                "DashBoard",
                                (user && user[0]) ? user : NULL,
                                (pass && pass[0]) ? pass : NULL)) {
            mqtt_client_subscribe(&ctx->mqtt, ctx->mqtt_topic, 1);
        }
    } else if (ctx->mode == TELEMETRY_UDP) {
#ifndef _WIN32
        int udp_port = (cfg->udp_port > 0) ? cfg->udp_port : 5005;
        int fd = socket(AF_INET, SOCK_DGRAM, 0);
        if (fd >= 0) {
            int flags = fcntl(fd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(fd, F_SETFL, flags | O_NONBLOCK);
            }
            struct sockaddr_in addr;
            memset(&addr, 0, sizeof(addr));
            addr.sin_family = AF_INET;
            addr.sin_addr.s_addr = htonl(INADDR_ANY);
            addr.sin_port = htons((uint16_t)udp_port);
            if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
                ctx->udp_fd = fd;
            } else {
                close(fd);
            }
        }
#endif
    }
}

bool telemetry_poll(TelemetryContext *ctx, uint32_t dt_ms, TelemetryData *out)
{
    if (!ctx || !out) return false;
    ctx->elapsed_ms += dt_ms;

    if (ctx->mode == TELEMETRY_DEMO) {
        double t = (double)ctx->elapsed_ms / 1000.0;
        double cycle = fmod(t, 12.0);
        int gear_num = 1 + (int)(cycle / 2.4);
        if (gear_num < 1) gear_num = 1;
        if (gear_num > 5) gear_num = 5;
        double gear_phase = fmod(cycle, 2.4) / 2.4;

        memset(out, 0, sizeof(*out));
        out->valid = true;
        out->has_rpm = true;
        out->rpm_raw = 2200.0 + gear_phase * 6650.0; /* sweeps up past REDLINE & SHIFT_RPM */
        out->has_fuel = true;
        out->fuel_pct = 86.0 - fmod(t * 1.4, 76.0);
        out->has_coolant = true;
        out->coolant_c = 88.0 + 18.0 * fmax(0.0, sin(t * 0.35));
        out->has_exhaust_temp = true;
        out->exhaust_c = 420.0 + gear_phase * 460.0;
        out->has_lambda = true;
        out->lambda_val = 0.86 + 0.24 * gear_phase;
        out->has_gear = true;
        snprintf(out->gear, sizeof(out->gear), "%d", gear_num);
        return true;
    }

    if (ctx->mode == TELEMETRY_CAN) {
        bool any = false;
        for (int burst = 0; burst < 16; ++burst) {
            uint8_t cmd = 0;
            bool got_cmd = false;
            int rc = can_bus_poll(&ctx->can_bus, &ctx->can_data, &cmd, &got_cmd);
            if (rc > 0) {
                any = true;
            } else {
                break;
            }
        }
        if (any && ctx->can_data.updated) {
            CanSensorData adj = ctx->can_data;
            can_adjust_for_environment(&adj);
            memset(out, 0, sizeof(*out));
            out->valid = true;
            out->has_rpm = true;
            out->rpm_raw = (double)adj.rpm;
            out->has_coolant = true;
            out->coolant_c = (double)adj.coolant;
            out->has_exhaust_temp = true;
            out->exhaust_c = (double)adj.exhaust_temp;
            out->has_fuel = true;
            out->fuel_pct = (double)adj.fuel;
            out->has_lambda = true;
            out->lambda_val = adj.lambda_val;
            out->has_throttle = true;
            out->throttle = (double)adj.throttle;
            out->has_oil_level = true;
            out->oil_level = (double)adj.oil_level;
            out->has_gear = true;
            format_gear_int(adj.gear, out->gear, sizeof(out->gear));
            return true;
        }
        return false;
    }

    if (ctx->mode == TELEMETRY_MQTT) {
        /* Drain broker queue; emit latest message at ~50 ms cadence like main.py */
        if (ctx->mqtt.connected) {
            mqtt_client_poll(&ctx->mqtt, ctx->elapsed_ms, on_mqtt_telemetry, ctx);
        } else if (ctx->elapsed_ms - ctx->last_mqtt_retry_ms >= 5000) {
            ctx->last_mqtt_retry_ms = ctx->elapsed_ms;
            if (mqtt_client_connect(&ctx->mqtt, ctx->mqtt_host, ctx->mqtt_port,
                                    "DashBoard", NULL, NULL)) {
                mqtt_client_subscribe(&ctx->mqtt, ctx->mqtt_topic, 1);
            }
        }

        ctx->poll_accum_ms += dt_ms;
        if (ctx->poll_accum_ms >= 50 && ctx->mqtt_dirty) {
            ctx->poll_accum_ms = 0;
            *out = ctx->latest_mqtt;
            ctx->mqtt_dirty = false;
            memset(&ctx->latest_mqtt, 0, sizeof(ctx->latest_mqtt));
            return true;
        }
        if (ctx->elapsed_ms - ctx->last_mqtt_retry_ms >= 5000 && !ctx->mqtt.connected) {
            ctx->last_mqtt_retry_ms = ctx->elapsed_ms;
            const char *user = getenv("MQTT_USERNAME");
            const char *pass = getenv("MQTT_PASSWORD");
            if (mqtt_client_connect(&ctx->mqtt, ctx->mqtt_host, ctx->mqtt_port,
                                    "DashBoard",
                                    (user && user[0]) ? user : NULL,
                                    (pass && pass[0]) ? pass : NULL)) {
                mqtt_client_subscribe(&ctx->mqtt, ctx->mqtt_topic, 1);
            }
        }
        return false;
    }

#ifndef _WIN32
    if (ctx->udp_fd >= 0) {
        char buf[256];
        ssize_t n = recvfrom(ctx->udp_fd, buf, sizeof(buf) - 1, 0, NULL, NULL);
        if (n > 0) {
            buf[n] = '\0';
            double rpm = 0, fuel = 0, coolant = 0, exhaust = 0;
            char gear[16] = "N";
            if (sscanf(buf, "%lf,%lf,%lf,%lf,%15s", &rpm, &fuel, &coolant, &exhaust, gear) == 5) {
                memset(out, 0, sizeof(*out));
                out->valid = true;
                out->has_rpm = true;          out->rpm_raw = rpm;
                out->has_fuel = true;         out->fuel_pct = fuel;
                out->has_coolant = true;      out->coolant_c = coolant;
                out->has_exhaust_temp = true; out->exhaust_c = exhaust;
                out->has_gear = true;
                snprintf(out->gear, sizeof(out->gear), "%.*s",
                         (int)(sizeof(out->gear) - 1), gear);
                return true;
            }
        }
    }
#endif

    return false;
}

void telemetry_destroy(TelemetryContext *ctx)
{
    if (!ctx) return;
    if (ctx->mode == TELEMETRY_CAN) {
        can_bus_close(&ctx->can_bus);
    } else if (ctx->mode == TELEMETRY_MQTT) {
        mqtt_client_disconnect(&ctx->mqtt);
    }
#ifndef _WIN32
    if (ctx->udp_fd >= 0) {
        close(ctx->udp_fd);
        ctx->udp_fd = -1;
    }
#endif
}
