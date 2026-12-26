#include "lab/lab.hpp"

#include <chrono>
#include <thread>

#include "common/crash_points.hpp"
#include "common/env.hpp"
#include "lab/judge.hpp"

using Clock = std::chrono::steady_clock;

namespace {
// A payment that is still pending after this long counts as stuck.
const int stuck_after_ms = std::stoi(env("LAB_STUCK_AFTER_MS", "20000"));

void pause(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

std::int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

bool is_point(const std::vector<std::string>& points, const std::string& name) {
    return std::find(points.begin(), points.end(), name) != points.end();
}

httplib::Client connect(const std::string& bank, int read_seconds) {
    httplib::Client client(bank);
    client.set_connection_timeout(1);
    client.set_read_timeout(read_seconds);
    client.set_tcp_nodelay(true);
    return client;
}
}  // namespace

Lab::Lab(Pool& db_a, Pool& db_b, FaultyLink& link, std::string bank_a, std::string bank_b)
    : db_a_(db_a), db_b_(db_b), link_(link), bank_a_(std::move(bank_a)), bank_b_(std::move(bank_b)) {}

std::string Lab::boot_id(const std::string& bank) {
    auto client = connect(bank, 1);
    const auto res = client.Get("/health");
    return res && res->status == 200 ? json::parse(res->body).value("boot", "") : "";
}

bool Lab::wait_until_up(int timeout_ms) {
    const auto end = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (Clock::now() < end) {
        if (!boot_id(bank_a_).empty() && !boot_id(bank_b_).empty()) return true;
        pause(10);
    }
    return false;
}

std::string Lab::new_run_id(const std::string& version) {
    static std::atomic<int> counter{0};
    return version + "-" + std::to_string(now_ms()) + "-" + std::to_string(++counter);
}

void Lab::open_accounts(const std::string& run_id, int count, bool shop_open, std::int64_t opening) {
    auto a = db_a_.take();
    auto b = db_b_.take();
    pqxx::work in_a(*a), in_b(*b);
    in_a.exec_params(
        "INSERT INTO account (id, name, opening, balance) SELECT $1 || '-c' || n, 'Customer', $3::bigint, $3::bigint "
        "FROM generate_series(1, $2::int) n",
        run_id, count, opening);
    in_b.exec_params(
        "INSERT INTO account (id, name, balance, is_open) SELECT $1 || '-s' || n, 'Shop', 0, $3::boolean "
        "FROM generate_series(1, $2::int) n",
        run_id, count, shop_open);
    in_a.commit();
    in_b.commit();
}

// Presses Pay once. Returns the status the customer sees, or "" for an error or no answer.
std::string Lab::press_pay(const std::string& version, const std::string& run_id, int n, std::int64_t amount) {
    const auto number = std::to_string(n);
    const json body = {{"from", run_id + "-c" + number}, {"to", run_id + "-s" + number}, {"amount_paise", amount}};
    auto client = connect(bank_a_, 5);
    const auto res = version == "simple"
                         ? client.Post("/simple/payments", body.dump(), "application/json")
                         : client.Put("/payments/" + run_id + "-p" + number, body.dump(), "application/json");
    if (!res || (res->status != 200 && res->status != 202)) return "";
    return json::parse(res->body).value("status", "");
}

void Lab::post(const std::string& bank, const std::string& path, const json& body) {
    auto client = connect(bank, 1);
    const auto res = client.Post(path, body.dump(), "application/json");
    if (!res || res->status != 200) throw std::runtime_error("the lab could not reach " + bank + path);
}

void Lab::ask_to_die(const std::string& bank, const json& when) {
    // With a delay of 0 ms the bank can be dead before it answers, so silence is fine here.
    connect(bank, 1).Post("/lab/kill", when.dump(), "application/json");
}

void Lab::set_up_faults(const Scenario& s, int restart_after_ms) {
    post(bank_a_, "/lab/disarm", json::object());
    post(bank_b_, "/lab/disarm", json::object());
    link_.arm(s.network);
    const json at_point = {{"point", s.crash}, {"restart_after_ms", restart_after_ms}};
    const json at_random = {{"after_ms", s.crash_after_ms}, {"restart_after_ms", restart_after_ms}};
    if (is_point(crash::bank_a_points, s.crash)) post(bank_a_, "/lab/crash", at_point);
    if (is_point(crash::bank_b_points, s.crash)) post(bank_b_, "/lab/crash", at_point);
    if (s.crash == "RANDOM_A" || s.crash == "RANDOM_BOTH") ask_to_die(bank_a_, at_random);
    if (s.crash == "RANDOM_B" || s.crash == "RANDOM_BOTH") ask_to_die(bank_b_, at_random);
}

bool Lab::wait_until_finished(const std::string& run_id, int timeout_ms) {
    const auto end = Clock::now() + std::chrono::milliseconds(timeout_ms);
    while (Clock::now() < end) {
        {
            auto c = db_a_.take();
            pqxx::work tx(*c);
            if (tx.exec_params("SELECT 1 FROM payment WHERE starts_with(id, $1) AND status = 'PENDING' LIMIT 1", run_id).empty())
                return true;
        }
        pause(20);
    }
    return false;
}

void Lab::deliver_late_copies(const std::string& run_id) {
    // Open the shops first. If a refusal had been forgotten, the late copy would now be paid.
    {
        auto c = db_b_.take();
        pqxx::work tx(*c);
        tx.exec_params("UPDATE account SET is_open = true WHERE starts_with(id, $1)", run_id);
        tx.commit();
    }
    link_.deliver_late_copies();
}

json Lab::run(const Scenario& s, const std::string& version) {
    std::lock_guard lock(one_at_a_time_);
    const auto started = Clock::now();
    if (!wait_until_up()) throw std::runtime_error("the banks are not running");
    const auto run_id = new_run_id(version);
    const std::int64_t opening = 100'000'000;
    open_accounts(run_id, s.payments, s.shop_open, opening);
    const auto boot_a = boot_id(bank_a_), boot_b = boot_id(bank_b_);
    set_up_faults(s, 0);

    std::vector<Outcome> outcomes(s.payments);
    std::vector<std::thread> customers;
    for (int i = 0; i < s.payments; ++i) {
        customers.emplace_back([&, i] {
            for (int press = 0; press < s.presses; ++press) {
                if (press > 0) wait_until_up();
                outcomes[i].told = press_pay(version, run_id, i + 1, s.amount);
                if (!outcomes[i].told.empty()) break;
            }
        });
    }
    for (auto& t : customers) t.join();

    // A random kill can still be on its way if every payment was quick.
    if (s.crash.rfind("RANDOM", 0) == 0) pause(s.crash_after_ms);
    pause(10);
    if (!wait_until_up()) throw std::runtime_error("a bank did not come back");
    const bool crash_landed = boot_id(bank_a_) != boot_a || boot_id(bank_b_) != boot_b;
    post(bank_a_, "/lab/disarm", json::object());
    post(bank_b_, "/lab/disarm", json::object());

    wait_until_finished(run_id, stuck_after_ms);
    const auto recovered = Clock::now();
    deliver_late_copies(run_id);

    // Read the result from the databases, not from the banks' own answers.
    json problems = json::array();
    auto a = db_a_.take();
    auto b = db_b_.take();
    pqxx::work in_a(*a), in_b(*b);
    for (int i = 0; i < s.payments; ++i) {
        auto& o = outcomes[i];
        const auto n = std::to_string(i + 1);
        o.amount = s.amount;
        o.charged = opening - in_a.exec_params1("SELECT balance FROM account WHERE id = $1", run_id + "-c" + n)[0].as<std::int64_t>();
        o.received = in_b.exec_params1("SELECT balance FROM account WHERE id = $1", run_id + "-s" + n)[0].as<std::int64_t>();
        o.still_pending = !in_a.exec_params("SELECT 1 FROM payment WHERE id = $1 AND status = 'PENDING'", run_id + "-p" + n).empty();
        for (const auto& kind : judge(o))
            problems.push_back({{"payment", i + 1}, {"kind", kind}, {"charged", o.charged}, {"received", o.received}});
    }

    const auto ms = [&](auto until) { return std::chrono::duration_cast<std::chrono::milliseconds>(until - started).count(); };
    return {{"version", version},           {"scenario", to_json(s)},     {"crash_landed", crash_landed},
            {"problems", problems},         {"passed", problems.empty()}, {"finished_after_ms", ms(recovered)}};
}

json Lab::audit() {
    auto a = db_a_.take();
    auto b = db_b_.take();
    pqxx::work in_a(*a), in_b(*b);
    const auto one = [](pqxx::work& tx, const std::string& sql) { return tx.exec1(sql)[0].as<std::string>(""); };

    const std::string settled = "SELECT coalesce(sum(amount), 0) FROM ledger WHERE account = 'settlement'";
    const auto owed_by_a = std::stoll(one(in_a, settled)), owed_to_b = std::stoll(one(in_b, settled));
    // The simple version keeps no ledger, so its accounts are left out.
    const std::string wrong_balances =
        "SELECT count(*) FROM account a WHERE NOT starts_with(id, 'simple') AND balance <> opening + "
        "coalesce((SELECT sum(amount) FROM ledger l WHERE l.account = a.id), 0)";
    const auto paid_a = one(in_a, "SELECT md5(string_agg(id || ':' || amount, ',' ORDER BY id COLLATE \"C\")) FROM payment WHERE status = 'SUCCESS'");
    const auto paid_b = one(in_b, "SELECT md5(string_agg(payment_id || ':' || amount, ',' ORDER BY payment_id COLLATE \"C\")) FROM incoming WHERE decision = 'CREDITED'");

    json checks = {
        {"no_payment_is_unfinished", one(in_a, "SELECT count(*) FROM payment WHERE status = 'PENDING'") == "0"},
        {"holding_account_is_empty", one(in_a, "SELECT coalesce(sum(amount), 0) FROM ledger WHERE account = 'holding'") == "0"},
        {"both_banks_agree_on_the_total", owed_by_a + owed_to_b == 0},
        {"both_banks_list_the_same_payments", paid_a == paid_b},
        {"bank_a_balances_match_its_ledger", one(in_a, wrong_balances) == "0"},
        {"bank_b_balances_match_its_ledger", one(in_b, wrong_balances) == "0"},
    };
    bool passed = true;
    for (const auto& check : checks) passed = passed && check.get<bool>();
    return {{"passed", passed},
            {"checks", checks},
            {"payments", std::stoll(one(in_a, "SELECT count(*) FROM payment"))},
            {"moved_paise", owed_by_a}};
}

// ---------------------------------------------------------------- demo for the dashboard

struct Lab::Demo {
    std::string id, version;
    Scenario scenario;
    std::mutex mutex;
    json log = json::array();
    std::atomic<bool> a_up{true}, b_up{true}, done{false};
    std::string told;

    void say(const std::string& who, const std::string& what) {
        std::lock_guard lock(mutex);
        log.push_back({{"at", now_ms()}, {"who", who}, {"what", what}});
    }
};

namespace {
const std::int64_t demo_opening = 200000, demo_amount = 50000;
}

std::string Lab::start_demo(const std::string& version, const std::string& crash, const std::string& network,
                            bool shop_open) {
    auto demo = std::make_shared<Demo>();
    demo->id = new_run_id(version);
    demo->version = version;
    demo->scenario.crash = crash;
    demo->scenario.network = network;
    demo->scenario.shop_open = shop_open;
    {
        std::lock_guard lock(demos_mutex_);
        if (demos_.size() > 200) demos_.clear();
        demos_[demo->id] = demo;
    }
    open_accounts(demo->id, 1, shop_open, demo_opening);
    std::thread([this, demo] {
        try {
            play_demo(demo);
        } catch (const std::exception& e) {
            demo->say("Lab", std::string("The demo stopped: ") + e.what());
        }
        demo->done = true;
    }).detach();
    return demo->id;
}

void Lab::play_demo(std::shared_ptr<Demo> demo) {
    std::lock_guard lock(one_at_a_time_);
    if (!wait_until_up()) throw std::runtime_error("the banks are not running");
    set_up_faults(demo->scenario, 2500);

    // Watch both banks, so the timeline shows when one dies and comes back.
    std::atomic<bool> watching{true};
    std::thread watcher([&] {
        while (watching) {
            for (auto [bank, up, name] : {std::tuple{&bank_a_, &demo->a_up, "Bank A"}, {&bank_b_, &demo->b_up, "Bank B"}}) {
                const bool is_up = !boot_id(*bank).empty();
                if (up->exchange(is_up) != is_up) demo->say(name, is_up ? "Started again" : "Killed with SIGKILL");
            }
            pause(40);
        }
    });

    for (int press = 1; press <= 3; ++press) {
        demo->say("Asha", press == 1 ? "Pressed Pay" : "Pressed Pay again");
        demo->told = press_pay(demo->version, demo->id, 1, demo_amount);
        if (!demo->told.empty()) break;
        demo->say("Asha", "Saw an error");
        pause(1200);
        wait_until_up();
    }
    wait_until_finished(demo->id, stuck_after_ms);
    if (demo->scenario.network == "LATE_COPY") {
        deliver_late_copies(demo->id);
        demo->say("Network", "A late copy of the message reached Bank B");
    }
    wait_until_up();
    pause(150);
    watching = false;
    watcher.join();
}

json Lab::demo_state(const std::string& id) {
    std::shared_ptr<Demo> demo;
    {
        std::lock_guard lock(demos_mutex_);
        const auto found = demos_.find(id);
        if (found == demos_.end()) throw ApiError(404, "No demo has this ID");
        demo = found->second;
    }
    const bool done = demo->done;
    json log;
    {
        std::lock_guard lock(demo->mutex);
        log = demo->log;
    }
    auto a = db_a_.take();
    auto b = db_b_.take();
    pqxx::work in_a(*a), in_b(*b);
    const auto payment = id + "-p1";
    const auto customer = in_a.exec_params1("SELECT balance FROM account WHERE id = $1", id + "-c1")[0].as<std::int64_t>();
    const auto held = in_a.exec_params1("SELECT coalesce(sum(amount), 0)::bigint FROM ledger WHERE payment_id = $1 AND account = 'holding'", payment)[0].as<std::int64_t>();
    const auto shop = in_b.exec_params1("SELECT balance FROM account WHERE id = $1", id + "-s1")[0].as<std::int64_t>();
    const auto rows = in_a.exec_params("SELECT status, attempts FROM payment WHERE id = $1", payment);
    for (const auto& e : in_a.exec_params("SELECT (extract(epoch FROM at) * 1000)::bigint, what FROM payment_event WHERE payment_id = $1 ORDER BY id", payment))
        log.push_back({{"at", e[0].as<std::int64_t>()}, {"who", "Bank A"}, {"what", e[1].as<std::string>()}});
    std::stable_sort(log.begin(), log.end(), [](const json& x, const json& y) { return x["at"] < y["at"]; });

    Outcome o{demo_amount, demo_opening - customer, shop, !rows.empty() && rows[0][0].as<std::string>() == "PENDING", ""};
    if (done) o.told = demo->told;
    return {{"id", id},
            {"version", demo->version},
            {"done", done},
            {"bank_a_up", demo->a_up.load()},
            {"bank_b_up", demo->b_up.load()},
            {"customer_paise", customer},
            {"holding_paise", held},
            {"shop_paise", shop},
            {"opening_paise", demo_opening},
            {"amount_paise", demo_amount},
            {"status", rows.empty() ? "" : rows[0][0].as<std::string>()},
            {"attempts", rows.empty() ? 0 : rows[0][1].as<int>()},
            {"log", log},
            {"problems", done ? json(judge(o)) : json::array()}};
}
