#pragma once
#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <optional>

#include "bank_a/payments.hpp"
#include "bank_b/transfers.hpp"
#include "common/crash_points.hpp"
#include "common/http.hpp"

struct SimulatedCrash {};  // not a std::exception, so nothing in the code can swallow it

// Connects Bank A straight to a real Bank B, with faults the test can queue up.
class TestLink : public BankBLink {
public:
    enum class Fault { lose_request, lose_reply, send_twice };
    explicit TestLink(Transfers& bank_b) : bank_b_(bank_b) {}
    std::optional<BankBAnswer> send(const std::string& id, const std::string& to, std::int64_t amount) override;
    std::deque<Fault> faults;
    int sent = 0;

private:
    Transfers& bank_b_;
};

// Both banks in one process, each with its own real PostgreSQL database.
class BanksTest : public ::testing::Test {
protected:
    static void SetUpTestSuite();
    void SetUp() override;
    void TearDown() override;

    static Pool& db_a();
    static Pool& db_b();
    std::int64_t number(Pool& db, const std::string& sql);
    std::string text(Pool& db, const std::string& sql);
    void run(Pool& db, const std::string& sql);

    std::int64_t asha() { return number(db_a(), "SELECT balance FROM account WHERE id = 'asha'"); }
    std::int64_t shop() { return number(db_b(), "SELECT balance FROM account WHERE id = 'shop'"); }
    std::int64_t held() { return number(db_a(), "SELECT coalesce(sum(amount), 0)::bigint FROM ledger WHERE account = 'holding'"); }
    // Make waiting jobs due now, then recover until nothing is left.
    void recover_everything();
    void expect_books_balance();

    Transfers bank_b{db_b()};
    TestLink link{bank_b};
    Payments bank_a{db_a(), link};
};
