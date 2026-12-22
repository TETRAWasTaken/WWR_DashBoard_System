#define SDL_MAIN_HANDLED

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "wwr/can_bus.h"
#include "config.h"
#include "wwr/dashboard.h"
#include "wwr/gfx.h"
#include "wwr/mqtt_client.h"
#include "wwr/splash.h"
#include "wwr/telemetry.h"

/* Deterministic PRNG for reproducible randomized sensor testing */
static uint32_t g_rng = 0x57575233u; /* "WWR3" */
static uint32_t next_u32(void)
{
    uint32_t x = g_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g_rng = x;
    return x;
}
static int rand_range(int lo, int hi)
{
    return lo + (int)(next_u32() % (uint32_t)(hi - lo + 1));
}

static void encode_be_u16(uint16_t v, uint8_t out[2])
{
    out[0] = (uint8_t)((v >> 8) & 0xFFu);
    out[1] = (uint8_t)(v & 0xFFu);
}

static void encode_be_i16(int16_t v, uint8_t out[2])
{
    encode_be_u16((uint16_t)v, out);
}

/* ===========================================================================
 * 1. Randomized CAN Frame Decoding & Signed Temperature / Fuzz Tests
 * =========================================================================== */
static void test_randomized_can_frames(void)
{
    CanSensorData d;
    can_sensor_data_init(&d);
    assert(d.fuel == MAX_FUEL);

    for (int iter = 0; iter < 250; ++iter) {
        int thr = rand_range(0, 100);
        int lam_c = rand_range(75, 125);
        int rpm = rand_range(0, MAX_RPM);
        int gear = rand_range(0, 5);
        int cool = rand_range(-30, 125);
        int ex = rand_range(-20, 1050);

        uint8_t b[2];
        encode_be_u16((uint16_t)thr, b);
        assert(can_process_frame(CAN_ID_THROTTLE, b, 2, &d, NULL, NULL));

        encode_be_u16((uint16_t)lam_c, b);
        assert(can_process_frame(CAN_ID_LAMBDA, b, 2, &d, NULL, NULL));

        encode_be_u16((uint16_t)rpm, b);
        assert(can_process_frame(CAN_ID_RPM, b, 2, &d, NULL, NULL));

        uint8_t gb = (uint8_t)gear;
        assert(can_process_frame(CAN_ID_GEAR, &gb, 1, &d, NULL, NULL));

        encode_be_i16((int16_t)cool, b);
        assert(can_process_frame(CAN_ID_COOLANT, b, 2, &d, NULL, NULL));

        encode_be_i16((int16_t)ex, b);
        assert(can_process_frame(CAN_ID_EXHAUST_TEMP, b, 2, &d, NULL, NULL));

        assert(d.throttle == thr);
        assert(fabs(d.lambda_val - ((double)lam_c / 100.0)) < 1e-6);
        assert(d.rpm == rpm);
        assert(d.gear == gear);
        assert(d.coolant == cool);
        assert(d.exhaust_temp == ex);

        /* Verify JSON serialization includes all 8 canonical schema keys */
        char json[256];
        can_sensor_to_json(&d, json, sizeof(json));
        double jv = 0.0;
        assert(json_extract_double(json, "rpm", &jv) && (int)llround(jv) == rpm);
        assert(json_extract_double(json, "coolant", &jv) && (int)llround(jv) == cool);
        assert(json_extract_double(json, "exhaust_temp", &jv) && (int)llround(jv) == ex);
        assert(json_extract_double(json, "fuel", &jv) && (int)llround(jv) == MAX_FUEL);
        assert(json_extract_double(json, "oil_level", &jv));

        /* Fuzz: malformed DLC or unknown arbitration ID must fail without mutating */
        uint8_t fuzz[8];
        for (int k = 0; k < 8; ++k) fuzz[k] = (uint8_t)(next_u32() & 0xFFu);
        assert(!can_process_frame(CAN_ID_RPM, fuzz, 1, &d, NULL, NULL));
        assert(!can_process_frame(0x7FEu, fuzz, 8, &d, NULL, NULL));
        assert(d.rpm == rpm);
    }

    printf("[PASS] test_randomized_can_frames (250 randomized cycles + fuzz)\n");
}

/* ===========================================================================
 * 2. Headless SDL_VIDEODRIVER=dummy Offscreen Rendering + Randomized MQTT
 * =========================================================================== */

typedef struct {
    int rpm;
    double fuel;
    int coolant;
    int exhaust_temp;
    double lambda_val;
    int gear;
} RandomScenarioPacket;

#define NUM_SCENARIOS 32

typedef struct {
#ifdef _WIN32
    SOCKET srv;
#else
    int srv;
#endif
    RandomScenarioPacket packets[NUM_SCENARIOS];
} MockBrokerArgs;

static int send_mqtt_publish(
#ifdef _WIN32
    SOCKET cli,
#else
    int cli,
#endif
    const char *topic, const char *payload)
{
    int tlen = (int)strlen(topic);
    int plen = (int)strlen(payload);
    int rem = 2 + tlen + plen;
    uint8_t pkt[512];
    int idx = 0;
    pkt[idx++] = 0x30; /* PUBLISH QoS 0 */
    if (rem < 128) {
        pkt[idx++] = (uint8_t)rem;
    } else {
        pkt[idx++] = (uint8_t)((rem % 128) | 0x80);
        pkt[idx++] = (uint8_t)(rem / 128);
    }
    pkt[idx++] = (uint8_t)(tlen >> 8);
    pkt[idx++] = (uint8_t)(tlen & 0xFF);
    memcpy(pkt + idx, topic, (size_t)tlen); idx += tlen;
    memcpy(pkt + idx, payload, (size_t)plen); idx += plen;
    return send(cli, (const char *)pkt, idx, 0);
}

#ifdef _WIN32
static DWORD WINAPI mock_mqtt_broker_thread(LPVOID arg)
#else
static void *mock_mqtt_broker_thread(void *arg)
#endif
{
    MockBrokerArgs *args = (MockBrokerArgs *)arg;
#ifdef _WIN32
    SOCKET cli = accept(args->srv, NULL, NULL);
    if (cli == INVALID_SOCKET) return 1;
#else
    int cli = accept(args->srv, NULL, NULL);
    if (cli < 0) return NULL;
#endif

    uint8_t buf[512];
    int n = (int)recv(cli, (char *)buf, sizeof(buf), 0);
    if (n > 0 && (buf[0] >> 4) == 1) {
        uint8_t connack[4] = { 0x20, 0x02, 0x00, 0x00 };
        send(cli, (const char *)connack, 4, 0);

        n = (int)recv(cli, (char *)buf, sizeof(buf), 0);
        if (n > 0 && (buf[0] >> 4) == 8) {
            uint8_t suback[5] = { 0x90, 0x03, buf[2], buf[3], 0x01 };
            send(cli, (const char *)suback, 5, 0);

            /* Inject 1 malformed/corrupted JSON message first to verify fault tolerance */
            send_mqtt_publish(cli, MQTT_DEFAULT_TOPIC,
                              "{\"rpm\":9999bad,\"fuel\":NaN,\"coolant\":\"err\"}");

            for (int i = 0; i < NUM_SCENARIOS; ++i) {
                const RandomScenarioPacket *p = &args->packets[i];
                char json[256];
                snprintf(json, sizeof(json),
                         "{\"rpm\":%d,\"fuel\":%.1f,\"coolant\":%d,"
                         "\"exhaust_temp\":%d,\"lambda\":%.2f,\"gear\":%d}",
                         p->rpm, p->fuel, p->coolant, p->exhaust_temp, p->lambda_val, p->gear);
                send_mqtt_publish(cli, MQTT_DEFAULT_TOPIC, json);
                int wait_ms = (i == NUM_SCENARIOS - 2) ? 300 : 60;
#ifdef _WIN32
                Sleep((DWORD)wait_ms);
#else
                usleep((useconds_t)wait_ms * 1000u);
#endif
            }
        }
    }

#ifdef _WIN32
    Sleep(200);
    closesocket(cli);
    return 0;
#else
    usleep(200000);
    close(cli);
    return NULL;
#endif
}

static uint32_t count_non_black_pixels(const uint32_t *px, int count)
{
    uint32_t lit = 0;
    for (int i = 0; i < count; ++i) {
        uint8_t r = (uint8_t)((px[i] >> 16) & 0xFFu);
        uint8_t g = (uint8_t)((px[i] >> 8) & 0xFFu);
        uint8_t b = (uint8_t)(px[i] & 0xFFu);
        if (r > 10 || g > 10 || b > 10) {
            lit++;
        }
    }
    return lit;
}

static void test_headless_offscreen_and_mqtt(void)
{
    /* Force headless dummy video driver (online CI best practice) */
#ifdef _WIN32
    _putenv_s("SDL_VIDEODRIVER", "dummy");
#else
    setenv("SDL_VIDEODRIVER", "dummy", 1);
#endif

    SDL_SetMainReady();
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    IMG_Init(IMG_INIT_PNG | IMG_INIT_JPG);
    assert(TTF_Init() == 0);
    char *base_path = SDL_GetBasePath();
    char exe_dir[512] = {0};
    if (base_path) {
        snprintf(exe_dir, sizeof(exe_dir), "%s", base_path);
        size_t len = strlen(exe_dir);
        while (len > 0 && (exe_dir[len - 1] == '/' || exe_dir[len - 1] == '\\')) {
            exe_dir[--len] = '\0';
        }
        SDL_free(base_path);
    }
    assert(gfx_fonts_init(exe_dir));

    char logo_path[1024] = {0};
    gfx_resolve_asset(exe_dir, "LOGO.png", logo_path, sizeof(logo_path));

    SDL_Window *win = SDL_CreateWindow("HeadlessTest", 0, 0, 800, 480, SDL_WINDOW_HIDDEN);
    assert(win != NULL);
    SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
    assert(ren != NULL);

    /* Offscreen render target texture for pixel readback assertions */
    SDL_Texture *target = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ARGB8888,
                                            SDL_TEXTUREACCESS_TARGET, 800, 480);
    assert(target != NULL);
    assert(SDL_SetRenderTarget(ren, target) == 0);

    uint32_t *pixels = (uint32_t *)malloc(800u * 480u * sizeof(uint32_t));
    assert(pixels != NULL);

    /* 1. Render splash screen offscreen and verify pixels are drawn */
    SplashScreen splash;
    splash_init(&splash, ren, logo_path);
    splash_render(&splash, ren, 800, 480);
    assert(SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, pixels, 800 * 4) == 0);
    assert(count_non_black_pixels(pixels, 800 * 480) > 2000);
    splash_destroy(&splash);

    /* 2. Initialize Dashboard and run startup calibration sweep to completion */
    Dashboard dash;
    dashboard_init(&dash, ren, logo_path, true);
    assert(dash.is_calibrating);
    for (int step = 0; step < 120 && dash.is_calibrating; ++step) {
        dashboard_update(&dash, 20);
        dashboard_render(&dash, ren);
    }
    assert(!dash.is_calibrating);
    assert(fabs(dash.rpm) < 1e-6);
    assert(strcmp(dash.gear_display, "N") == 0);

    /* 3. Start local loopback MQTT broker and stream randomized sensor packets */
#ifdef _WIN32
    WSADATA wsa;
    assert(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    SOCKET srv = socket(AF_INET, SOCK_STREAM, 0);
    assert(srv != INVALID_SOCKET);
#else
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    assert(srv >= 0);
#endif

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = 0;
    assert(bind(srv, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    assert(listen(srv, 1) == 0);

#ifdef _WIN32
    int alen = (int)sizeof(addr);
#else
    socklen_t alen = (socklen_t)sizeof(addr);
#endif
    assert(getsockname(srv, (struct sockaddr *)&addr, &alen) == 0);
    int port = ntohs(addr.sin_port);

    MockBrokerArgs bargs;
    memset(&bargs, 0, sizeof(bargs));
    bargs.srv = srv;

    for (int i = 0; i < NUM_SCENARIOS; ++i) {
        RandomScenarioPacket *p = &bargs.packets[i];
        if (i == NUM_SCENARIOS - 2) {
            /* Guarantee a shift-limit flash packet (>= SHIFT_RPM = 8000) */
            p->rpm = rand_range(SHIFT_RPM, MAX_RPM);
            p->fuel = 12.0;
            p->coolant = 109;
            p->exhaust_temp = 890;
        } else if (i == NUM_SCENARIOS - 1) {
            /* Return to normal idle */
            p->rpm = rand_range(1200, 2400);
            p->fuel = 78.0;
            p->coolant = 84;
            p->exhaust_temp = 420;
        } else {
            p->rpm = rand_range(900, MAX_RPM);
            p->fuel = (double)rand_range(5, 100);
            p->coolant = rand_range(-5, 118);
            p->exhaust_temp = rand_range(180, 950);
        }
        p->lambda_val = (double)rand_range(80, 120) / 100.0;
        p->gear = rand_range(0, 5);
    }

#ifdef _WIN32
    HANDLE th = CreateThread(NULL, 0, mock_mqtt_broker_thread, &bargs, 0, NULL);
    assert(th != NULL);
#else
    pthread_t th;
    assert(pthread_create(&th, NULL, mock_mqtt_broker_thread, &bargs) == 0);
#endif

    TelemetryContext tctx;
    TelemetryConfig tcfg = {
        .mode = TELEMETRY_MQTT,
        .mqtt_host = "127.0.0.1",
        .mqtt_port = port,
        .mqtt_topic = MQTT_DEFAULT_TOPIC
    };
    telemetry_init(&tctx, &tcfg);
    assert(tctx.mqtt.connected);

    int packets_applied = 0;
    bool saw_shift_flash_bg = false;
    bool saw_normal_black_bg = false;

    for (int tick = 0; tick < 70; ++tick) {
#ifdef _WIN32
        Sleep(55);
#else
        usleep(55000);
#endif
        TelemetryData td;
        if (telemetry_poll(&tctx, 55, &td)) {
            dashboard_update_telemetry(&dash, &td);
            packets_applied++;
        }
        dashboard_update(&dash, 55);
        dashboard_render(&dash, ren);

        assert(SDL_RenderReadPixels(ren, NULL, SDL_PIXELFORMAT_ARGB8888, pixels, 800 * 4) == 0);
        assert(count_non_black_pixels(pixels, 800 * 480) > 5000);

        /* Inspect background pixel inside border (x=10, y=10) and border pixel (x=2, y=2) */
        uint32_t bg_px = pixels[10 * 800 + 10];
        uint8_t br = (uint8_t)((bg_px >> 16) & 0xFFu);
        uint8_t bg = (uint8_t)((bg_px >> 8) & 0xFFu);
        uint8_t bb = (uint8_t)(bg_px & 0xFFu);

        uint32_t bd_px = pixels[2 * 800 + 2];
        uint8_t bdr = (uint8_t)((bd_px >> 16) & 0xFFu);
        uint8_t bdg = (uint8_t)((bd_px >> 8) & 0xFFu);
        uint8_t bdb = (uint8_t)(bd_px & 0xFFu);

        if (dash.rpm >= (double)SHIFT_RPM && dash.shift_flash_on) {
            if (br == 95 && bg == 24 && bb == 8 && bdr == 255 && bdg == 82 && bdb == 28) {
                saw_shift_flash_bg = true;
            }
        } else if (br == 0 && bg == 0 && bb == 0) {
            saw_normal_black_bg = true;
        }
    }

    assert(packets_applied >= 10);
    assert(saw_shift_flash_bg);
    assert(saw_normal_black_bg);
    assert(dash.rpm <= (double)MAX_RPM);

    telemetry_destroy(&tctx);
#ifdef _WIN32
    WaitForSingleObject(th, 2000);
    CloseHandle(th);
    closesocket(srv);
#else
    pthread_join(th, NULL);
    close(srv);
#endif

    free(pixels);
    dashboard_destroy(&dash);
    SDL_DestroyTexture(target);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    gfx_fonts_shutdown();
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    printf("[PASS] test_headless_offscreen_and_mqtt (%d randomized telemetry updates, shift-flash verified)\n",
           packets_applied);
}

int main(void)
{
    test_randomized_can_frames();
    test_headless_offscreen_and_mqtt();
    printf("ALL WWR_Dashboard_C TESTS PASSED\n");
    return 0;
}
