#include <algorithm>
#include <filesystem>
#include <set>

#include <drogon/drogon.h>

#include "api/helpers.h"
#include "core/page_plan.h"
#include "core/zip.h"

namespace fs = std::filesystem;

namespace df {
namespace {

Json::Value analysis_of(const Document &doc)
{
    try
    {
        return json_parse(doc.analysis_json);
    }
    catch (...)
    {
        return Json::Value(Json::objectValue);
    }
}

void check_job_inputs(AppState &state, const AuthContext &ctx,
                      const std::string &kind,
                      const std::vector<Document> &inputs)
{
    size_t count = inputs.size();
    if (kind == "merge")
    {
        if (count < 2)
            throw ApiError(400, "need_two",
                           "Select at least two documents for this operation");
    }
    else if (kind == "images_to_pdf")
    {
        if (count < 1)
            throw ApiError(400, "no_input", "Select at least one image");
    }
    else if (kind == "compress")
    {
        if (count < 1)
            throw ApiError(400, "no_input", "Select at least one document");
    }
    else if (kind == "compare")
    {
        if (count != 2)
            throw ApiError(400, "need_two",
                           "Comparison requires exactly two documents");
    }
    else if (kind == "organize")
    {
        if (count < 1 || count > 20)
            throw ApiError(400, "invalid_inputs",
                           "Select between 1 and 20 organizer sources");
    }
    else if (count != 1)
        throw ApiError(400, "one_input",
                       "Select exactly one document for this operation");

    for (const auto &doc : inputs)
    {
        if (doc.owner_id != ctx.user.id || !doc.trashed_at.empty())
            throw ApiError(404, "document_missing", "Document not found");
        const auto repairable = kind == "repair_pdf" && is_pdf_mime(doc.mime) &&
                                doc.status == "error";
        if (doc.status != "ready" && !repairable)
            throw ApiError(409, "document_not_ready",
                           "Wait for document analysis to finish");
        auto analysis = analysis_of(doc);
        bool encrypted = analysis.isMember("encrypted") &&
                         analysis["encrypted"].isBool() &&
                         analysis["encrypted"].asBool();
        if (encrypted && kind != "decrypt")
            throw ApiError(422, "encrypted",
                           "Unlock the PDF before using this tool");
        if (!encrypted && kind == "decrypt")
            throw ApiError(400, "not_encrypted",
                           "This document is not password protected");
        if (kind == "images_to_pdf" && !is_image_mime(doc.mime))
            throw ApiError(400, "not_image",
                           "Images to PDF accepts image files only");
        if ((kind == "merge" || kind == "split" || kind == "extract_pages" ||
             kind == "remove_pages" || kind == "reorder_pages" ||
             kind == "reverse_pages" || kind == "rotate_pages" ||
             kind == "odd_even" || kind == "insert_blank" ||
             kind == "compress" || kind == "pdf_to_images" ||
             kind == "pdf_to_text" || kind == "watermark" ||
             kind == "page_numbers" || kind == "metadata_edit" ||
             kind == "metadata_strip" || kind == "sanitize" ||
             kind == "encrypt" || kind == "decrypt" || kind == "redact" ||
             kind == "extract_images" || kind == "remove_blank" ||
             kind == "compare" || kind == "editor_export" ||
             kind == "fill_forms" || kind == "nup" || kind == "booklet" ||
             kind == "crop_pages" || kind == "extract_attachments" ||
             kind == "organize" || kind == "flatten_forms" ||
             kind == "delete_annotations" || kind == "pdf_to_docx" ||
             kind == "extract_tables" || kind == "repair_pdf" ||
             kind == "linearize_pdf" || kind == "pdfa" ||
             kind == "add_annotations" || kind == "set_outline" ||
             kind == "split_bookmarks" || kind == "split_size" ||
             kind == "redact_search") &&
            doc.mime != "application/pdf")
            throw ApiError(400, "not_pdf", "This operation requires a PDF");
        if (kind == "scan_cleanup" && doc.mime != "application/pdf" &&
            !is_image_mime(doc.mime))
            throw ApiError(400, "not_scannable",
                           "Scan cleanup accepts PDFs and images");
    }
    (void)state;
}

Json::Value signature_error(AppState &state, const std::vector<Document> &inputs)
{
    Json::Value docs(Json::arrayValue);
    for (const auto &doc : inputs)
    {
        if (document_has_signatures(doc))
        {
            Json::Value entry(Json::objectValue);
            entry["id"] = doc.id;
            entry["name"] = doc.name;
            docs.append(entry);
        }
    }
    Json::Value details(Json::objectValue);
    details["signed_documents"] = docs;
    throw ApiError(
        409, "signature_confirmation_required",
        "This document contains digital signatures. The operation creates an "
        "unsigned copy and may invalidate signature validity. Confirm explicitly "
        "to continue.",
        details);
}

}  // namespace

void register_job_routes(AppState &state);

void register_job_routes(AppState &state)
{
    route(state, "/api/v1/jobs", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;

              if (req->method() == drogon::Get)
              {
                  if (!state.auth.has_scope(*ctx, "jobs:read"))
                      throw ApiError(403, "insufficient_scope",
                                     "Token lacks jobs:read");
                  auto limit = query_int(req, "limit", 30, 1, 100);
                  auto page = query_int(req, "page", 1, 1, 1000000);
                  long long total = 0;
                  auto jobs = state.jobs.list(
                      ctx->user.id, query_string(req, "status"), false, limit,
                      (page - 1) * limit, &total);
                  Json::Value list(Json::arrayValue);
                  for (const auto &job : jobs)
                      list.append(state.jobs.to_json(job, false));
                  Json::Value out(Json::objectValue);
                  out["jobs"] = list;
                  out["total"] = Json::Value::Int64(total);
                  out["page"] = page;
                  out["limit"] = limit;
                  return json_response(out);
              }

              check_origin(state, req);
              if (!state.auth.has_scope(*ctx, "jobs:write"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks jobs:write");
              enforce_rate(state, "job:" + ctx->user.id, 180, 3600);
              auto body = request_json(req);
              auto kind = lower(trim(json_str(body, "kind")));
              if (!Jobs::is_public_kind(kind))
                  throw ApiError(400, "unknown_job", "Unknown job type");
              if (kind == "workflow" || kind == "batch")
                  throw ApiError(400, "dedicated_endpoint",
                                 "Use the workflow or batch endpoint for this operation");
              enforce_feature_enabled(state, kind);
              const auto &id_values = body["document_ids"];
              if (!id_values.isArray() || id_values.empty())
                  throw ApiError(400, "no_input",
                                 "Select at least one document");
              if (id_values.size() > 20)
                  throw ApiError(400, "too_many_inputs",
                                 "Too many input documents");
              std::vector<Document> inputs;
              for (const auto &value : id_values)
              {
                  if (!value.isString() || !is_uuid(value.asString()))
                      throw ApiError(400, "invalid_document", "Invalid document id");
                  inputs.push_back(
                      state.documents.get(ctx->user.id, value.asString()));
              }

              Json::Value params(Json::objectValue);
              if (body.isMember("params"))
              {
                  if (!body["params"].isObject())
                      throw ApiError(400, "invalid_params",
                                     "Job params must be an object");
                  params = body["params"];
              }
              bool temporary = json_bool(body, "temporary", false) ||
                               json_bool(params, "temporary", false);
              bool confirm = json_bool(body, "confirm_signatures", false) ||
                             json_bool(params, "confirm_signatures", false);
              params["temporary"] = temporary;
              params["confirm_signatures"] = confirm;
              params.removeMember("timeout_seconds");

              auto password = json_str(body, "password");
              if (password.empty())
                  password = json_str(body, "document_password");
              if ((kind == "encrypt" || kind == "decrypt") && password.empty())
                  throw ApiError(400, "password_required",
                                 "A document password is required");
              if (password.size() > 128)
                  throw ApiError(400, "invalid_password",
                                 "Document password is too long");

              check_job_inputs(state, *ctx, kind, inputs);
              if (!confirm && kind == "repair_pdf" && inputs.front().status == "error")
                  throw ApiError(409, "signature_confirmation_required",
                                 "Analysis could not check for digital signatures. "
                                 "Confirm that repair may invalidate signatures.");
              if (requires_signature_confirmation(kind) && !confirm)
              {
                  if (std::any_of(inputs.begin(), inputs.end(),
                                  document_has_signatures))
                      signature_error(state, inputs);
              }
              if (kind == "organize")
              {
                  std::vector<int> counts;
                  for (const auto &doc : inputs)
                      counts.push_back(doc.page_count);
                  parse_page_plan(params["pages"], counts);
              }
              if (kind == "redact" &&
                  (!params.isMember("pages") ||
                   !params["pages"].isArray() ||
                   params["pages"].empty()))
                  throw ApiError(400, "invalid_redaction",
                                 "Add at least one redaction area");
              if (kind == "editor_export")
              {
                  if (!params.isMember("overlay") ||
                      !params["overlay"].isObject())
                      throw ApiError(400, "invalid_overlay",
                                     "Editor overlay data is missing");
                  validate_overlay_payload(state, params["overlay"]);
              }

              std::vector<std::string> ids;
              ids.reserve(inputs.size());
              for (const auto &doc : inputs)
                  ids.push_back(doc.id);
              auto job = state.jobs.enqueue(
                  ctx->user.id, kind, params, ids, false,
                  password.empty() ? std::nullopt
                                   : std::optional<std::string>(password));
              audit(state, &*ctx, "job_created", "job", job.id,
                    Json::Value(Json::objectValue));
              Json::Value out(Json::objectValue);
              out["job"] = state.jobs.to_json(job, true);
              return json_response(out, 201);
          });

    route1(state, "/api/v1/jobs/{1}", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "jobs:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:read");
               if (!is_uuid(id))
                   throw ApiError(404, "job_missing", "Job not found");
               auto job = state.jobs.get(ctx->user.id, id, true);
               Json::Value out(Json::objectValue);
               out["job"] = state.jobs.to_json(job, true);
               return json_response(out);
           });

    route1(state, "/api/v1/jobs/{1}/cancel", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "jobs:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:write");
               if (!is_uuid(id))
                   throw ApiError(404, "job_missing", "Job not found");
               std::string status;
               state.jobs.cancel(ctx->user.id, id, &status);
               audit(state, &*ctx, "job_cancel_requested", "job", id,
                     Json::Value(Json::objectValue));
               Json::Value out(Json::objectValue);
               out["status"] = status;
               return json_response(out);
           });

    route1(state, "/api/v1/jobs/{1}/outputs", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "jobs:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:read");
               if (!is_uuid(id))
                   throw ApiError(404, "job_missing", "Job not found");
               auto job = state.jobs.get(ctx->user.id, id, true);
               auto ids = json_parse(job.output_ids_json);
               Json::Value docs(Json::arrayValue);
               for (const auto &value : ids)
               {
                   try
                   {
                       auto doc = state.documents.get(
                           ctx->user.id, value.asString());
                       if (doc.trashed_at.empty())
                           docs.append(state.documents.to_json(doc, false));
                   }
                   catch (const ApiError &error)
                   {
                       if (error.status != 404)
                           throw;
                   }
               }
               Json::Value out(Json::objectValue);
               out["documents"] = docs;
               return json_response(out);
           });

    route1(state, "/api/v1/jobs/{1}/download", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "jobs:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks jobs:read");
               if (!is_uuid(id))
                   throw ApiError(404, "job_missing", "Job not found");
               auto job = state.jobs.get(ctx->user.id, id, true);
               if (job.status != "succeeded")
                   throw ApiError(409, "job_not_ready",
                                  "Job has not completed successfully");
               auto ids = json_parse(job.output_ids_json);
               std::vector<Document> docs;
               for (const auto &value : ids)
               {
                   try
                   {
                       auto doc = state.documents.get(ctx->user.id, value.asString());
                       if (doc.trashed_at.empty())
                           docs.push_back(std::move(doc));
                   }
                   catch (const ApiError &error)
                   {
                       if (error.status != 404)
                           throw;
                   }
               }
               if (docs.empty())
                   throw ApiError(404, "no_outputs",
                                  "This job did not produce downloadable files");
               if (docs.size() == 1)
               {
                   auto path = state.storage.path_for_key(docs[0].storage_key);
                   std::error_code ec;
                   if (!fs::exists(path, ec))
                       throw ApiError(410, "file_missing",
                                      "The output file is no longer available");
                   auto response = drogon::HttpResponse::newFileResponse(
                       path, docs[0].name, drogon::CT_CUSTOM, docs[0].mime, req);
                   apply_download_headers(response, docs[0].mime);
                   return response;
               }

               check_bundle_budget(state, *ctx, docs);
               auto bundle_dir = state.storage.temp_root() + "/bundles";
               fs::create_directories(bundle_dir);
               auto bundle = bundle_dir + "/" + job.id + "-" + uuid4().substr(0, 8) +
                             ".zip";
               std::vector<ZipEntry> entries;
               std::set<std::string> names;
               for (const auto &doc : docs)
               {
                   auto name = doc.name;
                   int suffix = 2;
                   while (names.count(lower(name)))
                   {
                       auto dot = name.find_last_of('.');
                       std::string stem = dot == std::string::npos
                                              ? name
                                              : name.substr(0, dot);
                       std::string ext = dot == std::string::npos
                                             ? ""
                                             : name.substr(dot);
                       name = stem + " (" + std::to_string(suffix++) + ")" + ext;
                   }
                   names.insert(lower(name));
                   entries.push_back(
                       {name, state.storage.path_for_key(doc.storage_key)});
               }
               create_zip(bundle, entries);
               auto response = drogon::HttpResponse::newFileResponse(
                   bundle, "docforge-" + job.kind + "-results.zip",
                   drogon::CT_CUSTOM, "application/zip", req);
               response->addHeader("Cache-Control", "no-store, max-age=0");
               return response;
           });
}

}  // namespace df
