#include "bank_b/transfers.hpp"
#include "common/env.hpp"
#include "common/http.hpp"
#include "simple/simple_payment.hpp"

int main() {
    Pool db(env("DATABASE_URL", ""), 32);
    db.wait_until_ready();
    Transfers transfers(db);

    httplib::Server server;
    http::prepare(server);
    http::add_health(server);

    server.Put(R"(/transfers/([A-Za-z0-9_-]{1,64}))", http::wrap([&](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        const auto amount = body.at("amount_paise").get<std::int64_t>();
        if (amount <= 0) throw ApiError(400, "The amount must be more than zero");
        const auto d = transfers.receive(req.matches[1], body.at("to").get<std::string>(), amount);
        return json{{"decision", d.credited ? "CREDITED" : "REFUSED"}, {"reason", d.reason}, {"repeated", d.repeated}};
    }));

    if (env("CRASHPAY_LAB", "0") == "1") {
        http::add_lab_routes(server);
        simple::add_credit_route(server, db);
    }
    http::listen(server, 8080);
}
