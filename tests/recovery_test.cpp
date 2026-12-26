#include <thread>

#include "support.hpp"

using Fault = TestLink::Fault;
class Recovery : public BanksTest {};

TEST_F(Recovery, KeepsTheMoneyOnHoldWhileTheAnswerIsUnknown) {
    link.faults = {Fault::lose_reply};
    EXPECT_EQ(bank_a.pay("P-1", "asha", "shop", 50000).status, "PENDING");
    EXPECT_EQ(asha(), 50000);  // not refunded, because the shop may have been paid
    EXPECT_EQ(held(), 50000);
}

TEST_F(Recovery, FinishesAfterALostRequest) {
    link.faults = {Fault::lose_request};
    bank_a.pay("P-1", "asha", "shop", 50000);
    recover_everything();
    EXPECT_EQ(shop(), 50000);
    expect_books_balance();
}

TEST_F(Recovery, DoesNotPayTwiceAfterALostReply) {
    link.faults = {Fault::lose_reply, Fault::lose_reply, Fault::lose_reply};
    bank_a.pay("P-1", "asha", "shop", 50000);
    recover_everything();
    EXPECT_EQ(shop(), 50000);
    EXPECT_EQ(bank_a.find("P-1")->status, "SUCCESS");
    EXPECT_EQ(bank_a.find("P-1")->attempts, 4);
    expect_books_balance();
}

TEST_F(Recovery, IgnoresADuplicateMessage) {
    link.faults = {Fault::send_twice};
    bank_a.pay("P-1", "asha", "shop", 50000);
    EXPECT_EQ(shop(), 50000);
    expect_books_balance();
}

TEST_F(Recovery, ALateCopyCannotPayAfterARefund) {
    run(db_b(), "UPDATE account SET is_open = false");
    bank_a.pay("P-1", "asha", "shop", 50000);
    run(db_b(), "UPDATE account SET is_open = true");
    bank_b.receive("P-1", "shop", 50000);
    EXPECT_EQ(asha(), 100000);
    EXPECT_EQ(shop(), 0);
    expect_books_balance();
}

TEST_F(Recovery, WaitsLongerAfterEachFailedAttempt) {
    link.faults = {Fault::lose_request, Fault::lose_request, Fault::lose_request};
    bank_a.pay("P-1", "asha", "shop", 50000);
    const std::string wait = "SELECT (extract(epoch FROM next_try_at - clock_timestamp()) * 1000)::bigint FROM job";
    const auto first = number(db_a(), wait);
    for (int i = 0; i < 2; ++i) {
        run(db_a(), "UPDATE job SET next_try_at = clock_timestamp()");
        bank_a.recover_one();
    }
    EXPECT_GT(number(db_a(), wait), first * 2);
}

TEST_F(Recovery, TwoWorkersDoNotTakeTheSameJob) {
    link.faults = {Fault::lose_request};
    bank_a.pay("P-1", "asha", "shop", 50000);
    run(db_a(), "UPDATE job SET next_try_at = clock_timestamp()");
    std::atomic<int> took{0};
    std::vector<std::thread> workers;
    for (int i = 0; i < 6; ++i) workers.emplace_back([&] { took += bank_a.recover_one(); });
    for (auto& t : workers) t.join();
    EXPECT_EQ(took, 1);
    expect_books_balance();
}

// Every crash point, with a payment Bank B accepts and one it refuses.
class CrashAt : public BanksTest, public ::testing::WithParamInterface<std::tuple<std::string, bool>> {};

TEST_P(CrashAt, EndsWithCorrectBalances) {
    const auto& [point, accepted] = GetParam();
    if (!accepted) run(db_b(), "UPDATE account SET is_open = false");
    crash::arm(point);
    EXPECT_THROW(bank_a.pay("P-1", "asha", "shop", 50000), SimulatedCrash);

    recover_everything();
    bank_a.pay("P-1", "asha", "shop", 50000);  // Asha sees an error and presses Pay again

    EXPECT_EQ(bank_a.find("P-1")->status, accepted ? "SUCCESS" : "REFUNDED");
    EXPECT_EQ(shop(), accepted ? 50000 : 0);
    expect_books_balance();
}

std::vector<std::string> all_points() {
    auto points = crash::bank_a_points;
    points.insert(points.end(), crash::bank_b_points.begin(), crash::bank_b_points.end());
    return points;
}

INSTANTIATE_TEST_SUITE_P(EveryPoint, CrashAt,
                         ::testing::Combine(::testing::ValuesIn(all_points()), ::testing::Bool()),
                         [](const auto& info) {
                             return std::get<0>(info.param) + (std::get<1>(info.param) ? "_accepted" : "_refused");
                         });
