#include <algorithm>
#include <map>
#include <set>
#include <filesystem>
#include <fstream>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace df {
namespace {

void require_browser_admin(AppState &state, const HttpRequestPtr &req,
                           HttpResponsePtr &error, AuthContext &ctx)
{
    auto admin = require_admin(state, req, error);
    if (!admin)
        return;
    ctx = *admin;
    if (ctx.via_bearer)
        throw ApiError(403, "forbidden",
                       "Administration requires a browser session");
}

Json::Value backup_status()
{
    constexpr const char *path = "/var/lib/docforge/backup-status.json";
    Json::Value out(Json::objectValue);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec))
    {
        out["available"] = false;
        return out;
    }
    std::ifstream in(path, std::ios::binary);
    std::string data((std::istreambuf_iterator<char>(in)),
                     std::istreambuf_iterator<char>());
    if (data.empty() || data.size() > 65536)
    {
        out["available"] = false;
        return out;
    }
    try
    {
        out = json_parse(data);
        out["available"] = true;
    }
    catch (...)
    {
        out = Json::Value(Json::objectValue);
        out["available"] = false;
    }
    return out;
}


Json::Value validate_setting(const std::string &key, const Json::Value &value)
{
    auto fail = [&](const std::string &message) -> Json::Value {
        throw ApiError(400, "invalid_setting", message);
    };
    if (key == "registration_mode")
    {
        auto mode = value.isString() ? value.asString() : "";
        if (mode != "open" && mode != "invite" && mode != "closed")
            return fail("registration_mode must be open, invite or closed");
        return Json::Value(mode);
    }
    if (key == "require_email_verification")
    {
        if (!value.isBool())
            return fail("require_email_verification must be a boolean");
        return value;
    }
    if (key == "features")
    {
        if (!value.isObject())
            return fail("features must be an object");
        static const std::set<std::string> allowed = {
            "ocr", "office_convert", "redaction", "encryption",
            "editor", "comparison", "signatures", "sharing"};
        Json::Value out(Json::objectValue);
        for (const auto &name : value.getMemberNames())
        {
            if (!allowed.count(name))
                return fail("unknown feature flag: " + name);
            if (!value[name].isBool())
                return fail("feature flags must be booleans");
            out[name] = value[name];
        }
        return out;
    }
    static const std::map<std::string, std::pair<long long, long long>> ranges = {
        {"max_upload_bytes", {1048576, 524288000}},
        {"user_quota_bytes", {10485760, 107374182400}},
        {"job_timeout_seconds", {30, 1800}},
        {"max_pages", {1, 5000}},
        {"max_image_pixels", {1000000, 200000000}},
        {"max_active_jobs_per_user", {1, 20}},
        {"temporary_upload_ttl_hours", {1, 720}},
        {"temporary_output_ttl_hours", {1, 2160}},
        {"version_retention_count", {1, 500}},
        {"trash_retention_days", {1, 365}},
        {"max_draft_bytes", {65536, 33554432}},
        {"max_editor_drafts", {1, 200}},
        {"max_workflows", {1, 200}},
    };
    auto range = ranges.find(key);
    if (range == ranges.end())
        return fail("unknown setting: " + key);
    long long number = 0;
    if (value.isInt64())
        number = value.asInt64();
    else if (value.isString())
    {
        try
        {
            number = std::stoll(value.asString());
        }
        catch (...)
        {
            return fail("value must be an integer");
        }
    }
    else
        return fail("value must be an integer");
    if (number < range->second.first || number > range->second.second)
        return fail("value is outside the allowed range");
    return Json::Value::Int64(number);
}

}  // namespace

void register_admin_routes(AppState &state);

void register_admin_routes(AppState &state)
{
    route(state, "/api/v1/admin/stats", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              Json::Value out(Json::objectValue);
              out["users"] = Json::Value(Json::objectValue);
              out["documents"] = Json::Value(Json::objectValue);
              out["jobs"] = Json::Value(Json::objectValue);
              auto users = state.db.query(
                  "SELECT count(*)::text AS total, "
                  "count(*) FILTER (WHERE status='active')::text AS active, "
                  "count(*) FILTER (WHERE email_verified)::text AS verified "
                  "FROM users");
              if (!users.empty())
              {
                  out["users"]["total"] = Json::Value::Int64(users[0].as_i64("total"));
                  out["users"]["active"] =
                      Json::Value::Int64(users[0].as_i64("active"));
                  out["users"]["verified"] =
                      Json::Value::Int64(users[0].as_i64("verified"));
              }
              auto docs = state.db.query(
                  "SELECT count(*)::text AS count, "
                  "COALESCE(sum(size_bytes),0)::text AS bytes FROM documents");
              if (!docs.empty())
              {
                  out["documents"]["count"] =
                      Json::Value::Int64(docs[0].as_i64("count"));
                  out["documents"]["bytes"] =
                      Json::Value::Int64(docs[0].as_i64("bytes"));
              }
              auto jobs = state.db.query(
                  "SELECT status, count(*)::text AS n FROM jobs GROUP BY status");
              for (const auto &row : jobs)
                  out["jobs"][row["status"]] =
                      Json::Value::Int64(row.as_i64("n"));
              out["queue"] = state.jobs.stats();
              out["email"] = state.mailer.status();
              out["features"] = state.settings.get_json("features",
                                                        Json::Value(Json::objectValue));
              out["settings"] = state.settings.all();
              out["backup"] = backup_status();
              out["version"] = DOCFORGE_VERSION;
              return json_response(out);
          });

    route(state, "/api/v1/admin/users", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              auto limit = query_int(req, "limit", 30, 1, 100);
              auto page = query_int(req, "page", 1, 1, 1000000);
              auto needle = query_string(req, "q");
              auto q = "%" + escape_like(needle) + "%";
              auto rows = state.db.query(
                  "SELECT u.id::text AS id, u.email::text AS email, u.display_name, "
                  "u.role, u.status, u.email_verified, u.totp_enabled, "
                  "u.storage_quota_bytes::text AS quota, "
                  "COALESCE(sum(d.size_bytes),0)::text AS used, "
                  "count(d.id)::text AS documents, "
                  "to_char(u.created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                  "COALESCE(to_char(u.last_login_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS last_login_at "
                  "FROM users u LEFT JOIN documents d ON d.owner_id=u.id "
                  "WHERE ($1='%%' OR u.email ILIKE $1 ESCAPE '\\' OR u.display_name ILIKE $1 ESCAPE '\\') "
                  "GROUP BY u.id ORDER BY u.created_at DESC LIMIT $2::int OFFSET $3::int",
                  pqxx::params{q, std::to_string(limit),
                               std::to_string((page - 1) * limit)});
              auto total_rows = state.db.query(
                  "SELECT count(*)::text AS n FROM users "
                  "WHERE ($1='%%' OR email ILIKE $1 ESCAPE '\\' OR display_name ILIKE $1 ESCAPE '\\')",
                  pqxx::params{q});
              Json::Value list(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["id"] = row["id"];
                  entry["email"] = row["email"];
                  entry["display_name"] = row["display_name"];
                  entry["role"] = row["role"];
                  entry["status"] = row["status"];
                  entry["email_verified"] = row.as_bool("email_verified");
                  entry["totp_enabled"] = row.as_bool("totp_enabled");
                  entry["storage_quota_bytes"] =
                      Json::Value::Int64(row.as_i64("quota"));
                  entry["storage_used"] = Json::Value::Int64(row.as_i64("used"));
                  entry["document_count"] =
                      Json::Value::Int64(row.as_i64("documents"));
                  entry["created_at"] = row["created_at"];
                  entry["last_login_at"] = row["last_login_at"];
                  list.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["users"] = list;
              out["total"] = Json::Value::Int64(
                  total_rows.empty() ? 0 : total_rows[0].as_i64("n"));
              return json_response(out);
          });

    route1(state, "/api/v1/admin/users/{1}", {drogon::Patch},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               AuthContext ctx;
               require_browser_admin(state, req, error, ctx);
               if (error)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "user_missing", "User not found");
               auto body = request_json(req);
               const auto status = state.db.run([&](pqxx::work &tx) {
                   const auto administrators = tx.exec(
                       "SELECT id::text FROM users WHERE role='admin' AND status='active' ORDER BY id FOR UPDATE");
                   auto rows = tx.exec(
                       "SELECT role, status, email_verified, "
                       "storage_quota_bytes AS quota FROM users WHERE id=$1 FOR UPDATE",
                       pqxx::params{id});
                   if (rows.empty())
                       throw ApiError(404, "user_missing", "User not found");
                   std::string role = rows[0]["role"].as<std::string>();
                   std::string status = rows[0]["status"].as<std::string>();
                   bool verified = rows[0]["email_verified"].as<bool>();
                   long long quota = rows[0]["quota"].as<long long>();
                   if (body.isMember("role"))
                   {
                       if (!body["role"].isString() ||
                           (body["role"].asString() != "user" &&
                            body["role"].asString() != "admin"))
                           throw ApiError(400, "invalid_role", "Invalid role");
                       role = body["role"].asString();
                       if (id == ctx.user.id && role != "admin")
                           throw ApiError(400, "cannot_demote_self",
                                          "You cannot remove your own admin role");
                   }
                   if (body.isMember("status"))
                   {
                       if (!body["status"].isString() ||
                           (body["status"].asString() != "active" &&
                            body["status"].asString() != "disabled"))
                           throw ApiError(400, "invalid_status", "Invalid status");
                       status = body["status"].asString();
                       if (id == ctx.user.id && status != "active")
                           throw ApiError(400, "cannot_disable_self",
                                          "You cannot disable your own account");
                   }
                   if (body.isMember("email_verified"))
                   {
                       if (!body["email_verified"].isBool())
                           throw ApiError(400, "invalid_verified",
                                          "Invalid verification value");
                       verified = body["email_verified"].asBool();
                   }
                   if (body.isMember("storage_quota_bytes"))
                   {
                       long long value = json_int(body, "storage_quota_bytes", 0);
                       if (value < 10485760 || value > 107374182400LL)
                           throw ApiError(400, "invalid_quota",
                                          "Quota is outside the allowed range");
                       quota = value;
                   }
                   if (administrators.size() == 1 && administrators[0][0].as<std::string>() == id &&
                       (role != "admin" || status != "active"))
                       throw ApiError(409, "last_admin", "At least one active administrator is required");
                   tx.exec(
                       "UPDATE users SET role=$2, status=$3, email_verified=$4, "
                       "storage_quota_bytes=$5, updated_at=now() WHERE id=$1",
                       pqxx::params{id, role, status, verified,
                                    std::to_string(quota)});
                   return status;
               });
               if (status == "disabled")
                   state.auth.revoke_all_sessions(id);
               audit(state, &ctx, "admin_user_updated", "user", id,
                     Json::Value(Json::objectValue));
               return json_response(Json::Value(Json::objectValue));
           });

    route1(state, "/api/v1/admin/users/{1}/verify-email", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               AuthContext ctx;
               require_browser_admin(state, req, error, ctx);
               if (error)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "user_missing", "User not found");
               auto changed = state.db.execute(
                   "UPDATE users SET email_verified=true, updated_at=now() WHERE id=$1",
                   pqxx::params{id});
               if (changed == 0)
                   throw ApiError(404, "user_missing", "User not found");
               audit(state, &ctx, "admin_email_verified", "user", id);
               return json_response(Json::Value(Json::objectValue));
           });

    route1(state, "/api/v1/admin/users/{1}/reset-link", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               AuthContext ctx;
               require_browser_admin(state, req, error, ctx);
               if (error)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "user_missing", "User not found");
               auto rows = state.db.query(
                   "SELECT id::text AS id, email::text AS email FROM users WHERE id=$1",
                   pqxx::params{id});
               if (rows.empty())
                   throw ApiError(404, "user_missing", "User not found");
               auto token =
                   state.auth.create_auth_token(id, "reset_password", 3600);
               auto link = public_link(
                   state, "/reset-password?token=" + url_encode(token));
               state.mailer.enqueue(
                   rows[0]["email"], "Reset your DocForge password",
                   "An administrator generated a password reset link for your "
                   "account.\n\nOpen this link within one hour:\n" +
                       link + "\n");
               state.auth.log_event(id, "admin_reset_link_created",
                                    client_ip(req), request_user_agent(req));
               audit(state, &ctx, "admin_reset_link_created", "user", id);
               Json::Value out(Json::objectValue);
               out["url"] = link;
               out["expires_in"] = 3600;
               return json_response(out);
           });

    route(state, "/api/v1/admin/invitations", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              if (req->method() == drogon::Get)
              {
                  auto rows = state.db.query(
                      "SELECT id::text AS id, email::text AS email, "
                      "to_char(created_at AT TIME ZONE 'UTC',"
                      "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                      "to_char(expires_at AT TIME ZONE 'UTC',"
                      "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS expires_at, "
                      "used_at IS NOT NULL AS used "
                      "FROM invitations ORDER BY created_at DESC LIMIT 100");
                  Json::Value list(Json::arrayValue);
                  for (const auto &row : rows)
                  {
                      Json::Value entry(Json::objectValue);
                      entry["id"] = row["id"];
                      entry["email"] = row["email"];
                      entry["created_at"] = row["created_at"];
                      entry["expires_at"] = row["expires_at"];
                      entry["used"] = row.as_bool("used");
                      list.append(entry);
                  }
                  Json::Value out(Json::objectValue);
                  out["invitations"] = list;
                  return json_response(out);
              }
              enforce_rate(state, "invite:" + ctx.user.id, 60, 3600);
              auto body = request_json(req);
              auto email = lower(trim(json_str(body, "email")));
              if (!Auth::valid_email(email))
                  throw ApiError(400, "invalid_email",
                                 "Enter a valid email address");
              auto existing = state.db.query(
                  "SELECT 1 FROM users WHERE email=$1", pqxx::params{email});
              if (!existing.empty())
                  throw ApiError(409, "user_exists",
                                 "An account with this email already exists");
              auto token = base64url_encode(random_bytes(32));
              auto rows = state.db.query(
                  "INSERT INTO invitations(email, token_hash, invited_by, expires_at) "
                  "VALUES ($1,$2,$3, now()+interval '7 days') RETURNING id::text AS id",
                  pqxx::params{email, sha256_hex(token), ctx.user.id});
              auto link = public_link(
                  state, "/register?invite=" + url_encode(token));
              state.mailer.enqueue(
                  email, "You are invited to DocForge",
                  "An administrator invited you to DocForge.\n\nCreate your "
                  "account here:\n" +
                      link + "\n\nThis invitation expires in 7 days.\n");
              audit(state, &ctx, "admin_invitation_created", "invitation",
                    rows[0]["id"]);
              Json::Value out(Json::objectValue);
              out["id"] = rows[0]["id"];
              out["email"] = email;
              out["url"] = link;
              out["expires_in"] = 7 * 24 * 3600;
              return json_response(out, 201);
          });

    route1(state, "/api/v1/admin/invitations/{1}", {drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               AuthContext ctx;
               require_browser_admin(state, req, error, ctx);
               if (error)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "invitation_missing", "Invitation not found");
               state.db.execute("DELETE FROM invitations WHERE id=$1 AND used_at IS NULL",
                                pqxx::params{id});
               audit(state, &ctx, "admin_invitation_deleted", "invitation", id);
               return empty_response(204);
           });

    route(state, "/api/v1/admin/jobs", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              auto limit = query_int(req, "limit", 50, 1, 200);
              auto page = query_int(req, "page", 1, 1, 1000000);
              auto status = query_string(req, "status");
              bool include_internal =
                  lower(query_string(req, "internal")) != "false";
              auto rows = state.db.query(
                  "SELECT j.id::text AS id, j.owner_id::text AS owner_id, "
                  "u.email::text AS email, j.kind, j.status, j.progress, "
                  "j.internal, COALESCE(j.error_code,'') AS error_code, "
                  "to_char(j.created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                  "COALESCE(to_char(j.started_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS started_at, "
                  "COALESCE(to_char(j.finished_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS finished_at "
                  "FROM jobs j JOIN users u ON u.id=j.owner_id "
                  "WHERE ($1='' OR j.status=$1) AND ($2 OR NOT j.internal) "
                  "ORDER BY j.created_at DESC LIMIT $3::int OFFSET $4::int",
                  pqxx::params{status, include_internal, std::to_string(limit),
                               std::to_string((page - 1) * limit)});
              Json::Value list(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["id"] = row["id"];
                  entry["owner_id"] = row["owner_id"];
                  entry["email"] = row["email"];
                  entry["kind"] = row["kind"];
                  entry["status"] = row["status"];
                  entry["progress"] = Json::Value::Int64(row.as_i64("progress"));
                  entry["internal"] = row.as_bool("internal");
                  entry["error_code"] = row["error_code"];
                  entry["created_at"] = row["created_at"];
                  entry["started_at"] = row["started_at"];
                  entry["finished_at"] = row["finished_at"];
                  list.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["jobs"] = list;
              return json_response(out);
          });

    route1(state, "/api/v1/admin/jobs/{1}/cancel", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               AuthContext ctx;
               require_browser_admin(state, req, error, ctx);
               if (error)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "job_missing", "Job not found");
               state.jobs.cancel_internal(id);
               audit(state, &ctx, "admin_job_canceled", "job", id);
               return json_response(Json::Value(Json::objectValue));
           });

    route(state, "/api/v1/admin/settings", {drogon::Get, drogon::Patch},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              if (req->method() == drogon::Get)
                  return json_response(state.settings.all());
              enforce_rate(state, "invite:" + ctx.user.id, 60, 3600);
              auto body = request_json(req);
              auto names = body.getMemberNames();
              if (names.empty())
                  throw ApiError(400, "empty_settings",
                                 "No settings were provided");
              Json::Value validated(Json::objectValue);
              for (const auto &name : names)
                  validated[name] = validate_setting(name, body[name]);
              state.settings.set(validated);
              audit(state, &ctx, "admin_settings_updated", "settings", "",
                    validated);
              return json_response(state.settings.all());
          });

    route(state, "/api/v1/admin/audit", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              auto limit = query_int(req, "limit", 100, 1, 500);
              auto rows = state.db.query(
                  "SELECT a.id::text AS id, a.action, a.target_type, "
                  "COALESCE(a.target_id,'') AS target_id, "
                  "COALESCE(host(a.ip),'') AS ip, "
                  "COALESCE(a.detail::text,'{}') AS detail, "
                  "COALESCE(u.email::text,'system') AS actor, "
                  "to_char(a.created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at "
                  "FROM audit_log a LEFT JOIN users u ON u.id=a.actor_id "
                  "ORDER BY a.created_at DESC LIMIT $1::int",
                  pqxx::params{std::to_string(limit)});
              Json::Value list(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["id"] = row["id"];
                  entry["action"] = row["action"];
                  entry["target_type"] = row["target_type"];
                  entry["target_id"] = row["target_id"];
                  entry["ip"] = row["ip"];
                  try
                  {
                      entry["detail"] = json_parse(row["detail"]);
                  }
                  catch (...)
                  {
                      entry["detail"] = Json::Value(Json::objectValue);
                  }
                  entry["actor"] = row["actor"];
                  entry["created_at"] = row["created_at"];
                  list.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["entries"] = list;
              return json_response(out);
          });

    route(state, "/api/v1/admin/security", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              AuthContext ctx;
              require_browser_admin(state, req, error, ctx);
              if (error)
                  return error;
              auto rows = state.db.query(
                  "SELECT e.kind, COALESCE(u.email::text,'anonymous') AS email, "
                  "COALESCE(host(e.ip),'') AS ip, "
                  "to_char(e.created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at "
                  "FROM security_events e LEFT JOIN users u ON u.id=e.user_id "
                  "ORDER BY e.created_at DESC LIMIT 200");
              Json::Value list(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["kind"] = row["kind"];
                  entry["email"] = row["email"];
                  entry["ip"] = row["ip"];
                  entry["created_at"] = row["created_at"];
                  list.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["events"] = list;
              return json_response(out);
          });
}

}  // namespace df
