#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wwr/can_bus.h"
#include "config.h"
#include "wwr/mqtt_client.h"

static void encode_u16_be(uint16_t val, uint8_t out[2])
{
    out[0] = (uint8_t)((val >> 8) & 0xFFu);
    out[1] = (uint8_t)(val & 0xFFu);
}

static void encode_i16_be(int16_t val, uint8_t out[2])
{
    encode_u16_be((uint16_t)val, out);
}

typedef struct {
    uint16_t throttle;
    uint16_t lambda_centi;
    uint16_t rpm;
    uint8_t gear;
    int16_t coolant;
    int16_t exhaust_temp;
} CanTestSet;

static const CanTestSet k_sets[5] = {
    { 15,  85,  2000, 1, 65, 350 },
    { 35,  92,  4000, 2, 75, 480 },
    { 55,  98,  6000, 3, 85, 600 },
    { 75, 104,  8500, 4, 92, 720 },
    { 95, 112, 11000, 5, 98, 850 },
};

static void test_can_decoding(void)
{
    CanSensorData d;
    can_sensor_data_init(&d);
    uint8_t b[2];

    for (size_t i = 0; i < 5; ++i) {
        const CanTestSet *tc = &k_sets[i];

        encode_u16_be(tc->throttle, b);
        assert(can_process_frame(CAN_ID_THROTTLE, b, 2, &d, NULL, NULL));

        encode_u16_be(tc->lambda_centi, b);
        assert(can_process_frame(CAN_ID_LAMBDA, b, 2, &d, NULL, NULL));

        encode_u16_be(tc->rpm, b);
        assert(can_process_frame(CAN_ID_RPM, b, 2, &d, NULL, NULL));

        assert(can_process_frame(CAN_ID_GEAR, &tc->gear, 1, &d, NULL, NULL));

        encode_i16_be(tc->coolant, b);
        assert(can_process_frame(CAN_ID_COOLANT, b, 2, &d, NULL, NULL));

        encode_i16_be(tc->exhaust_temp, b);
        assert(can_process_frame(CAN_ID_EXHAUST_TEMP, b, 2, &d, NULL, NULL));

        assert(d.throttle == tc->throttle);
        assert(fabs(d.lambda_val - ((double)tc->lambda_centi / 100.0)) < 1e-6);
        assert(d.rpm == tc->rpm);
        assert(d.gear == tc->gear);
        assert(d.coolant == tc->coolant);
        assert(d.exhaust_temp == tc->exhaust_temp);
    }

    /* Negative signed temperatures (-10 C coolant, -15 C exhaust) */
    encode_i16_be(-10, b);
    assert(can_process_frame(CAN_ID_COOLANT, b, 2, &d, NULL, NULL));
    encode_i16_be(-15, b);
    assert(can_process_frame(CAN_ID_EXHAUST_TEMP, b, 2, &d, NULL, NULL));
    assert(d.coolant == -10);
    assert(d.exhaust_temp == -15);

    /* Malformed DLC / unknown arbitration ID must return false and preserve state */
    assert(!can_process_frame(CAN_ID_RPM, b, 1, &d, NULL, NULL));
    assert(!can_process_frame(0x7FFu, b, 2, &d, NULL, NULL));
    assert(d.rpm == k_sets[4].rpm);
}

static void test_environmental_calibration_non_cumulative(void)
{
#ifdef _WIN32
    _putenv_s("AMBIENT_TEMP_C", "0.0");
    _putenv_s("BAROMETRIC_PRESSURE_PA", "90000.0");
#else
    setenv("AMBIENT_TEMP_C", "0.0", 1);
    setenv("BAROMETRIC_PRESSURE_PA", "90000.0", 1);
#endif

    for (size_t i = 0; i < 5; ++i) {
        const CanTestSet *tc = &k_sets[i];
        CanSensorData raw;
        can_sensor_data_init(&raw);
        raw.rpm = tc->rpm;
        raw.coolant = tc->coolant;

        CanSensorData adj1 = raw;
        CanSensorData adj2 = raw;
        can_adjust_for_environment(&adj1);
        can_adjust_for_environment(&adj2);

        assert(adj1.coolant == tc->coolant + 2);
        assert(adj2.coolant == tc->coolant + 2);
        assert(adj1.rpm == (int)((double)tc->rpm * 0.98));
        assert(adj2.rpm == (int)((double)tc->rpm * 0.98));
        assert(raw.coolant == tc->coolant);
        assert(raw.rpm == tc->rpm);
    }

#ifdef _WIN32
    _putenv_s("AMBIENT_TEMP_C", "20.0");
    _putenv_s("BAROMETRIC_PRESSURE_PA", "101325.0");
#else
    setenv("AMBIENT_TEMP_C", "20.0", 1);
    setenv("BAROMETRIC_PRESSURE_PA", "101325.0", 1);
#endif
}

static void test_json_serialization(void)
{
    for (size_t i = 0; i < 5; ++i) {
        const CanTestSet *tc = &k_sets[i];
        CanSensorData data;
        can_sensor_data_init(&data);
        data.throttle = tc->throttle;
        data.lambda_val = (double)tc->lambda_centi / 100.0;
        data.rpm = tc->rpm;
        data.gear = tc->gear;
        data.coolant = tc->coolant;
        data.exhaust_temp = tc->exhaust_temp;
        data.fuel = (int)(20 + i * 20);
        data.oil_level = (int)(15 + i * 20);

        char actual[256];
        char expected[256];
        can_sensor_to_json(&data, actual, sizeof(actual));
        snprintf(expected, sizeof(expected),
                 "{\"throttle\":%d,\"lambda\":%.2f,\"rpm\":%d,\"gear\":%d,"
                 "\"coolant\":%d,\"exhaust_temp\":%d,\"fuel\":%d,\"oil_level\":%d}",
                 data.throttle, data.lambda_val, data.rpm, data.gear,
                 data.coolant, data.exhaust_temp, data.fuel, data.oil_level);

        assert(strcmp(actual, expected) == 0);
    }
}

int main(void)
{
    test_can_decoding();
    test_environmental_calibration_non_cumulative();
    test_json_serialization();
    printf("All wwr_backend_tests passed.\n");
    return 0;
}
