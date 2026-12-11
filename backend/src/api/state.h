#pragma once

#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>

#include "core/auth.h"
#include "core/config.h"
#include "core/db.h"
#include "core/documents.h"
#include "core/drafts.h"
#include "core/jobs.h"
#include "core/mailer.h"
#include "core/settings.h"
#include "core/storage.h"
#include "core/workflows.h"

namespace df {

class RateLimiter
{
  public:
    bool allow(const std::string &key, int limit, int window_seconds)
    {
        std::lock_guard lock(mutex_);
        auto now = std::chrono::steady_clock::now();
        auto &entries = buckets_[key];
        while (!entries.empty() &&
               now - entries.front() > std::chrono::seconds(window_seconds))
            entries.pop_front();
        if (static_cast<int>(entries.size()) >= limit)
            return false;
        entries.push_back(now);
        if (buckets_.size() > 20000)
            cleanup(now);
        return true;
    }

  private:
    void cleanup(std::chrono::steady_clock::time_point now)
    {
        for (auto it = buckets_.begin(); it != buckets_.end();)
        {
            if (it->second.empty() ||
                now - it->second.back() > std::chrono::hours(1))
                it = buckets_.erase(it);
            else
                ++it;
        }
    }

    std::mutex mutex_;
    std::unordered_map<std::string, std::deque<std::chrono::steady_clock::time_point>>
        buckets_;
};

struct AppState
{
    Config config;
    Storage storage;
    Db db;
    Settings settings;
    Auth auth;
    Mailer mailer;
    Documents documents;
    Drafts drafts;
    Workflows workflows;
    Jobs jobs;
    RateLimiter limiter;
    std::atomic<bool> stopping{false};

    AppState();
};

}  // namespace df
