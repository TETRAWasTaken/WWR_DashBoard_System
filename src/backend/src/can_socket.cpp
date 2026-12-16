#include "wwr/can_socket.hpp"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <iomanip>
#include <iostream>

#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

namespace wwr {

CanSocket::~CanSocket() {
    close();
}

bool CanSocket::open(const std::string& interface_name, std::string& error_out) {
    close();

    const std::string sys_path = "/sys/class/net/" + interface_name;
    if (::access(sys_path.c_str(), F_OK) != 0) {
        error_out = "CAN interface '" + interface_name +
                    "' not found. Ensure it is configured and up (e.g., sudo ip link set " +
                    interface_name + " up type can bitrate 500000).";
        return false;
    }

    if (interface_name.size() >= IFNAMSIZ) {
        error_out = "CAN interface name too long: " + interface_name;
        return false;
    }

    const int sock = ::socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (sock < 0) {
        error_out = std::string("Failed to create SocketCAN socket: ") + std::strerror(errno);
        return false;
    }

    struct ifreq ifr {};
    std::strncpy(ifr.ifr_name, interface_name.c_str(), IFNAMSIZ - 1);
    if (::ioctl(sock, SIOCGIFINDEX, &ifr) < 0) {
        error_out = std::string("Failed to resolve CAN interface index: ") + std::strerror(errno);
        ::close(sock);
        return false;
    }

    struct ifreq flags_req {};
    std::strncpy(flags_req.ifr_name, interface_name.c_str(), IFNAMSIZ - 1);
    if (::ioctl(sock, SIOCGIFFLAGS, &flags_req) < 0) {
        error_out = std::string("Failed to query CAN interface flags: ") + std::strerror(errno);
        ::close(sock);
        return false;
    }
    if ((flags_req.ifr_flags & IFF_UP) == 0) {
        error_out = "CAN interface '" + interface_name +
                    "' is down. Bring it up first (e.g., sudo ip link set " +
                    interface_name + " up type can bitrate 500000).";
        ::close(sock);
        return false;
    }

    struct sockaddr_can addr {};
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;
    if (::bind(sock, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) < 0) {
        error_out = std::string("Failed to bind SocketCAN socket: ") + std::strerror(errno);
        ::close(sock);
        return false;
    }

    fd_ = sock;
    return true;
}

void CanSocket::close() noexcept {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
    }
}

bool CanSocket::recv_frame(CanFrame& frame_out, int timeout_ms) {
    if (fd_ < 0) {
        return false;
    }

    struct pollfd pfd {};
    pfd.fd = fd_;
    pfd.events = POLLIN;

    const int poll_rc = ::poll(&pfd, 1, timeout_ms);
    if (poll_rc <= 0 || (pfd.revents & POLLIN) == 0) {
        return false;
    }

    struct can_frame raw {};
    const ssize_t nbytes = ::read(fd_, &raw, sizeof(raw));
    if (nbytes != static_cast<ssize_t>(sizeof(raw))) {
        if (nbytes < 0 && errno != EAGAIN && errno != EINTR) {
            std::cerr << "ERROR: CAN read failed: " << std::strerror(errno) << "\n";
        }
        return false;
    }

    if ((raw.can_id & (CAN_ERR_FLAG | CAN_RTR_FLAG)) != 0) {
        return false;
    }

    const bool is_extended = (raw.can_id & CAN_EFF_FLAG) != 0;
    frame_out.arbitration_id =
        is_extended ? (raw.can_id & CAN_EFF_MASK) : (raw.can_id & CAN_SFF_MASK);
    frame_out.dlc = std::min<std::uint8_t>(raw.can_dlc, 8);
    frame_out.data.fill(0);
    std::copy_n(raw.data, frame_out.dlc, frame_out.data.begin());
    return true;
}

bool CanSocket::send_command(std::uint8_t command_code) {
    if (fd_ < 0) {
        return false;
    }

    struct can_frame raw {};
    raw.can_id = kCanIdCommand;
    raw.can_dlc = 1;
    raw.data[0] = command_code;

    const ssize_t nbytes = ::write(fd_, &raw, sizeof(raw));
    if (nbytes != static_cast<ssize_t>(sizeof(raw))) {
        std::cerr << "ERROR: CAN send error: " << std::strerror(errno) << "\n";
        return false;
    }

    std::cout << "INFO: Sent command 0x"
              << std::hex << std::setw(2) << std::setfill('0')
              << static_cast<int>(command_code) << std::dec << " to ECU.\n";
    return true;
}

}  // namespace wwr
