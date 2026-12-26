#include <iostream>
#include <thread>

#include "bank_a/payments.hpp"
#include "common/env.hpp"
#include "common/http.hpp"
#include "simple/simple_payment.hpp"

namespace {
json to_json(const Payment& p) {
    return {{"id", p.id},         {"from", p.from},     {"to", p.to},           {"amount_paise", p.amount},
            {"status", p.status}, {"reason", p.reason}, {"attempts", p.attempts}};
}

void keep_recovering(Payments& payments) {
    for (;;) {
        bool found = false;
        try {
            found = payments.recover_one();
        } catch (const std::exception& e) {
            std::cerr << "recovery: " << e.what() << std::endl;
        }
        if (!found) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}
}  // namespace

int main() {
    Pool db(env("DATABASE_URL", ""), 32);
    db.wait_until_ready();
    const auto bank_b_url = env("BANK_B_URL", "http://bank-b:8080");
    HttpBankBLink bank_b(bank_b_url);
    Payments payments(db, bank_b);

    for (int i = 0; i < 4; ++i) std::thread(keep_recovering, std::ref(payments)).detach();

    httplib::Server server;
    http::prepare(server);
    http::add_health(server);

    // The customer's app chooses the ID before the first press and reuses it for every retry.
    server.Put(R"(/payments/([A-Za-z0-9_-]{1,64}))", http::wrap([&](const httplib::Request& req, httplib::Response& res) {
        const auto body = json::parse(req.body);
        const auto amount = body.at("amount_paise").get<std::int64_t>();
        if (amount <= 0 || amount > 10'000'000) throw ApiError(400, "The amount must be between 1 paisa and 1 lakh rupees");
        const auto p = payments.pay(req.matches[1], body.at("from").get<std::string>(), body.at("to").get<std::string>(), amount);
        if (p.status == "PENDING") res.status = 202;
        return to_json(p);
    }));
    server.Get(R"(/payments/([A-Za-z0-9_-]{1,64}))", http::wrap([&](const httplib::Request& req, auto&) {
        const auto p = payments.find(req.matches[1]);
        if (!p) throw ApiError(404, "No payment has this ID");
        return to_json(*p);
    }));

    if (env("CRASHPAY_LAB", "0") == "1") {
        http::add_lab_routes(server);
        simple::add_payment_route(server, db, bank_b_url);
    }
    http::listen(server, 8080);
}
