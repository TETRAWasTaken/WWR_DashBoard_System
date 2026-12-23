#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#ifdef WWR_SDL
#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>
#endif

#include "io.hpp"
#include "lvgl.h"
#include "ui.hpp"

namespace {

std::atomic<bool> running{true};
void stop(int) { running = false; }

uint32_t tick_ms() { return static_cast<uint32_t>(static_cast<uint64_t>(now_s() * 1000)); }

// Self-test: every gauge goes to maximum and back. f is 0..1.
Values sweep(double f) {
    Values v;
    v.v[THROTTLE] = 100 * f;
    v.v[LAMBDA] = 0.8 + 0.4 * f;
    v.v[RPM] = 9000 * f;
    v.v[GEAR] = std::round(5 * f);
    v.v[COOLANT] = 120 * f;
    v.v[EXHAUST] = 999 * f;
    v.v[FUEL] = 100 * f;
    return v;
}

}  // namespace

int main(int argc, char **argv) {
    bool sim = false, mqtt = false;
    std::string broker = "localhost", iface = "can0", log_dir = "logs", fb = "/dev/fb0";
    int port = 1883;

    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        const char *next = i + 1 < argc ? argv[i + 1] : nullptr;
        if (a == "--sim") sim = true;
        else if (a == "--mqtt") mqtt = true;
        else if (a == "--broker" && next) { broker = next; i++; }
        else if (a == "--port" && next) { port = std::atoi(next); i++; }
        else if (a == "--can" && next) { iface = next; i++; }
        else if (a == "--log-dir" && next) { log_dir = next; i++; }
        else if (a == "--fb" && next) { fb = next; i++; }
        else {
            printf("Usage: dashboard [--sim] [--mqtt] [--broker HOST] [--port N] [--can IFACE]\n"
                   "                 [--log-dir DIR] [--fb DEVICE]\n");
            return a == "--help" ? 0 : 1;
        }
    }

    std::signal(SIGINT, stop);
    std::signal(SIGTERM, stop);

    lv_init();
    lv_tick_set_cb(tick_ms);
#ifdef WWR_SDL
    SDL_SetMainReady();
    lv_sdl_window_create(800, 480);
#else
    lv_display_t *display = lv_linux_fbdev_create();
    lv_linux_fbdev_set_file(display, fb.c_str());
#endif
    ui_splash();
    lv_timer_handler();

    // Start reading straight away, so nothing is missed while the splash is up.
    Store store;
    std::vector<std::thread> threads;
    if (sim) threads.emplace_back(sim_thread, std::ref(store), std::ref(running));
    else threads.emplace_back(can_thread, std::ref(store), std::ref(running), iface, log_dir);
    if (mqtt) threads.emplace_back(mqtt_thread, std::ref(store), std::ref(running), broker, port);

    constexpr double SPLASH = 2.0, SWEEP = 2.0;
    const double start = now_s();
    bool built = false;
    while (running) {
        const double t = now_s() - start;
        if (t >= SPLASH) {
            if (!built) { ui_dashboard(); built = true; }
            const double u = (t - SPLASH) / SWEEP;
            ui_update(u < 1 ? sweep(1 - std::fabs(2 * u - 1)) : store.snapshot());
        }
        const uint32_t wait = lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(std::clamp<uint32_t>(wait, 2, 30)));
    }

    for (auto &th : threads) th.join();
    return 0;
}
