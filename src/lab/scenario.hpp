#pragma once
#include <cstdint>
#include <string>

#include "common/http.hpp"

// What goes wrong in one run. The same seed always gives the same scenario.
struct Scenario {
    std::uint64_t seed = 0;
    std::string crash = "none";    // none, a crash point, or RANDOM_A / RANDOM_B / RANDOM_BOTH
    int crash_after_ms = 0;        // for the random ones
    std::string network = "none";  // none, LOSE_REQUEST, LOSE_REPLY, SEND_TWICE, LATE_COPY
    bool shop_open = true;
    int payments = 1;  // sent at the same moment by different customers
    int presses = 1;   // how often a customer presses Pay before giving up
    std::int64_t amount = 50000;

    static Scenario from_seed(std::uint64_t seed);
};

json to_json(const Scenario& s);
