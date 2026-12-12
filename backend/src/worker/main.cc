#include <signal.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>
#include <vector>

#include <drogon/drogon.h>

#include "core/config.h"
#include "core/db.h"
#include "core/documents.h"
#include "core/json.h"
#include "core/jobs.h"
#include "core/settings.h"
#include "core/storage.h"
#include "core/util.h"
#include "worker/processors.h"

namespace fs = std::filesystem;
using namespace df;

namespace {

std::atomic<bool> g_stop{false};

void handle_signal(int)
{
    g_stop.store(true);
}

std::string prepare_thumbnail(ProcessorContext &ctx, PreparedOutput &output,
                              std::size_t index)
{
    auto &doc = output.document;
    auto analysis = Json::Value(Json::objectValue);
    std::string thumbnail;
    const auto prefix = ctx.work_path("out-thumb-" + std::to_string(index));
    if (is_pdf_mime(doc.mime))
    {
        if (pdf_is_encrypted(ctx, output.path))
            analysis["encrypted"] = true;
        else
        {
            analysis = inspect_pdf(ctx, output.path);
            doc.page_count = pdf_page_count(ctx, output.path);
            auto result = run_tool(
                ctx, {"pdftoppm", "-f", "1", "-l", "1", "-scale-to", "420", "-png",
                      "-singlefile", output.path, prefix},
                60, {}, true);
            if (result.exit_code == 0)
                thumbnail = prefix + ".png";
        }
    }
    else if (is_image_mime(doc.mime))
    {
        doc.page_count = 1;
        auto result = run_tool(
            ctx, {ctx.config.python_bin, ctx.config.helpers_dir + "/imgthumb.py",
                  output.path, prefix + ".png", "420"}, 60, {}, true);
        if (result.exit_code == 0)
            thumbnail = prefix + ".png";
    }
    analysis["page_count"] = doc.page_count;
    analysis["generated"] = true;
    analysis["source_job"] = ctx.job.kind;
    doc.analysis_json = json_dump(analysis);
    if (!thumbnail.empty())
    {
        std::error_code ec;
        auto size = fs::file_size(thumbnail, ec);
        if (!ec && size > 0 && size < 2 * 1024 * 1024)
            return thumbnail;
    }
    return {};
}

std::vector<PreparedOutput> prepare_outputs(ProcessorContext &ctx)
{
    std::vector<PreparedOutput> outputs;
    outputs.reserve(ctx.outputs.size());
    for (const auto &file : ctx.outputs)
    {
        ctx.check_cancel();
        PreparedOutput output;
        output.path = file.path;
        output.document.name = file.name;
        output.document.mime = file.mime;
        output.document.parent_id = file.parent_id.empty()
            ? (ctx.inputs.empty() ? std::string{} : ctx.inputs.front().id) : file.parent_id;
        output.document.version_operation = file.operation.empty() ? ctx.job.kind : file.operation;
        output.thumbnail_path = prepare_thumbnail(ctx, output, outputs.size());
        outputs.push_back(std::move(output));
    }
    return outputs;
}

void run_job(const Config &config, Db &db, Settings &settings, Storage &storage,
             Documents &documents, Jobs &jobs, const Job &job,
             const std::string &thread_name)
{
    Json::Value params(Json::objectValue);
    try
    {
        params = json_parse(job.params_json);
    }
    catch (...)
    {
        jobs.fail(job.id, job.lease_id, "invalid_params", "Job parameters are invalid", false);
        return;
    }
    std::vector<Document> inputs;
    try
    {
        auto ids = json_parse(job.input_ids_json);
        for (const auto &id_value : ids)
        {
            auto doc = documents.get_any(id_value.asString());
            if (doc.owner_id != job.owner_id)
                throw ApiError(403, "ownership_mismatch",
                               "Document ownership mismatch");
            inputs.push_back(doc);
        }
    }
    catch (const ApiError &)
    {
        jobs.fail(job.id, job.lease_id, "input_missing",
                  "An input document is unavailable", false);
        return;
    }

    auto dir = storage.create_job_dir();
    fs::create_directories(dir + "/tmp");
    ::chmod(dir.c_str(), 0700);
    ::chmod((dir + "/tmp").c_str(), 0700);

    struct ScratchDirectory
    {
        Storage &storage;
        const std::string &path;
        ~ScratchDirectory() { storage.remove_tree(path); }
    } scratch{storage, dir};
    std::jthread heartbeat_thread([&](std::stop_token stop) {
        while (!stop.stop_requested())
        {
            try
            {
                jobs.heartbeat(job.id, job.lease_id, 1);
            }
            catch (...)
            {
            }
            for (int i = 0; i < 50 && !stop.stop_requested(); ++i)
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    try
    {
        ProcessorContext ctx{config,
                             db,
                             settings,
                             storage,
                             documents,
                             jobs,
                             job,
                             params,
                             inputs,
                             dir,
                             {},
                             Json::Value(Json::objectValue),
                             g_stop,
                             std::chrono::steady_clock::now() +
                                 std::chrono::seconds(std::clamp(
                                     static_cast<int>(json_int(
                                         params, "timeout_seconds",
                                         settings.get_int(
                                             "job_timeout_seconds",
                                             config.job_timeout_seconds))),
                                     30, 900)),
                             jobs.read_secret(job.id, job.lease_id)};
        process_job(ctx);
        ctx.check_cancel();

        bool temporary = json_bool(params, "temporary", false);
        for (const auto &doc : inputs)
            if (doc.temporary)
                temporary = true;
        auto outputs = prepare_outputs(ctx);
        ctx.check_cancel();
        const auto folder = (job.kind == "workflow" || job.kind == "batch")
                                ? json_str(params, "folder_id") : std::string{};
        if (!documents.publish_job_outputs(job, std::move(outputs), folder, temporary, ctx.result))
            jobs.mark_canceled(job.id, job.lease_id);
    }
    catch (const pqxx::in_doubt_error &)
    {
        LOG_ERROR << "job " << job.id << " database commit outcome is unknown";
    }
    catch (const JobCanceled &e)
    {
        if (e.user_requested)
            jobs.mark_canceled(job.id, job.lease_id);
        else
            jobs.fail(job.id, job.lease_id, "worker_shutdown", "Worker stopped", true);
    }
    catch (const JobTimedOut &)
    {
        jobs.fail(job.id, job.lease_id, "job_timeout", "The operation exceeded its time limit",
                  false);
    }
    catch (const ApiError &e)
    {
        LOG_WARN << "job " << job.id << " (" << job.kind
                 << ") failed: " << e.code << " " << e.what();
        if (job.kind == "analyze" && !inputs.empty())
        {
            try
            {
                documents.mark_error(inputs[0].id, e.what());
            }
            catch (...)
            {
            }
        }
        jobs.fail(job.id, job.lease_id, e.code, e.what(), false);
    }
    catch (const pqxx::broken_connection &e)
    {
        LOG_ERROR << "job " << job.id << " database connection lost: "
                  << printable_error(e.what());
        jobs.fail(job.id, job.lease_id, "database_unavailable",
                  "Database connection was interrupted", true);
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "job " << job.id << " failed: "
                  << printable_error(e.what());
        if (job.kind == "analyze" && !inputs.empty())
        {
            try
            {
                documents.mark_error(inputs[0].id, "Analysis failed");
            }
            catch (...)
            {
            }
        }
        jobs.fail(job.id, job.lease_id, "internal_error",
                  "Processing failed unexpectedly", false);
    }

    (void)thread_name;
}

}  // namespace

int main()
{
    ::signal(SIGPIPE, SIG_IGN);
    struct sigaction action
    {
    };
    action.sa_handler = handle_signal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = 0;
    ::sigaction(SIGTERM, &action, nullptr);
    ::sigaction(SIGINT, &action, nullptr);

    try
    {
        auto config = Config::load();
        config.validate(true);
        trantor::Logger::setLogLevel(trantor::Logger::kWarn);
        LOG_INFO << "DocForge worker starting";

        Storage storage(config.storage_root, config.temp_root);
        storage.initialize();
        storage.cleanup_job_dirs(24);
        Db db(config.db_conninfo("docforge-worker"),
              config.worker_db_connections, "docforge-worker");
        Settings settings(db);
        Documents documents(db, storage, settings);
        Jobs jobs(config, db, settings);
        jobs.recover_stale(config.job_timeout_seconds);

        int concurrency = config.worker_concurrency;
        std::vector<std::thread> threads;
        for (int i = 0; i < concurrency; ++i)
        {
            auto name = config.worker_id + "/" + std::to_string(i);
            threads.emplace_back([&, i, name] {
                while (!g_stop.load())
                {
                    try
                    {
                        auto job = jobs.claim(name);
                        if (!job)
                        {
                            std::this_thread::sleep_for(
                                std::chrono::milliseconds(600));
                            continue;
                        }
                        if (job->cancel_requested)
                        {
                            jobs.mark_canceled(job->id, job->lease_id);
                            continue;
                        }
                        run_job(config, db, settings, storage, documents, jobs,
                                *job, name);
                    }
                    catch (const std::exception &e)
                    {
                        LOG_ERROR << "worker loop error: "
                                  << printable_error(e.what());
                        std::this_thread::sleep_for(std::chrono::seconds(1));
                    }
                }
            });
        }
        for (auto &thread : threads)
            thread.join();
        LOG_INFO << "DocForge worker stopped";
        // libpqxx 7.10 has a known static-destruction double free at exit.
        // All work is complete and flushed at this point, so skip static
        // destructors instead of leaving a misleading core dump.
        ::_exit(0);
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "DocForge worker failed to start: "
                  << printable_error(e.what());
        return 1;
    }
}
