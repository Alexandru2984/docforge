#pragma once

#include <algorithm>
#include <atomic>
#include <chrono>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "api/rate_limiter.h"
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
