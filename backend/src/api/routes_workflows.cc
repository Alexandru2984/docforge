#include <algorithm>
#include <set>

#include <drogon/drogon.h>

#include "api/helpers.h"
#include "core/workflow_spec.h"

namespace df {
namespace {

std::vector<Document> load_inputs(AppState &state, const AuthContext &ctx,
                                  const Json::Value &body)
{
    const auto &values = body["document_ids"];
    if (!values.isArray() || values.empty())
        throw ApiError(400, "no_input", "Select at least one document");
    if (values.size() > 20)
        throw ApiError(400, "too_many_inputs",
                       "Select at most 20 input documents");
    std::vector<Document> inputs;
    for (const auto &value : values)
    {
        if (!value.isString() || !is_uuid(value.asString()))
            throw ApiError(400, "invalid_document", "Invalid document id");
        auto doc = state.documents.get(ctx.user.id, value.asString());
        if (!doc.trashed_at.empty())
            throw ApiError(404, "document_missing", "Document not found");
        if (doc.status != "ready")
            throw ApiError(409, "document_not_ready",
                           "Wait for document analysis to finish");
        inputs.push_back(std::move(doc));
    }
    return inputs;
}

void check_folder(AppState &state, const AuthContext &ctx,
                  const std::string &folder)
{
    if (folder.empty())
        return;
    if (!is_uuid(folder))
        throw ApiError(404, "folder_missing", "Folder not found");
    auto rows = state.db.query(
        "SELECT 1 FROM folders WHERE id=$1 AND owner_id=$2",
        pqxx::params{folder, ctx.user.id});
    if (rows.empty())
        throw ApiError(404, "folder_missing", "Folder not found");
}

void require_signature_confirmation(const Json::Value &body,
                                    const std::vector<Document> &inputs)
{
    if (json_bool(body, "confirm_signatures", false))
        return;
    for (const auto &doc : inputs)
    {
        if (document_has_signatures(doc))
            throw ApiError(
                409, "signature_confirmation_required",
                "A selected document contains digital signatures. The result "
                "will be an unsigned copy; confirm explicitly to continue.");
    }
}

Json::Value workflow_result_summary(const WorkflowSpec &plan)
{
    Json::Value out(Json::objectValue);
    out["steps"] = static_cast<Json::UInt>(plan.steps.size());
    out["operations"] = plan.operations;
    out["initial_inputs"] = plan.initial_inputs;
    Json::Value steps(Json::arrayValue);
    for (const auto &step : plan.steps)
    {
        Json::Value item(Json::objectValue);
        item["kind"] = step.kind;
        item["mode"] = step.mode;
        steps.append(item);
    }
    out["plan"] = steps;
    return out;
}

}  // namespace

void register_workflow_routes(AppState &state);

void register_workflow_routes(AppState &state)
{
    route(state, "/api/v1/workflows/capabilities", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              Json::Value out(Json::objectValue);
              out["steps"] = workflow_capabilities_json();
              return json_response(out);
          });

    route(state, "/api/v1/workflows/validate", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              check_origin(state, req);
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope", "Token lacks documents:read");
              auto body = request_json(req);
              auto inputs = load_inputs(state, *ctx, body);
              auto steps = body["steps"];
              auto plan = parse_workflow(steps, static_cast<int>(inputs.size()));
              Json::Value out(Json::objectValue);
              out["valid"] = true;
              out["summary"] = workflow_result_summary(plan);
              return json_response(out);
          });

    route(state, "/api/v1/workflows", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (req->method() == drogon::Get)
              {
                  if (!state.auth.has_scope(*ctx, "documents:read"))
                      throw ApiError(403, "insufficient_scope",
                                     "Token lacks documents:read");
                  Json::Value list(Json::arrayValue);
                  for (const auto &workflow : state.workflows.list(ctx->user.id))
                      list.append(state.workflows.to_json(workflow));
                  Json::Value out(Json::objectValue);
                  out["workflows"] = list;
                  return json_response(out);
              }
              check_origin(state, req);
              if (!state.auth.has_scope(*ctx, "documents:write"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:write");
              enforce_rate(state, "workflow:" + ctx->user.id, 60, 3600);
              auto body = request_json(req);
              auto max = static_cast<int>(
                  state.settings.get_int("max_workflows", 30));
              auto workflow = state.workflows.create(
                  ctx->user.id, json_str(body, "name"),
                  json_str(body, "description"), body["steps"], max);
              audit(state, &*ctx, "workflow_created", "workflow", workflow.id);
              Json::Value out(Json::objectValue);
              out["workflow"] = state.workflows.to_json(workflow);
              return json_response(out, 201);
          });

    route1(state, "/api/v1/workflows/{1}", {drogon::Get, drogon::Patch,
                                            drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "workflow_missing", "Workflow not found");
               if (req->method() == drogon::Get)
               {
                   if (!state.auth.has_scope(*ctx, "documents:read"))
                       throw ApiError(403, "insufficient_scope",
                                      "Token lacks documents:read");
                   Json::Value out(Json::objectValue);
                   out["workflow"] = state.workflows.to_json(
                       state.workflows.get(ctx->user.id, id));
                   return json_response(out);
               }
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (req->method() == drogon::Delete)
               {
                   state.workflows.remove(ctx->user.id, id);
                   audit(state, &*ctx, "workflow_deleted", "workflow", id);
                   return empty_response(204);
               }
               auto body = request_json(req);
               std::optional<std::string> name;
               std::optional<std::string> description;
               std::optional<Json::Value> steps;
               if (body.isMember("name"))
               {
                   if (!body["name"].isString())
                       throw ApiError(400, "invalid_name", "Invalid name");
                   name = body["name"].asString();
               }
               if (body.isMember("description"))
               {
                   if (!body["description"].isString())
                       throw ApiError(400, "invalid_description",
                                      "Invalid description");
                   description = body["description"].asString();
               }
               if (body.isMember("steps"))
                   steps = body["steps"];
               auto workflow = state.workflows.update(ctx->user.id, id, name,
                                                       description, steps);
               audit(state, &*ctx, "workflow_updated", "workflow", id);
               Json::Value out(Json::objectValue);
               out["workflow"] = state.workflows.to_json(workflow);
               return json_response(out);
           });

    route1(state, "/api/v1/workflows/{1}/duplicate", {drogon::Post},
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
                   throw ApiError(404, "workflow_missing", "Workflow not found");
               auto max = static_cast<int>(
                   state.settings.get_int("max_workflows", 30));
               auto copy = state.workflows.duplicate(ctx->user.id, id, max);
               audit(state, &*ctx, "workflow_duplicated", "workflow", copy.id);
               Json::Value out(Json::objectValue);
               out["workflow"] = state.workflows.to_json(copy);
               return json_response(out, 201);
           });

    route1(state, "/api/v1/workflows/{1}/run", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "jobs:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:write");
               enforce_rate(state, "workflow-run:" + ctx->user.id, 60, 3600);
               if (!is_uuid(id))
                   throw ApiError(404, "workflow_missing", "Workflow not found");
               auto workflow = state.workflows.get(ctx->user.id, id);
               auto body = request_json(req);
               auto inputs = load_inputs(state, *ctx, body);
               auto steps = json_parse(workflow.steps_json);
               auto plan = parse_workflow(steps, static_cast<int>(inputs.size()));
               for (const auto &step : plan.steps)
                   enforce_feature_enabled(state, step.kind);
               require_signature_confirmation(body, inputs);
               auto folder = json_str(body, "folder_id");
               check_folder(state, *ctx, folder);

               Json::Value params(Json::objectValue);
               params["workflow_id"] = workflow.id;
               params["workflow_name"] = workflow.name;
               params["steps"] = steps;
               if (!folder.empty())
                   params["folder_id"] = folder;
               params["confirm_signatures"] =
                   json_bool(body, "confirm_signatures", false);
               params["timeout_seconds"] =
                   std::min(900, 120 + plan.operations * 30);
               std::vector<std::string> ids;
               ids.reserve(inputs.size());
               for (const auto &doc : inputs)
                   ids.push_back(doc.id);
               auto job = state.jobs.enqueue(ctx->user.id, "workflow", params,
                                             ids, false, std::nullopt);
               audit(state, &*ctx, "workflow_started", "workflow", workflow.id,
                     Json::Value(Json::objectValue));
               Json::Value out(Json::objectValue);
               out["job"] = state.jobs.to_json(job, true);
               out["summary"] = workflow_result_summary(plan);
               return json_response(out, 201);
           });

    route1(state, "/api/v1/workflows/{1}/runs", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "jobs:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:read");
               if (!is_uuid(id))
                   throw ApiError(404, "workflow_missing", "Workflow not found");
               state.workflows.get(ctx->user.id, id);
               auto limit = query_int(req, "limit", 20, 1, 100);
               auto page = query_int(req, "page", 1, 1, 1000000);
               long long total = 0;
               auto runs = state.jobs.list_workflow(
                   ctx->user.id, id, limit, (page - 1) * limit, &total);
               Json::Value list(Json::arrayValue);
               for (const auto &job : runs)
                   list.append(state.jobs.to_json(job, true));
               Json::Value out(Json::objectValue);
               out["runs"] = list;
               out["total"] = Json::Value::Int64(total);
               out["page"] = page;
               out["limit"] = limit;
               return json_response(out);
           });

    route(state, "/api/v1/batch", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              check_origin(state, req);
              if (!state.auth.has_scope(*ctx, "jobs:write"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks jobs:write");
              enforce_rate(state, "batch:" + ctx->user.id, 60, 3600);
              auto body = request_json(req);
              auto kind = lower(trim(json_str(body, "kind")));
              if (!workflow_supports_batch(kind))
                  throw ApiError(400, "unsupported_batch",
                                 "This tool does not support independent batch processing");
              enforce_feature_enabled(state, kind);
              auto inputs = load_inputs(state, *ctx, body);
              if (inputs.size() > 10)
                  throw ApiError(400, "too_many_inputs",
                                 "Batch processing accepts at most 10 documents");
              auto step_params = body["params"];
              if (!step_params.isNull() && !step_params.isObject())
                  throw ApiError(400, "invalid_params",
                                 "Batch parameters must be an object");
              require_signature_confirmation(body, inputs);
              auto folder = json_str(body, "folder_id");
              check_folder(state, *ctx, folder);

              Json::Value params(Json::objectValue);
              params["kind"] = kind;
              params["params"] = step_params.isObject()
                                     ? step_params
                                     : Json::Value(Json::objectValue);
              if (!folder.empty())
                  params["folder_id"] = folder;
              params["confirm_signatures"] =
                  json_bool(body, "confirm_signatures", false);
              params["timeout_seconds"] =
                  std::min(900, 120 + static_cast<int>(inputs.size()) * 45);
              std::vector<std::string> ids;
              ids.reserve(inputs.size());
              for (const auto &doc : inputs)
                  ids.push_back(doc.id);
              auto job = state.jobs.enqueue(ctx->user.id, "batch", params, ids,
                                            false, std::nullopt);
              audit(state, &*ctx, "batch_started", "job", job.id);
              Json::Value out(Json::objectValue);
              out["job"] = state.jobs.to_json(job, true);
              return json_response(out, 201);
          });
}

}  // namespace df
