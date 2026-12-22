#ifndef CAN_BUS_H
#define CAN_BUS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* CAN Message Identifiers (must match Arduino ECU firmware) */
#define CAN_ID_THROTTLE     0x100u
#define CAN_ID_LAMBDA       0x101u
#define CAN_ID_RPM          0x102u
#define CAN_ID_GEAR         0x103u
#define CAN_ID_COOLANT      0x104u
#define CAN_ID_EXHAUST_TEMP 0x105u
#define CAN_ID_COMMAND      0x200u

typedef struct {
    int throttle;      /* 0-100 % */
    double lambda_val; /* 0.80-1.20 AFR */
    int rpm;           /* 0-9000 RPM */
    int gear;          /* 0 (Neutral) to 5 */
    int coolant;       /* signed deg C */
    int exhaust_temp;  /* signed deg C */
    int fuel;          /* 0-100 % (default MAX_FUEL) */
    int oil_level;     /* 0-100 % */
    bool updated;      /* true once at least one sensor frame has been decoded */
} CanSensorData;

typedef struct {
    int sock_fd;
    char iface[32];
} CanBus;

/* Initialize CanSensorData with repo defaults (fuel = 100, oil_level = 0). */
void can_sensor_data_init(CanSensorData *data);

/* Open a SocketCAN interface (e.g. "can0"). Returns true on success. */
bool can_bus_open(CanBus *bus, const char *iface);
void can_bus_close(CanBus *bus);

/* Poll and decode one pending CAN frame (non-blocking).
 * Returns 1 if a frame was processed, 0 if no frame available, -1 on error. */
int can_bus_poll(CanBus *bus, CanSensorData *data, uint8_t *out_cmd, bool *got_cmd);

/* Decode a raw CAN frame payload (usable in tests or custom transports). */
bool can_process_frame(uint32_t can_id, const uint8_t *payload, uint8_t dlc,
                       CanSensorData *data, uint8_t *out_cmd, bool *got_cmd);

/* Send a 1-byte command frame (CAN_ID_COMMAND) to the ECU. */
bool can_bus_send_command(CanBus *bus, uint8_t command_code);

/* Apply AMBIENT_TEMP_C and BAROMETRIC_PRESSURE_PA corrections to sensor data. */
void can_adjust_for_environment(CanSensorData *data);

/* Print sensor readings to stdout. */
void can_display_sensor_data(const CanSensorData *data);

/* Format CanSensorData as JSON matching frontend schema. */
int can_sensor_to_json(const CanSensorData *data, char *buf, int buf_size);

#ifdef __cplusplus
}
#endif

#endif /* CAN_BUS_H */
