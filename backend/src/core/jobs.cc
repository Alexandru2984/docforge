#include "core/jobs.h"

#include <algorithm>

#include "core/util.h"

namespace df {
namespace {

constexpr const char *kColumns =
    "id, owner_id, kind, status, progress::text AS progress, params::text AS params_json, "
    "to_json(input_ids)::text AS input_ids_json, to_json(output_ids)::text AS output_ids_json, "
    "result::text AS result_json, COALESCE(error,'') AS error, "
    "COALESCE(error_code,'') AS error_code, internal, attempt, max_attempts, "
    "cancel_requested, COALESCE(lease_id::text,'') AS lease_id, "
    "to_char(created_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
    "COALESCE(to_char(started_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS started_at, "
    "COALESCE(to_char(finished_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS finished_at, "
    "COALESCE(to_char(expires_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS expires_at";

Job from_row(const Row &row)
{
    Job job;
    job.id = row["id"];
    job.owner_id = row["owner_id"];
    job.kind = row["kind"];
    job.status = row["status"];
    job.progress = static_cast<int>(row.as_i64("progress"));
    job.params_json = row["params_json"].empty() ? "{}" : row["params_json"];
    job.input_ids_json =
        row["input_ids_json"].empty() ? "[]" : row["input_ids_json"];
    job.output_ids_json =
        row["output_ids_json"].empty() ? "[]" : row["output_ids_json"];
    job.result_json = row["result_json"].empty() ? "{}" : row["result_json"];
    job.error = row["error"];
    job.error_code = row["error_code"];
    job.internal = row.as_bool("internal");
    job.attempt = static_cast<int>(row.as_i64("attempt"));
    job.max_attempts = static_cast<int>(row.as_i64("max_attempts"));
    job.cancel_requested = row.as_bool("cancel_requested");
    job.lease_id = row["lease_id"];
    job.created_at = row["created_at"];
    job.started_at = row["started_at"];
    job.finished_at = row["finished_at"];
    job.expires_at = row["expires_at"];
    return job;
}

std::string id_list(const std::vector<std::string> &ids)
{
    return join(ids, ",");
}

}  // namespace

Jobs::Jobs(const Config &config, Db &db, Settings &settings)
    : config_(config), db_(db), settings_(settings)
{
}

bool Jobs::is_public_kind(const std::string &kind)
{
    auto kinds = public_kinds();
    return std::find(kinds.begin(), kinds.end(), kind) != kinds.end();
}

bool Jobs::is_internal_kind(const std::string &kind)
{
    return kind == "analyze" || kind == "thumbnail";
}

std::vector<std::string> Jobs::public_kinds()
{
    return {
        "merge",          "split",        "extract_pages",
        "remove_pages",   "reorder_pages", "rotate_pages",
        "reverse_pages",  "insert_blank", "odd_even",
        "compress",       "images_to_pdf", "pdf_to_images",
        "pdf_to_text",    "office_to_pdf", "ocr",
        "watermark",      "page_numbers", "metadata_edit",
        "metadata_strip", "sanitize",     "encrypt",
        "decrypt",        "redact",       "extract_images",
        "remove_blank",   "compare",      "editor_export",
        "fill_forms",     "nup",          "booklet",
        "crop_pages",     "extract_attachments", "organize",
        "workflow",       "batch",        "flatten_forms",
        "delete_annotations", "pdf_to_docx", "extract_tables",
        "repair_pdf", "linearize_pdf", "pdfa", "add_annotations",
        "set_outline", "split_bookmarks", "split_size",
        "scan_cleanup", "redact_search"};
}

Job Jobs::enqueue(const std::string &owner_id, const std::string &kind,
                  const Json::Value &params,
                  const std::vector<std::string> &input_ids, bool internal,
                  const std::optional<std::string> &secret)
{
    if ((!internal && !is_public_kind(kind)) || (internal && !is_internal_kind(kind)))
        throw ApiError(400, "unknown_job", "Unknown job type");
    if (input_ids.empty() && !internal)
        throw ApiError(400, "no_input", "Select at least one document");
    if (input_ids.size() > 20)
        throw ApiError(400, "too_many_inputs", "Too many input documents");
    auto max_active = internal ? 0 : settings_.get_int("max_active_jobs_per_user", 3);

    auto serialized = json_dump(params);
    if (serialized.size() > 8 * 1024 * 1024)
        throw ApiError(413, "params_too_large", "Job settings are too large");

    auto id = uuid4();
    db_.run([&](pqxx::work &tx) {
        if (!internal)
        {
            tx.exec("SELECT id FROM users WHERE id=$1 FOR NO KEY UPDATE",
                    pqxx::params{owner_id});
            auto active = tx.exec(
                "SELECT count(*) FROM jobs WHERE owner_id=$1 "
                "AND status IN ('queued','running') AND NOT internal",
                pqxx::params{owner_id});
            if (active[0][0].as<long long>() >= max_active)
                throw ApiError(429, "too_many_jobs",
                               "Too many active jobs. Wait for one to finish.");
        }
        tx.exec(
            "INSERT INTO jobs(id, owner_id, kind, params, input_ids, internal, expires_at) "
            "VALUES ($1,$2,$3,$4::jsonb, "
            "CASE WHEN $5='' THEN '{}'::uuid[] ELSE string_to_array($5,',')::uuid[] END, "
            "$6, now()+interval '30 days')",
            pqxx::params{id, owner_id, kind, serialized, id_list(input_ids),
                         internal});
        if (secret && !secret->empty())
        {
            auto encrypted =
                aes_gcm_encrypt(config_.encryption_key, *secret, "job:" + id);
            tx.exec(
                "INSERT INTO job_secrets(job_id, secret_enc) VALUES ($1,$2)",
                pqxx::params{id, base64_encode(encrypted)});
        }
    });
    return get_any(id);
}

Job Jobs::get(const std::string &owner_id, const std::string &id,
              bool include_internal) const
{
    if (!is_uuid(id))
        throw ApiError(404, "job_missing", "Job not found");
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM jobs WHERE id=$1 AND owner_id=$2 AND ($3 OR NOT internal)",
        pqxx::params{id, owner_id, include_internal});
    if (rows.empty())
        throw ApiError(404, "job_missing", "Job not found");
    return from_row(rows[0]);
}

Job Jobs::get_any(const std::string &id) const
{
    auto rows = db_.query(std::string("SELECT ") + kColumns +
                              " FROM jobs WHERE id=$1",
                          pqxx::params{id});
    if (rows.empty())
        throw ApiError(404, "job_missing", "Job not found");
    return from_row(rows[0]);
}

std::vector<Job> Jobs::list_workflow(const std::string &owner_id,
                                     const std::string &workflow_id, int limit,
                                     int offset, long long *total) const
{
    limit = std::clamp(limit, 1, 100);
    offset = std::max(0, offset);
    if (total)
    {
        auto rows = db_.query(
            "SELECT count(*)::text AS n FROM jobs WHERE owner_id=$1 "
            "AND kind='workflow' AND params->>'workflow_id'=$2",
            pqxx::params{owner_id, workflow_id});
        *total = rows.empty() ? 0 : rows[0].as_i64("n");
    }
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM jobs WHERE owner_id=$1 AND kind='workflow' "
            "AND params->>'workflow_id'=$2 ORDER BY created_at DESC "
            "LIMIT $3::int OFFSET $4::int",
        pqxx::params{owner_id, workflow_id, std::to_string(limit),
                     std::to_string(offset)});
    std::vector<Job> jobs;
    jobs.reserve(rows.size());
    for (const auto &row : rows)
        jobs.push_back(from_row(row));
    return jobs;
}

std::vector<Job> Jobs::list(const std::string &owner_id,
                            const std::string &status, bool include_internal,
                            int limit, int offset, long long *total) const
{
    limit = std::clamp(limit, 1, 100);
    offset = std::max(0, offset);
    pqxx::params params;
    params.append(owner_id);
    std::string where = "owner_id=$1";
    int index = 1;
    if (!status.empty())
    {
        where += " AND status=$" + std::to_string(++index);
        params.append(status);
    }
    if (!include_internal)
        where += " AND NOT internal";
    const int limit_index = ++index;
    const int offset_index = ++index;
    auto sql = std::string("SELECT ") + kColumns +
               ", count(*) OVER()::text AS total FROM jobs WHERE " + where +
               " ORDER BY created_at DESC LIMIT $" + std::to_string(limit_index) +
               "::int OFFSET $" + std::to_string(offset_index) + "::int";
    params.append(std::to_string(limit));
    params.append(std::to_string(offset));
    auto rows = db_.query(sql, params);
    std::vector<Job> jobs;
    for (const auto &row : rows)
    {
        if (total)
            *total = row.as_i64("total");
        jobs.push_back(from_row(row));
    }
    return jobs;
}

long long Jobs::active_count(const std::string &owner_id) const
{
    auto rows = db_.query(
        "SELECT count(*)::text AS n FROM jobs WHERE owner_id=$1 AND "
        "status IN ('queued','running') AND NOT internal",
        pqxx::params{owner_id});
    return rows.empty() ? 0 : rows[0].as_i64("n");
}

bool Jobs::cancel(const std::string &owner_id, const std::string &id,
                  std::string *new_status)
{
    auto updated = db_.query(
        "UPDATE jobs SET cancel_requested=true, "
        "status=CASE WHEN status='queued' THEN 'canceled' ELSE status END, "
        "finished_at=CASE WHEN status='queued' THEN now() ELSE finished_at END "
        "WHERE id=$1 AND owner_id=$2 AND NOT internal AND status IN ('queued','running') "
        "RETURNING status", pqxx::params{id, owner_id});
    if (new_status)
        *new_status = updated.empty() ? get(owner_id, id).status
                     : updated[0]["status"] == "running" ? "canceling" : "canceled";
    else if (updated.empty())
        get(owner_id, id);
    return !updated.empty();
}

void Jobs::cancel_internal(const std::string &id)
{
    if (!is_uuid(id))
        return;
    db_.execute(
        "UPDATE jobs SET cancel_requested=true, status=CASE WHEN status='queued' "
        "THEN 'canceled' ELSE status END, finished_at=CASE WHEN status='queued' "
        "THEN now() ELSE finished_at END WHERE id=$1 AND status IN ('queued','running')",
        pqxx::params{id});
}

std::optional<Job> Jobs::claim(const std::string &worker_id)
{
    auto rows = db_.query(
        std::string("WITH candidate AS ("
        " SELECT id FROM jobs WHERE status='queued' AND attempt < max_attempts "
        " ORDER BY internal DESC, created_at LIMIT 1 FOR UPDATE SKIP LOCKED"
        ") "
        "UPDATE jobs SET status='running', worker_id=$1, started_at=now(), "
        "heartbeat_at=now(), attempt=attempt+1, progress=0, "
        "lease_id=gen_random_uuid() "
        "WHERE id=(SELECT id FROM candidate) "
        "RETURNING ") + kColumns,
        pqxx::params{worker_id});
    if (rows.empty())
        return std::nullopt;
    return from_row(rows[0]);
}

void Jobs::heartbeat(const std::string &id, const std::string &lease_id,
                     int progress)
{
    progress = std::clamp(progress, 0, 99);
    db_.execute(
        "UPDATE jobs SET heartbeat_at=now(), progress=GREATEST(progress,$3) "
        "WHERE id=$1 AND status='running' AND lease_id=$2::uuid",
        pqxx::params{id, lease_id, std::to_string(progress)});
}

bool Jobs::should_stop(const std::string &id, const std::string &lease_id)
{
    auto rows = db_.query(
        "SELECT cancel_requested FROM jobs WHERE id=$1 AND status='running' AND lease_id=$2",
        pqxx::params{id, lease_id});
    return rows.empty() || rows[0].as_bool("cancel_requested");
}

bool Jobs::succeed(const std::string &id, const std::string &lease_id,
                   const std::vector<std::string> &output_ids,
                   const Json::Value &result)
{
    return db_.run([&](pqxx::work &tx) {
        return succeed(tx, id, lease_id, output_ids, result);
    });
}

bool Jobs::succeed(pqxx::work &tx, const std::string &id, const std::string &lease_id,
                   const std::vector<std::string> &output_ids,
                   const Json::Value &result)
{
    auto ok = tx.exec(
               "UPDATE jobs SET status='succeeded', progress=100, finished_at=now(), "
               "output_ids=CASE WHEN $3='' THEN '{}'::uuid[] ELSE string_to_array($3,',')::uuid[] END, "
               "result=$4::jsonb, error=NULL, error_code=NULL, lease_id=NULL "
               "WHERE id=$1 AND status='running' AND lease_id=$2::uuid AND NOT cancel_requested",
               pqxx::params{id, lease_id, id_list(output_ids), json_dump(result)}).affected_rows() > 0;
    if (ok)
        tx.exec("DELETE FROM job_secrets WHERE job_id=$1", pqxx::params{id});
    return ok;
}

bool Jobs::fail(const std::string &id, const std::string &lease_id,
                const std::string &code, const std::string &message,
                bool retryable)
{
    return db_.run([&](pqxx::work &tx) {
        auto rows = tx.exec(
               "UPDATE jobs SET status=CASE WHEN cancel_requested THEN 'canceled' "
               "WHEN $5 AND attempt < max_attempts THEN 'queued' ELSE 'failed' END, "
               "error=CASE WHEN NOT cancel_requested THEN $3 END, "
               "error_code=CASE WHEN NOT cancel_requested THEN $4 END, "
               "progress=CASE WHEN NOT cancel_requested AND $5 AND attempt < max_attempts THEN 0 ELSE progress END, "
               "worker_id=NULL, heartbeat_at=NULL, "
               "finished_at=CASE WHEN cancel_requested OR NOT $5 OR attempt >= max_attempts THEN now() END, "
               "lease_id=NULL WHERE id=$1 AND status='running' AND lease_id=$2::uuid "
               "RETURNING status",
               pqxx::params{id, lease_id, printable_error(message), code, retryable});
        if (rows.empty())
            return false;
        auto status = rows[0][0].as<std::string>();
        if (status == "failed" || status == "canceled")
            tx.exec("DELETE FROM job_secrets WHERE job_id=$1", pqxx::params{id});
        return true;
    });
}

bool Jobs::mark_canceled(const std::string &id, const std::string &lease_id)
{
    return db_.run([&](pqxx::work &tx) {
        auto changed = tx.exec(
               "UPDATE jobs SET status='canceled', finished_at=now(), error=NULL, "
               "error_code=NULL, lease_id=NULL "
               "WHERE id=$1 AND status='running' AND lease_id=$2::uuid",
               pqxx::params{id, lease_id}).affected_rows();
        if (changed > 0)
            tx.exec("DELETE FROM job_secrets WHERE job_id=$1", pqxx::params{id});
        return changed > 0;
    });
}

void Jobs::recover_stale(int timeout_seconds)
{
    int timeout = std::max(30, timeout_seconds);
    db_.execute(
        "UPDATE jobs SET status=CASE WHEN cancel_requested THEN 'canceled' "
        "WHEN attempt < max_attempts THEN 'queued' ELSE 'failed' END, "
        "worker_id=NULL, heartbeat_at=NULL, lease_id=NULL, "
        "progress=CASE WHEN NOT cancel_requested AND attempt < max_attempts THEN 0 ELSE progress END, "
        "error=CASE WHEN NOT cancel_requested THEN 'Worker interrupted; job recovery' END, "
        "error_code=CASE WHEN NOT cancel_requested THEN 'worker_lost' END, "
        "finished_at=CASE WHEN cancel_requested OR attempt >= max_attempts THEN now() END "
        "WHERE status='running' AND heartbeat_at < now() - ($1 || ' seconds')::interval",
        pqxx::params{std::to_string(timeout * 2)});
}

void Jobs::cleanup_expired(int limit)
{
    db_.execute(
        "DELETE FROM job_secrets USING jobs WHERE job_secrets.job_id=jobs.id "
        "AND jobs.status IN ('succeeded','failed','canceled')");
    db_.execute(
        "DELETE FROM jobs WHERE id IN (SELECT id FROM jobs WHERE expires_at < now() "
        "AND status IN ('succeeded','failed','canceled') LIMIT $1)",
        pqxx::params{std::to_string(limit)});
}

void Jobs::set_secret(const std::string &job_id, const std::string &secret)
{
    auto encrypted = aes_gcm_encrypt(config_.encryption_key, secret, "job:" + job_id);
    db_.execute(
        "INSERT INTO job_secrets(job_id, secret_enc) VALUES ($1,$2) "
        "ON CONFLICT (job_id) DO UPDATE SET secret_enc=EXCLUDED.secret_enc",
        pqxx::params{job_id, base64_encode(encrypted)});
}

std::optional<std::string> Jobs::read_secret(const std::string &job_id,
                                            const std::string &lease_id)
{
    auto rows = db_.query(
        "SELECT s.secret_enc FROM job_secrets s JOIN jobs j ON s.job_id=j.id "
        "WHERE j.id=$1 AND j.lease_id=$2 AND j.status='running' AND NOT j.cancel_requested",
        pqxx::params{job_id, lease_id});
    if (rows.empty())
        return std::nullopt;
    auto raw = base64_decode(rows[0]["secret_enc"]);
    if (!raw)
        return std::nullopt;
    return aes_gcm_decrypt(config_.encryption_key, *raw, "job:" + job_id);
}

Json::Value Jobs::to_json(const Job &job, bool include_params) const
{
    Json::Value out(Json::objectValue);
    out["id"] = job.id;
    out["kind"] = job.kind;
    out["status"] = job.status;
    out["progress"] = job.progress;
    out["error"] = job.error;
    out["error_code"] = job.error_code;
    out["internal"] = job.internal;
    out["created_at"] = job.created_at;
    out["started_at"] = job.started_at;
    out["finished_at"] = job.finished_at;
    out["expires_at"] = job.expires_at;
    try
    {
        out["input_ids"] = json_parse(job.input_ids_json);
        out["output_ids"] = json_parse(job.output_ids_json);
        out["result"] = json_parse(job.result_json);
        if (include_params)
            out["params"] = json_parse(job.params_json);
    }
    catch (...)
    {
    }
    return out;
}

Json::Value Jobs::stats() const
{
    Json::Value out(Json::objectValue);
    auto rows = db_.query(
        "SELECT status, count(*)::text AS n FROM jobs WHERE created_at > now()-interval '30 days' GROUP BY status");
    for (const auto &row : rows)
        out["by_status"][row["status"]] = Json::Value::Int64(row.as_i64("n"));
    auto timing = db_.query(
        "SELECT COALESCE(avg(extract(epoch FROM (finished_at-started_at)))::text,'0') AS avg_seconds, "
        "count(*) FILTER (WHERE status='running')::text AS running, "
        "count(*) FILTER (WHERE status='queued')::text AS queued "
        "FROM jobs WHERE created_at > now()-interval '7 days'");
    if (!timing.empty())
    {
        out["avg_seconds"] = std::stod(timing[0]["avg_seconds"]);
        out["running"] = Json::Value::Int64(timing[0].as_i64("running"));
        out["queued"] = Json::Value::Int64(timing[0].as_i64("queued"));
    }
    return out;
}

}  // namespace df
