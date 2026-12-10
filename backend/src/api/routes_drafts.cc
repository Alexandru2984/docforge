#include <algorithm>
#include <set>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace df {
namespace {

constexpr size_t kMaxObjects = 2000;

std::string validate_payload(AppState &state, const Json::Value &payload)
{
    if (!payload.isObject())
        throw ApiError(400, "invalid_draft", "Draft payload must be an object");
    const auto &pages = payload["pages"];
    if (!pages.isObject())
        throw ApiError(400, "invalid_draft", "Draft must contain a pages object");
    size_t objects = 0;
    for (const auto &name : pages.getMemberNames())
    {
        int page = 0;
        try
        {
            page = std::stoi(name);
        }
        catch (...)
        {
            throw ApiError(400, "invalid_draft", "Invalid page key");
        }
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
                                    "fontSize", "strokeWidth", "x2", "y2"})
            {
                if (object.isMember(key) && !object[key].isNumeric())
                    throw ApiError(400, "invalid_draft", "Invalid object geometry");
            }
            for (const auto &key : {"x", "y", "w", "h"})
            {
                if (object.isMember(key))
                {
                    double value = object[key].asDouble();
                    if (!(value >= -0.001 && value <= 1.001))
                        throw ApiError(400, "invalid_draft",
                                       "Object coordinates out of bounds");
                }
            }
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
                if (!data.empty() && !starts_with(data, "data:image/"))
                    throw ApiError(400, "invalid_draft", "Image must be a data URL");
            }
            if (type == "ink" && object.isMember("points"))
            {
                if (!object["points"].isArray() || object["points"].size() > 20000)
                    throw ApiError(413, "draft_too_large", "Ink path is too large");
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

void check_draft_quota(AppState &state, const AuthContext &ctx,
                       const std::string &serialized)
{
    auto used = state.documents.usage(ctx.user.id) +
                state.drafts.payload_bytes(ctx.user.id) +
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
               auto serialized = validate_payload(state, payload);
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
               std::optional<Json::Value> payload;
               std::optional<std::string> name;
               std::optional<int> page_count;
               if (body.isMember("payload"))
               {
                   auto serialized = validate_payload(state, body["payload"]);
                   check_draft_quota(state, *ctx, serialized);
                   payload = body["payload"];
               }
               if (body.isMember("name"))
               {
                   if (!body["name"].isString())
                       throw ApiError(400, "invalid_name", "Invalid draft name");
                   name = body["name"].asString();
               }
               if (body.isMember("page_count"))
                   page_count = static_cast<int>(json_int(body, "page_count",
                                                          current.page_count));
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
