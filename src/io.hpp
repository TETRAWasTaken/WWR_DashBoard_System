#pragma once
#include "data.hpp"

// Each function is the body of one thread and returns when `run` becomes false.
void can_thread(Store &store, std::atomic<bool> &run, const std::string &iface, const std::string &log_dir);
void sim_thread(Store &store, std::atomic<bool> &run);
void mqtt_thread(Store &store, std::atomic<bool> &run, const std::string &host, int port);
