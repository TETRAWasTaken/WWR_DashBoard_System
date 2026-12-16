#pragma once

#include <string>

namespace wwr {

struct MqttConfig {
    std::string broker = "localhost";
    int port = 1883;
    std::string topic = "sensor/speeduino_data";
    std::string username;
    std::string password;
    std::string client_id = "RaspberryPiPublisher";
};

struct EnvCalibrationConfig {
    double ambient_temp_c = 20.0;
    double barometric_pressure_pa = 101325.0;
};

struct BackendConfig {
    std::string can_interface = "can0";
    double command_interval_sec = 0.0;  // 0 disables unsolicited periodic 0x200 frames
    MqttConfig mqtt;
    EnvCalibrationConfig env;
};

/// Loads backend configuration from environment variables with safe defaults.
BackendConfig load_config_from_env();

}  // namespace wwr
