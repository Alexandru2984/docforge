// Public share links: owners create revocable, expiring download links for a
// single document. The link token travels in the URL fragment ("/s#token"),
// so it never reaches access logs or Referer headers; public endpoints
// receive it in the request body.
#include <cctype>
#include <filesystem>
#include <optional>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace fs = std::filesystem;

namespace df {
namespace {

constexpr int kMaxActiveShares = 100;
constexpr int kDefaultExpiryHours = 168;
constexpr int kMaxExpiryHours = 720;

// Same ISO-8601 UTC format as the rest of the API.
std::string iso(const char *column, const char *alias)
{
    return std::string("to_char(") + column +
           " AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS " + alias;
}

bool sharing_enabled(AppState &state)
{
    auto features = state.settings.get_json("features",
                                            Json::Value(Json::objectValue));
    return !features.isObject() || !features["sharing"].isBool() ||
           features["sharing"].asBool();
}

bool valid_token(const std::string &token)
{
    if (token.size() != 43)
        return false;
    for (unsigned char c : token)
        if (!std::isalnum(c) && c != '-' && c != '_')
            return false;
    return true;
}

Json::Value share_json(const Row &row)
{
    Json::Value out(Json::objectValue);
    out["id"] = row["id"];
    out["document_id"] = row["document_id"];
    out["document_name"] = row["document_name"];
    out["password_protected"] = !row.is_null("password_hash");
    out["max_downloads"] = row.is_null("max_downloads")
                               ? Json::Value()
                               : Json::Value::Int64(row.as_i64("max_downloads"));
    out["download_count"] = Json::Value::Int64(row.as_i64("download_count"));
    out["expires_at"] = row["expires_at"];
    out["created_at"] = row["created_at"];
    out["last_downloaded_at"] =
        row.is_null("last_downloaded_at") ? Json::Value()
                                          : Json::Value(row["last_downloaded_at"]);
    out["exhausted"] = !row.is_null("max_downloads") &&
                       row.as_i64("download_count") >= row.as_i64("max_downloads");
    return out;
}

// Columns read by share_json(); `name_expr` yields the document name.
std::string share_columns(const std::string &name_expr)
{
    return "s.id, s.document_id, " + name_expr +
           " AS document_name, s.password_hash, s.max_downloads, "
           "s.download_count, " +
           iso("s.expires_at", "expires_at") + ", " +
           iso("s.created_at", "created_at") + ", " +
           iso("s.last_downloaded_at", "last_downloaded_at");
}

// Parse strictly from the HTTP POST body (never URL query parameters, so
// link tokens and passwords cannot leak into access logs).
std::string form_body_param(const HttpRequestPtr &req, const std::string &name)
{
    std::string_view body = req->body();
    size_t start = 0;
    auto decode = [](std::string_view encoded) {
        std::string out;
        out.reserve(encoded.size());
        auto hex_val = [](char c) -> int {
            if (c >= '0' && c <= '9')
                return c - '0';
            if (c >= 'a' && c <= 'f')
                return c - 'a' + 10;
            if (c >= 'A' && c <= 'F')
                return c - 'A' + 10;
            return -1;
        };
        for (size_t i = 0; i < encoded.size(); ++i)
        {
            if (encoded[i] == '+')
                out.push_back(' ');
            else if (encoded[i] == '%' && i + 2 < encoded.size())
            {
                int hi = hex_val(encoded[i + 1]);
                int lo = hex_val(encoded[i + 2]);
                if (hi >= 0 && lo >= 0)
                {
                    out.push_back(static_cast<char>((hi << 4) | lo));
                    i += 2;
                    continue;
                }
                out.push_back(encoded[i]);
            }
            else
                out.push_back(encoded[i]);
        }
        return out;
    };
    while (start <= body.size())
    {
        size_t amp = body.find('&', start);
        auto pair = body.substr(start, amp == std::string_view::npos
                                           ? body.size() - start
                                           : amp - start);
        size_t eq = pair.find('=');
        auto key = decode(eq == std::string_view::npos ? pair : pair.substr(0, eq));
        if (key == name)
            return eq == std::string_view::npos ? std::string{} : decode(pair.substr(eq + 1));
        if (amp == std::string_view::npos)
            break;
        start = amp + 1;
    }
    return {};
}

// Body fields come from JSON (fetch) or URL-encoded POST body (native form download).
std::string body_field(const HttpRequestPtr &req, const Json::Value &json,
                       const std::string &name)
{
    if (json.isObject() && json[name].isString())
        return json[name].asString();
    return form_body_param(req, name);
}

// Resolves a public token to a live share. Unknown, revoked and disabled links
// are indistinguishable; expiry and exhausted download limits are reported so
// recipients know to ask for a new link.
Row resolve_public(AppState &state, const HttpRequestPtr &req,
                           const std::string &token, const std::string &password)
{
    if (!sharing_enabled(state) || !valid_token(token))
        throw ApiError(404, "share_not_found", "This link is not available");
    auto rows = state.db.query(
        "SELECT s.id, s.user_id, s.password_hash, s.max_downloads, "
        "s.download_count, s.failed_attempts, "
        "s.locked_until IS NOT NULL AND s.locked_until > now() AS locked, " +
            iso("s.expires_at", "expires_at") +
            ", s.expires_at <= now() AS expired, "
        "d.id AS document_id, d.name, d.mime, d.size_bytes, d.page_count, "
        "d.storage_key FROM share_links s "
        "JOIN documents d ON d.id = s.document_id "
        "JOIN users u ON u.id = s.user_id "
        "WHERE s.token_hash=$1 AND s.revoked_at IS NULL "
        "AND d.trashed_at IS NULL AND u.status='active'",
        pqxx::params{sha256_hex(token)});
    if (rows.empty())
        throw ApiError(404, "share_not_found", "This link is not available");
    const auto &row = rows.front();
    if (row.as_bool("expired"))
        throw ApiError(410, "share_expired", "This link has expired");
    if (!row.is_null("max_downloads") &&
        row.as_i64("download_count") >= row.as_i64("max_downloads"))
        throw ApiError(410, "share_exhausted",
                       "This link has reached its download limit");
    if (!row.is_null("password_hash"))
    {
        if (row.as_bool("locked"))
            throw ApiError(429, "share_locked",
                           "Too many wrong passwords. Try again later.");
        if (password.empty())
            throw ApiError(401, "share_password_required",
                           "This link is protected by a password");
        // Argon2 verification is expensive: bound attempts per link and per IP,
        // plus durable per-link lockout across distributed IPs.
        enforce_rate(state, "share-pass:" + row["id"], 20, 900);
        enforce_rate(state, "share-pass-ip:" + client_ip(req), 40, 900);
        if (password.size() > 200 ||
            !state.auth.verify_password(password, row["password_hash"]))
        {
            state.db.execute(
                "UPDATE share_links SET "
                "failed_attempts = failed_attempts + 1, "
                "locked_until = CASE WHEN failed_attempts + 1 >= 10 "
                "  THEN now() + interval '15 minutes' ELSE locked_until END "
                "WHERE id=$1",
                pqxx::params{row["id"]});
            throw ApiError(401, "invalid_password", "The password is not correct");
        }
        if (row.as_i64("failed_attempts") > 0)
            state.db.execute(
                "UPDATE share_links SET failed_attempts = 0, locked_until = NULL "
                "WHERE id=$1",
                pqxx::params{row["id"]});
    }
    return row;
}

}  // namespace

void register_share_routes(AppState &state);

void register_share_routes(AppState &state)
{
    route1(state, "/api/v1/documents/{1}/shares", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!sharing_enabled(state))
                   throw ApiError(403, "feature_disabled",
                                  "Sharing is disabled on this server");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               auto body = request_json(req, 8192);
               auto hours = json_int(body, "expires_in_hours", kDefaultExpiryHours);
               if (hours < 1 || hours > kMaxExpiryHours)
                   throw ApiError(400, "invalid_expiry",
                                  "Expiry must be between 1 and 720 hours");
               auto max_downloads = json_int(body, "max_downloads", 0);
               if (max_downloads < 0 || max_downloads > 10000)
                   throw ApiError(400, "invalid_download_limit",
                                  "Download limit must be between 1 and 10000");
               auto password = json_str(body, "password");
               if (!password.empty() && (password.size() < 6 || password.size() > 200))
                   throw ApiError(400, "invalid_share_password",
                                  "Link passwords must have 6 to 200 characters");
               enforce_rate(state, "share-create:" + ctx->user.id, 30, 3600);
               auto active = state.db.query_one(
                   "SELECT count(*) AS n FROM share_links WHERE user_id=$1 "
                   "AND revoked_at IS NULL AND expires_at > now()",
                   pqxx::params{ctx->user.id});
               if (active.as_i64("n") >= kMaxActiveShares)
                   throw ApiError(409, "share_limit",
                                  "Revoke some active links before creating more");

               auto token = base64url_encode(random_bytes(32));
               std::optional<std::string> password_hash;
               if (!password.empty())
                   password_hash = state.auth.hash_password(password);
               std::optional<long long> limit;
               if (max_downloads > 0)
                   limit = max_downloads;
               auto row = state.db.query_one(
                   "WITH inserted AS ("
                   " INSERT INTO share_links(user_id, document_id, token_hash, "
                   " password_hash, max_downloads, expires_at) "
                   " VALUES ($1, $2, $3, $4, $5, now() + make_interval(hours => $6)) "
                   " RETURNING *) "
                   "SELECT " + share_columns("$7::text") + " FROM inserted s",
                   pqxx::params{ctx->user.id, id, sha256_hex(token), password_hash,
                                limit, static_cast<int>(hours), doc.name});
               Json::Value detail(Json::objectValue);
               detail["document_id"] = id;
               detail["expires_in_hours"] = Json::Value::Int64(hours);
               detail["password"] = password_hash.has_value();
               audit(state, &*ctx, "share_created", "share", row["id"], detail);
               state.auth.log_event(ctx->user.id, "share_created", ctx->ip,
                                    request_user_agent(req), detail);
               Json::Value out(Json::objectValue);
               out["share"] = share_json(row);
               out["url"] = public_link(state, "/s#" + token);
               return json_response(out, 201);
           });

    route(state, "/api/v1/shares", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              auto document_id = query_string(req, "document_id");
              if (!document_id.empty() && !is_uuid(document_id))
                  throw ApiError(404, "document_missing", "Document not found");
              auto rows = state.db.query(
                  "SELECT " + share_columns("d.name") +
                      " FROM share_links s JOIN documents d ON d.id = s.document_id "
                      "WHERE s.user_id=$1 AND s.revoked_at IS NULL "
                      "AND s.expires_at > now() AND d.trashed_at IS NULL "
                      "AND ($2 = '' OR s.document_id = NULLIF($2, '')::uuid) "
                      "ORDER BY s.created_at DESC LIMIT 200",
                  pqxx::params{ctx->user.id, document_id});
              Json::Value list(Json::arrayValue);
              for (const auto &row : rows)
                  list.append(share_json(row));
              Json::Value out(Json::objectValue);
              out["shares"] = list;
              out["enabled"] = sharing_enabled(state);
              return json_response(out);
          });

    route1(state, "/api/v1/shares/{1}", {drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(id))
                   throw ApiError(404, "share_not_found", "Link not found");
               auto changed = state.db.execute(
                   "UPDATE share_links SET revoked_at=now() WHERE id=$1 "
                   "AND user_id=$2 AND revoked_at IS NULL",
                   pqxx::params{id, ctx->user.id});
               if (changed == 0)
                   throw ApiError(404, "share_not_found", "Link not found");
               audit(state, &*ctx, "share_revoked", "share", id);
               state.auth.log_event(ctx->user.id, "share_revoked", ctx->ip,
                                    request_user_agent(req));
               return empty_response();
           });

    route(state, "/api/v1/public/shares/lookup", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "share-lookup:" + client_ip(req), 120, 600);
              auto body = request_json(req, 4096);
              auto row = resolve_public(state, req, json_str(body, "token"),
                                        json_str(body, "password"));
              Json::Value out(Json::objectValue);
              out["name"] = row["name"];
              out["mime"] = row["mime"];
              out["size_bytes"] = Json::Value::Int64(row.as_i64("size_bytes"));
              out["page_count"] = Json::Value::Int64(row.as_i64("page_count"));
              out["expires_at"] = row["expires_at"];
              out["password_protected"] = !row.is_null("password_hash");
              out["downloads_remaining"] =
                  row.is_null("max_downloads")
                      ? Json::Value()
                      : Json::Value::Int64(row.as_i64("max_downloads") -
                                           row.as_i64("download_count"));
              return json_response(out);
          });

    route(state, "/api/v1/public/shares/download", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "share-download:" + client_ip(req), 60, 600);
              Json::Value json(Json::objectValue);
              if (req->getContentType() == drogon::CT_APPLICATION_JSON)
                  json = request_json(req, 4096);
              else if (req->body().size() > 4096)
                  throw ApiError(413, "body_too_large", "Request body is too large");
              auto row = resolve_public(state, req, body_field(req, json, "token"),
                                        body_field(req, json, "password"));
              auto path = state.storage.path_for_key(row["storage_key"]);
              std::error_code ec;
              if (!fs::exists(path, ec))
                  throw ApiError(410, "file_missing",
                                 "The file is no longer available");
              // Count the download atomically so concurrent requests cannot
              // exceed the limit.
              auto counted = state.db.execute(
                  "UPDATE share_links SET download_count = download_count + 1, "
                  "last_downloaded_at = now() WHERE id=$1 AND revoked_at IS NULL "
                  "AND expires_at > now() AND (max_downloads IS NULL OR "
                  "download_count < max_downloads)",
                  pqxx::params{row["id"]});
              if (counted == 0)
                  throw ApiError(410, "share_exhausted",
                                 "This link has reached its download limit");
              auto response = drogon::HttpResponse::newFileResponse(
                  path, row["name"], drogon::CT_CUSTOM, row["mime"], req);
              apply_download_headers(response, row["mime"]);
              response->addHeader("X-Robots-Tag", "noindex, nofollow");
              return response;
          });
}

}  // namespace df
