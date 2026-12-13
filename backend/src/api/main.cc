#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>

#include <drogon/drogon.h>

#include "api/helpers.h"
#include "api/state.h"

namespace fs = std::filesystem;
using namespace df;

namespace df {
void register_auth_routes(AppState &state);
void register_document_routes(AppState &state);
void register_draft_routes(AppState &state);
void register_share_routes(AppState &state);
void register_job_routes(AppState &state);
void register_workflow_routes(AppState &state);
void register_admin_routes(AppState &state);
void register_public_routes(AppState &state);
}  // namespace df

namespace {

void cleanup_bundles(AppState &state)
{
    auto directory = state.storage.temp_root() + "/bundles";
    std::error_code ec;
    if (!fs::exists(directory, ec))
        return;
    for (const auto &entry : fs::directory_iterator(directory, ec))
    {
        if (ec)
            break;
        auto age = fs::file_time_type::clock::now() -
                   fs::last_write_time(entry.path(), ec);
        if (!ec && age > std::chrono::minutes(30))
            fs::remove(entry.path(), ec);
    }
}

void log_tool_availability(AppState &state)
{
    const char *tools[] = {"qpdf", "pdfinfo", "pdftotext", "pdftoppm",
                           "pdfimages", "pdfsig", "gs", "tesseract",
                           "ocrmypdf", "soffice", "img2pdf", "zip"};
    for (auto tool : tools)
    {
        bool found = false;
        for (auto directory : {"/usr/local/bin", "/usr/bin", "/bin"})
        {
            std::error_code ec;
            if (fs::exists(std::string(directory) + "/" + tool, ec))
            {
                found = true;
                break;
            }
        }
        if (!found)
            LOG_WARN << "Optional document tool is missing: " << tool;
    }
    (void)state;
}

}  // namespace

int main()
{
    try
    {
        AppState state;
        trantor::Logger::setLogLevel(trantor::Logger::kInfo);
        LOG_INFO << "DocForge API starting";
        log_tool_availability(state);

        auto uploads = state.storage.temp_root() + "/uploads";
        std::error_code ec;
        fs::create_directories(uploads, ec);
        ::chmod(uploads.c_str(), 0700);

        state.auth.ensure_bootstrap_admin();
        register_public_routes(state);
        register_auth_routes(state);
        register_document_routes(state);
        register_draft_routes(state);
        register_share_routes(state);
        register_job_routes(state);
        register_workflow_routes(state);
        register_admin_routes(state);

        auto &app = drogon::app();
        app.setThreadNum(static_cast<size_t>(state.config.io_threads));
        app.setClientMaxBodySize(250ULL * 1024 * 1024);
        app.setClientMaxMemoryBodySize(8ULL * 1024 * 1024);
        app.setUploadPath(uploads);
        app.setServerHeaderField("DocForge");
        app.addListener(state.config.bind_addr, state.config.port);
        app.setCustom404Page(
            json_response(error_body("not_found", "Endpoint not found"), 404),
            true);

        // Periodic maintenance runs on Drogon's event loop. Each operation is
        // bounded so a slow database or filesystem cannot stall the API for
        // long; expensive document work always happens in the worker process.
        app.getLoop()->runEvery(60.0, [&state] {
            try
            {
                state.mailer.process_pending(10);
            }
            catch (const std::exception &e)
            {
                LOG_WARN << "email processing failed: "
                         << printable_error(e.what());
            }
        });
        app.getLoop()->runEvery(300.0, [&state] {
            try
            {
                state.documents.cleanup_expired(100);
                state.jobs.cleanup_expired(200);
                state.jobs.recover_stale(state.config.job_timeout_seconds);
                state.documents.reconcile_job_outputs(20);
                state.db.execute(
                    "DELETE FROM sessions WHERE (revoked_at IS NOT NULL OR "
                    "expires_at < now() - interval '7 days') AND created_at < "
                    "now() - interval '30 days'");
                cleanup_bundles(state);
            }
            catch (const std::exception &e)
            {
                LOG_WARN << "maintenance failed: "
                         << printable_error(e.what());
            }
        });
        app.getLoop()->runEvery(3600.0, [&state] {
            try
            {
                state.db.execute(
                    "DELETE FROM email_outbox WHERE created_at < now() - "
                    "interval '7 days'");
                state.db.execute(
                    "DELETE FROM invitations WHERE used_at IS NULL AND "
                    "expires_at < now() - interval '30 days'");
                state.db.execute(
                    "DELETE FROM security_events WHERE created_at < now() - "
                    "interval '180 days'");
                state.db.execute(
                    "DELETE FROM audit_log WHERE created_at < now() - "
                    "interval '365 days'");
                state.db.execute(
                    "DELETE FROM share_links WHERE expires_at < now() - "
                    "interval '30 days' OR revoked_at < now() - "
                    "interval '30 days'");
            }
            catch (const std::exception &e)
            {
                LOG_WARN << "retention cleanup failed: "
                         << printable_error(e.what());
            }
        });

        LOG_INFO << "DocForge API listening on " << state.config.bind_addr << ":"
                 << state.config.port;
        app.run();
        state.stopping.store(true);
        LOG_INFO << "DocForge API stopped";
        // Avoid libpqxx 7.10 static-destruction at exit; shutdown is complete.
        ::_exit(0);
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "DocForge API failed to start: "
                  << printable_error(e.what());
        return 1;
    }
}
