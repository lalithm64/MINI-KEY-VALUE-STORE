#pragma once
// Custom hash table: separate chaining, FNV-1a hash, automatic resize.
// NOT thread-safe on its own -- KVStore wraps it with a mutex.

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace kv {

using Clock = std::chrono::steady_clock;  // monotonic: immune to wall-clock changes

struct Node {
    std::string key;
    std::string value;
    bool has_expiry = false;
    Clock::time_point expiry{};
    std::unique_ptr<Node> next;  // chain for collisions

    bool expired(Clock::time_point now) const { return has_expiry && now >= expiry; }
};

class HashTable {
public:
    explicit HashTable(std::size_t initial_buckets = 16)
        : buckets_(initial_buckets < 4 ? 4 : initial_buckets) {}

    // Insert or overwrite. Returns the node so the caller can set expiry.
    Node* put(const std::string& key, const std::string& value) {
        if (Node* n = find(key)) {
            n->value = value;
            return n;
        }
        if (static_cast<double>(size_ + 1) / buckets_.size() > kMaxLoadFactor) {
            rehash(buckets_.size() * 2);
        }
        auto node = std::make_unique<Node>();
        node->key = key;
        node->value = value;
        std::size_t idx = index_for(key, buckets_.size());
        node->next = std::move(buckets_[idx]);  // insert at head of chain: O(1)
        buckets_[idx] = std::move(node);
        ++size_;
        return buckets_[idx].get();
    }

    Node* find(const std::string& key) const {
        std::size_t idx = index_for(key, buckets_.size());
        for (Node* n = buckets_[idx].get(); n; n = n->next.get()) {
            if (n->key == key) return n;
        }
        return nullptr;
    }

    bool erase(const std::string& key) {
        std::size_t idx = index_for(key, buckets_.size());
        std::unique_ptr<Node>* link = &buckets_[idx];
        while (*link) {
            if ((*link)->key == key) {
                *link = std::move((*link)->next);  // unlink node
                --size_;
                return true;
            }
            link = &(*link)->next;
        }
        return false;
    }

    // Remove every node for which pred(node) is true. Returns number removed.
    template <typename Pred>
    std::size_t erase_if(Pred pred) {
        std::size_t removed = 0;
        for (auto& head : buckets_) {
            std::unique_ptr<Node>* link = &head;
            while (*link) {
                if (pred(**link)) {
                    *link = std::move((*link)->next);
                    --size_;
                    ++removed;
                } else {
                    link = &(*link)->next;
                }
            }
        }
        return removed;
    }

    std::size_t size() const { return size_; }
    std::size_t bucket_count() const { return buckets_.size(); }

private:
    static constexpr double kMaxLoadFactor = 0.75;

    // FNV-1a 64-bit
    static std::uint64_t hash(const std::string& s) {
        std::uint64_t h = 1469598103934665603ULL;
        for (unsigned char c : s) {
            h ^= c;
            h *= 1099511628211ULL;
        }
        return h;
    }

    static std::size_t index_for(const std::string& key, std::size_t n) {
        return static_cast<std::size_t>(hash(key) % n);
    }

    // Double the bucket array and move every node (O(n); amortized O(1) per insert).
    void rehash(std::size_t new_count) {
        std::vector<std::unique_ptr<Node>> fresh(new_count);
        for (auto& head : buckets_) {
            std::unique_ptr<Node> cur = std::move(head);
            while (cur) {
                std::unique_ptr<Node> next = std::move(cur->next);
                std::size_t idx = index_for(cur->key, new_count);
                cur->next = std::move(fresh[idx]);
                fresh[idx] = std::move(cur);
                cur = std::move(next);
            }
        }
        buckets_ = std::move(fresh);
    }

    std::vector<std::unique_ptr<Node>> buckets_;
    std::size_t size_ = 0;
};

}  // namespace kv
