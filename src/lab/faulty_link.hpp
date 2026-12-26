#pragma once
#include <mutex>
#include <string>
#include <vector>

#include "common/http.hpp"

// Sits on the network between Bank A and Bank B and passes messages on.
// It can lose, repeat or delay one, so the banks need no test code for network faults.
class FaultyLink {
public:
    explicit FaultyLink(std::string bank_b) : bank_b_(std::move(bank_b)) {}
    void add_routes(httplib::Server& server);

    // The next message gets this fault.
    void arm(const std::string& fault);
    // Send the copies that were kept back. Returns how many arrived.
    int deliver_late_copies();

private:
    struct Message {
        std::string method, path, body;
    };
    httplib::Result forward(const Message& m);
    void handle(const httplib::Request& req, httplib::Response& res);

    std::string bank_b_;
    std::mutex mutex_;
    std::string fault_ = "none";
    std::vector<Message> kept_back_;
};
