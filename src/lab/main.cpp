#include "common/env.hpp"
#include "lab/command_line.hpp"
#include "lab/lab.hpp"

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "run") return run_from_command_line({argv + 2, argv + argc});

    Pool db_a(env("BANK_A_DATABASE_URL", ""), 16), db_b(env("BANK_B_DATABASE_URL", ""), 16);
    db_a.wait_until_ready();
    db_b.wait_until_ready();
    const auto bank_a = env("BANK_A_URL", "http://bank-a:8080"), bank_b = env("BANK_B_URL", "http://bank-b:8080");
    FaultyLink link(bank_b);
    Lab lab(db_a, db_b, link, bank_a, bank_b);

    httplib::Server server;
    http::prepare(server);
    http::add_health(server);
    link.add_routes(server);

    const auto version_in = [](const json& body) {
        const auto version = body.value("version", "crashpay");
        if (version != "crashpay" && version != "simple") throw ApiError(400, "The version is crashpay or simple");
        return version;
    };
    server.Post("/api/runs", http::wrap([&](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        return lab.run(Scenario::from_seed(body.at("seed").get<std::uint64_t>()), version_in(body));
    }));
    server.Get("/api/audit", http::wrap([&](auto&, auto&) { return lab.audit(); }));
    server.Post("/api/demo", http::wrap([&](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        return json{{"id", lab.start_demo(version_in(body), body.value("crash", "none"), body.value("network", "none"),
                                          body.value("shop_open", true))}};
    }));
    server.Get(R"(/api/demo/([a-z0-9-]+))",
               http::wrap([&](const httplib::Request& req, auto&) { return lab.demo_state(req.matches[1]); }));

    server.set_mount_point("/", env("WEB_ROOT", "/srv/web"));
    http::listen(server, 8080);
}
