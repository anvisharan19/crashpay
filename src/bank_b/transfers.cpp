#include "bank_b/transfers.hpp"

#include "common/crash_points.hpp"
#include "common/http.hpp"

Decision Transfers::receive(const std::string& payment_id, const std::string& to_account, std::int64_t amount) {
    crash::reached("B_BEFORE_CREDIT");
    auto c = db_.take();
    pqxx::work tx(*c);

    const auto account = tx.exec_params("SELECT is_open FROM account WHERE id = $1 FOR UPDATE", to_account);
    std::string reason;
    if (account.empty()) reason = "The shop's account does not exist";
    else if (!account[0][0].as<bool>()) reason = "The shop's account is closed";
    const bool credit = reason.empty();

    // The primary key makes this the one place where a payment ID is decided.
    // If another request is deciding the same ID right now, this waits for it.
    const auto inserted = tx.exec_params(
        "INSERT INTO incoming (payment_id, to_account, amount, decision, reason) VALUES ($1, $2, $3, $4, $5) "
        "ON CONFLICT DO NOTHING",
        payment_id, to_account, amount, credit ? "CREDITED" : "REFUSED", reason);

    if (inserted.affected_rows() == 0) {
        const auto old = tx.exec_params1(
            "SELECT to_account, amount, decision, reason FROM incoming WHERE payment_id = $1", payment_id);
        if (old[0].as<std::string>() != to_account || old[1].as<std::int64_t>() != amount)
            throw ApiError(409, "This payment ID was already used for a different payment");
        return {old[2].as<std::string>() == "CREDITED", old[3].as<std::string>(), true};
    }

    if (credit) {
        tx.exec_params("UPDATE account SET balance = balance + $2 WHERE id = $1", to_account, amount);
        tx.exec_params("INSERT INTO ledger (payment_id, account, amount) VALUES ($1, 'settlement', -$3::bigint), ($1, $2, $3::bigint)",
                       payment_id, to_account, amount);
    }
    crash::reached("B_BEFORE_COMMIT");
    tx.commit();
    crash::reached("B_AFTER_COMMIT");
    return {credit, reason, false};
}
