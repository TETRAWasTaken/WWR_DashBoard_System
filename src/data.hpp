#pragma once
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>

// CAN IDs. These MUST match the ECU code.
constexpr uint32_t CAN_ID_THROTTLE = 0x100;
constexpr uint32_t CAN_ID_LAMBDA   = 0x101;  // value x100
constexpr uint32_t CAN_ID_RPM      = 0x102;
constexpr uint32_t CAN_ID_GEAR     = 0x103;  // 1 byte, 0 = neutral
constexpr uint32_t CAN_ID_COOLANT  = 0x104;  // deg C
constexpr uint32_t CAN_ID_EXHAUST  = 0x105;  // deg C  (PLACEHOLDER: confirm with ECU)
constexpr uint32_t CAN_ID_FUEL     = 0x106;  // percent (PLACEHOLDER: confirm with ECU)

enum Signal { THROTTLE, LAMBDA, RPM, GEAR, COOLANT, EXHAUST, FUEL, SIGNAL_COUNT };

inline double now_s() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// A copy of the latest values. NAN means never received, or too old to trust.
struct Values {
    double v[SIGNAL_COUNT];
};

class Store {
public:
    void set(Signal s, double value) {
        std::lock_guard<std::mutex> lock(m_);
        value_[s] = value;
        time_[s] = now_s();
    }
    Values snapshot() {
        std::lock_guard<std::mutex> lock(m_);
        Values out;
        const double t = now_s();
        for (int i = 0; i < SIGNAL_COUNT; i++) {
            const double max_age = (i == COOLANT || i == EXHAUST || i == FUEL) ? 3.0 : 1.0;
            out.v[i] = (time_[i] > 0 && t - time_[i] <= max_age) ? value_[i] : NAN;
        }
        return out;
    }
private:
    std::mutex m_;
    double value_[SIGNAL_COUNT] = {};
    double time_[SIGNAL_COUNT] = {};
};
