#include <thread>

#include "support.hpp"

class BankB : public BanksTest {};

TEST_F(BankB, CreditsTheShop) {
    const auto d = bank_b.receive("P-1", "shop", 50000);
    EXPECT_TRUE(d.credited);
    EXPECT_FALSE(d.repeated);
    EXPECT_EQ(shop(), 50000);
}

TEST_F(BankB, RepeatsItsAnswerWithoutPayingAgain) {
    bank_b.receive("P-1", "shop", 50000);
    const auto again = bank_b.receive("P-1", "shop", 50000);
    EXPECT_TRUE(again.credited);
    EXPECT_TRUE(again.repeated);
    EXPECT_EQ(shop(), 50000);
}

TEST_F(BankB, PaysOnceWhenCopiesArriveTogether) {
    std::vector<std::thread> copies;
    for (int i = 0; i < 12; ++i) copies.emplace_back([&] { bank_b.receive("P-1", "shop", 50000); });
    for (auto& t : copies) t.join();
    EXPECT_EQ(shop(), 50000);
}

TEST_F(BankB, RefusesAClosedAccount) {
    run(db_b(), "UPDATE account SET is_open = false");
    const auto d = bank_b.receive("P-1", "shop", 50000);
    EXPECT_FALSE(d.credited);
    EXPECT_EQ(d.reason, "The shop's account is closed");
    EXPECT_EQ(shop(), 0);
}

TEST_F(BankB, RefusesAnUnknownAccount) { EXPECT_FALSE(bank_b.receive("P-1", "nobody", 50000).credited); }

TEST_F(BankB, KeepsRefusingAfterTheAccountReopens) {
    run(db_b(), "UPDATE account SET is_open = false");
    bank_b.receive("P-1", "shop", 50000);
    run(db_b(), "UPDATE account SET is_open = true");
    EXPECT_FALSE(bank_b.receive("P-1", "shop", 50000).credited);
    EXPECT_EQ(shop(), 0);
}

TEST_F(BankB, RejectsAReusedIdWithAnotherAmount) {
    bank_b.receive("P-1", "shop", 50000);
    EXPECT_THROW(bank_b.receive("P-1", "shop", 60000), ApiError);
    EXPECT_EQ(shop(), 50000);
}
