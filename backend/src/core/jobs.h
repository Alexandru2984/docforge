#pragma once

#include <optional>
#include <string>
#include <vector>

#include <json/json.h>

#include "core/config.h"
#include "core/db.h"
#include "core/settings.h"

namespace df {

struct Job
{
    std::string id;
    std::string owner_id;
    std::string kind;
    std::string status;
    int progress{0};
    std::string params_json{"{}"};
    std::string input_ids_json{"[]"};
    std::string output_ids_json{"[]"};
    std::string result_json{"{}"};
    std::string error;
    std::string error_code;
    bool internal{false};
    int attempt{0};
    int max_attempts{2};
    bool cancel_requested{false};
    std::string lease_id;
    std::string created_at;
    std::string started_at;
    std::string finished_at;
    std::string expires_at;
};

class Jobs
{
  public:
    Jobs(const Config &config, Db &db, Settings &settings);

    static bool is_public_kind(const std::string &kind);
    static bool is_internal_kind(const std::string &kind);
    static std::vector<std::string> public_kinds();

    Job enqueue(const std::string &owner_id, const std::string &kind,
                const Json::Value &params,
                const std::vector<std::string> &input_ids,
                bool internal = false,
                const std::optional<std::string> &secret = std::nullopt);

    Job get(const std::string &owner_id, const std::string &id,
            bool include_internal = false) const;
    Job get_any(const std::string &id) const;
    std::vector<Job> list(const std::string &owner_id, const std::string &status,
                          bool include_internal, int limit, int offset,
                          long long *total = nullptr) const;
    std::vector<Job> list_workflow(const std::string &owner_id,
                                   const std::string &workflow_id, int limit,
                                   int offset, long long *total = nullptr) const;

    long long active_count(const std::string &owner_id) const;
    bool cancel(const std::string &owner_id, const std::string &id,
                std::string *new_status);
    void cancel_internal(const std::string &id);

    // Worker operations
    std::optional<Job> claim(const std::string &worker_id);
    void heartbeat(const std::string &id, const std::string &lease_id,
                   int progress);
    bool should_stop(const std::string &id, const std::string &lease_id);
    bool succeed(const std::string &id, const std::string &lease_id,
                 const std::vector<std::string> &output_ids,
                 const Json::Value &result);
    static bool succeed(pqxx::work &tx, const std::string &id,
                        const std::string &lease_id,
                        const std::vector<std::string> &output_ids,
                        const Json::Value &result);
    bool fail(const std::string &id, const std::string &lease_id,
              const std::string &code, const std::string &message, bool retryable);
    bool mark_canceled(const std::string &id, const std::string &lease_id);
    void recover_stale(int timeout_seconds);
    void cleanup_expired(int limit = 200);

    void set_secret(const std::string &job_id, const std::string &secret);
    std::optional<std::string> read_secret(const std::string &job_id,
                                           const std::string &lease_id);

    Json::Value to_json(const Job &job, bool include_params = false) const;
    Json::Value stats() const;

  private:
    const Config &config_;
    Db &db_;
    Settings &settings_;
};

}  // namespace df
