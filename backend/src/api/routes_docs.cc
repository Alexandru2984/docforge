#include <sys/stat.h>

#include <filesystem>
#include <set>
#include <fstream>

#include <drogon/MultiPart.h>
#include <drogon/drogon.h>

#include "api/helpers.h"
#include "core/zip.h"

namespace fs = std::filesystem;

namespace df {
namespace {

std::string document_text(AppState &state, const Document &doc)
{
    auto path = state.storage.path_for_key(doc.storage_key);
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw ApiError(410, "file_missing", "The file is no longer available");
    std::string data(1024 * 1024, '\0');
    in.read(data.data(), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<size_t>(in.gcount()));
    return data;
}

}  // namespace

void register_document_routes(AppState &state);

namespace {

Json::Value validate_organizer_payload(AppState &state, const AuthContext &ctx,
                                       const Json::Value &payload)
{
    if (!payload.isObject())
        throw ApiError(400, "invalid_organizer_draft",
                       "Organizer draft must be an object");
    auto pages = payload["pages"];
    if (!pages.isArray() || pages.empty() || pages.size() > 500)
        throw ApiError(400, "invalid_organizer_draft",
                       "Organizer draft needs 1 to 500 pages");
    auto sources = payload["sources"];
    if (!sources.isNull() && !sources.isArray())
        throw ApiError(400, "invalid_organizer_draft",
                       "Organizer sources must be an array");
    if (sources.isArray() && sources.size() > 20)
        throw ApiError(400, "invalid_organizer_draft",
                       "Too many organizer sources");
    for (const auto &source : sources)
    {
        if (!source.isString() || !is_uuid(source.asString()))
            throw ApiError(400, "invalid_organizer_draft",
                           "Invalid organizer source");
        auto doc = state.documents.get(ctx.user.id, source.asString());
        if (!doc.trashed_at.empty() || !is_pdf_mime(doc.mime))
            throw ApiError(400, "invalid_organizer_draft",
                           "Organizer sources must be active PDFs");
    }
    for (const auto &page : pages)
    {
        if (!page.isObject())
            throw ApiError(400, "invalid_organizer_draft",
                           "Invalid organizer page");
        if (!page["documentId"].isString())
            throw ApiError(400, "invalid_organizer_draft",
                           "Organizer page is missing a document");
        auto document_id = page["documentId"].asString();
        if (!document_id.empty())
        {
            if (!is_uuid(document_id))
                throw ApiError(400, "invalid_organizer_draft",
                               "Invalid organizer document");
            auto doc = state.documents.get(ctx.user.id, document_id);
            if (!doc.trashed_at.empty() || !is_pdf_mime(doc.mime))
                throw ApiError(400, "invalid_organizer_draft",
                               "Organizer pages must reference active PDFs");
        }
        if (page.isMember("source") && !page["source"].isNull())
        {
            if (!page["source"].isInt())
                throw ApiError(400, "invalid_organizer_draft",
                               "Invalid organizer source page");
        }
        if (page.isMember("rotate") &&
            (!page["rotate"].isInt() || page["rotate"].asInt() % 90 != 0))
            throw ApiError(400, "invalid_organizer_draft",
                           "Invalid organizer rotation");
        if (page.isMember("crop") && !page["crop"].isBool())
            throw ApiError(400, "invalid_organizer_draft",
                           "Invalid organizer crop flag");
    }
    auto serialized = json_dump(payload);
    if (serialized.size() > 2 * 1024 * 1024)
        throw ApiError(413, "draft_too_large",
                       "Organizer draft exceeds the size limit");
    return payload;
}

}  // namespace

void register_document_routes(AppState &state)
{
    route(state, "/api/v1/documents/bulk-download", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              check_origin(state, req);
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              auto body = request_json(req);
              const auto &values = body["ids"];
              if (!values.isArray() || values.empty() || values.size() > 100)
                  throw ApiError(400, "invalid_selection",
                                 "Select between 1 and 100 documents");
              std::vector<Document> docs;
              for (const auto &value : values)
              {
                  if (!value.isString() || !is_uuid(value.asString()))
                      throw ApiError(400, "invalid_document",
                                     "Invalid document id");
                  auto doc = state.documents.get(ctx->user.id, value.asString());
                  if (!doc.trashed_at.empty())
                      throw ApiError(404, "document_missing",
                                     "Document not found");
                  docs.push_back(std::move(doc));
              }
              if (docs.size() == 1)
              {
                  auto path = state.storage.path_for_key(docs[0].storage_key);
                  std::error_code ec;
                  if (!fs::exists(path, ec))
                      throw ApiError(410, "file_missing",
                                     "The file is no longer available");
                  auto response = drogon::HttpResponse::newFileResponse(
                      path, docs[0].name, drogon::CT_CUSTOM, docs[0].mime, req);
                  apply_download_headers(response, docs[0].mime);
                  return response;
              }
              check_bundle_budget(state, *ctx, docs);
              auto bundle_dir = state.storage.temp_root() + "/bundles";
              fs::create_directories(bundle_dir);
              auto bundle = bundle_dir + "/documents-" + uuid4() + ".zip";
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
                  bundle, "docforge-documents.zip", drogon::CT_CUSTOM,
                  "application/zip", req);
              response->addHeader("Cache-Control", "no-store, max-age=0");
              return response;
          });

    route(state, "/api/v1/documents", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(
                      *ctx, req->method() == drogon::Post ? "documents:write"
                                                          : "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks the required document scope");

              if (req->method() == drogon::Post)
              {
                  check_origin(state, req);
                  enforce_rate(state, "upload:" + ctx->user.id, 300, 3600);
                  drogon::MultiPartParser parser;
                  if (parser.parse(req) != 0)
                      throw ApiError(400, "invalid_upload",
                                     "The upload payload is invalid");
                  const auto &files = parser.getFiles();
                  if (files.empty())
                      throw ApiError(400, "no_file", "No files were uploaded");
                  if (files.size() > 20)
                      throw ApiError(400, "too_many_files",
                                     "Upload at most 20 files at once");

                  auto max_upload =
                      state.settings.get_int("max_upload_bytes", 104857600);
                  long long total_size = 0;
                  for (const auto &file : files)
                  {
                      total_size += static_cast<long long>(file.fileLength());
                      if (static_cast<long long>(file.fileLength()) > max_upload)
                          throw ApiError(413, "file_too_large",
                                         "A file exceeds the upload limit");
                  }
                  if (total_size > 250LL * 1024 * 1024)
                      throw ApiError(413, "request_too_large",
                                     "The upload is too large");

                  auto temporary =
                      lower(trim(parser.getParameter<std::string>("temporary"))) ==
                      "true";
                  auto folder_id = trim(
                      parser.getParameter<std::string>("folder_id"));
                  if (!folder_id.empty() && !is_uuid(folder_id))
                      throw ApiError(400, "invalid_folder", "Invalid folder");
                  if (!folder_id.empty())
                  {
                      auto folders = state.db.query(
                          "SELECT 1 FROM folders WHERE id=$1 AND owner_id=$2",
                          pqxx::params{folder_id, ctx->user.id});
                      if (folders.empty())
                          throw ApiError(404, "folder_missing",
                                         "Folder not found");
                  }

                  auto directory = state.storage.temp_root() + "/uploads/" +
                                   uuid4();
                  fs::create_directories(directory);
                  ::chmod(directory.c_str(), 0700);
                  Json::Value created(Json::arrayValue);
                  try
                  {
                      for (const auto &file : files)
                      {
                          auto original = sanitize_filename(file.getFileName());
                          auto stored = directory + "/" + uuid4() + ".upload";
                          if (file.saveAs(stored) != 0)
                              throw ApiError(500, "upload_failed",
                                             "Could not store uploaded file");
                          auto doc = state.documents.create_from_upload(
                              ctx->user.id, stored, original, temporary, "",
                              "original");
                          if (!folder_id.empty())
                              state.documents.update_metadata(
                                  ctx->user.id, doc.id, std::nullopt, folder_id,
                                  std::nullopt, std::nullopt);
                          enqueue_analysis(state, doc);
                          created.append(state.documents.to_json(doc));
                          audit(state, &*ctx, "document_uploaded", "document",
                                doc.id,
                                Json::Value(Json::objectValue));
                      }
                  }
                  catch (...)
                  {
                      std::error_code ec;
                      fs::remove_all(directory, ec);
                      throw;
                  }
                  std::error_code ec;
                  fs::remove_all(directory, ec);
                  Json::Value out(Json::objectValue);
                  out["documents"] = created;
                  return json_response(out, 201);
              }

              auto limit = query_int(req, "limit", 30, 1, 100);
              auto page = query_int(req, "page", 1, 1, 1000000);
              auto result = state.documents.list(
                  ctx->user.id, query_string(req, "q"),
                  query_string(req, "folder"), query_string(req, "tag"),
                  lower(query_string(req, "favorite")) == "true",
                  query_string(req, "sort", "created_desc"), limit,
                  (page - 1) * limit, query_string(req, "status"),
                  lower(query_string(req, "trash")) == "true");
              Json::Value docs(Json::arrayValue);
              for (const auto &doc : result.items)
                  docs.append(state.documents.to_json(doc));
              Json::Value out(Json::objectValue);
              out["documents"] = docs;
              out["total"] = Json::Value::Int64(result.total);
              out["page"] = page;
              out["limit"] = limit;
              out["storage_used"] =
                  Json::Value::Int64(state.documents.usage(ctx->user.id));
              out["storage_quota"] =
                  Json::Value::Int64(ctx->user.storage_quota_bytes);
              return json_response(out);
          });

    route1(state, "/api/v1/documents/{1}", {drogon::Get, drogon::Patch,
                                            drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(
                       *ctx, req->method() == drogon::Get ? "documents:read"
                                                          : "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks the required document scope");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               if (req->method() == drogon::Get)
               {
                   auto doc = state.documents.get(ctx->user.id, id);
                   if (!doc.trashed_at.empty())
                       throw ApiError(404, "document_missing", "Document not found");
                   return json_response(state.documents.to_json(doc));
               }
               if (req->method() == drogon::Delete)
               {
                   state.documents.trash(ctx->user.id, id);
                   audit(state, &*ctx, "document_trashed", "document", id,
                         Json::Value(Json::objectValue));
                   return empty_response(204);
               }

               auto before = state.documents.get(ctx->user.id, id);
               if (!before.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               auto body = request_json(req);
               std::optional<std::string> name;
               std::optional<std::string> folder;
               std::optional<bool> favorite;
               std::optional<Json::Value> tags;
               std::optional<std::string> version_name;
               std::optional<std::string> version_note;
               if (body.isMember("name"))
               {
                   if (!body["name"].isString())
                       throw ApiError(400, "invalid_name", "Invalid name");
                   name = body["name"].asString();
               }
               if (body.isMember("folder_id"))
               {
                   if (body["folder_id"].isNull())
                       folder = std::string();
                   else if (body["folder_id"].isString())
                       folder = body["folder_id"].asString();
                   else
                       throw ApiError(400, "invalid_folder", "Invalid folder");
               }
               if (body.isMember("is_favorite"))
               {
                   if (!body["is_favorite"].isBool())
                       throw ApiError(400, "invalid_favorite",
                                      "Invalid favorite value");
                   favorite = body["is_favorite"].asBool();
               }
               if (body.isMember("tags"))
                   tags = body["tags"];
               if (body.isMember("version_name"))
               {
                   if (!body["version_name"].isString())
                       throw ApiError(400, "invalid_version_name",
                                      "Invalid version name");
                   version_name = body["version_name"].asString();
               }
               if (body.isMember("version_note"))
               {
                   if (!body["version_note"].isString())
                       throw ApiError(400, "invalid_version_note",
                                      "Invalid version note");
                   version_note = body["version_note"].asString();
               }
               state.documents.update_metadata(ctx->user.id, id, name, folder,
                                               favorite, tags, version_name,
                                               version_note);
               audit(state, &*ctx, "document_updated", "document", id);
               auto doc = state.documents.get(ctx->user.id, id);
               return json_response(state.documents.to_json(doc));
           });

    route1(state, "/api/v1/documents/{1}/organizer-draft",
           {drogon::Get, drogon::Put, drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               if (req->method() == drogon::Get)
               {
                   if (!state.auth.has_scope(*ctx, "documents:read"))
                       throw ApiError(403, "insufficient_scope",
                                      "Token lacks documents:read");
                   auto rows = state.db.query(
                       "SELECT payload::text AS payload FROM organizer_drafts "
                       "WHERE owner_id=$1 AND document_id=$2",
                       pqxx::params{ctx->user.id, id});
                   Json::Value out(Json::objectValue);
                   if (!rows.empty())
                   {
                       try
                       {
                           out["draft"] = Json::Value(Json::objectValue);
                           out["draft"]["payload"] = json_parse(rows[0]["payload"]);
                       }
                       catch (...)
                       {
                       }
                   }
                   return json_response(out);
               }
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (req->method() == drogon::Delete)
               {
                   state.db.execute(
                       "DELETE FROM organizer_drafts WHERE owner_id=$1 AND document_id=$2",
                       pqxx::params{ctx->user.id, id});
                   return empty_response(204);
               }
               auto body = request_json(req);
               auto payload = validate_organizer_payload(
                   state, *ctx, body["payload"]);
               state.db.execute(
                   "INSERT INTO organizer_drafts(owner_id, document_id, payload) "
                   "VALUES ($1,$2,$3::jsonb) ON CONFLICT (owner_id, document_id) "
                   "DO UPDATE SET payload=EXCLUDED.payload, updated_at=now()",
                   pqxx::params{ctx->user.id, id, json_dump(payload)});
               Json::Value out(Json::objectValue);
               out["draft"] = Json::Value(Json::objectValue);
               out["draft"]["payload"] = payload;
               return json_response(out);
           });

    route1(state, "/api/v1/documents/{1}/versions", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:read");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto current = state.documents.get(ctx->user.id, id);
               if (!current.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               auto docs = state.documents.lineage(ctx->user.id, id);
               Json::Value versions(Json::arrayValue);
               for (const auto &doc : docs)
               {
                   auto item = state.documents.to_json(doc, false);
                   item["is_current"] = doc.id == current.id;
                   item["is_root"] = doc.parent_id.empty();
                   versions.append(item);
               }
               Json::Value out(Json::objectValue);
               out["root_id"] = docs.front().id;
               out["current_id"] = current.id;
               out["total"] = static_cast<Json::UInt>(versions.size());
               out["versions"] = versions;
               return json_response(out);
           });

    route2(state, "/api/v1/documents/{1}/versions/{2}/restore",
           {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &current_id,
                    const std::string &version_id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(current_id) || !is_uuid(version_id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto restored = state.documents.restore_version(
                   ctx->user.id, current_id, version_id);
               audit(state, &*ctx, "version_restored", "document", restored.id);
               return json_response(state.documents.to_json(restored), 201);
           });

    route2(state, "/api/v1/documents/{1}/versions/{2}/duplicate",
           {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &current_id,
                    const std::string &version_id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               check_origin(state, req);
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(current_id) || !is_uuid(version_id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto current = state.documents.get(ctx->user.id, current_id);
               auto version = state.documents.get(ctx->user.id, version_id);
               auto group_a = current.version_group_id.empty()
                                  ? current.id
                                  : current.version_group_id;
               auto group_b = version.version_group_id.empty()
                                  ? version.id
                                  : version.version_group_id;
               if (group_a != group_b)
                   throw ApiError(404, "version_missing", "Version not found");
               auto copy = state.documents.duplicate_version(
                   ctx->user.id, version_id);
               audit(state, &*ctx, "version_duplicated", "document", copy.id);
               return json_response(state.documents.to_json(copy), 201);
           });

    route1(state, "/api/v1/documents/{1}/duplicate", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               auto source = state.storage.path_for_key(doc.storage_key);
               std::error_code ec;
               if (!fs::exists(source, ec))
                   throw ApiError(410, "file_missing",
                                  "The source file is no longer available");
               auto directory = state.storage.temp_root() + "/duplicates/" + uuid4();
               fs::create_directories(directory);
               ::chmod(directory.c_str(), 0700);
               auto temporary = directory + "/copy";
               fs::copy_file(source, temporary, ec);
               if (ec)
               {
                   fs::remove_all(directory, ec);
                   throw ApiError(500, "copy_failed",
                                  "Could not duplicate the document");
               }
               auto dot = doc.name.find_last_of('.');
               std::string copy_name =
                   (dot == std::string::npos ? doc.name : doc.name.substr(0, dot)) +
                   " copy" + (dot == std::string::npos ? "" : doc.name.substr(dot));
               try
               {
                   auto copy = state.documents.create_from_upload(
                       ctx->user.id, temporary, copy_name, doc.temporary, "", "original");
                   if (!doc.folder_id.empty())
                       state.documents.update_metadata(
                           ctx->user.id, copy.id, std::nullopt, doc.folder_id,
                           doc.is_favorite, std::nullopt);
                   else if (doc.is_favorite)
                       state.documents.update_metadata(
                           ctx->user.id, copy.id, std::nullopt, std::nullopt, true,
                           std::nullopt);
                   try
                   {
                       auto tags = json_parse(doc.tags_json);
                       if (tags.isArray() && !tags.empty())
                           state.documents.update_metadata(
                               ctx->user.id, copy.id, std::nullopt, std::nullopt,
                               std::nullopt, tags);
                   }
                   catch (...)
                   {
                   }
                   enqueue_analysis(state, copy);
                   audit(state, &*ctx, "document_duplicated", "document", copy.id);
                   std::error_code cleanup_ec;
                   fs::remove_all(directory, cleanup_ec);
                   return json_response(state.documents.to_json(copy), 201);
               }
               catch (...)
               {
                   std::error_code cleanup_ec;
                   fs::remove_all(directory, cleanup_ec);
                   throw;
               }
           });

    route1(state, "/api/v1/documents/{1}/restore", {drogon::Post},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               state.documents.restore(ctx->user.id, id);
               audit(state, &*ctx, "document_restored", "document", id);
               return json_response(Json::Value(Json::objectValue));
           });

    route1(state, "/api/v1/documents/{1}/permanent", {drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               state.documents.purge(ctx->user.id, id);
               audit(state, &*ctx, "document_permanently_deleted", "document", id);
               return empty_response(204);
           });

    route(state, "/api/v1/documents/trash/empty", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:write"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:write");
              state.documents.empty_trash(ctx->user.id);
              audit(state, &*ctx, "trash_emptied", "document", "");
              return json_response(Json::Value(Json::objectValue));
          });

    route1(state, "/api/v1/documents/{1}/file", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:read");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               auto path = state.storage.path_for_key(doc.storage_key);
               std::error_code ec;
               if (!fs::exists(path, ec))
                   throw ApiError(410, "file_missing",
                                  "The file is no longer available");
               auto response = drogon::HttpResponse::newFileResponse(
                   path, doc.name, drogon::CT_CUSTOM, doc.mime, req);
               apply_download_headers(response, doc.mime);
               return response;
           });

    route1(state, "/api/v1/documents/{1}/thumb", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:read");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               if (doc.thumb_key.empty())
                   throw ApiError(404, "thumb_missing", "No thumbnail available");
               auto path = state.storage.path_for_key(doc.thumb_key);
               std::error_code ec;
               if (!fs::exists(path, ec))
                   throw ApiError(404, "thumb_missing", "No thumbnail available");
               auto response = drogon::HttpResponse::newFileResponse(
                   path, "", drogon::CT_CUSTOM, "image/png", req);
               response->addHeader("Cache-Control", "private, max-age=3600");
               return response;
           });

    route1(state, "/api/v1/documents/{1}/metadata", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:read");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               Json::Value analysis(Json::objectValue);
               try
               {
                   analysis = json_parse(doc.analysis_json);
               }
               catch (...)
               {
               }
               Json::Value out(Json::objectValue);
               out["document"] = state.documents.to_json(doc, false);
               out["analysis"] = analysis;
               out["signatures"] = analysis.isMember("signatures")
                                       ? analysis["signatures"]
                                       : Json::Value(Json::arrayValue);
               out["form_fields"] = analysis.isMember("form_fields")
                                        ? analysis["form_fields"]
                                        : Json::Value(Json::arrayValue);
               out["metadata"] = analysis.isMember("metadata")
                                     ? analysis["metadata"]
                                     : Json::Value(Json::objectValue);
               out["signature_verification"] =
                   analysis.isMember("signature_verification")
                       ? analysis["signature_verification"]
                       : Json::Value("unavailable");
               return json_response(out);
           });

    route1(state, "/api/v1/documents/{1}/text", {drogon::Get},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:read"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:read");
               if (!is_uuid(id))
                   throw ApiError(404, "document_missing", "Document not found");
               auto doc = state.documents.get(ctx->user.id, id);
               if (!doc.trashed_at.empty())
                   throw ApiError(404, "document_missing", "Document not found");
               if (doc.mime != "text/plain")
                   throw ApiError(400, "not_text",
                                  "This document is not a text file");
               auto text = document_text(state, doc);
               bool valid = is_valid_utf8(text);
               Json::Value out(Json::objectValue);
               out["text"] = valid ? text : sanitize_utf8(text);
               if (!valid)
                   out["encoding"] = "lossy";
               return json_response(out);
           });

    route(state, "/api/v1/stats/overview", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              Json::Value out(Json::objectValue);
              auto totals = state.db.query(
                  "SELECT count(*) FILTER (WHERE trashed_at IS NULL)::text AS documents, "
                  "count(*) FILTER (WHERE trashed_at IS NOT NULL)::text AS trashed, "
                  "COALESCE(sum(size_bytes),0)::text AS bytes FROM documents WHERE owner_id=$1",
                  pqxx::params{ctx->user.id});
              out["document_count"] = Json::Value::Int64(
                  totals.empty() ? 0 : totals[0].as_i64("documents"));
              out["trashed_count"] = Json::Value::Int64(
                  totals.empty() ? 0 : totals[0].as_i64("trashed"));
              out["storage_used"] = Json::Value::Int64(
                  totals.empty() ? 0 : totals[0].as_i64("bytes"));
              out["storage_quota"] =
                  Json::Value::Int64(ctx->user.storage_quota_bytes);
              auto jobs = state.db.query(
                  "SELECT status, count(*)::text AS n FROM jobs WHERE owner_id=$1 "
                  "AND created_at > now()-interval '30 days' GROUP BY status",
                  pqxx::params{ctx->user.id});
              out["jobs"] = Json::Value(Json::objectValue);
              for (const auto &row : jobs)
                  out["jobs"][row["status"]] = Json::Value::Int64(row.as_i64("n"));
              auto activity = state.db.query(
                  "SELECT to_char(day::date,'YYYY-MM-DD') AS day, "
                  "(SELECT count(*) FROM documents d WHERE d.owner_id=$1 AND d.trashed_at IS NULL "
                  " AND d.created_at >= day AND d.created_at < day + interval '1 day')::text AS documents, "
                  "(SELECT count(*) FROM jobs j WHERE j.owner_id=$1 "
                  " AND j.created_at >= day AND j.created_at < day + interval '1 day')::text AS jobs "
                  "FROM generate_series(current_date - interval '13 days', current_date, interval '1 day') day "
                  "ORDER BY day",
                  pqxx::params{ctx->user.id});
              out["activity"] = Json::Value(Json::arrayValue);
              for (const auto &row : activity)
              {
                  Json::Value entry(Json::objectValue);
                  entry["day"] = row["day"];
                  entry["documents"] =
                      Json::Value::Int64(row.as_i64("documents"));
                  entry["jobs"] = Json::Value::Int64(row.as_i64("jobs"));
                  out["activity"].append(entry);
              }
              auto types = state.db.query(
                  "SELECT CASE "
                  " WHEN mime='application/pdf' THEN 'pdf' "
                  " WHEN mime LIKE 'image/%' THEN 'image' "
                  " WHEN mime LIKE 'text/%' OR mime='application/rtf' THEN 'text' "
                  " ELSE 'office' END AS kind, "
                  "count(*)::text AS count, COALESCE(sum(size_bytes),0)::text AS bytes "
                  "FROM documents WHERE owner_id=$1 AND trashed_at IS NULL GROUP BY 1 ORDER BY 1",
                  pqxx::params{ctx->user.id});
              out["types"] = Json::Value(Json::objectValue);
              for (const auto &row : types)
              {
                  out["types"][row["kind"]]["count"] =
                      Json::Value::Int64(row.as_i64("count"));
                  out["types"][row["kind"]]["bytes"] =
                      Json::Value::Int64(row.as_i64("bytes"));
              }
              return json_response(out);
          });

    route(state, "/api/v1/folders", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(
                      *ctx, req->method() == drogon::Post ? "documents:write"
                                                          : "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks the required document scope");
              if (req->method() == drogon::Get)
              {
                  auto rows = state.db.query(
                      "SELECT f.id::text AS id, f.name, "
                      "to_char(f.created_at AT TIME ZONE 'UTC',"
                      "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                      "count(d.id)::text AS document_count "
                      "FROM folders f LEFT JOIN documents d ON d.folder_id=f.id AND d.trashed_at IS NULL "
                      "WHERE f.owner_id=$1 GROUP BY f.id ORDER BY lower(f.name)",
                      pqxx::params{ctx->user.id});
                  Json::Value folders(Json::arrayValue);
                  for (const auto &row : rows)
                  {
                      Json::Value entry(Json::objectValue);
                      entry["id"] = row["id"];
                      entry["name"] = row["name"];
                      entry["created_at"] = row["created_at"];
                      entry["document_count"] =
                          Json::Value::Int64(row.as_i64("document_count"));
                      folders.append(entry);
                  }
                  Json::Value out(Json::objectValue);
                  out["folders"] = folders;
                  return json_response(out);
              }
              auto body = request_json(req);
              auto name = sanitize_label(json_str(body, "name"), 64);
              if (name.empty())
                  throw ApiError(400, "invalid_name", "Folder name is invalid");
              try
              {
                  auto rows = state.db.query(
                      "INSERT INTO folders(owner_id, name) VALUES ($1,$2) "
                      "RETURNING id::text AS id, name",
                      pqxx::params{ctx->user.id, name});
                  Json::Value out(Json::objectValue);
                  out["id"] = rows[0]["id"];
                  out["name"] = rows[0]["name"];
                  return json_response(out, 201);
              }
              catch (const pqxx::unique_violation &)
              {
                  throw ApiError(409, "folder_exists",
                                 "A folder with this name already exists");
              }
          });

    route1(state, "/api/v1/folders/{1}", {drogon::Patch, drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (!state.auth.has_scope(*ctx, "documents:write"))
                   throw ApiError(403, "insufficient_scope",
                                  "Token lacks documents:write");
               if (!is_uuid(id))
                   throw ApiError(404, "folder_missing", "Folder not found");
               auto rows = state.db.query(
                   "SELECT id FROM folders WHERE id=$1 AND owner_id=$2",
                   pqxx::params{id, ctx->user.id});
               if (rows.empty())
                   throw ApiError(404, "folder_missing", "Folder not found");
               if (req->method() == drogon::Delete)
               {
                   state.db.execute("DELETE FROM folders WHERE id=$1 AND owner_id=$2",
                                    pqxx::params{id, ctx->user.id});
                   return empty_response(204);
               }
               auto body = request_json(req);
               auto name = sanitize_label(json_str(body, "name"), 64);
               if (name.empty())
                   throw ApiError(400, "invalid_name", "Folder name is invalid");
               try
               {
                   state.db.execute(
                       "UPDATE folders SET name=$2 WHERE id=$1 AND owner_id=$3",
                       pqxx::params{id, name, ctx->user.id});
               }
               catch (const pqxx::unique_violation &)
               {
                   throw ApiError(409, "folder_exists",
                                  "A folder with this name already exists");
               }
               Json::Value out(Json::objectValue);
               out["id"] = id;
               out["name"] = name;
               return json_response(out);
           });

    route(state, "/api/v1/storage", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (!state.auth.has_scope(*ctx, "documents:read"))
                  throw ApiError(403, "insufficient_scope",
                                 "Token lacks documents:read");
              Json::Value out(Json::objectValue);
              out["used"] = Json::Value::Int64(
                  state.documents.usage(ctx->user.id));
              out["quota"] =
                  Json::Value::Int64(ctx->user.storage_quota_bytes);
              out["documents"] =
                  Json::Value::Int64(state.documents.count(ctx->user.id));
              return json_response(out);
          });
}

}  // namespace df
