#pragma once
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>

#include "common/db.hpp"
#include "lab/faulty_link.hpp"
#include "lab/scenario.hpp"

// Runs scenarios against the two live banks and checks the money afterwards.
class Lab {
public:
    Lab(Pool& db_a, Pool& db_b, FaultyLink& link, std::string bank_a, std::string bank_b);

    // version is "crashpay" or "simple".
    json run(const Scenario& scenario, const std::string& version);

    // Compares the two banks' complete books. Every check must be true.
    json audit();

    // One slow, watchable payment for the dashboard.
    std::string start_demo(const std::string& version, const std::string& crash, const std::string& network,
                           bool shop_open);
    json demo_state(const std::string& id);

private:
    struct Demo;
    std::string boot_id(const std::string& bank);
    bool wait_until_up(int timeout_ms = 10000);
    void open_accounts(const std::string& run_id, int count, bool shop_open, std::int64_t opening);
    std::string press_pay(const std::string& version, const std::string& run_id, int n, std::int64_t amount);
    void post(const std::string& bank, const std::string& path, const json& body);
    void ask_to_die(const std::string& bank, const json& when);
    void set_up_faults(const Scenario& s, int restart_after_ms);
    bool wait_until_finished(const std::string& run_id, int timeout_ms);
    void deliver_late_copies(const std::string& run_id);
    std::string new_run_id(const std::string& version);
    void play_demo(std::shared_ptr<Demo> demo);

    Pool& db_a_;
    Pool& db_b_;
    FaultyLink& link_;
    std::string bank_a_, bank_b_;
    std::mutex one_at_a_time_;
    std::mutex demos_mutex_;
    std::map<std::string, std::shared_ptr<Demo>> demos_;
};
