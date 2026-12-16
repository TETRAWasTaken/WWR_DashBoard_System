#include "wwr/config.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace wwr {

namespace {

std::string get_env_string(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return fallback;
    }
    return std::string(value);
}

int get_env_int(const char* name, int fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return fallback;
    }
    try {
        std::size_t idx = 0;
        int parsed = std::stoi(value, &idx);
        if (idx != std::string(value).size()) {
            std::cerr << "WARNING: " << name << " environment variable is not a valid integer.\n";
            return fallback;
        }
        return parsed;
    } catch (...) {
        std::cerr << "WARNING: " << name << " environment variable is not a valid integer.\n";
        return fallback;
    }
}

double get_env_double(const char* name, double fallback) {
    const char* value = std::getenv(name);
    if (value == nullptr || value[0] == '\0') {
        return fallback;
    }
    try {
        std::size_t idx = 0;
        double parsed = std::stod(value, &idx);
        if (idx != std::string(value).size()) {
            std::cerr << "WARNING: " << name << " environment variable is not a valid number.\n";
            return fallback;
        }
        return parsed;
    } catch (...) {
        std::cerr << "WARNING: " << name << " environment variable is not a valid number.\n";
        return fallback;
    }
}

}  // namespace

BackendConfig load_config_from_env() {
    BackendConfig cfg;
    cfg.can_interface = get_env_string("CAN_INTERFACE", cfg.can_interface);
    cfg.command_interval_sec = get_env_double("CAN_COMMAND_INTERVAL_SEC", cfg.command_interval_sec);

    cfg.mqtt.broker = get_env_string("MQTT_BROKER", cfg.mqtt.broker);
    cfg.mqtt.port = get_env_int("MQTT_PORT", cfg.mqtt.port);
    cfg.mqtt.topic = get_env_string("MQTT_TOPIC", cfg.mqtt.topic);
    cfg.mqtt.username = get_env_string("MQTT_USERNAME", "");
    cfg.mqtt.password = get_env_string("MQTT_PASSWORD", "");

    cfg.env.ambient_temp_c = get_env_double("AMBIENT_TEMP_C", cfg.env.ambient_temp_c);
    cfg.env.barometric_pressure_pa =
        get_env_double("BAROMETRIC_PRESSURE_PA", cfg.env.barometric_pressure_pa);
    return cfg;
}

}  // namespace wwr
