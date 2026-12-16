#pragma once

#include <array>
#include <cstdint>

#include "wwr/config.hpp"
#include "wwr/telemetry.hpp"

namespace wwr {

// CAN Message Identifiers (must match ECU firmware).
constexpr std::uint32_t kCanIdThrottle = 0x100;
constexpr std::uint32_t kCanIdLambda = 0x101;
constexpr std::uint32_t kCanIdRpm = 0x102;
constexpr std::uint32_t kCanIdGear = 0x103;
constexpr std::uint32_t kCanIdCoolant = 0x104;
constexpr std::uint32_t kCanIdExhaustTemp = 0x105;
constexpr std::uint32_t kCanIdCommand = 0x200;

struct CanFrame {
    std::uint32_t arbitration_id = 0;
    std::uint8_t dlc = 0;
    std::array<std::uint8_t, 8> data{};
};

/// Decodes incoming ECU CAN frames and holds the latest raw telemetry state.
class CanDecoder {
public:
    bool process_frame(const CanFrame& frame);

    const TelemetryData& raw_data() const noexcept { return raw_data_; }

    TelemetryData calibrated_data(const EnvCalibrationConfig& env) const {
        return adjust_for_environment(raw_data_, env);
    }

private:
    TelemetryData raw_data_;
};

}  // namespace wwr
