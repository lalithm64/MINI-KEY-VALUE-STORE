#pragma once
// Thread-safe in-memory key-value store with TTL expiration.
//  - One mutex guards the hash table (simple and correct; see README for scaling ideas).
//  - Lazy expiration: expired keys are removed when accessed.
//  - Active expiration: a background thread sweeps expired keys periodically.

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "hash_table.hpp"

namespace kv {

class KVStore {
public:
    // sweep_interval: how often the background evictor wakes up.
    explicit KVStore(std::chrono::milliseconds sweep_interval = std::chrono::milliseconds(1000))
        : sweep_interval_(sweep_interval), evictor_([this] { evictor_loop(); }) {}

    ~KVStore() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cv_.notify_all();  // wake the evictor immediately instead of waiting out the interval
        evictor_.join();
    }

    KVStore(const KVStore&) = delete;
    KVStore& operator=(const KVStore&) = delete;

    // ttl_seconds <= 0 means "never expires". Overwriting a key resets its TTL.
    void set(const std::string& key, const std::string& value, long ttl_seconds = 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        Node* n = table_.put(key, value);
        if (ttl_seconds > 0) {
            n->has_expiry = true;
            n->expiry = Clock::now() + std::chrono::seconds(ttl_seconds);
        } else {
            n->has_expiry = false;
        }
    }

    // Test helper: millisecond-precision TTL.
    void set_ttl_ms(const std::string& key, const std::string& value, long ttl_ms) {
        std::lock_guard<std::mutex> lock(mutex_);
        Node* n = table_.put(key, value);
        n->has_expiry = true;
        n->expiry = Clock::now() + std::chrono::milliseconds(ttl_ms);
    }

    std::optional<std::string> get(const std::string& key) {
        std::lock_guard<std::mutex> lock(mutex_);
        Node* n = table_.find(key);
        if (!n) return std::nullopt;
        if (n->expired(Clock::now())) {  // lazy expiration
            table_.erase(key);
            ++evicted_;
            return std::nullopt;
        }
        return n->value;
    }

    bool del(const std::string& key) {
        std::lock_guard<std::mutex> lock(mutex_);
        return table_.erase(key);
    }

    // Remaining seconds: -2 = key missing/expired, -1 = no expiry, >=0 = seconds left.
    long ttl(const std::string& key) {
        std::lock_guard<std::mutex> lock(mutex_);
        Node* n = table_.find(key);
        if (!n) return -2;
        auto now = Clock::now();
        if (n->expired(now)) {
            table_.erase(key);
            ++evicted_;
            return -2;
        }
        if (!n->has_expiry) return -1;
        auto left = std::chrono::duration_cast<std::chrono::seconds>(n->expiry - now).count();
        return static_cast<long>(left);
    }

    // Number of stored entries (may include expired ones not yet swept).
    std::size_t size() {
        std::lock_guard<std::mutex> lock(mutex_);
        return table_.size();
    }

    std::size_t evicted_count() const { return evicted_.load(); }

private:
    void evictor_loop() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!stop_) {
            // wait_for releases the mutex while sleeping, so clients are never blocked by it.
            cv_.wait_for(lock, sweep_interval_, [this] { return stop_; });
            if (stop_) break;
            auto now = Clock::now();
            evicted_ += table_.erase_if([now](const Node& n) { return n.expired(now); });
        }
    }

    HashTable table_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_ = false;
    std::atomic<std::size_t> evicted_{0};
    std::chrono::milliseconds sweep_interval_;
    std::thread evictor_;  // declared last: starts after all other members are initialized
};

}  // namespace kv
