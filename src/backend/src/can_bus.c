#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif

#include "wwr/can_bus.h"
#include "config.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __linux__
#include <fcntl.h>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

static uint16_t unpack_be_u16(const uint8_t *d)
{
    return (uint16_t)(((uint16_t)d[0] << 8) | (uint16_t)d[1]);
}

static int16_t unpack_be_i16(const uint8_t *d)
{
    return (int16_t)unpack_be_u16(d);
}

void can_sensor_data_init(CanSensorData *data)
{
    if (!data) return;
    memset(data, 0, sizeof(*data));
    data->fuel = MAX_FUEL;
}

bool can_bus_open(CanBus *bus, const char *iface)
{
    if (!bus) return false;
    memset(bus, 0, sizeof(*bus));
    bus->sock_fd = -1;
    snprintf(bus->iface, sizeof(bus->iface), "%s", (iface && iface[0]) ? iface : "can0");

#ifdef __linux__
    char sysfs_path[128];
    snprintf(sysfs_path, sizeof(sysfs_path), "/sys/class/net/%s", bus->iface);
    if (access(sysfs_path, F_OK) != 0) {
        fprintf(stderr, "Error: CAN interface '%s' not found.\n", bus->iface);
        fprintf(stderr, "Configure it with: sudo ip link set %s up type can bitrate 500000\n", bus->iface);
        return false;
    }

    int fd = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (fd < 0) {
        perror("socket(PF_CAN)");
        return false;
    }

    struct ifreq ifr;
    memset(&ifr, 0, sizeof(ifr));
    snprintf(ifr.ifr_name, sizeof(ifr.ifr_name), "%s", bus->iface);
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0) {
        perror("ioctl(SIOCGIFINDEX)");
        close(fd);
        return false;
    }

    struct sockaddr_can addr;
    memset(&addr, 0, sizeof(addr));
    addr.can_family = AF_CAN;
    addr.can_ifindex = ifr.ifr_ifindex;

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind(AF_CAN)");
        close(fd);
        return false;
    }

    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) {
        fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }

    bus->sock_fd = fd;
    printf("CAN bus communication initialized on %s. Waiting for data from ECU...\n", bus->iface);
    return true;
#else
    fprintf(stderr, "SocketCAN ('%s') is only supported on Linux (Raspberry Pi).\n", bus->iface);
    return false;
#endif
}

void can_bus_close(CanBus *bus)
{
    if (!bus) return;
#ifdef __linux__
    if (bus->sock_fd >= 0) {
        close(bus->sock_fd);
        bus->sock_fd = -1;
        printf("CAN Bus shut down.\n");
    }
#endif
}

bool can_process_frame(uint32_t can_id, const uint8_t *payload, uint8_t dlc,
                       CanSensorData *data, uint8_t *out_cmd, bool *got_cmd)
{
    if (got_cmd) *got_cmd = false;
    if (!payload || !data) return false;

    switch (can_id) {
    case CAN_ID_THROTTLE:
        if (dlc == 2) {
            data->throttle = (int)unpack_be_u16(payload);
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_LAMBDA:
        if (dlc == 2) {
            data->lambda_val = (double)unpack_be_u16(payload) / 100.0;
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_RPM:
        if (dlc == 2) {
            data->rpm = (int)unpack_be_u16(payload);
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_GEAR:
        if (dlc == 1) {
            data->gear = (int)payload[0];
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_COOLANT:
        if (dlc == 2) {
            data->coolant = (int)unpack_be_i16(payload);
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_EXHAUST_TEMP:
        if (dlc == 2) {
            data->exhaust_temp = (int)unpack_be_i16(payload);
            data->updated = true;
            return true;
        }
        break;
    case CAN_ID_COMMAND:
        if (dlc >= 1) {
            printf("Received Command from ECU: 0x%02x\n", payload[0]);
            if (out_cmd) *out_cmd = payload[0];
            if (got_cmd) *got_cmd = true;
            return true;
        }
        fprintf(stderr, "ERROR: Received command message with insufficient data length (%u bytes).\n", dlc);
        return true;
    default:
        break;
    }

    fprintf(stderr, "WARNING: Received unknown or malformed CAN message: ID=0x%03x, DLC=%u\n",
            can_id, dlc);
    return false;
}

int can_bus_poll(CanBus *bus, CanSensorData *data, uint8_t *out_cmd, bool *got_cmd)
{
    if (got_cmd) *got_cmd = false;
    if (!bus || bus->sock_fd < 0 || !data) return -1;

#ifdef __linux__
    struct can_frame frame;
    ssize_t nbytes = read(bus->sock_fd, &frame, sizeof(frame));
    if (nbytes < 0) {
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return 0;
        }
        perror("read(can)");
        return -1;
    }
    if ((size_t)nbytes < sizeof(struct can_frame)) {
        return 0;
    }

    uint32_t std_id = frame.can_id & CAN_SFF_MASK;
    bool ok = can_process_frame(std_id, frame.data, frame.can_dlc, data, out_cmd, got_cmd);
    return ok ? 1 : 0;
#else
    (void)out_cmd;
    return -1;
#endif
}

bool can_bus_send_command(CanBus *bus, uint8_t command_code)
{
    if (!bus || bus->sock_fd < 0) return false;

#ifdef __linux__
    struct can_frame frame;
    memset(&frame, 0, sizeof(frame));
    frame.can_id = CAN_ID_COMMAND;
    frame.can_dlc = 1;
    frame.data[0] = command_code;

    ssize_t sent = write(bus->sock_fd, &frame, sizeof(frame));
    if (sent != (ssize_t)sizeof(frame)) {
        perror("ERROR: CAN Send error");
        return false;
    }
    printf("INFO: Sent command 0x%02x to ECU.\n", command_code);
    return true;
#else
    (void)command_code;
    return false;
#endif
}

void can_adjust_for_environment(CanSensorData *data)
{
    if (!data) return;

    const char *ambient_str = getenv("AMBIENT_TEMP_C");
    if (ambient_str && ambient_str[0] != '\0') {
        char *endp = NULL;
        double ambient_temp_pi = strtod(ambient_str, &endp);
        if (endp == ambient_str || *endp != '\0') {
            fprintf(stderr, "WARNING: AMBIENT_TEMP_C environment variable is not a valid number.\n");
        } else if (ambient_temp_pi < 5.0) {
            data->coolant += 2;
        } else if (ambient_temp_pi > 40.0) {
            data->coolant -= 1;
        }
    }

    const char *pressure_str = getenv("BAROMETRIC_PRESSURE_PA");
    if (pressure_str && pressure_str[0] != '\0') {
        char *endp = NULL;
        double baro_pa = strtod(pressure_str, &endp);
        if (endp == pressure_str || *endp != '\0') {
            fprintf(stderr, "WARNING: BAROMETRIC_PRESSURE_PA environment variable is not a valid number.\n");
        } else if (baro_pa < 95000.0) {
            data->rpm = (int)((double)data->rpm * 0.98);
        } else if (baro_pa > 105000.0) {
            data->rpm = (int)((double)data->rpm * 1.01);
        }
    }
}

void can_display_sensor_data(const CanSensorData *data)
{
    if (!data) return;
    const char *gear_str = "Unknown";
    switch (data->gear) {
    case 0: gear_str = "Neutral"; break;
    case 1: gear_str = "1st"; break;
    case 2: gear_str = "2nd"; break;
    case 3: gear_str = "3rd"; break;
    case 4: gear_str = "4th"; break;
    case 5: gear_str = "5th"; break;
    default: break;
    }

    printf("\n--- Current Sensor Readings ---\n");
    printf("Throttle Position: %d %%\n", data->throttle);
    printf("Lambda Value: %.2f AFR\n", data->lambda_val);
    printf("Engine RPM: %d RPM\n", data->rpm);
    printf("Gear Position: %s\n", gear_str);
    printf("Coolant Temperature: %d C\n", data->coolant);
    printf("Exhaust Temperature: %d C\n", data->exhaust_temp);
    printf("Fuel Level: %d %%\n", data->fuel);
    printf("-----------------------------\n");
}

int can_sensor_to_json(const CanSensorData *data, char *buf, int buf_size)
{
    if (!data || !buf || buf_size <= 0) return 0;
    return snprintf(buf, (size_t)buf_size,
                    "{\"throttle\":%d,\"lambda\":%.2f,\"rpm\":%d,\"gear\":%d,"
                    "\"coolant\":%d,\"exhaust_temp\":%d,\"fuel\":%d,\"oil_level\":%d}",
                    data->throttle, data->lambda_val, data->rpm, data->gear,
                    data->coolant, data->exhaust_temp, data->fuel, data->oil_level);
}
