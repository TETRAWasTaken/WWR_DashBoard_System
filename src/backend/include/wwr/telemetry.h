#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>

#include "wwr/can_bus.h"
#include "config.h"
#include "wwr/mqtt_client.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TELEMETRY_MQTT = 0,
    TELEMETRY_DEMO = 1,
    TELEMETRY_CAN  = 2,
    TELEMETRY_UDP  = 3
} TelemetryMode;

typedef struct {
    bool valid;
    bool has_rpm;
    double rpm_raw;
    bool has_fuel;
    double fuel_pct;
    bool has_coolant;
    double coolant_c;
    bool has_exhaust_temp;
    double exhaust_c;
    bool has_lambda;
    double lambda_val;
    bool has_throttle;
    double throttle;
    bool has_oil_level;
    double oil_level;
    bool has_gear;
    char gear[16];
} TelemetryData;

typedef struct {
    TelemetryMode mode;
    uint32_t elapsed_ms;
    uint32_t poll_accum_ms;
    int udp_fd;

    CanBus can_bus;
    CanSensorData can_data;
    char can_iface[32];

    MqttClient mqtt;
    char mqtt_host[128];
    int mqtt_port;
    char mqtt_topic[128];
    uint32_t last_mqtt_retry_ms;
    TelemetryData latest_mqtt;
    bool mqtt_dirty;
} TelemetryContext;

typedef struct {
    TelemetryMode mode;
    int udp_port;
    const char *can_iface;
    const char *mqtt_host;
    int mqtt_port;
    const char *mqtt_topic;
} TelemetryConfig;

void telemetry_init(TelemetryContext *ctx, const TelemetryConfig *cfg);
bool telemetry_poll(TelemetryContext *ctx, uint32_t dt_ms, TelemetryData *out);
void telemetry_destroy(TelemetryContext *ctx);

#ifdef __cplusplus
}
#endif

#endif /* TELEMETRY_H */
