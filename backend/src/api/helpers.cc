#include "api/helpers.h"

#include <algorithm>
#include <set>

namespace df {
namespace {

std::vector<drogon::internal::HttpConstraint> constraints(
    const std::vector<drogon::HttpMethod> &methods)
{
    std::vector<drogon::internal::HttpConstraint> out;
    for (auto method : methods)
        out.emplace_back(method);
    return out;
}

bool signature_sensitive(const std::string &kind)
{
    static const std::set<std::string> exempt = {
        "analyze", "compare", "pdf_to_text", "pdf_to_images", "extract_images"};
    return !exempt.count(kind);
}

}  // namespace

HttpResponsePtr dispatch(AppState &state, const HttpRequestPtr &req,
                         const std::function<HttpResponsePtr()> &handler)
{
    auto rid = request_id(req);
    try
    {
        auto response = handler();
        if (!response)
            response = empty_response(204);
        apply_common_headers(req, response);
        return response;
    }
    catch (const ApiError &e)
    {
        auto response = api_error_response(e);
        apply_common_headers(req, response);
        return response;
    }
    catch (const pqxx::data_exception &e)
    {
        // Malformed identifiers or values rejected by PostgreSQL are client
        // errors, not server failures.
        LOG_INFO << "request " << rid << " rejected invalid value: "
                 << printable_error(e.what());
        auto response = api_error_response(
            ApiError(400, "invalid_input", "The request contains an invalid value"));
        apply_common_headers(req, response);
        return response;
    }
    catch (const pqxx::broken_connection &e)
    {
        LOG_ERROR << "request " << rid << " database unavailable: "
                  << printable_error(e.what());
        auto response = api_error_response(ApiError(
            503, "database_unavailable", "Database is temporarily unavailable"));
        apply_common_headers(req, response);
        return response;
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "request " << rid << " failed: "
                  << printable_error(e.what());
        auto response = api_error_response(
            ApiError(500, "internal_error", "An unexpected error occurred"));
        apply_common_headers(req, response);
        return response;
    }
}

void route(AppState &state, const std::string &path,
           const std::vector<drogon::HttpMethod> &methods, Handler0 handler)
{
    drogon::app().registerHandler(
        path,
        [&state, handler = std::move(handler)](
            const HttpRequestPtr &req,
            std::function<void(const HttpResponsePtr &)> &&callback) {
            callback(dispatch(state, req, [&] { return handler(req); }));
        },
        constraints(methods));
}

void route1(AppState &state, const std::string &path,
            const std::vector<drogon::HttpMethod> &methods, Handler1 handler)
{
    drogon::app().registerHandler(
        path,
        [&state, handler = std::move(handler)](
            const HttpRequestPtr &req,
            std::function<void(const HttpResponsePtr &)> &&callback,
            const std::string &p1) {
            callback(dispatch(state, req, [&] { return handler(req, p1); }));
        },
        constraints(methods));
}

void route2(AppState &state, const std::string &path,
            const std::vector<drogon::HttpMethod> &methods, Handler2 handler)
{
    drogon::app().registerHandler(
        path,
        [&state, handler = std::move(handler)](
            const HttpRequestPtr &req,
            std::function<void(const HttpResponsePtr &)> &&callback,
            const std::string &p1, const std::string &p2) {
            callback(dispatch(state, req, [&] { return handler(req, p1, p2); }));
        },
        constraints(methods));
}

std::optional<AuthContext> require_auth(AppState &state,
                                        const HttpRequestPtr &req,
                                        HttpResponsePtr &error,
                                        bool allow_pending)
{
    auto ctx = state.auth.authenticate(req, error, true, allow_pending);
    if (!ctx)
        return std::nullopt;
    return ctx;
}

std::optional<AuthContext> require_admin(AppState &state,
                                         const HttpRequestPtr &req,
                                         HttpResponsePtr &error)
{
    auto ctx = require_auth(state, req, error);
    if (!ctx)
        return std::nullopt;
    if (ctx->user.role != "admin")
    {
        error = api_error_response(
            ApiError(403, "forbidden", "Administrator access required"));
        return std::nullopt;
    }
    return ctx;
}

void check_origin(AppState &state, const HttpRequestPtr &req)
{
    auto origin = req->getHeader("origin");
    if (!origin.empty() && origin != state.config.public_base_url)
        throw ApiError(403, "origin_rejected", "Cross-origin request rejected");
}

void enforce_rate(AppState &state, const std::string &key, int limit,
                  int window_seconds)
{
    if (!state.limiter.allow(key, limit, window_seconds))
        throw ApiError(429, "rate_limited",
                       "Too many requests. Try again later.");
}

void audit(AppState &state, const AuthContext *ctx, const std::string &action,
           const std::string &target_type, const std::string &target_id,
           const Json::Value &detail)
{
    try
    {
        state.db.execute(
            "INSERT INTO audit_log(actor_id, action, target_type, target_id, detail, ip) "
            "VALUES (NULLIF($1,'')::uuid,$2,$3,$4,$5::jsonb,$6::inet)",
            pqxx::params{ctx ? ctx->user.id : std::string(), action, target_type,
                         target_id,
                         json_dump(detail.isNull() ? Json::Value(Json::objectValue)
                                                   : detail),
                         ctx && !ctx->ip.empty() ? ctx->ip : "127.0.0.1"});
    }
    catch (const std::exception &e)
    {
        LOG_WARN << "audit write failed: " << printable_error(e.what());
    }
}

Json::Value session_json(AppState &state, const AuthContext &ctx)
{
    Json::Value out(Json::objectValue);
    out["user"] = state.auth.user_json(
        state.auth.load_user(ctx.user.id));
    out["csrf_token"] =
        ctx.session_id.empty() ? "" : state.auth.csrf_for_session(ctx.session_id);
    out["via_api_token"] = ctx.via_bearer;
    out["storage_used"] =
        Json::Value::Int64(state.documents.usage(ctx.user.id));
    out["document_count"] =
        Json::Value::Int64(state.documents.count(ctx.user.id));
    return out;
}

int query_int(const HttpRequestPtr &req, const std::string &name, int fallback,
              int minimum, int maximum)
{
    auto text = trim(req->getParameter(name));
    if (text.empty())
        return fallback;
    try
    {
        return std::clamp(std::stoi(text), minimum, maximum);
    }
    catch (...)
    {
        return fallback;
    }
}

std::string query_string(const HttpRequestPtr &req, const std::string &name,
                         const std::string &fallback)
{
    auto text = trim(req->getParameter(name));
    return text.empty() ? fallback : text;
}

void enqueue_analysis(AppState &state, const Document &doc)
{
    try
    {
        state.jobs.enqueue(doc.owner_id, "analyze", Json::Value(Json::objectValue),
                           {doc.id}, true);
    }
    catch (const std::exception &e)
    {
        LOG_WARN << "could not enqueue analysis for " << doc.id << ": "
                 << printable_error(e.what());
    }
}

bool document_has_signatures(const Document &doc)
{
    try
    {
        auto analysis = json_parse(doc.analysis_json);
        return analysis.isMember("signatures") &&
               analysis["signatures"].isArray() &&
               !analysis["signatures"].empty();
    }
    catch (...)
    {
        return false;
    }
}

bool requires_signature_confirmation(const std::string &kind)
{
    return signature_sensitive(kind);
}

void check_bundle_budget(AppState &state, const AuthContext &ctx,
                         const std::vector<Document> &docs)
{
    constexpr long long kMaxBundleBytes = 1024LL * 1024 * 1024;
    long long total = 0;
    for (const auto &doc : docs)
        total += std::max(0LL, doc.size_bytes);
    if (total > kMaxBundleBytes)
        throw ApiError(413, "bundle_too_large",
                       "The selected files exceed 1 GB. Download them in smaller groups.");
    enforce_rate(state, "bundle:" + ctx.user.id, 30, 3600);
}

std::string public_link(AppState &state, const std::string &path)
{
    return state.config.public_base_url + path;
}

Json::Value error_body(const std::string &code, const std::string &message)
{
    Json::Value out(Json::objectValue);
    out["error"] = Json::Value(Json::objectValue);
    out["error"]["code"] = code;
    out["error"]["message"] = message;
    return out;
}

}  // namespace df
