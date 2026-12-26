#pragma once
#include <cstdint>
#include <optional>
#include <string>

struct BankBAnswer {
    bool credited;
    std::string reason;
};

// How Bank A talks to Bank B. An empty answer means "we don't know what happened",
// which is different from a refusal.
class BankBLink {
public:
    virtual ~BankBLink() = default;
    virtual std::optional<BankBAnswer> send(const std::string& payment_id, const std::string& to_account,
                                            std::int64_t amount) = 0;
};

class HttpBankBLink : public BankBLink {
public:
    explicit HttpBankBLink(const std::string& url);
    std::optional<BankBAnswer> send(const std::string& payment_id, const std::string& to_account,
                                    std::int64_t amount) override;

private:
    std::string host_;
    std::string prefix_;
};
