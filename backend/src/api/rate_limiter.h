#pragma once

#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace df {

// In-process sliding-window rate limiter. Each key keeps the timestamps of its
// recent hits; memory is bounded by a hard key limit.
class RateLimiter
{
  public:
    using Clock = std::chrono::steady_clock;

    static constexpr size_t kCleanupThreshold = 20000;
    static constexpr size_t kMaxKeys = 50000;

    bool allow(const std::string &key, int limit, int window_seconds)
    {
        return allow_at(key, limit, window_seconds, Clock::now());
    }

    // Exposed for tests: evaluates the limit at an explicit time.
    bool allow_at(const std::string &key, int limit, int window_seconds,
                  Clock::time_point now)
    {
        std::lock_guard lock(mutex_);
        auto &bucket = buckets_[key];
        bucket.window = std::chrono::seconds(window_seconds);
        // Denied attempts count as activity so a blocked key stays enforced.
        bucket.last_seen = now;
        while (!bucket.hits.empty() && now - bucket.hits.front() >= bucket.window)
            bucket.hits.pop_front();
        bool allowed = static_cast<int>(bucket.hits.size()) < limit;
        if (allowed)
            bucket.hits.push_back(now);
        if (buckets_.size() > next_cleanup_)
            cleanup(now);
        return allowed;
    }

    size_t size()
    {
        std::lock_guard lock(mutex_);
        return buckets_.size();
    }

  private:
    struct Bucket
    {
        std::deque<Clock::time_point> hits;
        Clock::duration window{};
        Clock::time_point last_seen{};
    };

    void cleanup(Clock::time_point now)
    {
        // Drop buckets whose newest hit is outside their own window.
        for (auto it = buckets_.begin(); it != buckets_.end();)
        {
            if (now - it->second.last_seen >= it->second.window)
                it = buckets_.erase(it);
            else
                ++it;
        }
        if (buckets_.size() > kMaxKeys)
            evict_least_recent();
        // Amortize: the next full scan happens only after more keys arrive.
        next_cleanup_ = std::max(kCleanupThreshold, buckets_.size() + kCleanupThreshold / 4);
    }

    void evict_least_recent()
    {
        // Hard bound: evict the least recently used buckets. Keys an attacker
        // is actively exercising stay recent and therefore stay enforced.
        std::vector<std::pair<Clock::time_point, std::string>> order;
        order.reserve(buckets_.size());
        for (const auto &[name, bucket] : buckets_)
            order.emplace_back(bucket.last_seen, name);
        auto excess = buckets_.size() - kCleanupThreshold;
        std::nth_element(order.begin(),
                         order.begin() + static_cast<std::ptrdiff_t>(excess),
                         order.end());
        for (size_t i = 0; i < excess; ++i)
            buckets_.erase(order[i].second);
    }

    std::mutex mutex_;
    std::unordered_map<std::string, Bucket> buckets_;
    size_t next_cleanup_{kCleanupThreshold};
};

}  // namespace df
