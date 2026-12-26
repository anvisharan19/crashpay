#pragma once
#include <cstdint>
#include <string>

#include "common/db.hpp"

struct Decision {
    bool credited;
    std::string reason;
    bool repeated;  // true if this payment had already been decided
};

// Bank B's side of a payment: decide once for each payment ID, then repeat that answer forever.
class Transfers {
public:
    explicit Transfers(Pool& db) : db_(db) {}
    Decision receive(const std::string& payment_id, const std::string& to_account, std::int64_t amount);

private:
    Pool& db_;
};
