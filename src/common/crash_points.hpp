#pragma once
#include <functional>
#include <mutex>
#include <string>
#include <vector>

// Named places in the code where the Crash Lab can kill the process.
// Nothing happens at any of them unless one has been armed.
namespace crash {

inline const std::vector<std::string> bank_a_points = {
    "A_BEFORE_HOLD_COMMIT",    // money taken, but not saved yet
    "A_AFTER_HOLD",            // hold saved, Bank B not told yet
    "A_AFTER_REPLY",           // Bank B answered, nothing written down yet
    "A_BEFORE_FINISH_COMMIT",  // result written, but not saved yet
    "A_AFTER_FINISH",          // all saved, customer not told yet
};
inline const std::vector<std::string> bank_b_points = {
    "B_BEFORE_CREDIT",  // message received, nothing done yet
    "B_BEFORE_COMMIT",  // decision made, but not saved yet
    "B_AFTER_COMMIT",   // decision saved, Bank A not told yet
};

// Kill the process the first time this point is reached.
// The supervisor script starts it again after restart_after_ms.
void arm(const std::string& point, int restart_after_ms = 0);
void disarm();

// Called by the payment code.
void reached(const char* point);

// Kill the process with SIGKILL, now or a little later.
[[noreturn]] void kill_now(int restart_after_ms = 0);
void kill_later(int after_ms, int restart_after_ms = 0);

// Tests replace the kill with an exception.
void set_action(std::function<void(int)> action);

}  // namespace crash
