#include <algorithm>
#include <set>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace df {
namespace {

void check_draft_quota(AppState &state, const AuthContext &ctx,
                       const std::string &serialized,
                       long long replace_bytes = 0)
{
    auto existing = std::max(0LL, state.drafts.payload_bytes(ctx.user.id) -
                                      std::max(0LL, replace_bytes));
    auto used = state.documents.usage(ctx.user.id) + existing +
                static_cast<long long>(serialized.size());
    if (used > ctx.user.storage_quota_bytes)
        throw ApiError(413, "quota_exceeded", "Storage quota exceeded");
}

}  // namespace

void register_draft_routes(AppState &state);

void register_draft_routes(AppState &state)
{
    route(state, "/api/v1/drafts", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              auto drafts = state.drafts.list(ctx->user.id);
              Json::Value list(Json::arrayValue);
              for (const auto &draft : drafts)
                  list.append(state.drafts.to_json(draft, false));
              Json::Value out(Json::objectValue);
              out["drafts"] = list;
              return json_response(out);
          });

    route1(state, "/api/v1/documents/{1}/drafts", {drogon::Get, drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &document_id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!is_uuid(document_id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, document_id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               if (req->method() == drogon::Get)
               {
                   if (!state.auth.has_scope(*ctx, "documents:read"))
                       throw ApiError(403, "insufficient_scope",
                                      "Token lacks documents:read");
                   auto drafts = state.drafts.list(ctx->user.id, document_id);
                   Json::Value list(Json::arrayValue);
                   for (const auto &draft : drafts)
                       list.append(state.drafts.to_json(draft, false));
                   Json::Value out(Json::objectValue);
                   out["drafts"] = list;
                   return json_response(out);
               }
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               auto body = request_json(req);
               auto payload = body["payload"];
               auto serialized = validate_overlay_payload(state, payload);
               check_draft_quota(state, *ctx, serialized);
               int pages = static_cast<int>(json_int(body, "page_count",
                                                     doc.page_count));
               pages = std::clamp(pages, 1, std::max(1, doc.page_count));
               auto draft = state.drafts.create(
                   ctx->user.id, document_id, json_str(body, "name"),
                   payload, pages,
                   static_cast<int>(state.settings.get_int("max_editor_drafts", 20)));
               audit(state, &*ctx, "draft_created", "draft", draft.id);
               Json::Value out(Json::objectValue);
               out["draft"] = state.drafts.to_json(draft, true);
               return json_response(out, 201);
           });

    route1(state, "/api/v1/drafts/{1}", {drogon::Get, drogon::Patch,
                                        drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "draft_missing", "Draft not found");
               if (req->method() == drogon::Get)
               {
                   if (!state.auth.has_scope(*ctx, "documents:read"))
                       throw ApiError(403, "insufficient_scope",
                                      "Token lacks documents:read");
                   auto draft = state.drafts.get(ctx->user.id, id);
                   Json::Value out(Json::objectValue);
                   out["draft"] = state.drafts.to_json(draft, true);
                   return json_response(out);
               }
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (req->method() == drogon::Delete)
               {
                   state.drafts.remove(ctx->user.id, id);
                   audit(state, &*ctx, "draft_deleted", "draft", id);
                   return empty_response(204);
               }
               auto body = request_json(req);
               auto current = state.drafts.get(ctx->user.id, id);
               auto doc = state.documents.get(ctx->user.id, current.document_id);
               std::optional<Json::Value> payload;
               std::optional<std::string> name;
               std::optional<int> page_count;
               if (body.isMember("payload"))
               {
                   auto serialized = validate_overlay_payload(state, body["payload"]);
                   check_draft_quota(
                       state, *ctx, serialized,
                       static_cast<long long>(current.payload_json.size()));
                   payload = body["payload"];
               }
               if (body.isMember("name"))
               {
                   if (!body["name"].isString())
                       throw ApiError(400, "invalid_name", "Invalid draft name");
                   name = body["name"].asString();
               }
               if (body.isMember("page_count"))
                   page_count = std::clamp(
                       static_cast<int>(json_int(body, "page_count",
                                                 current.page_count)),
                       1, std::max(1, doc.page_count));
               auto expected = static_cast<int>(json_int(body, "version", -1));
               if (expected < 0)
                   throw ApiError(400, "version_required",
                                  "Draft version is required");
               auto draft = state.drafts.update(ctx->user.id, id, name, payload,
                                               page_count, expected);
               Json::Value out(Json::objectValue);
               out["draft"] = state.drafts.to_json(draft, true);
               return json_response(out);
           });

    route1(state, "/api/v1/drafts/{1}/duplicate", {drogon::Post},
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
                   throw ApiError(404, "draft_missing", "Draft not found");
               auto source = state.drafts.get(ctx->user.id, id);
               check_draft_quota(state, *ctx, source.payload_json);
               auto draft = state.drafts.duplicate(
                   ctx->user.id, id,
                   static_cast<int>(state.settings.get_int("max_editor_drafts", 20)));
               audit(state, &*ctx, "draft_duplicated", "draft", draft.id);
               Json::Value out(Json::objectValue);
               out["draft"] = state.drafts.to_json(draft, true);
               return json_response(out, 201);
           });
}

}  // namespace df
