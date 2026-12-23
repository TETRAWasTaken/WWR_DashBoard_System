#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "wwr/mqtt_client.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
static bool g_wsa_inited = false;
static void ensure_wsa(void)
{
    if (!g_wsa_inited) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
            g_wsa_inited = true;
        }
    }
}
static void close_sock(int fd) { closesocket((SOCKET)fd); }
static bool set_nonblocking(int fd, bool nb)
{
    u_long mode = nb ? 1UL : 0UL;
    return ioctlsocket((SOCKET)fd, FIONBIO, &mode) == 0;
}
static bool would_block(void)
{
    int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK;
}
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
static void ensure_wsa(void) {}
static void close_sock(int fd) { close(fd); }
static bool set_nonblocking(int fd, bool nb)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return fcntl(fd, F_SETFL, nb ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK)) == 0;
}
static bool would_block(void)
{
    return errno == EAGAIN || errno == EWOULDBLOCK;
}
#endif

static int send_all(int fd, const uint8_t *buf, int len)
{
    int sent = 0;
    while (sent < len) {
        int n = (int)send(fd, (const char *)(buf + sent), len - sent, 0);
        if (n <= 0) {
            if (n < 0 && would_block()) continue;
            return -1;
        }
        sent += n;
    }
    return sent;
}

static int encode_rem_len(uint8_t *out, int len)
{
    int idx = 0;
    do {
        uint8_t b = (uint8_t)(len % 128);
        len /= 128;
        if (len > 0) b |= 0x80;
        out[idx++] = b;
    } while (len > 0);
    return idx;
}

static int write_utf8_str(uint8_t *dst, const char *s)
{
    uint16_t slen = s ? (uint16_t)strlen(s) : 0;
    dst[0] = (uint8_t)(slen >> 8);
    dst[1] = (uint8_t)(slen & 0xFF);
    if (slen > 0) {
        memcpy(dst + 2, s, slen);
    }
    return 2 + (int)slen;
}

bool mqtt_client_connect(MqttClient *c, const char *host, int port,
                         const char *client_id, const char *username, const char *password)
{
    if (!c) return false;
    memset(c, 0, sizeof(*c));
    c->sock_fd = -1;
    c->next_packet_id = 1;

    ensure_wsa();

    const char *target_host = (host && host[0]) ? host : MQTT_DEFAULT_BROKER;
    int target_port = (port > 0) ? port : MQTT_DEFAULT_PORT;
    const char *cid = (client_id && client_id[0]) ? client_id : "fs_c_client";

    char port_str[16];
    snprintf(port_str, sizeof(port_str), "%d", target_port);

    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    if (getaddrinfo(target_host, port_str, &hints, &res) != 0 || !res) {
        fprintf(stderr, "MQTT: Failed to resolve host '%s'\n", target_host);
        return false;
    }

    int fd = -1;
    for (struct addrinfo *p = res; p != NULL; p = p->ai_next) {
        fd = (int)socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;
#ifdef _WIN32
        DWORD tv = 2000;
        setsockopt((SOCKET)fd, SOL_SOCKET, SO_RCVTIMEO, (const char *)&tv, sizeof(tv));
        setsockopt((SOCKET)fd, SOL_SOCKET, SO_SNDTIMEO, (const char *)&tv, sizeof(tv));
#else
        struct timeval tv = { .tv_sec = 2, .tv_usec = 0 };
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
#endif
        if (connect(fd, p->ai_addr, (socklen_t)p->ai_addrlen) == 0) {
            break;
        }
        close_sock(fd);
        fd = -1;
    }
    freeaddrinfo(res);

    if (fd < 0) {
        fprintf(stderr, "MQTT: Connection failed to %s:%d\n", target_host, target_port);
        return false;
    }

    /* Build MQTT 3.1.1 CONNECT packet */
    uint8_t body[1024];
    int blen = 0;

    /* Protocol Name "MQTT" + Level 4 */
    blen += write_utf8_str(body + blen, "MQTT");
    body[blen++] = 0x04;

    uint8_t flags = 0x02; /* Clean Session */
    if (username && username[0]) flags |= 0x80;
    if (password && password[0]) flags |= 0x40;
    body[blen++] = flags;

    /* Keep Alive = 60 seconds */
    body[blen++] = 0x00;
    body[blen++] = 0x3C;

    /* Payload: client_id, optional username, optional password */
    blen += write_utf8_str(body + blen, cid);
    if (username && username[0]) blen += write_utf8_str(body + blen, username);
    if (password && password[0]) blen += write_utf8_str(body + blen, password);

    uint8_t pkt[1040];
    int hlen = 0;
    pkt[hlen++] = 0x10; /* CONNECT */
    hlen += encode_rem_len(pkt + hlen, blen);
    memcpy(pkt + hlen, body, (size_t)blen);

    if (send_all(fd, pkt, hlen + blen) < 0) {
        close_sock(fd);
        return false;
    }

    /* Wait for CONNACK (4 bytes: 0x20 0x02 flags rc) */
    uint8_t ack[4];
    int got = 0;
    while (got < 4) {
        int n = (int)recv(fd, (char *)(ack + got), 4 - got, 0);
        if (n <= 0) {
            close_sock(fd);
            fprintf(stderr, "MQTT: Failed waiting for CONNACK\n");
            return false;
        }
        got += n;
    }

    if (ack[0] != 0x20 || ack[1] != 0x02 || ack[3] != 0) {
        fprintf(stderr, "MQTT: Broker rejected connection (rc=%u)\n", ack[3]);
        close_sock(fd);
        return false;
    }

    set_nonblocking(fd, true);
    c->sock_fd = fd;
    c->connected = true;
    printf("Connected to MQTT Broker (%s:%d)\n", target_host, target_port);
    return true;
}

bool mqtt_client_subscribe(MqttClient *c, const char *topic, int qos)
{
    if (!c || !c->connected || !topic || topic[0] == '\0') return false;

    uint8_t body[512];
    int blen = 0;
    uint16_t pid = c->next_packet_id++;
    if (c->next_packet_id == 0) c->next_packet_id = 1;

    body[blen++] = (uint8_t)(pid >> 8);
    body[blen++] = (uint8_t)(pid & 0xFF);
    blen += write_utf8_str(body + blen, topic);
    body[blen++] = (uint8_t)(qos > 0 ? 1 : 0);

    uint8_t pkt[520];
    int hlen = 0;
    pkt[hlen++] = 0x82; /* SUBSCRIBE */
    hlen += encode_rem_len(pkt + hlen, blen);
    memcpy(pkt + hlen, body, (size_t)blen);

    if (send_all(c->sock_fd, pkt, hlen + blen) < 0) {
        return false;
    }
    printf("Subscribed to %s\n", topic);
    return true;
}

bool mqtt_client_publish(MqttClient *c, const char *topic, const char *payload, int qos)
{
    if (!c || !c->connected || !topic || !payload) return false;

    int plen = (int)strlen(payload);
    if (plen > 3500) return false;

    uint8_t body[4096];
    int blen = 0;
    blen += write_utf8_str(body + blen, topic);

    if (qos > 0) {
        uint16_t pid = c->next_packet_id++;
        if (c->next_packet_id == 0) c->next_packet_id = 1;
        body[blen++] = (uint8_t)(pid >> 8);
        body[blen++] = (uint8_t)(pid & 0xFF);
    }

    memcpy(body + blen, payload, (size_t)plen);
    blen += plen;

    uint8_t pkt[4112];
    int hlen = 0;
    pkt[hlen++] = (uint8_t)(0x30 | ((qos > 0 ? 1 : 0) << 1));
    hlen += encode_rem_len(pkt + hlen, blen);
    memcpy(pkt + hlen, body, (size_t)blen);

    if (send_all(c->sock_fd, pkt, hlen + blen) < 0) {
        c->connected = false;
        return false;
    }
    return true;
}

static bool decode_rem_len(const uint8_t *buf, int avail, int *out_rem_len, int *out_hdr_bytes)
{
    int multiplier = 1;
    int value = 0;
    int idx = 1;

    while (idx < avail && idx <= 4) {
        uint8_t b = buf[idx++];
        value += (b & 0x7F) * multiplier;
        if ((b & 0x80) == 0) {
            *out_rem_len = value;
            *out_hdr_bytes = idx;
            return true;
        }
        multiplier *= 128;
    }
    return false;
}

int mqtt_client_poll(MqttClient *c, uint32_t now_ms, MqttMessageCallback cb, void *user_data)
{
    if (!c || !c->connected || c->sock_fd < 0) return -1;

    /* Periodic keepalive ping every 20s */
    if (now_ms - c->last_ping_ms >= 20000) {
        uint8_t ping[2] = { 0xC0, 0x00 };
        if (send_all(c->sock_fd, ping, 2) < 0) {
            c->connected = false;
            return -1;
        }
        c->last_ping_ms = now_ms;
    }

    /* Non-blocking socket read */
    int space = MQTT_RX_BUF_SIZE - c->rx_len;
    if (space > 0) {
        int n = (int)recv(c->sock_fd, (char *)(c->rx_buf + c->rx_len), space, 0);
        if (n == 0) {
            c->connected = false;
            return -1;
        }
        if (n < 0) {
            if (!would_block()) {
                c->connected = false;
                return -1;
            }
        } else {
            c->rx_len += n;
        }
    }

    int dispatched = 0;
    while (c->rx_len >= 2) {
        int rem_len = 0;
        int hdr_bytes = 0;
        if (!decode_rem_len(c->rx_buf, c->rx_len, &rem_len, &hdr_bytes)) {
            break; /* Need more bytes for header */
        }
        int total_len = hdr_bytes + rem_len;
        if (total_len > MQTT_RX_BUF_SIZE) {
            /* Oversized packet: reset buffer */
            c->rx_len = 0;
            break;
        }
        if (c->rx_len < total_len) {
            break; /* Wait for complete packet */
        }

        uint8_t pkt_type = (c->rx_buf[0] >> 4) & 0x0F;
        uint8_t qos = (c->rx_buf[0] >> 1) & 0x03;
        const uint8_t *body = c->rx_buf + hdr_bytes;

        if (pkt_type == 3 && rem_len >= 2) { /* PUBLISH */
            uint16_t tlen = (uint16_t)(((uint16_t)body[0] << 8) | body[1]);
            int pos = 2;
            if (pos + tlen <= rem_len) {
                char topic_buf[256];
                int copy_t = (tlen < (int)sizeof(topic_buf) - 1) ? tlen : (int)sizeof(topic_buf) - 1;
                memcpy(topic_buf, body + pos, (size_t)copy_t);
                topic_buf[copy_t] = '\0';
                pos += tlen;

                if (qos > 0 && pos + 2 <= rem_len) {
                    uint8_t puback[4] = { 0x40, 0x02, body[pos], body[pos + 1] };
                    send_all(c->sock_fd, puback, 4);
                    pos += 2;
                }

                int plen = rem_len - pos;
                if (plen >= 0 && cb) {
                    char payload_buf[2048];
                    int copy_p = (plen < (int)sizeof(payload_buf) - 1) ? plen : (int)sizeof(payload_buf) - 1;
                    memcpy(payload_buf, body + pos, (size_t)copy_p);
                    payload_buf[copy_p] = '\0';
                    cb(topic_buf, payload_buf, copy_p, user_data);
                    dispatched++;
                }
            }
        }

        int leftover = c->rx_len - total_len;
        if (leftover > 0) {
            memmove(c->rx_buf, c->rx_buf + total_len, (size_t)leftover);
        }
        c->rx_len = leftover;
    }

    return dispatched;
}

void mqtt_client_disconnect(MqttClient *c)
{
    if (!c) return;
    if (c->sock_fd >= 0) {
        if (c->connected) {
            uint8_t disc[2] = { 0xE0, 0x00 };
            send_all(c->sock_fd, disc, 2);
        }
        close_sock(c->sock_fd);
        c->sock_fd = -1;
    }
    c->connected = false;
    c->rx_len = 0;
}

/* --- Lightweight JSON value extractors --- */

static const char *find_json_value(const char *json, const char *key)
{
    if (!json || !key) return NULL;
    char pattern[96];
    snprintf(pattern, sizeof(pattern), "\"%s\"", key);

    const char *p = json;
    while ((p = strstr(p, pattern)) != NULL) {
        p += strlen(pattern);
        while (*p && isspace((unsigned char)*p)) p++;
        if (*p == ':') {
            p++;
            while (*p && isspace((unsigned char)*p)) p++;
            return p;
        }
    }
    return NULL;
}

bool json_extract_double(const char *json, const char *key, double *out_val)
{
    const char *v = find_json_value(json, key);
    if (!v || !out_val) return false;
    char *endp = NULL;
    double d = strtod(v, &endp);
    if (endp == v || !isfinite(d)) return false;
    if (*endp != '\0' && !isspace((unsigned char)*endp) &&
        *endp != ',' && *endp != '}' && *endp != ']') {
        return false;
    }
    *out_val = d;
    return true;
}

bool json_extract_string(const char *json, const char *key, char *out_buf, int buf_size)
{
    const char *v = find_json_value(json, key);
    if (!v || *v != '"' || !out_buf || buf_size <= 0) return false;
    v++;
    int i = 0;
    while (*v && *v != '"' && i < buf_size - 1) {
        out_buf[i++] = *v++;
    }
    out_buf[i] = '\0';
    return true;
}
