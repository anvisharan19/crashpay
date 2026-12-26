#pragma once
#include <cstdint>
#include <optional>
#include <string>

#include "bank_a/bank_b_link.hpp"
#include "common/db.hpp"

struct Payment {
    std::string id, from, to;
    std::int64_t amount = 0;
    std::string status, reason;
    int attempts = 0;
};

// Bank A's side of a payment: hold the money, ask Bank B, then finish or refund.
class Payments {
public:
    Payments(Pool& db, BankBLink& bank_b) : db_(db), bank_b_(bank_b) {}

    // Safe to call any number of times with the same ID and details.
    Payment pay(const std::string& id, const std::string& from, const std::string& to, std::int64_t amount);
    std::optional<Payment> find(const std::string& id);

    // Pick one unfinished payment whose turn it is and ask Bank B about it again.
    // Returns false if nothing is waiting.
    bool recover_one();

private:
    struct Held {
        Payment payment;
        bool is_new;
    };
    Held hold(const std::string& id, const std::string& from, const std::string& to, std::int64_t amount);
    void ask_bank_b(const Payment& payment);
    void finish(const Payment& payment, const BankBAnswer& answer);
    void try_again_later(const Payment& payment);

    Pool& db_;
    BankBLink& bank_b_;
};
