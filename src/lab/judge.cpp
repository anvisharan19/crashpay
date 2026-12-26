#include "lab/judge.hpp"

std::vector<std::string> judge(const Outcome& o) {
    std::vector<std::string> problems;
    if (o.still_pending) problems.push_back("STUCK");
    if (o.charged > o.received && !o.still_pending) problems.push_back("MONEY_LOST");
    if (o.received > o.charged) problems.push_back("MONEY_CREATED");
    if (o.charged > o.amount) problems.push_back("CHARGED_TWICE");
    if (o.received > o.amount) problems.push_back("SHOP_PAID_TWICE");
    if (problems.empty() && o.told == "SUCCESS" && o.received == 0) problems.push_back("WRONG_ANSWER");
    if (problems.empty() && o.told == "REFUNDED" && o.charged != 0) problems.push_back("WRONG_ANSWER");
    return problems;
}
