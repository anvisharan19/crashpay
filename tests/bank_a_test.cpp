#include <thread>

#include "support.hpp"

class BankA : public BanksTest {};

TEST_F(BankA, MovesTheMoney) {
    EXPECT_EQ(bank_a.pay("P-1", "asha", "shop", 50000).status, "SUCCESS");
    EXPECT_EQ(asha(), 50000);
    EXPECT_EQ(shop(), 50000);
    expect_books_balance();
}

TEST_F(BankA, PayingAgainWithTheSameIdChangesNothing) {
    bank_a.pay("P-1", "asha", "shop", 50000);
    EXPECT_EQ(bank_a.pay("P-1", "asha", "shop", 50000).status, "SUCCESS");
    EXPECT_EQ(asha(), 50000);
    EXPECT_EQ(link.sent, 1);
    expect_books_balance();
}

TEST_F(BankA, ChargesOnceWhenPressedManyTimesTogether) {
    std::vector<std::thread> presses;
    for (int i = 0; i < 12; ++i) presses.emplace_back([&] { bank_a.pay("P-1", "asha", "shop", 50000); });
    for (auto& t : presses) t.join();
    EXPECT_EQ(asha(), 50000);
    expect_books_balance();
}

TEST_F(BankA, RejectsAReusedIdWithAnotherAmount) {
    bank_a.pay("P-1", "asha", "shop", 50000);
    EXPECT_THROW(bank_a.pay("P-1", "asha", "shop", 100), ApiError);
    EXPECT_EQ(asha(), 50000);
}

TEST_F(BankA, DeclinesWhenThereIsNotEnoughMoney) {
    EXPECT_EQ(bank_a.pay("P-1", "asha", "shop", 100001).status, "DECLINED");
    EXPECT_EQ(link.sent, 0);
    expect_books_balance();
}

TEST_F(BankA, NeverOverspendsWithDifferentPaymentsAtOnce) {
    std::vector<std::thread> payments;
    for (int i = 0; i < 8; ++i)
        payments.emplace_back([&, i] { bank_a.pay("P-" + std::to_string(i), "asha", "shop", 30000); });
    for (auto& t : payments) t.join();
    EXPECT_EQ(shop(), 90000);
    EXPECT_EQ(number(db_a(), "SELECT count(*) FROM payment WHERE status = 'DECLINED'"), 5);
    expect_books_balance();
}

TEST_F(BankA, RejectsAnUnknownCustomer) {
    EXPECT_THROW(bank_a.pay("P-1", "nobody", "shop", 100), ApiError);
    EXPECT_FALSE(bank_a.find("P-1").has_value());
}

TEST_F(BankA, RefundsWhenBankBRefuses) {
    run(db_b(), "UPDATE account SET is_open = false");
    const auto p = bank_a.pay("P-1", "asha", "shop", 50000);
    EXPECT_EQ(p.status, "REFUNDED");
    EXPECT_EQ(p.reason, "The shop's account is closed");
    EXPECT_EQ(asha(), 100000);
    expect_books_balance();
}
