#include "lab/command_line.hpp"

#include <iomanip>
#include <iostream>
#include <map>

#include "common/http.hpp"

namespace {
struct Tally {
    int runs = 0, failed = 0;
};
std::string fault_name(const json& scenario) {
    const auto crash = scenario.at("crash").get<std::string>(), network = scenario.at("network").get<std::string>();
    if (crash == "none") return network;
    return network == "none" ? crash : crash + " + " + "network fault";
}
}  // namespace

int run_from_command_line(const std::vector<std::string>& args) {
    std::uint64_t from = 1;
    int count = 50;
    std::string which = "both";
    bool as_json = false, stop_on_failure = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const bool has_value = i + 1 < args.size();
        if (args[i] == "--from" && has_value) from = std::stoull(args[++i]);
        else if (args[i] == "--count" && has_value) count = std::stoi(args[++i]);
        else if (args[i] == "--version" && has_value) which = args[++i];
        else if (args[i] == "--json") as_json = true;
        else if (args[i] == "--stop-on-failure") stop_on_failure = true;
        else {
            std::cerr << "usage: crash-lab run [--from N] [--count N] [--version both|crashpay|simple] [--json] [--stop-on-failure]\n";
            return 2;
        }
    }
    std::vector<std::string> versions = {"crashpay", "simple"};
    if (which != "both") versions = {which};

    httplib::Client lab("http://localhost:8080");
    lab.set_read_timeout(120);
    json all = json::array();
    std::map<std::string, std::map<std::string, Tally>> by_fault;
    std::map<std::string, Tally> total;
    std::map<std::string, int> landed;
    std::map<std::string, std::map<std::string, int>> kinds;

    for (std::uint64_t seed = from; seed < from + count; ++seed) {
        for (const auto& version : versions) {
            const auto res = lab.Post("/api/runs", json{{"seed", seed}, {"version", version}}.dump(), "application/json");
            if (!res || res->status != 200) {
                std::cerr << "seed " << seed << " (" << version << ") could not run: " << (res ? res->body : "no answer") << "\n";
                return 1;
            }
            const auto run = json::parse(res->body);
            const bool failed = !run.at("passed").get<bool>();
            for (auto* t : {&total[version], &by_fault[fault_name(run.at("scenario"))][version]}) {
                ++t->runs;
                t->failed += failed;
            }
            landed[version] += run.at("crash_landed").get<bool>();
            std::map<std::string, bool> seen;
            for (const auto& p : run.at("problems")) seen[p.at("kind")] = true;
            for (const auto& [kind, _] : seen) ++kinds[version][kind];
            if (failed && version == "crashpay") std::cerr << "CRASHPAY FAILED: " << run.dump() << "\n";
            all.push_back(run);
            if (stop_on_failure && failed && version == "crashpay") {
                std::cout << "scenario " << seed << ": " << run.at("problems")[0].at("kind").get<std::string>() << std::endl;
                return 1;
            }
        }
    }
    const auto audit = json::parse(lab.Get("/api/audit")->body);

    if (as_json) {
        std::cout << json{{"runs", all}, {"audit", audit}}.dump() << std::endl;
    } else {
        std::cout << std::left << std::setw(42) << "What went wrong" << std::setw(20) << "CrashPay failed" << "Simple version failed\n";
        const auto cell = [](const Tally& t) { return std::to_string(t.failed) + " of " + std::to_string(t.runs); };
        for (auto& [fault, t] : by_fault)
            std::cout << std::setw(42) << fault << std::setw(20) << cell(t["crashpay"]) << cell(t["simple"]) << "\n";
        std::cout << std::setw(42) << "TOTAL" << std::setw(20) << cell(total["crashpay"]) << cell(total["simple"]) << "\n\n";
        for (const auto& version : versions) {
            std::cout << version << ": a process was killed in " << landed[version] << " runs";
            for (const auto& [kind, n] : kinds[version]) std::cout << ", " << kind << " in " << n;
            std::cout << "\n";
        }
        std::cout << "\nFull audit of both banks after " << audit.at("payments") << " CrashPay payments:\n";
        for (const auto& [name, ok] : audit.at("checks").items())
            std::cout << (ok.get<bool>() ? "  ok      " : "  WRONG   ") << name << "\n";
    }
    return total["crashpay"].failed == 0 && audit.at("passed").get<bool>() ? 0 : 1;
}
