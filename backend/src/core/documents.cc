#include "core/documents.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <sys/stat.h>
#include <set>

#include <drogon/drogon.h>

#include "core/jobs.h"
#include "core/util.h"

namespace df {
namespace fs = std::filesystem;
namespace {

constexpr const char *kColumns =
    "id, owner_id, COALESCE(folder_id::text,'') AS folder_id, name, mime, "
    "size_bytes, sha256, storage_key, kind, COALESCE(parent_id::text,'') AS "
    "parent_id, COALESCE(source_job_id::text,'') AS source_job_id, "
    "COALESCE(version_group_id::text,'') AS version_group_id, version_number, "
    "COALESCE(version_name,'') AS version_name, COALESCE(version_note,'') AS version_note, "
    "COALESCE(version_operation,'') AS version_operation, "
    "COALESCE(to_char(trashed_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS trashed_at, "
    "page_count, status, COALESCE(error,'') AS error, "
    "analysis::text AS analysis_json, COALESCE(thumb_key,'') AS thumb_key, "
    "is_favorite, to_json(tags)::text AS tags_json, temporary, "
    "COALESCE(to_char(expires_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS expires_at, "
    "to_char(created_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
    "to_char(updated_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS updated_at";

Document from_row(const Row &row)
{
    Document doc;
    doc.id = row["id"];
    doc.owner_id = row["owner_id"];
    doc.folder_id = row["folder_id"];
    doc.name = row["name"];
    doc.mime = row["mime"];
    doc.size_bytes = row.as_i64("size_bytes");
    doc.sha256 = row["sha256"];
    doc.storage_key = row["storage_key"];
    doc.kind = row["kind"];
    doc.parent_id = row["parent_id"];
    doc.source_job_id = row["source_job_id"];
    doc.version_group_id = row["version_group_id"];
    doc.version_number = static_cast<int>(row.as_i64("version_number"));
    doc.version_name = row["version_name"];
    doc.version_note = row["version_note"];
    doc.version_operation = row["version_operation"];
    doc.trashed_at = row["trashed_at"];
    doc.page_count = static_cast<int>(row.as_i64("page_count"));
    doc.status = row["status"];
    doc.error = row["error"];
    doc.analysis_json = row["analysis_json"].empty() ? "{}" : row["analysis_json"];
    doc.thumb_key = row["thumb_key"];
    doc.is_favorite = row.as_bool("is_favorite");
    doc.tags_json = row["tags_json"].empty() ? "[]" : row["tags_json"];
    doc.temporary = row.as_bool("temporary");
    doc.expires_at = row["expires_at"];
    doc.created_at = row["created_at"];
    doc.updated_at = row["updated_at"];
    return doc;
}

std::string ensure_extension(std::string name, const std::string &mime)
{
    auto dot = name.find_last_of('.');
    bool has_extension = dot != std::string::npos && dot > 0 &&
                         name.size() - dot <= 12;
    if (!has_extension)
        name += extension_for_mime(mime);
    return name;
}

std::string tags_to_sql(const std::vector<std::string> &tags)
{
    Json::Value array(Json::arrayValue);
    for (const auto &tag : tags)
        array.append(tag);
    return json_dump(array);
}

std::string unique_name(pqxx::work &tx, const std::string &owner_id,
                                   const std::string &name)
{
    auto dot = name.find_last_of('.');
    std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
    std::string ext = dot == std::string::npos ? "" : name.substr(dot);
    std::string candidate = name;
    for (int i = 2; i < 200; ++i)
    {
        auto rows = tx.exec(
            "SELECT 1 AS present FROM documents WHERE owner_id=$1 AND lower(name)=lower($2) LIMIT 1",
            pqxx::params{owner_id, candidate});
        if (rows.empty())
            return candidate;
        candidate = stem + " (" + std::to_string(i) + ")" + ext;
    }
    return stem + " (" + uuid4().substr(0, 6) + ")" + ext;
}

long long remaining_quota(pqxx::work &tx, const std::string &owner)
{
    auto user = tx.exec("SELECT storage_quota_bytes FROM users WHERE id=$1 FOR UPDATE",
                        pqxx::params{owner});
    if (user.empty())
        throw ApiError(404, "user_missing", "Account not found");
    auto used = tx.exec(
        "SELECT COALESCE(sum(size_bytes),0) FROM documents WHERE owner_id=$1",
        pqxx::params{owner});
    return user[0][0].as<long long>() - used[0][0].as<long long>();
}

void check_folder(pqxx::work &tx, const std::string &owner, const std::string &folder)
{
    if (!folder.empty() &&
        tx.exec("SELECT id FROM folders WHERE id=$1 AND owner_id=$2 FOR KEY SHARE",
                pqxx::params{folder, owner}).empty())
        throw ApiError(409, "output_folder_unavailable", "The output folder is no longer available");
}

void insert_document(pqxx::work &tx, const Document &doc, long long ttl)
{
    auto group = doc.id;
    int version = 1;
    if (!doc.parent_id.empty())
    {
        auto parent = tx.exec(
            "SELECT COALESCE(version_group_id,id)::text FROM documents "
            "WHERE id=$1 AND owner_id=$2 FOR KEY SHARE",
            pqxx::params{doc.parent_id, doc.owner_id});
        if (parent.empty())
            throw ApiError(404, "parent_missing", "Source document not found");
        group = parent[0][0].as<std::string>();
        auto number = tx.exec(
            "SELECT COALESCE(max(version_number),0)+1 FROM documents "
            "WHERE owner_id=$1 AND version_group_id=$2",
            pqxx::params{doc.owner_id, group});
        version = number[0][0].as<int>();
    }
    tx.exec(
        "INSERT INTO documents(id, owner_id, name, mime, size_bytes, sha256, storage_key, "
        "kind, parent_id, temporary, expires_at, source_job_id, version_group_id, "
        "version_number, version_operation, folder_id, status, page_count, analysis, "
        "thumb_key, version_name, version_note) "
        "VALUES ($1,$2,$3,$4,$5,$6,$7,$8,NULLIF($9,'')::uuid,$10, "
        "CASE WHEN $10 THEN now()+($11 || ' hours')::interval ELSE NULL END, "
        "NULLIF($12,'')::uuid,$13,$14,$15,NULLIF($16,'')::uuid,$17,$18,$19::jsonb,"
        "NULLIF($20,''),$21,$22)",
        pqxx::params{doc.id, doc.owner_id, unique_name(tx, doc.owner_id, doc.name),
                     doc.mime, doc.size_bytes, doc.sha256, doc.storage_key, doc.kind,
                     doc.parent_id, doc.temporary, std::to_string(ttl), doc.source_job_id,
                     group, version, doc.version_operation, doc.folder_id, doc.status,
                     doc.page_count, doc.analysis_json, doc.thumb_key, doc.version_name,
                     doc.version_note});
}

std::string publication_prefix(const std::string &lease)
{
    if (!is_uuid(lease))
        throw std::runtime_error("invalid output publication lease");
    return "objects/job-output/" + lease + "/";
}

}  // namespace

Documents::Documents(Db &db, Storage &storage, Settings &settings)
    : db_(db), storage_(storage), settings_(settings)
{
}

Document Documents::create_from_upload(const std::string &owner_id,
                                       const std::string &temp_path,
                                       const std::string &original_name,
                                       bool temporary,
                                       const std::string &parent_id,
                                       const std::string &kind)
{
    std::error_code ec;
    auto size = static_cast<long long>(std::filesystem::file_size(temp_path, ec));
    if (ec)
        throw ApiError(400, "upload_failed", "Uploaded file is not readable");
    auto max_upload = settings_.get_int("max_upload_bytes", 104857600);
    if (size <= 0)
        throw ApiError(400, "empty_file", "The uploaded file is empty");
    if (size > max_upload)
        throw ApiError(413, "file_too_large", "File exceeds the upload limit");

    auto info = sniff_file(temp_path, original_name);
    if (!info.allowed)
        throw ApiError(415, "unsupported_type",
                       "Unsupported file type: " + info.mime);

    if (is_image_mime(info.mime))
    {
        auto dims = image_dimensions(temp_path);
        if (dims)
        {
            auto pixels = static_cast<long long>(dims->first) * dims->second;
            auto max_pixels = settings_.get_int("max_image_pixels", 50000000);
            if (dims->first <= 0 || dims->second <= 0 || pixels > max_pixels)
                throw ApiError(413, "image_too_large",
                               "Image dimensions exceed the allowed limit");
        }
    }

    auto name = sanitize_filename(original_name.empty() ? "document" : original_name);
    name = ensure_extension(name, info.mime);
    return insert_checked(owner_id, temp_path, name, info.mime, parent_id,
                          temporary, kind);
}

Document Documents::insert_checked(const std::string &owner_id,
                                   const std::string &temp_path,
                                   const std::string &name,
                                   const std::string &mime,
                                   const std::string &parent_id, bool temporary,
                                   const std::string &kind,
                                   const std::string &version_operation,
                                   const std::string &version_name,
                                   const std::string &version_note,
                                   const std::string &required_source_id)
{
    Document doc;
    doc.id = uuid4();
    doc.owner_id = owner_id;
    doc.name = name;
    doc.mime = mime;
    doc.kind = kind == "output" ? "output" : "original";
    doc.parent_id = parent_id;
    doc.temporary = temporary;
    doc.version_operation = version_operation;
    doc.version_name = version_name;
    doc.version_note = version_note;
    const auto ttl = temporary ? (kind == "output"
                     ? settings_.get_int("temporary_output_ttl_hours", 168)
                     : settings_.get_int("temporary_upload_ttl_hours", 24)) : 0;
    doc.storage_key = storage_.import_file(temp_path, &doc.sha256, &doc.size_bytes,
                                           extension_for_mime(mime));
    try
    {
        db_.run([&](pqxx::work &tx) {
            if (doc.size_bytes > remaining_quota(tx, owner_id))
                throw ApiError(413, "quota_exceeded", "Storage quota exceeded for this account");
            if (!required_source_id.empty() &&
                tx.exec("SELECT id FROM documents WHERE id=$1 AND owner_id=$2 "
                        "AND trashed_at IS NULL FOR SHARE",
                        pqxx::params{required_source_id, owner_id}).empty())
                throw ApiError(409, "version_unavailable", "The source version is no longer available");
            insert_document(tx, doc, ttl);
        });
    }
    catch (const pqxx::in_doubt_error &)
    {
        // A committed row may already reference this file.
        throw;
    }
    catch (...)
    {
        storage_.remove_key(doc.storage_key);
        throw;
    }
    return get(owner_id, doc.id);
}

bool Documents::publish_job_outputs(const Job &job, std::vector<PreparedOutput> outputs,
                                    const std::string &folder, bool temporary,
                                    const Json::Value &result)
{
    if (outputs.empty())
        return db_.run([&](pqxx::work &tx) { return Jobs::succeed(tx, job.id, job.lease_id, {}, result); });

    const auto ttl = temporary ? settings_.get_int("temporary_output_ttl_hours", 168) : 0;
    const auto prefix = publication_prefix(job.lease_id);
    Json::Value keys(Json::arrayValue);
    std::vector<std::string> ids;
    for (auto &output : outputs)
    {
        auto &doc = output.document;
        doc.id = uuid4();
        doc.owner_id = job.owner_id;
        doc.source_job_id = job.id;
        doc.folder_id = folder;
        doc.temporary = temporary;
        doc.kind = "output";
        doc.status = "ready";
        doc.name = ensure_extension(sanitize_filename(doc.name.empty() ? "output" : doc.name),
                                    doc.mime);
        doc.storage_key = prefix + doc.id + extension_for_mime(doc.mime);
        keys.append(doc.storage_key);
        if (!output.thumbnail_path.empty())
        {
            doc.thumb_key = prefix + doc.id + "-thumb.png";
            keys.append(doc.thumb_key);
        }
        ids.push_back(doc.id);
    }

    auto lock = storage_.lock_publications();
    const auto inserted = db_.execute(
        "INSERT INTO job_output_publications(lease_id, job_id, keys) "
        "SELECT lease_id, id, $4::jsonb FROM jobs WHERE id=$1 AND owner_id=$2 "
        "AND lease_id=$3 AND status='running' AND NOT cancel_requested",
        pqxx::params{job.id, job.owner_id, job.lease_id, json_dump(keys)});
    if (inserted == 0)
        return false;

    for (auto &output : outputs)
    {
        auto &doc = output.document;
        storage_.store_publication_file(output.path, doc.storage_key, &doc.sha256, &doc.size_bytes);
        if (!doc.thumb_key.empty())
            storage_.store_publication_file(output.thumbnail_path, doc.thumb_key, nullptr, nullptr);
    }

    return db_.run([&](pqxx::work &tx) {
        auto quota = remaining_quota(tx, job.owner_id);
        auto active = tx.exec(
            "SELECT id FROM jobs WHERE id=$1 AND owner_id=$2 AND lease_id=$3 "
            "AND status='running' AND NOT cancel_requested FOR UPDATE",
            pqxx::params{job.id, job.owner_id, job.lease_id});
        if (active.empty())
            return false;
        check_folder(tx, job.owner_id, folder);
        for (const auto &output : outputs)
        {
            if (output.document.size_bytes > quota)
                throw ApiError(413, "quota_exceeded", "Storage quota exceeded for this account");
            quota -= output.document.size_bytes;
        }
        for (const auto &output : outputs)
            insert_document(tx, output.document, ttl);
        if (!Jobs::succeed(tx, job.id, job.lease_id, ids, result))
            throw std::runtime_error("locked output publication lost its lease");
        tx.exec("DELETE FROM job_output_publications WHERE lease_id=$1",
                pqxx::params{job.lease_id});
        return true;
    });
}

void Documents::reconcile_job_outputs(int limit)
{
    auto lock = storage_.lock_publications(true);
    if (!lock)
        return;
    auto abandoned = db_.query(
        "SELECT p.lease_id, p.keys::text AS keys FROM job_output_publications p "
        "WHERE NOT EXISTS (SELECT 1 FROM jobs j WHERE j.id=p.job_id "
        "AND j.lease_id=p.lease_id AND j.status='running') "
        "ORDER BY p.created_at, p.lease_id LIMIT $1",
        pqxx::params{std::clamp(limit, 1, 200)});
    for (const auto &row : abandoned)
    {
        const auto lease = row["lease_id"];
        try
        {
            const auto prefix = publication_prefix(lease);
            const auto keys = json_parse(row["keys"]);
            if (!keys.isArray() || keys.empty())
                throw std::runtime_error("invalid output publication manifest");
            for (const auto &entry : keys)
            {
                const auto key = entry.asString();
                if (!key.starts_with(prefix) || key.size() <= prefix.size() ||
                    key.find('/', prefix.size()) != std::string::npos)
                    throw std::runtime_error("publication key is outside its attempt directory");
            }
            const auto referenced = db_.query(
                "SELECT 1 FROM documents d WHERE d.storage_key IN "
                "(SELECT jsonb_array_elements_text($1::jsonb)) LIMIT 1",
                pqxx::params{row["keys"]});
            if (!referenced.empty())
                throw std::runtime_error("publication still has a visible document reference");
            for (const auto &entry : keys)
                storage_.remove_publication_file(entry.asString());
            fs::remove(storage_.path_for_key(prefix.substr(0, prefix.size() - 1)));
            db_.execute("DELETE FROM job_output_publications WHERE lease_id=$1",
                        pqxx::params{lease});
        }
        catch (const std::exception &)
        {
            LOG_WARN << "output publication reconciliation deferred for lease " << lease;
        }
    }
}

Document Documents::get(const std::string &owner_id,
                        const std::string &id) const
{
    if (!is_uuid(id))
        throw ApiError(404, "document_missing", "Document not found");
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM documents WHERE id=$1 AND owner_id=$2",
        pqxx::params{id, owner_id});
    if (rows.empty())
        throw ApiError(404, "document_missing", "Document not found");
    return from_row(rows[0]);
}

std::vector<Document> Documents::lineage(const std::string &owner_id,
                                          const std::string &id,
                                          int limit) const
{
    auto target = get(owner_id, id);
    auto group = target.version_group_id;
    if (group.empty())
        group = target.id;
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM documents WHERE owner_id=$1 AND version_group_id=$2::uuid "
            "ORDER BY version_number, created_at LIMIT $3::int",
        pqxx::params{owner_id, group,
                     std::to_string(std::clamp(limit, 1, 500))});
    std::vector<Document> out;
    out.reserve(rows.size());
    for (const auto &row : rows)
        out.push_back(from_row(row));
    if (out.empty())
        out.push_back(target);
    return out;
}

Document Documents::restore_version(const std::string &owner_id,
                                       const std::string &current_id,
                                       const std::string &version_id)
{
    auto current = get(owner_id, current_id);
    auto version = get(owner_id, version_id);
    auto current_group = current.version_group_id.empty() ? current.id
                                                           : current.version_group_id;
    auto version_group = version.version_group_id.empty() ? version.id
                                                           : version.version_group_id;
    if (current_group != version_group)
        throw ApiError(404, "version_missing", "Version not found");
    if (!version.trashed_at.empty())
        throw ApiError(409, "version_trashed",
                       "Restore the version from trash before using it");
    auto source = storage_.path_for_key(version.storage_key);
    std::error_code ec;
    if (!fs::exists(source, ec))
        throw ApiError(410, "file_missing",
                       "The version file is no longer available");
    auto directory = storage_.temp_root() + "/versions/" + uuid4();
    fs::create_directories(directory);
    ::chmod(directory.c_str(), 0700);
    auto temporary = directory + "/restore";
    fs::copy_file(source, temporary, ec);
    if (ec)
    {
        fs::remove_all(directory, ec);
        throw ApiError(500, "copy_failed", "Could not restore the version");
    }
    auto dot = current.name.find_last_of('.');
    std::string stem = dot == std::string::npos ? current.name
                                                : current.name.substr(0, dot);
    std::string extension = dot == std::string::npos ? "" : current.name.substr(dot);
    try
    {
        auto restored = insert_checked(owner_id, temporary, stem + "-restored" + extension,
                                       version.mime, current.id, current.temporary, "output",
                                       "restore", "Restored from v" + std::to_string(version.version_number),
                                       version.name, version.id);
        storage_.remove_tree(directory);
        return restored;
    }
    catch (...)
    {
        storage_.remove_tree(directory);
        throw;
    }
}

Document Documents::duplicate_version(const std::string &owner_id,
                                      const std::string &version_id)
{
    auto version = get(owner_id, version_id);
    if (!version.trashed_at.empty())
        throw ApiError(409, "version_trashed",
                       "Restore the version from trash before duplicating it");
    auto source = storage_.path_for_key(version.storage_key);
    std::error_code ec;
    if (!fs::exists(source, ec))
        throw ApiError(410, "file_missing",
                       "The version file is no longer available");
    auto directory = storage_.temp_root() + "/versions/" + uuid4();
    fs::create_directories(directory);
    ::chmod(directory.c_str(), 0700);
    auto temporary = directory + "/copy";
    fs::copy_file(source, temporary, ec);
    if (ec)
    {
        fs::remove_all(directory, ec);
        throw ApiError(500, "copy_failed", "Could not duplicate the version");
    }
    auto dot = version.name.find_last_of('.');
    std::string stem = dot == std::string::npos ? version.name
                                                : version.name.substr(0, dot);
    std::string extension = dot == std::string::npos ? "" : version.name.substr(dot);
    auto copy = create_from_upload(owner_id, temporary,
                                   stem + " copy" + extension, version.temporary,
                                   "", "original");
    fs::remove_all(directory, ec);
    update_metadata(owner_id, copy.id, std::nullopt, std::nullopt,
                    std::nullopt, std::nullopt, "Duplicated version",
                    "Duplicated from " + version.name);
    return get(owner_id, copy.id);
}

Document Documents::get_any(const std::string &id) const
{
    auto rows = db_.query(std::string("SELECT ") + kColumns +
                              " FROM documents WHERE id=$1",
                          pqxx::params{id});
    if (rows.empty())
        throw ApiError(404, "document_missing", "Document not found");
    return from_row(rows[0]);
}

DocumentList Documents::list(const std::string &owner_id,
                             const std::string &query,
                             const std::string &folder,
                             const std::string &tag, bool favorite,
                             const std::string &sort, int limit,
                             int offset, const std::string &status,
                             bool trash_only) const
{
    limit = std::clamp(limit, 1, 100);
    offset = std::max(0, offset);
    pqxx::params params;
    std::string where = trash_only ? "owner_id=$1 AND trashed_at IS NOT NULL"
                              : "owner_id=$1 AND trashed_at IS NULL";
    params.append(owner_id);
    int index = 1;
    if (!query.empty())
    {
        auto needle = utf8_prefix(trim(query), 100);
        // Search is literal: escape LIKE metacharacters in user input.
        std::string escaped;
        for (char c : needle)
        {
            if (c == '\\' || c == '%' || c == '_')
                escaped.push_back('\\');
            escaped.push_back(c);
        }
        where += " AND name ILIKE $" + std::to_string(++index) + " ESCAPE '\\'";
        params.append("%" + escaped + "%");
    }
    if (!folder.empty())
    {
        if (folder == "root")
            where += " AND folder_id IS NULL";
        else if (is_uuid(folder))
        {
            where += " AND folder_id=$" + std::to_string(++index);
            params.append(folder);
        }
    }
    if (!tag.empty())
    {
        where += " AND tags @> ARRAY[$" + std::to_string(++index) + "]::text[]";
        params.append(trim(tag));
    }
    if (favorite)
        where += " AND is_favorite=true";
    if (!status.empty())
    {
        where += " AND status=$" + std::to_string(++index);
        params.append(status);
    }

    std::string order = "created_at DESC";
    if (sort == "created_asc")
        order = "created_at ASC";
    else if (sort == "name_asc")
        order = "lower(name) ASC";
    else if (sort == "name_desc")
        order = "lower(name) DESC";
    else if (sort == "size_asc")
        order = "size_bytes ASC";
    else if (sort == "size_desc")
        order = "size_bytes DESC";

    const int limit_index = ++index;
    const int offset_index = ++index;
    std::string sql = std::string("SELECT ") + kColumns +
                      ", count(*) OVER()::text AS total FROM documents WHERE " +
                      where + " ORDER BY " + order + " LIMIT $" +
                      std::to_string(limit_index) + "::int OFFSET $" +
                      std::to_string(offset_index) + "::int";
    params.append(std::to_string(limit));
    params.append(std::to_string(offset));
    auto rows = db_.query(sql, params);
    DocumentList out;
    for (const auto &row : rows)
    {
        out.total = row.as_i64("total");
        out.items.push_back(from_row(row));
    }
    return out;
}

void Documents::update_metadata(const std::string &owner_id,
                                const std::string &id,
                                const std::optional<std::string> &name,
                                const std::optional<std::string> &folder_id,
                                std::optional<bool> favorite,
                                const std::optional<Json::Value> &tags,
                                const std::optional<std::string> &version_name,
                                const std::optional<std::string> &version_note)
{
    auto doc = get(owner_id, id);
    pqxx::params params;
    std::string set = "updated_at=now()";
    int index = 0;
    auto add = [&](const std::string &fragment) {
        params.append(fragment);
        (void)index;
    };
    if (name)
    {
        auto clean = sanitize_filename(*name);
        if (clean.empty())
            throw ApiError(400, "invalid_name", "Invalid document name");
        set += ", name=$" + std::to_string(++index);
        add(clean);
    }
    if (folder_id)
    {
        if (!folder_id->empty())
        {
            auto rows = db_.query(
                "SELECT 1 FROM folders WHERE id=$1 AND owner_id=$2",
                pqxx::params{*folder_id, owner_id});
            if (rows.empty())
                throw ApiError(404, "folder_missing", "Folder not found");
        }
        set += ", folder_id=NULLIF($" + std::to_string(++index) + ",'')::uuid";
        add(*folder_id);
    }
    if (favorite)
    {
        set += ", is_favorite=$" + std::to_string(++index);
        params.append(*favorite);
    }
    if (tags)
    {
        auto normalized = normalize_tags(*tags);
        set += ", tags=ARRAY(SELECT jsonb_array_elements_text($" +
               std::to_string(++index) + "::jsonb))";
        add(tags_to_sql(normalized));
    }
    if (version_name)
    {
        auto clean = trim(*version_name);
        if (clean.size() > 200)
            throw ApiError(400, "invalid_version_name",
                           "Version name is too long");
        set += ", version_name=$" + std::to_string(++index);
        add(clean);
    }
    if (version_note)
    {
        auto clean = trim(*version_note);
        if (clean.size() > 2000)
            throw ApiError(400, "invalid_version_note",
                           "Version note is too long");
        set += ", version_note=$" + std::to_string(++index);
        add(clean);
    }
    params.append(id);
    int id_index = ++index;
    params.append(owner_id);
    int owner_index = ++index;
    db_.execute("UPDATE documents SET " + set + " WHERE id=$" +
                    std::to_string(id_index) + " AND owner_id=$" +
                    std::to_string(owner_index),
                params);
    (void)doc;
}

void Documents::set_analysis(const std::string &id,
                             const std::string &analysis_json, int page_count,
                             const std::string &thumb_key,
                             const std::string &status, const std::string &error)
{
    db_.execute(
        "UPDATE documents SET analysis=$1::jsonb, page_count=$2, "
        "thumb_key=COALESCE(NULLIF($3,''), thumb_key), status=$4, error=NULLIF($5,''), "
        "updated_at=now() WHERE id=$6",
        pqxx::params{analysis_json, std::to_string(page_count), thumb_key,
                     status, error, id});
}

void Documents::mark_error(const std::string &id, const std::string &message)
{
    db_.execute(
        "UPDATE documents SET status='error', error=$1, updated_at=now() WHERE id=$2",
        pqxx::params{printable_error(message), id});
}

void Documents::remove_row_and_files(const Document &doc)
{
    storage_.remove_key(doc.storage_key);
    if (!doc.thumb_key.empty())
        storage_.remove_key(doc.thumb_key);
}

void Documents::delete_account(const std::string &owner_id)
{
    const auto files = db_.run([&](pqxx::work &tx) {
        // Account deletion and job publication serialize on the same user row.
        // Lock the administrators in a consistent order before checking their count.
        const auto administrators = tx.exec(
            "SELECT id::text FROM users WHERE role='admin' AND status='active' ORDER BY id FOR UPDATE");
        const auto account = tx.exec(
            "SELECT id FROM users WHERE id=$1 FOR UPDATE", pqxx::params{owner_id});
        if (account.empty())
            throw ApiError(404, "user_missing", "Account not found");
        if (administrators.size() == 1 && administrators[0][0].as<std::string>() == owner_id)
            throw ApiError(409, "last_admin", "At least one active administrator is required");
        auto file_keys = tx.exec(
            "SELECT storage_key, COALESCE(thumb_key,'') FROM documents WHERE owner_id=$1",
            pqxx::params{owner_id});
        tx.exec("DELETE FROM users WHERE id=$1", pqxx::params{owner_id});
        return file_keys;
    });
    for (const auto &row : files)
    {
        storage_.remove_key(row[0].as<std::string>());
        storage_.remove_key(row[1].as<std::string>());
    }
}

void Documents::trash(const std::string &owner_id, const std::string &id)
{
    get(owner_id, id);
    auto changed = db_.execute(
        "UPDATE documents SET trashed_at=now(), updated_at=now() "
        "WHERE id=$1 AND owner_id=$2 AND trashed_at IS NULL",
        pqxx::params{id, owner_id});
    if (changed == 0)
        throw ApiError(404, "document_missing", "Document not found");
}

void Documents::restore(const std::string &owner_id, const std::string &id)
{
    get(owner_id, id);
    auto changed = db_.execute(
        "UPDATE documents SET trashed_at=NULL, updated_at=now() "
        "WHERE id=$1 AND owner_id=$2 AND trashed_at IS NOT NULL",
        pqxx::params{id, owner_id});
    if (changed == 0)
        throw ApiError(404, "document_missing", "Document not found");
}

void Documents::purge(const std::string &owner_id, const std::string &id)
{
    if (!is_uuid(id))
        throw ApiError(404, "document_missing", "Document not found");
    const auto rows = db_.query(
        "DELETE FROM documents WHERE id=$1 AND owner_id=$2 AND trashed_at IS NOT NULL "
        "RETURNING storage_key, thumb_key", pqxx::params{id, owner_id});
    if (rows.empty())
    {
        get(owner_id, id);
        throw ApiError(409, "trash_required", "Move the document to trash before deleting it permanently");
    }
    storage_.remove_key(rows.front()["storage_key"]);
    storage_.remove_key(rows.front()["thumb_key"]);
}

void Documents::empty_trash(const std::string &owner_id, int limit)
{
    auto rows = db_.query(
        "DELETE FROM documents WHERE owner_id=$1 AND trashed_at IS NOT NULL AND id IN "
        "(SELECT id FROM documents WHERE owner_id=$1 AND trashed_at IS NOT NULL "
        "ORDER BY trashed_at LIMIT $2) RETURNING storage_key, thumb_key",
        pqxx::params{owner_id, std::clamp(limit, 1, 2000)});
    for (const auto &row : rows)
    {
        storage_.remove_key(row["storage_key"]);
        storage_.remove_key(row["thumb_key"]);
    }
}

void Documents::cleanup_expired(int limit)
{
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM documents WHERE expires_at IS NOT NULL AND expires_at < now() "
            "ORDER BY expires_at LIMIT $1",
        pqxx::params{std::to_string(limit)});
    for (const auto &row : rows)
    {
        auto doc = from_row(row);
        try
        {
            db_.execute("DELETE FROM documents WHERE id=$1", pqxx::params{doc.id});
            remove_row_and_files(doc);
        }
        catch (const std::exception &e)
        {
            LOG_WARN << "expired document cleanup failed for " << doc.id;
        }
    }
    auto keep_versions = settings_.get_int("version_retention_count", 50);
    if (keep_versions > 0)
    {
        db_.execute(
            "WITH ranked AS ("
            " SELECT id, row_number() OVER ("
            "   PARTITION BY owner_id, version_group_id "
            "   ORDER BY version_number DESC) AS rn "
            " FROM documents WHERE trashed_at IS NULL"
            ") UPDATE documents SET trashed_at=now(), updated_at=now() "
            "WHERE id IN (SELECT id FROM ranked WHERE rn > $1::int)",
            pqxx::params{std::to_string(
                std::clamp(static_cast<int>(keep_versions), 1, 500))});
    }
    auto retention = settings_.get_int("trash_retention_days", 30);
    auto trash_rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM documents WHERE trashed_at IS NOT NULL AND trashed_at < "
            "now() - ($1 || ' days')::interval ORDER BY trashed_at LIMIT $2::int",
        pqxx::params{std::to_string(std::max(1, static_cast<int>(retention))),
                     std::to_string(limit)});
    for (const auto &row : trash_rows)
    {
        auto doc = from_row(row);
        try
        {
            db_.execute("DELETE FROM documents WHERE id=$1", pqxx::params{doc.id});
            remove_row_and_files(doc);
        }
        catch (const std::exception &)
        {
            LOG_WARN << "trash cleanup failed for " << doc.id;
        }
    }
}

long long Documents::usage(const std::string &owner_id) const
{
    auto rows = db_.query(
        "SELECT COALESCE(sum(size_bytes),0)::text AS used FROM documents WHERE owner_id=$1",
        pqxx::params{owner_id});
    return rows.empty() ? 0 : rows[0].as_i64("used");
}

long long Documents::count(const std::string &owner_id) const
{
    auto rows = db_.query(
        "SELECT count(*)::text AS n FROM documents WHERE owner_id=$1",
        pqxx::params{owner_id});
    return rows.empty() ? 0 : rows[0].as_i64("n");
}

Json::Value Documents::to_json(const Document &doc, bool include_analysis) const
{
    Json::Value out(Json::objectValue);
    out["id"] = doc.id;
    out["name"] = doc.name;
    out["mime"] = doc.mime;
    out["size_bytes"] = Json::Value::Int64(doc.size_bytes);
    out["kind"] = doc.kind;
    out["parent_id"] = doc.parent_id;
    out["version_group_id"] = doc.version_group_id;
    out["version_number"] = doc.version_number;
    out["version_name"] = doc.version_name;
    out["version_note"] = doc.version_note;
    out["version_operation"] = doc.version_operation;
    out["folder_id"] = doc.folder_id;
    out["page_count"] = doc.page_count;
    out["status"] = doc.status;
    out["error"] = doc.error;
    out["is_favorite"] = doc.is_favorite;
    out["temporary"] = doc.temporary;
    out["is_trashed"] = !doc.trashed_at.empty();
    out["trashed_at"] = doc.trashed_at;
    out["source_job_id"] = doc.source_job_id;
    out["expires_at"] = doc.expires_at;
    out["created_at"] = doc.created_at;
    out["updated_at"] = doc.updated_at;
    out["has_thumb"] = !doc.thumb_key.empty();
    out["download_url"] = "/api/v1/documents/" + doc.id + "/file";
    if (!doc.thumb_key.empty())
        out["thumb_url"] = "/api/v1/documents/" + doc.id + "/thumb";
    try
    {
        out["tags"] = json_parse(doc.tags_json);
    }
    catch (...)
    {
        out["tags"] = Json::Value(Json::arrayValue);
    }
    if (include_analysis)
    {
        try
        {
            out["analysis"] = json_parse(doc.analysis_json);
        }
        catch (...)
        {
            out["analysis"] = Json::Value(Json::objectValue);
        }
    }
    return out;
}

std::vector<std::string> Documents::normalize_tags(const Json::Value &tags)
{
    if (!tags.isArray())
        throw ApiError(400, "invalid_tags", "Tags must be an array of strings");
    std::vector<std::string> out;
    std::set<std::string> seen;
    for (const auto &item : tags)
    {
        if (!item.isString())
            continue;
        auto value = trim(item.asString());
        if (value.empty())
            continue;
        if (value.size() > 32)
            value.resize(32);
        std::string clean;
        for (char c : value)
            if (static_cast<unsigned char>(c) >= 0x20)
                clean.push_back(c);
        if (clean.empty())
            continue;
        auto fingerprint = lower(clean);
        if (seen.insert(fingerprint).second)
            out.push_back(clean);
        if (out.size() >= 20)
            break;
    }
    return out;
}

}  // namespace df
