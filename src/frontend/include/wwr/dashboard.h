#ifndef DASHBOARD_H
#define DASHBOARD_H

#include <SDL2/SDL.h>
#include <stdbool.h>
#include <stdint.h>

#include "wwr/cluster_widgets.h"
#include "config.h"
#include "wwr/telemetry.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    TrackClusterWidget cluster;

    bool is_calibrating;
    bool shift_flash_on;

    double rpm;
    double fuel;
    bool has_coolant;
    double coolant;
    bool has_exhaust_temp;
    double exhaust_temp;
    double lambda_val;
    char gear_display[16];

    /* Calibration timer (20 ms interval) */
    int calibration_phase;
    double calibration_value;
    int count;
    int cal_gear;
    uint32_t cal_accum_ms;

    /* Shift flash timer (120 ms interval) */
    uint32_t flash_accum_ms;
} Dashboard;

void dashboard_init(Dashboard *d, SDL_Renderer *renderer, const char *logo_path, bool auto_calibrate);
void dashboard_start_calibration(Dashboard *d);
void dashboard_update(Dashboard *d, uint32_t dt_ms);
void dashboard_update_telemetry(Dashboard *d, const TelemetryData *t);
void dashboard_reset(Dashboard *d);
void dashboard_render(Dashboard *d, SDL_Renderer *renderer);
void dashboard_destroy(Dashboard *d);

#ifdef __cplusplus
}
#endif

#endif /* DASHBOARD_H */
