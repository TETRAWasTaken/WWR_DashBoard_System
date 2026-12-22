#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MQTT_DEFAULT_BROKER "localhost"
#define MQTT_DEFAULT_PORT   1883
#define MQTT_DEFAULT_TOPIC  "sensor/speeduino_data"
#define MQTT_RX_BUF_SIZE    4096

typedef void (*MqttMessageCallback)(const char *topic, const char *payload,
                                    int payload_len, void *user_data);

typedef struct {
    int sock_fd;
    bool connected;
    uint16_t next_packet_id;
    uint32_t last_ping_ms;
    uint8_t rx_buf[MQTT_RX_BUF_SIZE];
    int rx_len;
} MqttClient;

/* Connect to an MQTT 3.1.1 broker over TCP. username/password may be NULL. */
bool mqtt_client_connect(MqttClient *c, const char *host, int port,
                         const char *client_id, const char *username, const char *password);

/* Subscribe to a topic (QoS 0 or 1). */
bool mqtt_client_subscribe(MqttClient *c, const char *topic, int qos);

/* Publish a UTF-8/JSON payload to a topic (QoS 0 or 1). */
bool mqtt_client_publish(MqttClient *c, const char *topic, const char *payload, int qos);

/* Non-blocking poll for incoming messages and keepalive pings.
 * Returns number of PUBLISH messages dispatched, or -1 on disconnect/error. */
int mqtt_client_poll(MqttClient *c, uint32_t now_ms, MqttMessageCallback cb, void *user_data);

/* Gracefully disconnect and close socket. */
void mqtt_client_disconnect(MqttClient *c);

/* Helper to extract a numeric JSON field (e.g. "rpm": 8500 or "lambda": 0.98). */
bool json_extract_double(const char *json, const char *key, double *out_val);

/* Helper to extract a string JSON field (e.g. "gear": "N"). */
bool json_extract_string(const char *json, const char *key, char *out_buf, int buf_size);

#ifdef __cplusplus
}
#endif

#endif /* MQTT_CLIENT_H */
