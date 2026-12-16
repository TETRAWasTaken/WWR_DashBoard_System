#include "wwr/can_decoder.hpp"

#include <iomanip>
#include <iostream>

namespace wwr {

namespace {

std::uint16_t unpack_be_uint16(const std::array<std::uint8_t, 8>& data) {
    return static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(data[0]) << 8U) |
        static_cast<std::uint16_t>(data[1])
    );
}

std::int16_t unpack_be_int16(const std::array<std::uint8_t, 8>& data) {
    return static_cast<std::int16_t>(unpack_be_uint16(data));
}

}  // namespace

bool CanDecoder::process_frame(const CanFrame& frame) {
    switch (frame.arbitration_id) {
        case kCanIdThrottle:
            if (frame.dlc == 2) {
                raw_data_.throttle = static_cast<int>(unpack_be_uint16(frame.data));
                return true;
            }
            break;

        case kCanIdLambda:
            if (frame.dlc == 2) {
                raw_data_.lambda = static_cast<double>(unpack_be_uint16(frame.data)) / 100.0;
                return true;
            }
            break;

        case kCanIdRpm:
            if (frame.dlc == 2) {
                raw_data_.rpm = static_cast<int>(unpack_be_uint16(frame.data));
                return true;
            }
            break;

        case kCanIdGear:
            if (frame.dlc == 1) {
                raw_data_.gear = static_cast<int>(frame.data[0]);
                return true;
            }
            break;

        case kCanIdCoolant:
            if (frame.dlc == 2) {
                raw_data_.coolant = static_cast<int>(unpack_be_int16(frame.data));
                return true;
            }
            break;

        case kCanIdExhaustTemp:
            if (frame.dlc == 2) {
                raw_data_.exhaust_temp = static_cast<int>(unpack_be_int16(frame.data));
                return true;
            }
            break;

        case kCanIdCommand:
            if (frame.dlc >= 1) {
                std::cout << "Received Command from ECU: 0x"
                          << std::hex << std::setw(2) << std::setfill('0')
                          << static_cast<int>(frame.data[0]) << std::dec << "\n";
            } else {
                std::cerr << "ERROR: Received command message with insufficient data length ("
                          << static_cast<int>(frame.dlc) << " bytes).\n";
            }
            return true;

        default:
            break;
    }

    std::cerr << "WARNING: Received unknown or malformed CAN message: ID=0x"
              << std::hex << std::setw(3) << std::setfill('0') << frame.arbitration_id
              << ", DLC=" << std::dec << static_cast<int>(frame.dlc) << ", Data=";
    for (std::uint8_t i = 0; i < frame.dlc && i < frame.data.size(); ++i) {
        std::cerr << std::hex << std::setw(2) << std::setfill('0')
                  << static_cast<int>(frame.data[i]);
    }
    std::cerr << std::dec << "\n";
    return false;
}

}  // namespace wwr
