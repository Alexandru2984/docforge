#include "core/drafts.h"

#include <algorithm>

#include "core/util.h"

namespace df {
namespace {

constexpr const char *kColumns =
    "d.id::text AS id, d.owner_id::text AS owner_id, d.document_id::text AS document_id, "
    "doc.name AS document_name, d.name, d.payload::text AS payload_json, "
    "d.page_count::text AS page_count, d.version::text AS version, "
    "to_char(d.created_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
    "to_char(d.updated_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS updated_at";

Draft from_row(const Row &row)
{
    Draft draft;
    draft.id = row["id"];
    draft.owner_id = row["owner_id"];
    draft.document_id = row["document_id"];
    draft.document_name = row["document_name"];
    draft.name = row["name"];
    draft.payload_json = row["payload_json"].empty() ? "{}" : row["payload_json"];
    draft.page_count = static_cast<int>(row.as_i64("page_count"));
    draft.version = static_cast<int>(row.as_i64("version"));
    draft.created_at = row["created_at"];
    draft.updated_at = row["updated_at"];
    return draft;
}

std::string draft_name(const std::string &name, const std::string &fallback)
{
    auto value = sanitize_label(name, 120);
    if (value.empty())
        value = sanitize_label(fallback, 120);
    if (value.empty())
        value = "Draft";
    return value;
}

}  // namespace

Draft Drafts::create(const std::string &owner_id,
                     const std::string &document_id, const std::string &name,
                     const Json::Value &payload, int page_count, int max_drafts)
{
    if (!is_uuid(document_id))
        throw ApiError(404, "document_missing", "Document not found");
    auto document = db_.query(
        "SELECT name FROM documents WHERE id=$1 AND owner_id=$2",
        pqxx::params{document_id, owner_id});
    if (document.empty())
        throw ApiError(404, "document_missing", "Document not found");
    auto count = db_.query(
        "SELECT count(*)::text AS n FROM editor_drafts WHERE owner_id=$1",
        pqxx::params{owner_id});
    if (!count.empty() && count[0].as_i64("n") >= max_drafts)
        throw ApiError(409, "draft_limit",
                       "You have reached the maximum number of editable drafts");
    auto id = uuid4();
    db_.execute(
        "INSERT INTO editor_drafts(id, owner_id, document_id, name, payload, "
        "page_count) VALUES ($1,$2,$3,$4,$5::jsonb,$6)",
        pqxx::params{id, owner_id, document_id,
                     draft_name(name, document[0]["name"] + " draft"),
                     json_dump(payload),
                     std::to_string(std::clamp(page_count, 1, 5000))});
    return get(owner_id, id);
}

Draft Drafts::get(const std::string &owner_id, const std::string &id) const
{
    if (!is_uuid(id))
        throw ApiError(404, "draft_missing", "Draft not found");
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM editor_drafts d JOIN documents doc ON doc.id=d.document_id "
            "WHERE d.id=$1 AND d.owner_id=$2",
        pqxx::params{id, owner_id});
    if (rows.empty())
        throw ApiError(404, "draft_missing", "Draft not found");
    return from_row(rows[0]);
}

std::vector<Draft> Drafts::list(const std::string &owner_id,
                                const std::string &document_id) const
{
    pqxx::params params;
    std::string where = "d.owner_id=$1";
    params.append(owner_id);
    if (!document_id.empty())
    {
        where += " AND d.document_id=$2";
        params.append(document_id);
    }
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM editor_drafts d JOIN documents doc ON doc.id=d.document_id "
            "WHERE " +
            where + " ORDER BY d.updated_at DESC LIMIT 100",
        params);
    std::vector<Draft> drafts;
    for (const auto &row : rows)
        drafts.push_back(from_row(row));
    return drafts;
}

Draft Drafts::update(const std::string &owner_id, const std::string &id,
                     const std::optional<std::string> &name,
                     const std::optional<Json::Value> &payload,
                     std::optional<int> page_count, int expected_version)
{
    auto current = get(owner_id, id);
    auto next_name = name ? draft_name(*name, current.name) : current.name;
    auto next_payload = payload ? json_dump(*payload) : current.payload_json;
    int next_pages = page_count ? std::clamp(*page_count, 1, 5000)
                                : current.page_count;
    auto rows = db_.query(
        "UPDATE editor_drafts SET name=$3, payload=$4::jsonb, page_count=$5, "
        "version=version+1, updated_at=now() WHERE id=$1 AND owner_id=$2 "
        "AND version=$6 RETURNING version::text AS version",
        pqxx::params{id, owner_id, next_name, next_payload,
                     std::to_string(next_pages),
                     std::to_string(expected_version)});
    if (rows.empty())
        throw ApiError(409, "draft_conflict",
                       "The draft was changed in another tab. Reload it before saving.");
    return get(owner_id, id);
}

Draft Drafts::duplicate(const std::string &owner_id, const std::string &id,
                        int max_drafts)
{
    auto source = get(owner_id, id);
    auto count = db_.query(
        "SELECT count(*)::text AS n FROM editor_drafts WHERE owner_id=$1",
        pqxx::params{owner_id});
    if (!count.empty() && count[0].as_i64("n") >= max_drafts)
        throw ApiError(409, "draft_limit",
                       "You have reached the maximum number of editable drafts");
    auto new_id = uuid4();
    db_.execute(
        "INSERT INTO editor_drafts(id, owner_id, document_id, name, payload, "
        "page_count) VALUES ($1,$2,$3,$4,$5::jsonb,$6)",
        pqxx::params{new_id, owner_id, source.document_id,
                     draft_name(source.name + " copy", source.name),
                     source.payload_json, std::to_string(source.page_count)});
    return get(owner_id, new_id);
}

void Drafts::remove(const std::string &owner_id, const std::string &id)
{
    if (!is_uuid(id))
        throw ApiError(404, "draft_missing", "Draft not found");
    auto changed = db_.execute(
        "DELETE FROM editor_drafts WHERE id=$1 AND owner_id=$2",
        pqxx::params{id, owner_id});
    if (changed == 0)
        throw ApiError(404, "draft_missing", "Draft not found");
}

long long Drafts::payload_bytes(const std::string &owner_id) const
{
    auto rows = db_.query(
        "SELECT COALESCE(sum(octet_length(payload::text)),0)::text AS bytes "
        "FROM editor_drafts WHERE owner_id=$1",
        pqxx::params{owner_id});
    return rows.empty() ? 0 : rows[0].as_i64("bytes");
}

Json::Value Drafts::to_json(const Draft &draft, bool include_payload) const
{
    Json::Value out(Json::objectValue);
    out["id"] = draft.id;
    out["document_id"] = draft.document_id;
    out["document_name"] = draft.document_name;
    out["name"] = draft.name;
    out["page_count"] = draft.page_count;
    out["version"] = draft.version;
    out["created_at"] = draft.created_at;
    out["updated_at"] = draft.updated_at;
    out["payload_bytes"] = static_cast<Json::Int64>(
        static_cast<long long>(draft.payload_json.size()));
    if (include_payload)
    {
        try
        {
            out["payload"] = json_parse(draft.payload_json);
        }
        catch (...)
        {
            out["payload"] = Json::Value(Json::objectValue);
        }
    }
    return out;
}

}  // namespace df
