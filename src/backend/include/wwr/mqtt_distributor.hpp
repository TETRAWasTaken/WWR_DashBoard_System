#pragma once

#include <atomic>
#include <string>

#include "wwr/config.hpp"
#include "wwr/telemetry.hpp"

struct mosquitto;

namespace wwr {

/// Publishes JSON-serialized telemetry snapshots via libmosquitto.
class MqttDistributor {
public:
    explicit MqttDistributor(MqttConfig config);
    ~MqttDistributor();

    MqttDistributor(const MqttDistributor&) = delete;
    MqttDistributor& operator=(const MqttDistributor&) = delete;

    bool connect();
    void close() noexcept;
    bool distribute(const TelemetryData& data);
    bool is_connected() const noexcept { return connected_.load(); }

private:
    static void on_connect_cb(struct mosquitto* mosq, void* userdata, int rc);
    static void on_disconnect_cb(struct mosquitto* mosq, void* userdata, int rc);

    MqttConfig config_;
    struct mosquitto* mosq_ = nullptr;
    std::atomic<bool> connected_{false};
    bool loop_started_ = false;
    bool lib_initialized_ = false;
};

}  // namespace wwr
