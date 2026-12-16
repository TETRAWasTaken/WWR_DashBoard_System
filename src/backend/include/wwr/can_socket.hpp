#pragma once

#include <cstdint>
#include <string>

#include "wwr/can_decoder.hpp"

namespace wwr {

/// RAII Linux SocketCAN wrapper for non-blocking CAN frame I/O.
class CanSocket {
public:
    CanSocket() = default;
    ~CanSocket();

    CanSocket(const CanSocket&) = delete;
    CanSocket& operator=(const CanSocket&) = delete;

    bool open(const std::string& interface_name, std::string& error_out);
    void close() noexcept;
    bool is_open() const noexcept { return fd_ >= 0; }

    /// Polls for up to timeout_ms and reads one CAN frame if available.
    bool recv_frame(CanFrame& frame_out, int timeout_ms);

    /// Sends a 1-byte command frame (kCanIdCommand) to the ECU.
    bool send_command(std::uint8_t command_code);

private:
    int fd_ = -1;
};

}  // namespace wwr
