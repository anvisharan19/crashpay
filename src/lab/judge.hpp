#pragma once
#include <cstdint>
#include <string>
#include <vector>

// What one customer and one shop ended up with. Each payment in a run has its own customer
// and its own shop, so the two balances alone show what happened.
struct Outcome {
    std::int64_t amount = 0;
    std::int64_t charged = 0;   // missing from the customer's account
    std::int64_t received = 0;  // added to the shop's account
    bool still_pending = false;
    std::string told;  // the last definite answer the customer saw, or empty
};

// Returns the problems with an outcome, or nothing if it is correct.
// The judge knows nothing about how a payment works. It only looks at the money.
std::vector<std::string> judge(const Outcome& o);
