#pragma once
#include <httplib.h>

#include <functional>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <string>

using json = nlohmann::json;

// An error the caller should see, with its HTTP status.
struct ApiError : std::runtime_error {
    ApiError(int s, const std::string& message) : std::runtime_error(message), status(s) {}
    int status;
};

namespace http {
using Handler = std::function<json(const httplib::Request&, httplib::Response&)>;

void prepare(httplib::Server& server);
httplib::Server::Handler wrap(Handler handler);
// GET /health, with an ID that changes every time the process starts.
void add_health(httplib::Server& server);
// POST /lab/crash, /lab/kill and /lab/disarm. Only added when CRASHPAY_LAB=1.
void add_lab_routes(httplib::Server& server);
void listen(httplib::Server& server, int port);
}  // namespace http
