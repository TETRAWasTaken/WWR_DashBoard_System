#include "wwr/dashboard.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static double clamp_d(double v, double lo, double hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static double round_to(double x, int digits)
{
    double p = pow(10.0, (double)digits);
    return round(x * p) / p;
}

static void sync_shift_flash_timer(Dashboard *d)
{
    bool should_flash = (!d->is_calibrating && d->rpm >= (double)REDLINE_RPM);
    if (should_flash) {
        if (!d->shift_flash_on && d->flash_accum_ms == 0) {
            d->shift_flash_on = true;
            track_cluster_set_shift_flash(&d->cluster, true);
        }
    } else {
        d->flash_accum_ms = 0;
        if (d->shift_flash_on) {
            d->shift_flash_on = false;
            track_cluster_set_shift_flash(&d->cluster, false);
        }
    }
}

static void push_cluster_state(Dashboard *d)
{
    track_cluster_set_state(
        &d->cluster,
        d->rpm,
        d->gear_display,
        d->has_coolant,
        d->coolant,
        d->has_exhaust_temp,
        d->exhaust_temp,
        d->fuel,
        d->lambda_val,
        (d->fuel < LOW_FUEL_THRESHOLD),
        d->is_calibrating
    );
    sync_shift_flash_timer(d);
}

void dashboard_init(Dashboard *d, SDL_Renderer *renderer, const char *logo_path, bool auto_calibrate)
{
    memset(d, 0, sizeof(*d));
    d->fuel = (double)MAX_FUEL;
    d->lambda_val = 1.0;
    snprintf(d->gear_display, sizeof(d->gear_display), "N");

    track_cluster_init(&d->cluster, renderer, logo_path);
    push_cluster_state(d);

    if (auto_calibrate) {
        dashboard_start_calibration(d);
    }
}

void dashboard_reset(Dashboard *d)
{
    d->rpm = 0.0;
    d->fuel = (double)MAX_FUEL;
    d->has_coolant = false;
    d->coolant = 0.0;
    d->has_exhaust_temp = false;
    d->exhaust_temp = 0.0;
    d->lambda_val = 1.0;
    snprintf(d->gear_display, sizeof(d->gear_display), "N");
    push_cluster_state(d);
}

void dashboard_start_calibration(Dashboard *d)
{
    d->is_calibrating = true;
    d->calibration_phase = 0;
    d->calibration_value = 0.0;
    d->count = 0;
    d->cal_gear = -1; /* "N" */
    d->cal_accum_ms = 0;
}

void dashboard_update_telemetry(Dashboard *d, const TelemetryData *t)
{
    if (!d || !t || !t->valid) return;

    if (t->has_rpm) {
        d->rpm = clamp_d(t->rpm_raw, 0.0, (double)MAX_RPM);
    }
    if (t->has_fuel) {
        d->fuel = clamp_d(t->fuel_pct, 0.0, (double)MAX_FUEL);
    }
    if (t->has_coolant) {
        d->has_coolant = true;
        d->coolant = t->coolant_c;
    }
    if (t->has_exhaust_temp) {
        d->has_exhaust_temp = true;
        d->exhaust_temp = t->exhaust_c;
    }
    if (t->has_lambda) {
        d->lambda_val = t->lambda_val;
    }
    if (t->has_gear) {
        /* Map integer gear "0" -> "N" (matches GEAR_LABELS) */
        if (strcmp(t->gear, "0") == 0) {
            snprintf(d->gear_display, sizeof(d->gear_display), "N");
        } else {
            snprintf(d->gear_display, sizeof(d->gear_display), "%.*s",
                     (int)(sizeof(d->gear_display) - 1), t->gear);
        }
    }

    push_cluster_state(d);
}

static void step_calibration(Dashboard *d)
{
    if (!d->is_calibrating) return;

    TelemetryData step;
    memset(&step, 0, sizeof(step));
    step.valid = true;
    step.has_rpm = true;
    step.has_fuel = true;
    step.has_coolant = true;
    step.has_exhaust_temp = true;
    step.has_lambda = true;
    step.has_gear = true;

    if (d->calibration_phase == 0) {
        d->calibration_value += 2.0;
        d->count += 1;
        if (d->count % 9 == 0) {
            int g = d->count / 9;
            d->cal_gear = (g > 5) ? 5 : g;
        }

        step.rpm_raw = round_to(d->calibration_value * (double)MAX_RPM / 100.0, 1);
        step.fuel_pct = round_to(d->calibration_value, 1);
        step.coolant_c = round_to(40.0 + d->calibration_value * 0.8, 1);
        step.exhaust_c = round_to(d->calibration_value * 9.0, 1);
        step.lambda_val = round_to(0.80 + d->calibration_value * 0.004, 2);
        if (d->cal_gear < 0) {
            snprintf(step.gear, sizeof(step.gear), "N");
        } else {
            snprintf(step.gear, sizeof(step.gear), "%d", d->cal_gear);
        }

        dashboard_update_telemetry(d, &step);

        if (d->calibration_value >= 100.0) {
            d->calibration_phase = 1;
        }
    } else {
        d->calibration_value -= 2.0;
        d->count = (d->count > 0) ? (d->count - 1) : 0;
        if (d->count % 9 == 0) {
            int g = d->count / 9;
            d->cal_gear = (g > 5) ? 5 : g;
        }

        step.rpm_raw = round_to(d->calibration_value * (double)MAX_RPM / 100.0, 1);
        step.fuel_pct = round_to(d->calibration_value, 1);
        step.coolant_c = round_to(40.0 + d->calibration_value * 0.8, 1);
        step.exhaust_c = round_to(d->calibration_value * 9.0, 1);
        step.lambda_val = round_to(0.80 + d->calibration_value * 0.004, 2);
        if (d->cal_gear < 0) {
            snprintf(step.gear, sizeof(step.gear), "N");
        } else {
            snprintf(step.gear, sizeof(step.gear), "%d", d->cal_gear);
        }

        dashboard_update_telemetry(d, &step);

        if (d->calibration_value <= 0.0) {
            d->is_calibrating = false;
            dashboard_reset(d);
        }
    }
}

void dashboard_update(Dashboard *d, uint32_t dt_ms)
{
    if (d->is_calibrating) {
        d->cal_accum_ms += dt_ms;
        while (d->cal_accum_ms >= 20 && d->is_calibrating) {
            d->cal_accum_ms -= 20;
            step_calibration(d);
        }
    }

    if (!d->is_calibrating && d->rpm >= (double)REDLINE_RPM) {
        d->flash_accum_ms += dt_ms;
        if (d->flash_accum_ms >= 120) {
            d->flash_accum_ms %= 120;
            d->shift_flash_on = !d->shift_flash_on;
            track_cluster_set_shift_flash(&d->cluster, d->shift_flash_on);
        }
    }
}

void dashboard_render(Dashboard *d, SDL_Renderer *renderer)
{
    track_cluster_render(&d->cluster, renderer);
}

void dashboard_destroy(Dashboard *d)
{
    track_cluster_destroy(&d->cluster);
}
