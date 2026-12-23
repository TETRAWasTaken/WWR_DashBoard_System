#include "io.hpp"

#include <cstdio>
#include <thread>

#ifdef __linux__
#include <condition_variable>
#include <ctime>
#include <deque>
#include <filesystem>
#include <linux/can.h>
#include <linux/can/raw.h>
#include <net/if.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#ifdef WWR_MQTT
#include <mosquitto.h>
#endif

using std::chrono::milliseconds;

#ifdef __linux__
namespace {

// Writes lines on its own thread, so a slow SD card never delays CAN reading.
class Logger {
public:
    explicit Logger(const std::string &dir) : thread_([this, dir] { work(dir); }) {}
    ~Logger() {
        { std::lock_guard<std::mutex> lock(m_); done_ = true; }
        cv_.notify_one();
        thread_.join();
    }
    void push(std::string line) {
        {
            std::lock_guard<std::mutex> lock(m_);
            if (queue_.size() >= 20000) return;  // disk stalled: drop, don't grow forever
            queue_.push_back(std::move(line));
        }
        cv_.notify_one();
    }
private:
    void work(const std::string &dir) {
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        char name[64];
        const time_t t = time(nullptr);
        strftime(name, sizeof name, "/can_%Y%m%d_%H%M%S.log", localtime(&t));
        FILE *f = fopen((dir + name).c_str(), "a");
        if (!f) perror("cannot open CAN log");
        double last_flush = now_s();
        std::unique_lock<std::mutex> lock(m_);
        while (!done_ || !queue_.empty()) {
            cv_.wait_for(lock, milliseconds(500), [this] { return done_ || !queue_.empty(); });
            std::deque<std::string> batch;
            batch.swap(queue_);
            lock.unlock();
            if (f) {
                for (const auto &line : batch) fputs(line.c_str(), f);
                if (now_s() - last_flush >= 1.0) { fflush(f); last_flush = now_s(); }
            }
            lock.lock();
        }
        if (f) fclose(f);
    }
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<std::string> queue_;
    bool done_ = false;
    std::thread thread_;  // last member: starts after the others exist
};

// Same layout as `candump -l`: (seconds.micros) can0 102#1F40
std::string format_frame(const can_frame &f, const std::string &iface) {
    timeval tv;
    gettimeofday(&tv, nullptr);
    char buf[96];
    const bool ext = f.can_id & CAN_EFF_FLAG;
    int n = snprintf(buf, sizeof buf, ext ? "(%lld.%06ld) %s %08X#" : "(%lld.%06ld) %s %03X#",
                     static_cast<long long>(tv.tv_sec), static_cast<long>(tv.tv_usec), iface.c_str(),
                     f.can_id & (ext ? CAN_EFF_MASK : CAN_SFF_MASK));
    if (f.can_id & CAN_RTR_FLAG) n += snprintf(buf + n, sizeof buf - n, "R");
    else
        for (int i = 0; i < f.can_dlc && i < 8; i++) n += snprintf(buf + n, sizeof buf - n, "%02X", f.data[i]);
    return std::string(buf, n) + "\n";
}

void decode(const can_frame &f, Store &store) {
    if (f.can_id & (CAN_EFF_FLAG | CAN_RTR_FLAG | CAN_ERR_FLAG)) return;
    if (f.can_id == CAN_ID_GEAR) {
        if (f.can_dlc == 1 && f.data[0] <= 6) store.set(GEAR, f.data[0]);
        return;
    }
    if (f.can_dlc != 2) return;
    const unsigned x = (f.data[0] << 8) | f.data[1];  // big-endian
    switch (f.can_id) {
        case CAN_ID_THROTTLE: store.set(THROTTLE, x); break;
        case CAN_ID_LAMBDA:   store.set(LAMBDA, x / 100.0); break;
        case CAN_ID_RPM:      store.set(RPM, x); break;
        case CAN_ID_COOLANT:  store.set(COOLANT, x); break;
        case CAN_ID_EXHAUST:  store.set(EXHAUST, x); break;
        case CAN_ID_FUEL:     store.set(FUEL, x); break;
    }
}

int open_can(const std::string &iface) {
    const int s = socket(PF_CAN, SOCK_RAW, CAN_RAW);
    if (s < 0) return -1;
    sockaddr_can addr{};
    addr.can_family = AF_CAN;
    addr.can_ifindex = static_cast<int>(if_nametoindex(iface.c_str()));
    const timeval timeout{0, 200000};  // so the thread can notice shutdown
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    if (addr.can_ifindex == 0 || bind(s, reinterpret_cast<sockaddr *>(&addr), sizeof addr) < 0) {
        close(s);
        return -1;
    }
    return s;
}

}  // namespace

void can_thread(Store &store, std::atomic<bool> &run, const std::string &iface, const std::string &log_dir) {
    Logger logger(log_dir);
    int s = -1;
    bool warned = false;
    while (run) {
        if (s < 0) {
            s = open_can(iface);
            if (s < 0) {
                if (!warned) fprintf(stderr, "waiting for CAN interface %s\n", iface.c_str());
                warned = true;
                std::this_thread::sleep_for(milliseconds(500));
                continue;
            }
            warned = false;
        }
        can_frame frame{};
        const ssize_t n = read(s, &frame, sizeof frame);
        if (n == static_cast<ssize_t>(sizeof frame)) {
            logger.push(format_frame(frame, iface));
            decode(frame, store);
        } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
            close(s);
            s = -1;
            std::this_thread::sleep_for(milliseconds(500));
        }
    }
    if (s >= 0) close(s);
}
#else
void can_thread(Store &, std::atomic<bool> &, const std::string &, const std::string &) {
    fprintf(stderr, "CAN is only supported on Linux. Run with --sim.\n");
}
#endif

void sim_thread(Store &store, std::atomic<bool> &run) {
    const double start = now_s();
    while (run) {
        const double t = now_s() - start;
        const double rev = std::fmod(t, 4.0) / 4.0;  // one "gear" every 4 s
        store.set(RPM, std::round(3500 + 5200 * rev));
        store.set(GEAR, 1 + static_cast<int>(t / 4.0) % 5);
        store.set(THROTTLE, std::round(100 * rev));
        store.set(LAMBDA, 0.90 + 0.08 * std::sin(t));
        store.set(COOLANT, std::round(84 + 6 * std::sin(t / 7)));
        store.set(EXHAUST, std::round(650 + 120 * std::sin(t / 3)));
        store.set(FUEL, 100 - static_cast<int>(t) % 90);
        std::this_thread::sleep_for(milliseconds(20));
    }
}

#ifdef WWR_MQTT
void mqtt_thread(Store &store, std::atomic<bool> &run, const std::string &host, int port) {
    static const char *const names[SIGNAL_COUNT] =
        {"throttle", "lambda", "rpm", "gear", "coolant", "exhaust", "fuel"};
    std::atomic<bool> connected{false};
    mosquitto_lib_init();
    mosquitto *m = mosquitto_new(nullptr, true, &connected);
    if (!m) return;
    mosquitto_connect_callback_set(m, [](mosquitto *, void *flag, int rc) {
        *static_cast<std::atomic<bool> *>(flag) = (rc == 0);
        if (rc == 0) fprintf(stderr, "MQTT connected\n");
    });
    mosquitto_disconnect_callback_set(m, [](mosquitto *, void *flag, int) {
        *static_cast<std::atomic<bool> *>(flag) = false;
    });
    mosquitto_reconnect_delay_set(m, 1, 10, false);
    mosquitto_connect_async(m, host.c_str(), port, 30);  // failures are retried by the loop
    mosquitto_loop_start(m);
    while (run) {
        if (connected) {  // nothing is queued while offline: old values are useless live
            const Values val = store.snapshot();
            std::string json = "{";
            for (int i = 0; i < SIGNAL_COUNT; i++) {
                char item[48];
                if (std::isnan(val.v[i])) snprintf(item, sizeof item, "\"%s\":null,", names[i]);
                else snprintf(item, sizeof item, "\"%s\":%g,", names[i], val.v[i]);
                json += item;
            }
            json.back() = '}';
            mosquitto_publish(m, nullptr, "sensor/speeduino_data",
                              static_cast<int>(json.size()), json.data(), 0, false);
        }
        std::this_thread::sleep_for(milliseconds(100));
    }
    mosquitto_disconnect(m);
    mosquitto_loop_stop(m, true);
    mosquitto_destroy(m);
    mosquitto_lib_cleanup();
}
#else
void mqtt_thread(Store &, std::atomic<bool> &, const std::string &, int) {
    fprintf(stderr, "Built without libmosquitto: --mqtt is unavailable.\n");
}
#endif
