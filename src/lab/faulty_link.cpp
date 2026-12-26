#include "lab/faulty_link.hpp"

#include <thread>

void FaultyLink::add_routes(httplib::Server& server) {
    const auto handler = [this](const httplib::Request& req, httplib::Response& res) { handle(req, res); };
    server.Put("/link(/.*)", handler);
    server.Post("/link(/.*)", handler);
}

void FaultyLink::arm(const std::string& fault) {
    std::lock_guard lock(mutex_);
    fault_ = fault;
    kept_back_.clear();
}

httplib::Result FaultyLink::forward(const Message& m) {
    httplib::Client client(bank_b_);
    client.set_connection_timeout(1);
    client.set_read_timeout(2);
    client.set_tcp_nodelay(true);
    return m.method == "PUT" ? client.Put(m.path, m.body, "application/json")
                             : client.Post(m.path, m.body, "application/json");
}

void FaultyLink::handle(const httplib::Request& req, httplib::Response& res) {
    const Message message{req.method, req.matches[1], req.body};
    std::string fault;
    {
        std::lock_guard lock(mutex_);
        fault = fault_;
        fault_ = "none";
        if (fault == "LATE_COPY") kept_back_.push_back(message);
    }
    // 504 stands in for silence. Bank A treats it exactly like a timeout, and the run stays quick.
    res.status = 504;
    if (fault == "LOSE_REQUEST") return;

    std::thread copy;
    if (fault == "SEND_TWICE") copy = std::thread([&] { forward(message); });
    const auto reply = forward(message);
    if (copy.joinable()) copy.join();

    if (!reply || fault == "LOSE_REPLY") return;
    res.status = reply->status;
    res.set_content(reply->body, "application/json");
}

int FaultyLink::deliver_late_copies() {
    std::vector<Message> copies;
    {
        std::lock_guard lock(mutex_);
        copies.swap(kept_back_);
    }
    int arrived = 0;
    for (const auto& m : copies) {
        const auto res = forward(m);
        if (res && res->status == 200) ++arrived;
    }
    return arrived;
}
