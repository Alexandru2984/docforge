#include "api/helpers.h"

#include <algorithm>
#include <cmath>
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
        "analyze", "compare", "pdf_to_text", "pdf_to_images", "extract_images",
        "redact_search"};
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

void enforce_feature_enabled(AppState &state, const std::string &kind)
{
    std::string flag;
    if (kind == "ocr" || kind == "scan_cleanup")
        flag = "ocr";
    else if (kind == "office_to_pdf" || kind == "pdf_to_docx")
        flag = "office_convert";
    else if (kind == "redact" || kind == "redact_search")
        flag = "redaction";
    else if (kind == "encrypt" || kind == "decrypt")
        flag = "encryption";
    else if (kind == "editor_export")
        flag = "editor";
    else if (kind == "compare")
        flag = "comparison";
    if (flag.empty())
        return;
    auto features =
        state.settings.get_json("features", Json::Value(Json::objectValue));
    if (features.isObject() && features[flag].isBool() &&
        !features[flag].asBool())
        throw ApiError(403, "feature_disabled",
                       "This feature is disabled on this server");
}

std::string validate_overlay_payload(AppState &state, const Json::Value &payload)
{
    constexpr size_t kMaxObjects = 2000;
    if (!payload.isObject())
        throw ApiError(400, "invalid_draft", "Draft payload must be an object");
    const auto &pages = payload["pages"];
    if (!pages.isObject())
        throw ApiError(400, "invalid_draft", "Draft must contain a pages object");
    size_t objects = 0;
    for (const auto &name : pages.getMemberNames())
    {
        if (name.empty() || name.size() > 5 ||
            !std::all_of(name.begin(), name.end(), [](unsigned char c) {
                return c >= '0' && c <= '9';
            }))
            throw ApiError(400, "invalid_draft", "Invalid page key");
        int page = std::stoi(name);
        if (page < 1 || page > 5000 || !pages[name].isArray())
            throw ApiError(400, "invalid_draft", "Invalid page entry");
        for (const auto &object : pages[name])
        {
            if (!object.isObject())
                throw ApiError(400, "invalid_draft", "Invalid editor object");
            auto type = json_str(object, "type");
            static const std::set<std::string> allowed = {
                "text", "image", "rect", "ellipse", "line", "highlight",
                "ink", "signature", "watermark", "signature-text"};
            if (!allowed.count(type))
                throw ApiError(400, "invalid_draft", "Unsupported editor object");
            for (const auto &key : {"x", "y", "w", "h", "opacity", "rotation",
                                    "fontSize", "strokeWidth", "borderWidth",
                                    "lineHeight", "x2", "y2"})
            {
                if (object.isMember(key))
                {
                    if (!object[key].isNumeric() ||
                        !std::isfinite(object[key].asDouble()))
                        throw ApiError(400, "invalid_draft",
                                       "Invalid object geometry");
                }
            }
            for (const auto &key : {"x", "y", "w", "h", "x2", "y2"})
            {
                if (object.isMember(key))
                {
                    double value = object[key].asDouble();
                    if (value < -0.5 || value > 1.5)
                        throw ApiError(400, "invalid_draft",
                                       "Object coordinates out of bounds");
                }
            }
            if (object.isMember("opacity") &&
                (object["opacity"].asDouble() < 0.0 ||
                 object["opacity"].asDouble() > 1.0))
                throw ApiError(400, "invalid_draft", "Invalid opacity");
            if (object.isMember("rotation") &&
                std::abs(object["rotation"].asDouble()) > 360.0)
                throw ApiError(400, "invalid_draft", "Invalid rotation");
            if (object.isMember("fontSize") &&
                (object["fontSize"].asDouble() < 4.0 ||
                 object["fontSize"].asDouble() > 300.0))
                throw ApiError(400, "invalid_draft", "Invalid font size");
            if (object.isMember("strokeWidth") &&
                (object["strokeWidth"].asDouble() < 0.1 ||
                 object["strokeWidth"].asDouble() > 40.0))
                throw ApiError(400, "invalid_draft", "Invalid stroke width");
            if (object.isMember("borderWidth") &&
                (object["borderWidth"].asDouble() < 0.0 ||
                 object["borderWidth"].asDouble() > 40.0))
                throw ApiError(400, "invalid_draft", "Invalid border width");
            if (object.isMember("lineHeight") &&
                (object["lineHeight"].asDouble() < 0.8 ||
                 object["lineHeight"].asDouble() > 4.0))
                throw ApiError(400, "invalid_draft", "Invalid line height");
            if (type == "text" || type == "signature-text")
            {
                if (json_str(object, "text").size() > 10000)
                    throw ApiError(413, "draft_too_large", "Text object is too large");
            }
            if (type == "image" || type == "signature")
            {
                auto data = json_str(object, "dataUrl");
                if (data.size() > 6 * 1024 * 1024)
                    throw ApiError(413, "draft_too_large", "Image object is too large");
                if (!data.empty() && !is_safe_image_data_url(data))
                    throw ApiError(400, "invalid_draft",
                                   "Image must be a base64 PNG, JPEG or WebP data URL");
            }
            if (type == "ink" && object.isMember("points"))
            {
                if (!object["points"].isArray() || object["points"].size() > 20000)
                    throw ApiError(413, "draft_too_large", "Ink path is too large");
                for (const auto &pt : object["points"])
                {
                    if (!pt.isArray() || pt.size() != 2 || !pt[0].isNumeric() ||
                        !pt[1].isNumeric() || !std::isfinite(pt[0].asDouble()) ||
                        !std::isfinite(pt[1].asDouble()))
                        throw ApiError(400, "invalid_draft", "Invalid ink point");
                }
            }
            ++objects;
            if (objects > kMaxObjects)
                throw ApiError(413, "draft_too_large",
                               "Draft contains too many objects");
        }
    }
    auto serialized = json_dump(payload);
    auto max_bytes = state.settings.get_int("max_draft_bytes", 8388608);
    if (static_cast<long long>(serialized.size()) > max_bytes)
        throw ApiError(413, "draft_too_large", "Draft exceeds the size limit");
    return serialized;
}

void apply_download_headers(const HttpResponsePtr &response,
                            const std::string &mime)
{
    response->addHeader("Cache-Control", "no-store, max-age=0");
    response->addHeader("X-Content-Type-Options", "nosniff");
    if (mime == "text/html" || mime == "application/xhtml+xml" ||
        mime == "image/svg+xml")
        response->addHeader("Content-Security-Policy",
                            "sandbox; default-src 'none'");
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
