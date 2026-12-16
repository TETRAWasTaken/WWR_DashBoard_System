#pragma once

#include <string>

#include "wwr/config.hpp"

namespace wwr {

constexpr int kMaxFuel = 100;

struct TelemetryData {
    int throttle = 0;      // 0-100 %
    double lambda = 0.0;   // 0.80-1.20 AFR
    int rpm = 0;           // 0-9000 RPM
    int gear = 0;          // 0 (Neutral) to 5
    int coolant = 0;       // Celsius
    int exhaust_temp = 0;  // Celsius
    int fuel = kMaxFuel;   // 0-100 %
    int oil_level = 0;     // 0-100 %
};

/// Returns a calibrated copy of raw telemetry without mutating the source.
TelemetryData adjust_for_environment(
    const TelemetryData& raw,
    const EnvCalibrationConfig& env
);

/// Serializes telemetry fields to a JSON string matching the frontend schema.
std::string to_json(const TelemetryData& data);

/// Formats a human-readable diagnostic summary for stdout logging.
std::string format_sensor_summary(const TelemetryData& data);

}  // namespace wwr
