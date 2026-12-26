#pragma once
#include <string>

#include "common/db.hpp"
#include "common/http.hpp"

// The payment most people would write first: take the money, call the other bank,
// and give the money back if that fails. No payment ID, no holding account, no saved job.
// It only exists so the Crash Lab can show what goes wrong without them.
namespace simple {
void add_payment_route(httplib::Server& bank_a, Pool& db, const std::string& bank_b_url);
void add_credit_route(httplib::Server& bank_b, Pool& db);
}  // namespace simple
