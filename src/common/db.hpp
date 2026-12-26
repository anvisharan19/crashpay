#pragma once
#include <condition_variable>
#include <memory>
#include <mutex>
#include <pqxx/pqxx>
#include <string>
#include <vector>

// A small pool of PostgreSQL connections. A broken connection is dropped and replaced,
// so the service carries on by itself after a database restart.
class Pool {
public:
    Pool(std::string url, std::size_t size) : url_(std::move(url)), free_slots_(size) {}

    class Lease {
    public:
        Lease(Pool& pool, std::unique_ptr<pqxx::connection> c) : pool_(pool), c_(std::move(c)) {}
        ~Lease() { pool_.give_back(std::move(c_)); }
        Lease(const Lease&) = delete;
        Lease& operator=(const Lease&) = delete;
        pqxx::connection& operator*() { return *c_; }

    private:
        Pool& pool_;
        std::unique_ptr<pqxx::connection> c_;
    };

    Lease take();
    void wait_until_ready();

private:
    void give_back(std::unique_ptr<pqxx::connection> c);

    std::string url_;
    std::mutex mutex_;
    std::condition_variable freed_;
    std::size_t free_slots_;
    std::vector<std::unique_ptr<pqxx::connection>> idle_;
};
