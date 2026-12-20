#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <drogon/drogon.h>
#include <json/json.h>

#include "api/state.h"
#include "core/json.h"
#include "core/util.h"

namespace df {

using Handler0 = std::function<HttpResponsePtr(const HttpRequestPtr &)>;
using Handler1 =
    std::function<HttpResponsePtr(const HttpRequestPtr &, const std::string &)>;
using Handler2 = std::function<HttpResponsePtr(
    const HttpRequestPtr &, const std::string &, const std::string &)>;

HttpResponsePtr dispatch(AppState &state, const HttpRequestPtr &req,
                         const std::function<HttpResponsePtr()> &handler);
void route(AppState &state, const std::string &path,
           const std::vector<drogon::HttpMethod> &methods, Handler0 handler);
void route1(AppState &state, const std::string &path,
            const std::vector<drogon::HttpMethod> &methods, Handler1 handler);
void route2(AppState &state, const std::string &path,
            const std::vector<drogon::HttpMethod> &methods, Handler2 handler);

std::optional<AuthContext> require_auth(AppState &state,
                                        const HttpRequestPtr &req,
                                        HttpResponsePtr &error,
                                        bool allow_pending = false);
std::optional<AuthContext> require_admin(AppState &state,
                                         const HttpRequestPtr &req,
                                         HttpResponsePtr &error);
void check_origin(AppState &state, const HttpRequestPtr &req);
void enforce_rate(AppState &state, const std::string &key, int limit,
                  int window_seconds);

void audit(AppState &state, const AuthContext *ctx, const std::string &action,
           const std::string &target_type, const std::string &target_id,
           const Json::Value &detail = Json::Value());
Json::Value session_json(AppState &state, const AuthContext &ctx);

int query_int(const HttpRequestPtr &req, const std::string &name, int fallback,
              int minimum, int maximum);
std::string query_string(const HttpRequestPtr &req, const std::string &name,
                         const std::string &fallback = {});

void enqueue_analysis(AppState &state, const Document &doc);
bool document_has_signatures(const Document &doc);
bool requires_signature_confirmation(const std::string &kind);
void enforce_feature_enabled(AppState &state, const std::string &kind);
std::string validate_overlay_payload(AppState &state, const Json::Value &payload);
void apply_download_headers(const HttpResponsePtr &response,
                            const std::string &mime);
std::string public_link(AppState &state, const std::string &path);
// ZIP bundles are built synchronously on an API thread: bound their total size
// and frequency per account so the temporary volume cannot be exhausted.
void check_bundle_budget(AppState &state, const AuthContext &ctx,
                         const std::vector<Document> &docs);

Json::Value error_body(const std::string &code, const std::string &message);

}  // namespace df
