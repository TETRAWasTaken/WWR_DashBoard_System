#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>

#include "wwr/can_decoder.hpp"
#include "wwr/config.hpp"
#include "wwr/telemetry.hpp"

namespace {

wwr::CanFrame make_u16_frame(std::uint32_t id, std::uint16_t value) {
    wwr::CanFrame f{};
    f.arbitration_id = id;
    f.dlc = 2;
    f.data[0] = static_cast<std::uint8_t>((value >> 8U) & 0xFFU);
    f.data[1] = static_cast<std::uint8_t>(value & 0xFFU);
    return f;
}

wwr::CanFrame make_i16_frame(std::uint32_t id, std::int16_t value) {
    return make_u16_frame(id, static_cast<std::uint16_t>(value));
}

struct CanTestSet {
    std::uint16_t throttle;
    std::uint16_t lambda_centi;
    std::uint16_t rpm;
    std::uint8_t gear;
    std::int16_t coolant;
    std::int16_t exhaust_temp;
};

constexpr std::array<CanTestSet, 5> kAscendingSets{{
    {15, 85, 2000, 1, 65, 350},
    {35, 92, 4000, 2, 75, 480},
    {55, 98, 6000, 3, 85, 600},
    {75, 104, 8500, 4, 92, 720},
    {95, 112, 11000, 5, 98, 850},
}};

void test_can_decoding() {
    wwr::CanDecoder decoder;

    for (const auto& tc : kAscendingSets) {
        assert(decoder.process_frame(make_u16_frame(wwr::kCanIdThrottle, tc.throttle)));
        assert(decoder.process_frame(make_u16_frame(wwr::kCanIdLambda, tc.lambda_centi)));
        assert(decoder.process_frame(make_u16_frame(wwr::kCanIdRpm, tc.rpm)));

        wwr::CanFrame gear_frame{};
        gear_frame.arbitration_id = wwr::kCanIdGear;
        gear_frame.dlc = 1;
        gear_frame.data[0] = tc.gear;
        assert(decoder.process_frame(gear_frame));

        assert(decoder.process_frame(make_i16_frame(wwr::kCanIdCoolant, tc.coolant)));
        assert(decoder.process_frame(make_i16_frame(wwr::kCanIdExhaustTemp, tc.exhaust_temp)));

        const wwr::TelemetryData& raw = decoder.raw_data();
        assert(raw.throttle == tc.throttle);
        assert(std::abs(raw.lambda - (static_cast<double>(tc.lambda_centi) / 100.0)) < 1e-6);
        assert(raw.rpm == tc.rpm);
        assert(raw.gear == tc.gear);
        assert(raw.coolant == tc.coolant);
        assert(raw.exhaust_temp == tc.exhaust_temp);
    }

    // Negative signed temperatures (-10 C coolant, -15 C exhaust)
    assert(decoder.process_frame(make_i16_frame(wwr::kCanIdCoolant, -10)));
    assert(decoder.process_frame(make_i16_frame(wwr::kCanIdExhaustTemp, -15)));
    assert(decoder.raw_data().coolant == -10);
    assert(decoder.raw_data().exhaust_temp == -15);

    // Malformed frame should return false and not mutate state
    wwr::CanFrame bad_frame{};
    bad_frame.arbitration_id = wwr::kCanIdRpm;
    bad_frame.dlc = 1;
    assert(!decoder.process_frame(bad_frame));
    assert(decoder.raw_data().rpm == kAscendingSets.back().rpm);
}

void test_environmental_calibration_non_cumulative() {
    wwr::EnvCalibrationConfig cold_high_alt;
    cold_high_alt.ambient_temp_c = 0.0;
    cold_high_alt.barometric_pressure_pa = 90000.0;

    for (const auto& tc : kAscendingSets) {
        wwr::TelemetryData raw;
        raw.rpm = tc.rpm;
        raw.coolant = tc.coolant;

        const wwr::TelemetryData adj1 = wwr::adjust_for_environment(raw, cold_high_alt);
        const wwr::TelemetryData adj2 = wwr::adjust_for_environment(raw, cold_high_alt);

        assert(adj1.coolant == tc.coolant + 2);
        assert(adj2.coolant == tc.coolant + 2);
        assert(adj1.rpm == static_cast<int>(tc.rpm * 0.98));
        assert(adj2.rpm == static_cast<int>(tc.rpm * 0.98));
        assert(raw.coolant == tc.coolant);
        assert(raw.rpm == tc.rpm);
    }
}

void test_json_serialization() {
    for (std::size_t i = 0; i < kAscendingSets.size(); ++i) {
        const auto& tc = kAscendingSets[i];
        wwr::TelemetryData data;
        data.throttle = tc.throttle;
        data.lambda = static_cast<double>(tc.lambda_centi) / 100.0;
        data.rpm = tc.rpm;
        data.gear = tc.gear;
        data.coolant = tc.coolant;
        data.exhaust_temp = tc.exhaust_temp;
        data.fuel = static_cast<int>(20 + i * 20);
        data.oil_level = static_cast<int>(15 + i * 20);

        std::ostringstream expected;
        expected.precision(2);
        expected << std::fixed
                 << "{\"throttle\":" << data.throttle
                 << ",\"lambda\":" << data.lambda
                 << ",\"rpm\":" << data.rpm
                 << ",\"gear\":" << data.gear
                 << ",\"coolant\":" << data.coolant
                 << ",\"exhaust_temp\":" << data.exhaust_temp
                 << ",\"fuel\":" << data.fuel
                 << ",\"oil_level\":" << data.oil_level << "}";

        assert(wwr::to_json(data) == expected.str());
    }
}

}  // namespace

int main() {
    test_can_decoding();
    test_environmental_calibration_non_cumulative();
    test_json_serialization();
    std::cout << "All wwr_backend_tests passed.\n";
    return 0;
}
