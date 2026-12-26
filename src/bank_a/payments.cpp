#include "bank_a/payments.hpp"

#include "common/crash_points.hpp"
#include "common/http.hpp"

namespace {
const char* const select_payment =
    "SELECT id, from_account, to_account, amount, status, reason, attempts FROM payment WHERE id = $1";

Payment read(const pqxx::row& r) {
    return {r[0].as<std::string>(), r[1].as<std::string>(), r[2].as<std::string>(), r[3].as<std::int64_t>(),
            r[4].as<std::string>(), r[5].as<std::string>(), r[6].as<int>()};
}

void note(pqxx::work& tx, const std::string& id, const std::string& what) {
    tx.exec_params("INSERT INTO payment_event (payment_id, what) VALUES ($1, $2)", id, what);
}
}  // namespace

Payment Payments::pay(const std::string& id, const std::string& from, const std::string& to, std::int64_t amount) {
    const auto held = hold(id, from, to, amount);
    if (!held.is_new || held.payment.status != "PENDING") return held.payment;
    ask_bank_b(held.payment);
    return find(id).value();
}

std::optional<Payment> Payments::find(const std::string& id) {
    auto c = db_.take();
    pqxx::work tx(*c);
    const auto rows = tx.exec_params(select_payment, id);
    if (rows.empty()) return std::nullopt;
    return read(rows[0]);
}

Payments::Held Payments::hold(const std::string& id, const std::string& from, const std::string& to,
                              std::int64_t amount) {
    auto c = db_.take();
    pqxx::work tx(*c);

    if (tx.exec_params("SELECT 1 FROM account WHERE id = $1", from).empty())
        throw ApiError(404, "The paying account does not exist");

    const auto inserted = tx.exec_params(
        "INSERT INTO payment (id, from_account, to_account, amount, status) VALUES ($1, $2, $3, $4, 'PENDING') "
        "ON CONFLICT DO NOTHING",
        id, from, to, amount);
    if (inserted.affected_rows() == 0) {
        const auto old = read(tx.exec_params1(select_payment, id));
        if (old.from != from || old.to != to || old.amount != amount)
            throw ApiError(409, "This payment ID was already used for a different payment");
        return {old, false};
    }

    Payment p{id, from, to, amount, "PENDING", "", 0};
    const auto taken =
        tx.exec_params("UPDATE account SET balance = balance - $2 WHERE id = $1 AND balance >= $2", from, amount);
    if (taken.affected_rows() == 0) {
        p.status = "DECLINED";
        p.reason = "Not enough money in the account";
        tx.exec_params("UPDATE payment SET status = $2, reason = $3, finished_at = clock_timestamp() WHERE id = $1", id,
                       p.status, p.reason);
        note(tx, id, "Declined: not enough money");
        tx.commit();
        return {p, true};
    }

    tx.exec_params(
        "INSERT INTO ledger (payment_id, step, account, amount) "
        "VALUES ($1, 'HOLD', $2, -$3::bigint), ($1, 'HOLD', 'holding', $3::bigint)",
        id, from, amount);
    // The job is saved with the hold: either both exist after a crash or neither does.
    // This request makes the first attempt itself, so recovery waits two seconds before stepping in.
    tx.exec_params("INSERT INTO job (payment_id, next_try_at) VALUES ($1, clock_timestamp() + interval '2 seconds')", id);
    note(tx, id, "Money moved to the holding account");
    crash::reached("A_BEFORE_HOLD_COMMIT");
    tx.commit();
    crash::reached("A_AFTER_HOLD");
    return {p, true};
}

void Payments::ask_bank_b(const Payment& payment) {
    const auto answer = bank_b_.send(payment.id, payment.to, payment.amount);
    if (!answer) return try_again_later(payment);
    crash::reached("A_AFTER_REPLY");
    finish(payment, *answer);
}

void Payments::finish(const Payment& payment, const BankBAnswer& answer) {
    auto c = db_.take();
    pqxx::work tx(*c);
    // Two attempts can finish at the same moment. The row lock lets one through, the other finds it done.
    const auto status = tx.exec_params1("SELECT status FROM payment WHERE id = $1 FOR UPDATE", payment.id)[0];
    if (status.as<std::string>() != "PENDING") return;

    const std::string step = answer.credited ? "SETTLE" : "REFUND";
    const std::string goes_to = answer.credited ? "settlement" : payment.from;
    tx.exec_params(
        "INSERT INTO ledger (payment_id, step, account, amount) "
        "VALUES ($1, $2, 'holding', -$4::bigint), ($1, $2, $3, $4::bigint)",
        payment.id, step, goes_to, payment.amount);
    if (!answer.credited)
        tx.exec_params("UPDATE account SET balance = balance + $2 WHERE id = $1", payment.from, payment.amount);
    tx.exec_params(
        "UPDATE payment SET status = $2, reason = $3, attempts = attempts + 1, finished_at = clock_timestamp() "
        "WHERE id = $1",
        payment.id, answer.credited ? "SUCCESS" : "REFUNDED", answer.reason);
    tx.exec_params("DELETE FROM job WHERE payment_id = $1", payment.id);
    note(tx, payment.id,
         answer.credited ? "Bank B confirmed the shop was paid" : "Bank B refused, money returned to the customer");
    crash::reached("A_BEFORE_FINISH_COMMIT");
    tx.commit();
    crash::reached("A_AFTER_FINISH");
}

void Payments::try_again_later(const Payment& payment) {
    auto c = db_.take();
    pqxx::work tx(*c);
    // Wait 0.25 s, 0.5 s, 1 s... up to 5 s between attempts.
    const auto updated = tx.exec_params(
        "UPDATE payment SET attempts = attempts + 1 WHERE id = $1 AND status = 'PENDING' RETURNING attempts", payment.id);
    if (updated.empty()) return;
    const int attempts = updated[0][0].as<int>();
    tx.exec_params(
        "UPDATE job SET next_try_at = clock_timestamp() + "
        "least(5, 0.25 * power(2, least($2::int, 10) - 1)) * interval '1 second' WHERE payment_id = $1",
        payment.id, attempts);
    if (attempts == 1) note(tx, payment.id, "No answer from Bank B, so the money stays on hold");
    tx.commit();
}

bool Payments::recover_one() {
    std::optional<Payment> payment;
    {
        auto c = db_.take();
        pqxx::work tx(*c);
        // Claim it for two seconds. If this process dies too, the claim runs out by itself.
        const auto claimed = tx.exec(
            "UPDATE job SET next_try_at = clock_timestamp() + interval '2 seconds' WHERE payment_id = ("
            "  SELECT payment_id FROM job WHERE next_try_at <= clock_timestamp() "
            "  ORDER BY next_try_at LIMIT 1 FOR UPDATE SKIP LOCKED) RETURNING payment_id");
        if (claimed.empty()) return false;
        payment = read(tx.exec_params1(select_payment, claimed[0][0].as<std::string>()));
        if (payment->attempts <= 1) note(tx, payment->id, "Recovery found the unfinished payment and asked Bank B again");
        tx.commit();
    }
    ask_bank_b(*payment);
    return true;
}
