#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <iostream>
#include <string>

#include "wwr/can_decoder.hpp"
#include "wwr/can_socket.hpp"
#include "wwr/config.hpp"
#include "wwr/mqtt_distributor.hpp"
#include "wwr/telemetry.hpp"

namespace {

std::atomic<bool> g_running{true};

void handle_signal(int /*sig*/) {
    g_running.store(false);
}

}  // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::setvbuf(stderr, nullptr, _IOLBF, 0);
    std::cout << std::unitbuf;

    std::signal(SIGINT, handle_signal);
    std::signal(SIGTERM, handle_signal);

    std::cout << "Starting Raspberry Pi C++ backend (SocketCAN + libmosquitto). "
                 "Press Ctrl+C to exit.\n";

    const wwr::BackendConfig cfg = wwr::load_config_from_env();

    wwr::CanSocket can_socket;
    std::string can_error;
    if (!can_socket.open(cfg.can_interface, can_error)) {
        std::cerr << "Error initializing CAN bus: " << can_error << "\n";
        return 1;
    }
    std::cout << "CAN bus communication initialized on " << cfg.can_interface
              << ". Waiting for data from ECU...\n";

    wwr::MqttDistributor distributor(cfg.mqtt);
    if (!distributor.connect()) {
        std::cerr << "WARNING: Failed to initialize MQTT distributor; telemetry publishing disabled.\n";
    }

    wwr::CanDecoder decoder;

    using clock = std::chrono::steady_clock;
    constexpr auto kPublishInterval = std::chrono::milliseconds(100);
    constexpr auto kDisplayInterval = std::chrono::seconds(1);
    const bool send_periodic_command = cfg.command_interval_sec > 0.0;
    const auto command_interval = std::chrono::duration_cast<clock::duration>(
        std::chrono::duration<double>(send_periodic_command ? cfg.command_interval_sec : 1.0)
    );
    constexpr int kPollTimeoutMs = 10;

    auto last_publish_time = clock::now();
    auto last_display_time = clock::now();
    auto last_command_time = clock::now();

    while (g_running.load()) {
        wwr::CanFrame frame{};
        if (can_socket.recv_frame(frame, kPollTimeoutMs)) {
            decoder.process_frame(frame);
        }

        const auto now = clock::now();

        if (now - last_publish_time >= kPublishInterval) {
            distributor.distribute(decoder.calibrated_data(cfg.env));
            last_publish_time = now;
        }

        if (now - last_display_time >= kDisplayInterval) {
            std::cout << wwr::format_sensor_summary(decoder.calibrated_data(cfg.env)) << "\n";
            last_display_time = now;
        }

        if (send_periodic_command && (now - last_command_time >= command_interval)) {
            can_socket.send_command(0x01);
            last_command_time = now;
        }
    }

    std::cout << "\nStopping backend service...\n";
    distributor.close();
    can_socket.close();
    std::cout << "Backend shut down cleanly.\n";
    return 0;
}
