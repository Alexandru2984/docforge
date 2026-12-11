#pragma once

#include <atomic>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include <json/json.h>

#include "core/config.h"
#include "core/db.h"
#include "core/documents.h"
#include "core/jobs.h"
#include "core/settings.h"
#include "core/storage.h"
#include "worker/exec.h"

namespace df {

struct JobCanceled : std::runtime_error
{
    bool user_requested;
    explicit JobCanceled(bool user) : std::runtime_error("job canceled"),
                                      user_requested(user)
    {
    }
};

struct JobTimedOut : std::runtime_error
{
    JobTimedOut() : std::runtime_error("job timed out") {}
};

struct OutputFile
{
    std::string path;
    std::string name;
    std::string mime;
    std::string parent_id;
    std::string operation;
};

struct ProcessorContext
{
    const Config &config;
    Db &db;
    Settings &settings;
    Storage &storage;
    Documents &documents;
    Jobs &jobs;
    Job job;
    Json::Value params;
    std::vector<Document> inputs;
    std::string dir;
    std::vector<OutputFile> outputs;
    Json::Value result{Json::objectValue};
    std::atomic<bool> &stop;
    std::chrono::steady_clock::time_point deadline;
    std::optional<std::string> secret;
    int progress_base{0};
    int progress_span{100};

    std::string input_path(size_t index) const
    {
        return storage.path_for_key(inputs.at(index).storage_key);
    }
    std::string work_path(const std::string &name) const;
    void check_cancel();
    int remaining_seconds(int requested) const;
    void set_progress(int value);
    void add_output(const std::string &path, const std::string &name,
                    const std::string &mime,
                    const std::string &parent_id = {},
                    const std::string &operation = {});
};

void process_job(ProcessorContext &ctx);

RunResult run_tool(ProcessorContext &ctx, const std::vector<std::string> &argv,
                   int timeout_seconds,
                   const std::vector<std::pair<std::string, std::string>> &env = {},
                   bool allow_failure = false,
                   const std::string &stdin_data = {});

std::string run_helper(ProcessorContext &ctx, const std::string &helper,
                       const Json::Value &payload, int timeout_seconds,
                       const std::vector<std::string> &args = {});

int pdf_page_count(ProcessorContext &ctx, const std::string &path);
Json::Value inspect_pdf(ProcessorContext &ctx, const std::string &path);
bool pdf_is_encrypted(ProcessorContext &ctx, const std::string &path);
std::string output_stem(const Document &doc);

}  // namespace df
