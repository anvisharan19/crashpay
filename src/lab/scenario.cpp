#include "lab/scenario.hpp"

#include <random>

#include "common/crash_points.hpp"

Scenario Scenario::from_seed(std::uint64_t seed) {
    // mt19937_64 gives the same numbers on every machine; the standard distributions do not.
    std::mt19937_64 random(seed);
    const auto pick = [&](std::uint64_t n) { return static_cast<int>(random() % n); };

    auto points = crash::bank_a_points;
    points.insert(points.end(), crash::bank_b_points.begin(), crash::bank_b_points.end());
    const std::string kills[] = {"RANDOM_A", "RANDOM_B", "RANDOM_BOTH"};
    const std::string faults[] = {"LOSE_REQUEST", "LOSE_REPLY", "SEND_TWICE", "LATE_COPY"};

    Scenario s;
    s.seed = seed;
    const int kind = pick(100);
    if (kind < 50) s.crash = points[pick(points.size())];
    else if (kind < 80) s.crash = kills[pick(3)];
    // The last 20% have no crash and always have a network fault. Of the others, 25% have both.
    if (s.crash == "none" || pick(4) == 0) s.network = faults[pick(4)];
    s.crash_after_ms = pick(25);
    s.shop_open = pick(4) != 0;
    s.payments = 1 + pick(6);
    s.presses = 1 + pick(3);
    s.amount = 100 * (1 + pick(2000));
    return s;
}

json to_json(const Scenario& s) {
    return {{"seed", s.seed},           {"crash", s.crash},       {"crash_after_ms", s.crash_after_ms},
            {"network", s.network},     {"shop_open", s.shop_open}, {"payments", s.payments},
            {"presses", s.presses},     {"amount_paise", s.amount}};
}
