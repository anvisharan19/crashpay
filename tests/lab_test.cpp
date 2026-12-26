#include <gtest/gtest.h>

#include <set>

#include "lab/judge.hpp"
#include "lab/scenario.hpp"

using Problems = std::vector<std::string>;

TEST(Judge, AcceptsACompletePayment) { EXPECT_EQ(judge({500, 500, 500, false, "SUCCESS"}), Problems{}); }
TEST(Judge, AcceptsAFullRefund) { EXPECT_EQ(judge({500, 0, 0, false, "REFUNDED"}), Problems{}); }
TEST(Judge, AcceptsAPaymentThatNeverStarted) { EXPECT_EQ(judge({500, 0, 0, false, ""}), Problems{}); }
TEST(Judge, FindsLostMoney) { EXPECT_EQ(judge({500, 500, 0, false, ""}), Problems{"MONEY_LOST"}); }
TEST(Judge, FindsMoneyFromNowhere) { EXPECT_EQ(judge({500, 0, 500, false, ""}), Problems{"MONEY_CREATED"}); }
TEST(Judge, FindsADoublePayment) {
    EXPECT_EQ(judge({500, 1000, 1000, false, ""}), (Problems{"CHARGED_TWICE", "SHOP_PAID_TWICE"}));
}
TEST(Judge, FindsAStuckPayment) { EXPECT_EQ(judge({500, 500, 0, true, ""}), Problems{"STUCK"}); }
TEST(Judge, FindsAWrongAnswer) {
    EXPECT_EQ(judge({500, 0, 0, false, "SUCCESS"}), Problems{"WRONG_ANSWER"});
    EXPECT_EQ(judge({500, 500, 500, false, "REFUNDED"}), Problems{"WRONG_ANSWER"});
}

TEST(Scenario, TheSameSeedGivesTheSameScenario) {
    for (std::uint64_t seed = 1; seed <= 100; ++seed)
        EXPECT_EQ(to_json(Scenario::from_seed(seed)), to_json(Scenario::from_seed(seed)));
}
TEST(Scenario, SomethingAlwaysGoesWrong) {
    for (std::uint64_t seed = 1; seed <= 1000; ++seed) {
        const auto s = Scenario::from_seed(seed);
        EXPECT_TRUE(s.crash != "none" || s.network != "none") << "seed " << seed;
    }
}
TEST(Scenario, SeedsCoverEveryFault) {
    std::set<std::string> crashes, faults;
    for (std::uint64_t seed = 1; seed <= 500; ++seed) {
        crashes.insert(Scenario::from_seed(seed).crash);
        faults.insert(Scenario::from_seed(seed).network);
    }
    EXPECT_EQ(crashes.size(), 12u);  // 8 points, 3 random kills and none
    EXPECT_EQ(faults.size(), 5u);
}
