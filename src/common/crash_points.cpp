#include "common/crash_points.hpp"

#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <thread>

namespace crash {
namespace {
std::mutex mutex;
std::string armed_point;
int armed_restart_ms = 0;
std::atomic<bool> anything_armed{false};
std::function<void(int)> action = [](int restart_ms) { kill_now(restart_ms); };
}  // namespace

void arm(const std::string& point, int restart_after_ms) {
    std::lock_guard lock(mutex);
    armed_point = point;
    armed_restart_ms = restart_after_ms;
    anything_armed = true;
}

void disarm() {
    std::lock_guard lock(mutex);
    armed_point.clear();
    anything_armed = false;
}

void reached(const char* point) {
    if (!anything_armed) return;
    std::function<void(int)> run;
    int restart_ms;
    {
        std::lock_guard lock(mutex);
        if (armed_point != point) return;
        armed_point.clear();
        anything_armed = false;
        run = action;
        restart_ms = armed_restart_ms;
    }
    run(restart_ms);
}

void kill_now(int restart_after_ms) {
    if (restart_after_ms > 0) std::ofstream("/tmp/restart_after_ms") << restart_after_ms;
    // SIGKILL cannot be caught: no cleanup, no destructors, no goodbye to the database.
    ::kill(::getpid(), SIGKILL);
    for (;;) ::pause();
}

void kill_later(int after_ms, int restart_after_ms) {
    std::thread([=] {
        std::this_thread::sleep_for(std::chrono::milliseconds(after_ms));
        kill_now(restart_after_ms);
    }).detach();
}

void set_action(std::function<void(int)> a) {
    std::lock_guard lock(mutex);
    action = std::move(a);
}

}  // namespace crash
