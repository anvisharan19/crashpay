#include "simple/simple_payment.hpp"

#include "common/crash_points.hpp"

namespace simple {
namespace {
bool take_money(Pool& db, const std::string& from, std::int64_t amount) {
    auto c = db.take();
    pqxx::work tx(*c);
    const auto taken =
        tx.exec_params("UPDATE account SET balance = balance - $2 WHERE id = $1 AND balance >= $2", from, amount);
    crash::reached("A_BEFORE_HOLD_COMMIT");
    tx.commit();
    return taken.affected_rows() == 1;
}

void give_back(Pool& db, const std::string& from, std::int64_t amount) {
    auto c = db.take();
    pqxx::work tx(*c);
    tx.exec_params("UPDATE account SET balance = balance + $2 WHERE id = $1", from, amount);
    crash::reached("A_BEFORE_FINISH_COMMIT");
    tx.commit();
}
}  // namespace

void add_payment_route(httplib::Server& bank_a, Pool& db, const std::string& bank_b_url) {
    const auto path = bank_b_url.find('/', bank_b_url.find("://") + 3);
    const auto host = bank_b_url.substr(0, path);
    const auto prefix = path == std::string::npos ? "" : bank_b_url.substr(path);

    bank_a.Post("/simple/payments", http::wrap([&db, host, prefix](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        const auto from = body.at("from").get<std::string>();
        const auto amount = body.at("amount_paise").get<std::int64_t>();

        if (!take_money(db, from, amount)) return json{{"status", "DECLINED"}};
        crash::reached("A_AFTER_HOLD");

        httplib::Client bank_b(host);
        bank_b.set_connection_timeout(1);
        bank_b.set_read_timeout(1, 500000);
        const json message = {{"to", body.at("to")}, {"amount_paise", amount}};
        const auto res = bank_b.Post(prefix + "/simple/credits", message.dump(), "application/json");
        crash::reached("A_AFTER_REPLY");

        const bool answered = res && res->status == 200;
        const bool credited = answered && json::parse(res->body).value("credited", false);
        if (credited) crash::reached("A_BEFORE_FINISH_COMMIT");
        else give_back(db, from, amount);
        crash::reached("A_AFTER_FINISH");

        if (!answered) throw ApiError(502, "The payment failed. Please try again.");
        return json{{"status", credited ? "SUCCESS" : "REFUNDED"}};
    }));
}

void add_credit_route(httplib::Server& bank_b, Pool& db) {
    bank_b.Post("/simple/credits", http::wrap([&db](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        crash::reached("B_BEFORE_CREDIT");
        auto c = db.take();
        pqxx::work tx(*c);
        const auto credited = tx.exec_params("UPDATE account SET balance = balance + $2 WHERE id = $1 AND is_open",
                                             body.at("to").get<std::string>(), body.at("amount_paise").get<std::int64_t>());
        crash::reached("B_BEFORE_COMMIT");
        tx.commit();
        crash::reached("B_AFTER_COMMIT");
        return json{{"credited", credited.affected_rows() == 1}};
    }));
}
}  // namespace simple
