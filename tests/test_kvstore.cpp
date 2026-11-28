#include <atomic>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "kv_store.hpp"

using namespace std::chrono_literals;

static int failures = 0;
#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << "  " #cond "\n"; \
            ++failures;                                                          \
        }                                                                        \
    } while (0)

static void test_basic() {
    kv::KVStore s;
    s.set("a", "1");
    CHECK(s.get("a") == "1");
    s.set("a", "2");  // overwrite
    CHECK(s.get("a") == "2");
    CHECK(s.size() == 1);
    CHECK(s.del("a"));
    CHECK(!s.del("a"));
    CHECK(!s.get("a").has_value());
    CHECK(s.ttl("a") == -2);
    std::cout << "  basic ok\n";
}

static void test_hash_table_resize_and_collisions() {
    kv::HashTable t(4);
    const int N = 10000;
    for (int i = 0; i < N; ++i) t.put("key" + std::to_string(i), std::to_string(i));
    CHECK(t.size() == static_cast<std::size_t>(N));
    CHECK(t.bucket_count() > 4);  // it grew
    for (int i = 0; i < N; ++i) {
        kv::Node* n = t.find("key" + std::to_string(i));
        CHECK(n && n->value == std::to_string(i));
    }
    for (int i = 0; i < N; i += 2) CHECK(t.erase("key" + std::to_string(i)));
    CHECK(t.size() == static_cast<std::size_t>(N / 2));
    CHECK(t.find("key0") == nullptr);
    CHECK(t.find("key1") != nullptr);
    std::cout << "  resize/collisions ok\n";
}

static void test_lazy_expiration() {
    kv::KVStore s(10s);  // sweeper effectively off: only lazy expiry can remove the key
    s.set_ttl_ms("k", "v", 100);
    CHECK(s.get("k") == "v");
    std::this_thread::sleep_for(200ms);
    CHECK(!s.get("k").has_value());
    CHECK(s.size() == 0);
    std::cout << "  lazy expiration ok\n";
}

static void test_active_eviction() {
    kv::KVStore s(50ms);
    for (int i = 0; i < 100; ++i) s.set_ttl_ms("k" + std::to_string(i), "v", 50);
    s.set("forever", "v");
    std::this_thread::sleep_for(400ms);  // never read the keys: only the background thread can evict
    CHECK(s.size() == 1);
    CHECK(s.evicted_count() == 100);
    CHECK(s.get("forever") == "v");
    std::cout << "  active eviction ok\n";
}

static void test_overwrite_resets_ttl() {
    kv::KVStore s(10s);
    s.set_ttl_ms("k", "v1", 100);
    s.set("k", "v2");  // no TTL now
    std::this_thread::sleep_for(200ms);
    CHECK(s.get("k") == "v2");
    CHECK(s.ttl("k") == -1);
    std::cout << "  overwrite resets ttl ok\n";
}

static void test_concurrency() {
    kv::KVStore s(20ms);  // evictor running aggressively during the test
    const int kThreads = 8, kOps = 20000;
    std::atomic<int> bad{0};
    std::vector<std::thread> ts;
    for (int t = 0; t < kThreads; ++t) {
        ts.emplace_back([&, t] {
            for (int i = 0; i < kOps; ++i) {
                std::string key = "t" + std::to_string(t) + "_" + std::to_string(i % 500);
                std::string val = std::to_string(i);
                s.set(key, val);  // each thread owns its keys, so reads must see its own writes
                auto got = s.get(key);
                if (!got || *got != val) ++bad;
                if (i % 7 == 0) s.del(key);
                // shared hot key contended by all threads
                s.set("shared", std::to_string(t));
                s.get("shared");
            }
        });
    }
    for (auto& th : ts) th.join();
    CHECK(bad.load() == 0);
    std::cout << "  concurrency ok (" << kThreads * kOps << " iterations, size=" << s.size() << ")\n";
}

static void test_shutdown_is_prompt() {
    auto start = kv::Clock::now();
    { kv::KVStore s(60s); }  // destructor must not wait for the 60s interval
    auto elapsed = kv::Clock::now() - start;
    CHECK(elapsed < 1s);
    std::cout << "  prompt shutdown ok\n";
}

int main() {
    std::cout << "Running tests\n";
    test_basic();
    test_hash_table_resize_and_collisions();
    test_lazy_expiration();
    test_active_eviction();
    test_overwrite_resets_ttl();
    test_concurrency();
    test_shutdown_is_prompt();
    if (failures) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All tests passed\n";
    return 0;
}
