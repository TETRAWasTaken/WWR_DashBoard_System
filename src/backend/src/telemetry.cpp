#include "wwr/telemetry.hpp"

#include <cstdio>
#include <iomanip>
#include <sstream>

namespace wwr {

TelemetryData adjust_for_environment(
    const TelemetryData& raw,
    const EnvCalibrationConfig& env
) {
    TelemetryData adjusted = raw;

    if (env.ambient_temp_c < 5.0) {
        adjusted.coolant += 2;
    } else if (env.ambient_temp_c > 40.0) {
        adjusted.coolant -= 1;
    }

    if (env.barometric_pressure_pa < 95000.0) {
        adjusted.rpm = static_cast<int>(adjusted.rpm * 0.98);
    } else if (env.barometric_pressure_pa > 105000.0) {
        adjusted.rpm = static_cast<int>(adjusted.rpm * 1.01);
    }

    return adjusted;
}

std::string to_json(const TelemetryData& data) {
    char buf[256];
    const int written = std::snprintf(
        buf,
        sizeof(buf),
        "{\"throttle\":%d,\"lambda\":%.2f,\"rpm\":%d,\"gear\":%d,"
        "\"coolant\":%d,\"exhaust_temp\":%d,\"fuel\":%d,\"oil_level\":%d}",
        data.throttle,
        data.lambda,
        data.rpm,
        data.gear,
        data.coolant,
        data.exhaust_temp,
        data.fuel,
        data.oil_level
    );

    if (written < 0) {
        return "{}";
    }
    if (static_cast<std::size_t>(written) < sizeof(buf)) {
        return std::string(buf, static_cast<std::size_t>(written));
    }

    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "{\"throttle\":" << data.throttle
        << ",\"lambda\":" << data.lambda
        << ",\"rpm\":" << data.rpm
        << ",\"gear\":" << data.gear
        << ",\"coolant\":" << data.coolant
        << ",\"exhaust_temp\":" << data.exhaust_temp
        << ",\"fuel\":" << data.fuel
        << ",\"oil_level\":" << data.oil_level << "}";
    return oss.str();
}

std::string format_sensor_summary(const TelemetryData& data) {
    const char* gear_str = "Unknown";
    switch (data.gear) {
        case 0: gear_str = "Neutral"; break;
        case 1: gear_str = "1st"; break;
        case 2: gear_str = "2nd"; break;
        case 3: gear_str = "3rd"; break;
        case 4: gear_str = "4th"; break;
        case 5: gear_str = "5th"; break;
        default: break;
    }

    std::ostringstream oss;
    oss << "\n--- Current Sensor Readings ---\n"
        << std::fixed << std::setprecision(1)
        << "Throttle Position: " << static_cast<double>(data.throttle) << " %\n"
        << std::setprecision(2)
        << "Lambda Value: " << data.lambda << " AFR\n"
        << "Engine RPM: " << data.rpm << " RPM\n"
        << "Gear Position: " << gear_str << "\n"
        << std::setprecision(1)
        << "Coolant Temperature: " << static_cast<double>(data.coolant) << " C\n"
        << "Exhaust Temperature: " << static_cast<double>(data.exhaust_temp) << " C\n"
        << "-----------------------------";
    return oss.str();
}

}  // namespace wwr
