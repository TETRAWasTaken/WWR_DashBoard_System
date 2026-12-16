#include "wwr/mqtt_distributor.hpp"

#include <iostream>
#include <utility>
#include <mosquitto.h>

namespace wwr {

MqttDistributor::MqttDistributor(MqttConfig config)
    : config_(std::move(config)) {}

MqttDistributor::~MqttDistributor() {
    close();
}

void MqttDistributor::on_connect_cb(struct mosquitto* /*mosq*/, void* userdata, int rc) {
    auto* self = static_cast<MqttDistributor*>(userdata);
    if (self == nullptr) {
        return;
    }
    if (rc == 0) {
        self->connected_.store(true);
        std::cout << "Connected to MQTT Broker\n";
    } else {
        self->connected_.store(false);
        std::cerr << "Failed to connect to MQTT Broker, return code " << rc << "\n";
    }
}

void MqttDistributor::on_disconnect_cb(struct mosquitto* /*mosq*/, void* userdata, int /*rc*/) {
    auto* self = static_cast<MqttDistributor*>(userdata);
    if (self != nullptr) {
        self->connected_.store(false);
    }
}

bool MqttDistributor::connect() {
    close();

    if (mosquitto_lib_init() != MOSQ_ERR_SUCCESS) {
        std::cerr << "Failed to initialize libmosquitto.\n";
        return false;
    }
    lib_initialized_ = true;

    mosq_ = mosquitto_new(config_.client_id.c_str(), true, this);
    if (mosq_ == nullptr) {
        std::cerr << "Failed to allocate mosquitto client instance.\n";
        close();
        return false;
    }

    mosquitto_connect_callback_set(mosq_, &MqttDistributor::on_connect_cb);
    mosquitto_disconnect_callback_set(mosq_, &MqttDistributor::on_disconnect_cb);

    if (!config_.username.empty() && !config_.password.empty()) {
        const int auth_rc = mosquitto_username_pw_set(
            mosq_, config_.username.c_str(), config_.password.c_str()
        );
        if (auth_rc != MOSQ_ERR_SUCCESS) {
            std::cerr << "Failed to set MQTT credentials: " << mosquitto_strerror(auth_rc) << "\n";
            close();
            return false;
        }
    }

    const int conn_rc = mosquitto_connect_async(mosq_, config_.broker.c_str(), config_.port, 60);
    if (conn_rc != MOSQ_ERR_SUCCESS) {
        std::cerr << "MQTT async connect failed: " << mosquitto_strerror(conn_rc) << "\n";
        close();
        return false;
    }

    const int loop_rc = mosquitto_loop_start(mosq_);
    if (loop_rc != MOSQ_ERR_SUCCESS) {
        std::cerr << "Failed to start mosquitto loop: " << mosquitto_strerror(loop_rc) << "\n";
        close();
        return false;
    }

    loop_started_ = true;
    return true;
}

bool MqttDistributor::distribute(const TelemetryData& data) {
    if (mosq_ == nullptr || !connected_.load()) {
        return false;
    }
    const std::string payload = to_json(data);
    const int rc = mosquitto_publish(
        mosq_,
        nullptr,
        config_.topic.c_str(),
        static_cast<int>(payload.size()),
        payload.data(),
        1,
        false
    );
    if (rc != MOSQ_ERR_SUCCESS) {
        if (rc != MOSQ_ERR_NO_CONN) {
            std::cerr << "Error publishing telemetry: " << mosquitto_strerror(rc) << "\n";
        }
        return false;
    }
    return true;
}

void MqttDistributor::close() noexcept {
    if (mosq_ != nullptr) {
        mosquitto_disconnect(mosq_);
        if (loop_started_) {
            mosquitto_loop_stop(mosq_, true);
            loop_started_ = false;
        }
        mosquitto_destroy(mosq_);
        mosq_ = nullptr;
    }
    connected_.store(false);
    if (lib_initialized_) {
        mosquitto_lib_cleanup();
        lib_initialized_ = false;
    }
}

}  // namespace wwr
