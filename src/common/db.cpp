#include "common/db.hpp"

#include <chrono>
#include <iostream>
#include <thread>

Pool::Lease Pool::take() {
    std::unique_ptr<pqxx::connection> c;
    {
        std::unique_lock lock(mutex_);
        freed_.wait(lock, [&] { return free_slots_ > 0; });
        --free_slots_;
        if (!idle_.empty()) {
            c = std::move(idle_.back());
            idle_.pop_back();
        }
    }
    try {
        if (!c || !c->is_open()) c = std::make_unique<pqxx::connection>(url_);
    } catch (...) {
        give_back(nullptr);
        throw;
    }
    return Lease(*this, std::move(c));
}

void Pool::give_back(std::unique_ptr<pqxx::connection> c) {
    {
        std::lock_guard lock(mutex_);
        ++free_slots_;
        if (c && c->is_open()) idle_.push_back(std::move(c));
    }
    freed_.notify_one();
}

void Pool::wait_until_ready() {
    for (;;) {
        try {
            auto c = take();
            pqxx::work tx(*c);
            tx.exec("SELECT 1");
            return;
        } catch (const std::exception& e) {
            std::cerr << "waiting for the database: " << e.what() << std::endl;
            std::this_thread::sleep_for(std::chrono::milliseconds(300));
        }
    }
}
