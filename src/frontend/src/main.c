#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"
#include "wwr/dashboard.h"
#include "wwr/gfx.h"
#include "wwr/splash.h"
#include "wwr/telemetry.h"

#define LOGICAL_W 800
#define LOGICAL_H 480
#define SPLASH_DURATION_MS 2500

static volatile sig_atomic_t g_quit_requested = 0;

static void handle_signal(int sig)
{
    (void)sig;
    g_quit_requested = 1;
}

int main(int argc, char *argv[])
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);

    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    bool force_fullscreen = false;
    bool skip_splash = false;
    const char *cli_logo = NULL;
    const char *env_iface = getenv("CAN_INTERFACE");
    const char *env_broker = getenv("MQTT_BROKER");
    const char *env_port = getenv("MQTT_PORT");
    const char *env_topic = getenv("MQTT_TOPIC");

    TelemetryConfig tel_cfg = {
        .mode = TELEMETRY_MQTT,
        .udp_port = 5005,
        .can_iface = (env_iface && env_iface[0]) ? env_iface : "can0",
        .mqtt_host = (env_broker && env_broker[0]) ? env_broker : MQTT_DEFAULT_BROKER,
        .mqtt_port = (env_port && env_port[0]) ? atoi(env_port) : MQTT_DEFAULT_PORT,
        .mqtt_topic = (env_topic && env_topic[0]) ? env_topic : MQTT_DEFAULT_TOPIC
    };

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--demo") == 0) {
            tel_cfg.mode = TELEMETRY_DEMO;
        } else if (strcmp(argv[i], "--can") == 0) {
            tel_cfg.mode = TELEMETRY_CAN;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                tel_cfg.can_iface = argv[++i];
            }
        } else if (strcmp(argv[i], "--mqtt") == 0) {
            tel_cfg.mode = TELEMETRY_MQTT;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                tel_cfg.mqtt_host = argv[++i];
            }
        } else if (strcmp(argv[i], "--udp") == 0) {
            tel_cfg.mode = TELEMETRY_UDP;
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                tel_cfg.udp_port = atoi(argv[++i]);
            }
        } else if (strcmp(argv[i], "--no-splash") == 0) {
            skip_splash = true;
        } else if (strcmp(argv[i], "--fullscreen") == 0) {
            force_fullscreen = true;
        } else if (strcmp(argv[i], "--logo") == 0 && i + 1 < argc) {
            cli_logo = argv[++i];
        }
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    int img_flags = IMG_INIT_PNG | IMG_INIT_JPG;
    if ((IMG_Init(img_flags) & img_flags) == 0) {
        fprintf(stderr, "IMG_Init warning: %s\n", IMG_GetError());
    }

    if (TTF_Init() != 0) {
        fprintf(stderr, "TTF_Init failed: %s\n", TTF_GetError());
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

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

    if (!gfx_fonts_init(exe_dir)) {
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    char logo_path[1024] = {0};
    if (cli_logo) {
        snprintf(logo_path, sizeof(logo_path), "%s", cli_logo);
    } else if (!gfx_resolve_asset(exe_dir, "LOGO.png", logo_path, sizeof(logo_path))) {
        gfx_resolve_asset(exe_dir, "LOGO.jpeg", logo_path, sizeof(logo_path));
    }

    const char *driver = SDL_GetCurrentVideoDriver();
    bool is_kmsdrm = (driver && strcmp(driver, "KMSDRM") == 0);
    Uint32 win_flags = SDL_WINDOW_SHOWN | SDL_WINDOW_BORDERLESS;
    if (force_fullscreen || is_kmsdrm) {
        win_flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
    }

    SDL_Window *window = SDL_CreateWindow(
        "Wrench Weilders Racing",
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        LOGICAL_W,
        LOGICAL_H,
        win_flags
    );
    if (!window) {
        fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        gfx_fonts_shutdown();
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_ShowCursor(SDL_DISABLE);

    SDL_Renderer *renderer = SDL_CreateRenderer(
        window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC
    );
    if (!renderer) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer) {
        fprintf(stderr, "SDL_CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        gfx_fonts_shutdown();
        TTF_Quit();
        IMG_Quit();
        SDL_Quit();
        return 1;
    }

    SDL_RenderSetLogicalSize(renderer, LOGICAL_W, LOGICAL_H);

    printf("Initiating MainStack\n");
    SplashScreen splash;
    if (!skip_splash) {
        splash_init(&splash, renderer, logo_path);
        printf("Splash Screen Initiated\n");
    } else {
        memset(&splash, 0, sizeof(splash));
    }

    Dashboard dash;
    dashboard_init(&dash, renderer, logo_path, false);

    TelemetryContext telemetry;
    bool telemetry_started = false;
    memset(&telemetry, 0, sizeof(telemetry));
    telemetry.udp_fd = -1;
    telemetry.can_bus.sock_fd = -1;
    telemetry.mqtt.sock_fd = -1;

    int active_screen = skip_splash ? 1 : 0;
    if (skip_splash) {
        printf("Dashboard Initiated\n");
        printf("Running Calibration Animation\n");
        dashboard_start_calibration(&dash);
        printf("Waiting For Sensory Input...\n");
        telemetry_init(&telemetry, &tel_cfg);
        telemetry_started = true;
    }

    uint32_t start_ticks = SDL_GetTicks();
    uint32_t prev_ticks = start_ticks;

    while (!g_quit_requested) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                g_quit_requested = 1;
            } else if (ev.type == SDL_KEYDOWN && ev.key.keysym.sym == SDLK_ESCAPE) {
                g_quit_requested = 1;
            }
        }

        uint32_t now = SDL_GetTicks();
        uint32_t dt = now - prev_ticks;
        prev_ticks = now;

        if (active_screen == 0 && (now - start_ticks) >= SPLASH_DURATION_MS) {
            printf("Dashboard Initiated\n");
            active_screen = 1;
            splash_destroy(&splash);
            printf("Running Calibration Animation\n");
            dashboard_start_calibration(&dash);
            printf("Waiting For Sensory Input...\n");
            telemetry_init(&telemetry, &tel_cfg);
            telemetry_started = true;
        }

        if (active_screen == 1) {
            dashboard_update(&dash, dt);
            TelemetryData tdata;
            if (telemetry_started && !dash.is_calibrating &&
                telemetry_poll(&telemetry, dt, &tdata)) {
                dashboard_update_telemetry(&dash, &tdata);
            }
            dashboard_render(&dash, renderer);
        } else {
            splash_render(&splash, renderer, LOGICAL_W, LOGICAL_H);
        }

        SDL_RenderPresent(renderer);

        uint32_t frame_ms = SDL_GetTicks() - now;
        if (frame_ms < 16) {
            SDL_Delay(16 - frame_ms);
        }
    }

    if (telemetry_started) {
        telemetry_destroy(&telemetry);
    }
    dashboard_destroy(&dash);
    splash_destroy(&splash);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    gfx_fonts_shutdown();
    TTF_Quit();
    IMG_Quit();
    SDL_Quit();

    return 0;
}
