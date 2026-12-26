#include "common/http.hpp"

#include <algorithm>
#include <iostream>
#include <pqxx/pqxx>
#include <random>

#include "common/crash_points.hpp"

namespace http {

void prepare(httplib::Server& server) {
    server.new_task_queue = [] { return new httplib::ThreadPool(128); };
    server.set_keep_alive_max_count(100000);
    server.set_tcp_nodelay(true);
    server.set_payload_max_length(64 * 1024);
}

httplib::Server::Handler wrap(Handler handler) {
    return [handler = std::move(handler)](const httplib::Request& req, httplib::Response& res) {
        json body;
        try {
            res.status = 200;
            body = handler(req, res);
        } catch (const ApiError& e) {
            res.status = e.status;
            body = {{"error", e.what()}};
        } catch (const json::exception&) {
            res.status = 400;
            body = {{"error", "The request body is not valid"}};
        } catch (const std::exception& e) {
            std::cerr << req.method << " " << req.path << ": " << e.what() << std::endl;
            res.status = 500;
            body = {{"error", "Something went wrong. It is safe to send the same payment ID again."}};
        }
        res.set_content(body.dump(), "application/json");
    };
}

void add_health(httplib::Server& server) {
    static const std::string boot = std::to_string(std::random_device{}());
    server.Get("/health", wrap([](auto&, auto&) { return json{{"ok", true}, {"boot", boot}}; }));
}

void add_lab_routes(httplib::Server& server) {
    server.Post("/lab/crash", wrap([](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        const auto point = body.at("point").get<std::string>();
        const auto known = [&](const auto& list) { return std::find(list.begin(), list.end(), point) != list.end(); };
        if (!known(crash::bank_a_points) && !known(crash::bank_b_points)) throw ApiError(400, "Unknown crash point");
        crash::arm(point, body.value("restart_after_ms", 0));
        return json{{"armed", point}};
    }));
    server.Post("/lab/kill", wrap([](const httplib::Request& req, auto&) {
        const auto body = json::parse(req.body);
        crash::kill_later(body.value("after_ms", 0), body.value("restart_after_ms", 0));
        return json{{"ok", true}};
    }));
    server.Post("/lab/disarm", wrap([](auto&, auto&) {
        crash::disarm();
        return json{{"ok", true}};
    }));
}

void listen(httplib::Server& server, int port) {
    std::cout << "listening on port " << port << std::endl;
    int fd = -1;
    server.set_socket_options([&fd](socket_t s) {
        httplib::default_socket_options(s);
        fd = s;
    });
    if (!server.bind_to_port("0.0.0.0", port)) throw std::runtime_error("could not open the port");
    // The library lets only 5 new connections wait. More than that at once are dropped, and Linux tries
    // again a second later, which is longer than Bank A waits. Calling listen again raises the limit.
    ::listen(fd, 512);
    if (!server.listen_after_bind()) throw std::runtime_error("the server stopped");
}

}  // namespace http
