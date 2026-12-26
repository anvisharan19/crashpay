#include "support.hpp"

#include <fstream>
#include <sstream>

#include "common/env.hpp"

namespace {
const std::string server = env("TEST_DATABASE_URL", "postgresql://crashpay:crashpay@localhost/");

void create(const std::string& name) {
    pqxx::connection c(server + "postgres");
    pqxx::nontransaction tx(c);
    tx.exec("DROP DATABASE IF EXISTS " + name + " WITH (FORCE)");
    tx.exec("CREATE DATABASE " + name);
    std::stringstream schema;
    schema << std::ifstream("sql/" + name + ".sql").rdbuf();
    pqxx::connection fresh(server + name);
    pqxx::work w(fresh);
    w.exec(schema.str());
    w.commit();
}
}  // namespace

std::optional<BankBAnswer> TestLink::send(const std::string& id, const std::string& to, std::int64_t amount) {
    ++sent;
    std::optional<Fault> fault;
    if (!faults.empty()) {
        fault = faults.front();
        faults.pop_front();
    }
    if (fault == Fault::lose_request) return std::nullopt;
    const auto d = bank_b_.receive(id, to, amount);
    if (fault == Fault::lose_reply) return std::nullopt;
    if (fault == Fault::send_twice) bank_b_.receive(id, to, amount);
    return BankBAnswer{d.credited, d.reason};
}

Pool& BanksTest::db_a() {
    static Pool pool(server + "bank_a", 16);
    return pool;
}
Pool& BanksTest::db_b() {
    static Pool pool(server + "bank_b", 16);
    return pool;
}

void BanksTest::SetUpTestSuite() {
    static const bool once = [] {
        create("bank_a");
        create("bank_b");
        return true;
    }();
    (void)once;
}

void BanksTest::SetUp() {
    crash::set_action([](int) { throw SimulatedCrash{}; });
    run(db_a(), "TRUNCATE account, payment, ledger, job, payment_event");
    run(db_b(), "TRUNCATE account, incoming, ledger");
    run(db_a(), "INSERT INTO account VALUES ('asha', 'Asha', 100000, 100000)");
    run(db_b(), "INSERT INTO account VALUES ('shop', 'Shop', 0, 0, true)");
}

void BanksTest::TearDown() { crash::disarm(); }

std::int64_t BanksTest::number(Pool& db, const std::string& sql) {
    auto c = db.take();
    pqxx::work tx(*c);
    return tx.exec(sql)[0][0].as<std::int64_t>();
}
std::string BanksTest::text(Pool& db, const std::string& sql) {
    auto c = db.take();
    pqxx::work tx(*c);
    return tx.exec(sql)[0][0].as<std::string>();
}
void BanksTest::run(Pool& db, const std::string& sql) {
    auto c = db.take();
    pqxx::work tx(*c);
    tx.exec(sql);
    tx.commit();
}

void BanksTest::recover_everything() {
    for (int i = 0; i < 50; ++i) {
        run(db_a(), "UPDATE job SET next_try_at = clock_timestamp()");
        if (!bank_a.recover_one()) return;
    }
    FAIL() << "still unfinished after 50 attempts";
}

void BanksTest::expect_books_balance() {
    EXPECT_EQ(held(), 0);
    EXPECT_EQ(number(db_a(), "SELECT count(*) FROM job"), 0);
    EXPECT_EQ(number(db_a(), "SELECT coalesce(sum(amount), 0)::bigint FROM ledger"), 0);
    EXPECT_EQ(number(db_b(), "SELECT coalesce(sum(amount), 0)::bigint FROM ledger"), 0);
    const std::string settled = "SELECT coalesce(sum(amount), 0)::bigint FROM ledger WHERE account = 'settlement'";
    EXPECT_EQ(number(db_a(), settled) + number(db_b(), settled), 0) << "the banks disagree";
    EXPECT_EQ(asha() + shop(), 100000);
}
