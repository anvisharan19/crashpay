#include "bank_a/bank_b_link.hpp"

#include <memory>

#include "common/http.hpp"

HttpBankBLink::HttpBankBLink(const std::string& url) {
    const auto path = url.find('/', url.find("://") + 3);
    host_ = url.substr(0, path);
    if (path != std::string::npos) prefix_ = url.substr(path);
}

std::optional<BankBAnswer> HttpBankBLink::send(const std::string& payment_id, const std::string& to_account,
                                               std::int64_t amount) {
    // One connection for each thread, kept open between payments.
    thread_local std::unique_ptr<httplib::Client> client;
    if (!client) {
        client = std::make_unique<httplib::Client>(host_);
        client->set_keep_alive(true);
        client->set_tcp_nodelay(true);
        client->set_connection_timeout(1);
        client->set_read_timeout(1, 500000);
    }
    const json body = {{"to", to_account}, {"amount_paise", amount}};
    const auto res = client->Put(prefix_ + "/transfers/" + payment_id, body.dump(), "application/json");

    // A timeout, a dropped connection or any error status proves nothing about the money.
    if (!res || res->status != 200) return std::nullopt;
    const auto reply = json::parse(res->body, nullptr, false);
    if (!reply.is_object()) return std::nullopt;
    const auto decision = reply.value("decision", "");
    if (decision == "CREDITED") return BankBAnswer{true, ""};
    if (decision == "REFUSED") return BankBAnswer{false, reply.value("reason", "")};
    return std::nullopt;
}
