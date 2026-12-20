#include "core/workflows.h"

#include <algorithm>

#include "core/json.h"
#include "core/util.h"
#include "core/workflow_spec.h"

namespace df {
namespace {

constexpr const char *kColumns =
    "id, owner_id, name, description, steps::text AS steps_json, "
    "to_char(created_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
    "to_char(updated_at AT TIME ZONE 'UTC','YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS updated_at";

Workflow from_row(const Row &row)
{
    Workflow workflow;
    workflow.id = row["id"];
    workflow.owner_id = row["owner_id"];
    workflow.name = row["name"];
    workflow.description = row["description"];
    workflow.steps_json = row["steps_json"].empty() ? "[]" : row["steps_json"];
    workflow.created_at = row["created_at"];
    workflow.updated_at = row["updated_at"];
    return workflow;
}

}  // namespace

std::string Workflows::clean_name(const std::string &name)
{
    auto clean = trim(name);
    if (clean.empty())
        throw ApiError(400, "invalid_name", "Workflow name is required");
    if (clean.size() > 120)
        throw ApiError(400, "invalid_name", "Workflow name is too long");
    return clean;
}

std::string Workflows::clean_description(const std::string &description)
{
    auto clean = trim(description);
    if (clean.size() > 2000)
        throw ApiError(400, "invalid_description",
                       "Workflow description is too long");
    return clean;
}

Workflow Workflows::create(const std::string &owner_id,
                           const std::string &name,
                           const std::string &description,
                           const Json::Value &steps, int max_workflows,
                           int max_steps)
{
    auto count = db_.query_one(
        "SELECT count(*)::text AS n FROM workflows WHERE owner_id=$1",
        pqxx::params{owner_id});
    if (count.as_i64("n") >= std::max(1, max_workflows))
        throw ApiError(429, "workflow_limit",
                       "The workflow limit for this account has been reached");
    // Structural validation. Run-time validation repeats this with the actual
    // number of selected documents.
    parse_workflow(steps, 20, max_steps);
    auto id = uuid4();
    auto steps_text = json_dump(steps);
    db_.execute(
        "INSERT INTO workflows(id, owner_id, name, description, steps) "
        "VALUES ($1,$2,$3,$4,$5::jsonb)",
        pqxx::params{id, owner_id, clean_name(name), clean_description(description),
                     steps_text});
    return get(owner_id, id);
}

Workflow Workflows::get(const std::string &owner_id,
                        const std::string &id) const
{
    if (!is_uuid(id))
        throw ApiError(404, "workflow_missing", "Workflow not found");
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM workflows WHERE id=$1 AND owner_id=$2",
        pqxx::params{id, owner_id});
    if (rows.empty())
        throw ApiError(404, "workflow_missing", "Workflow not found");
    return from_row(rows[0]);
}

std::vector<Workflow> Workflows::list(const std::string &owner_id) const
{
    auto rows = db_.query(
        std::string("SELECT ") + kColumns +
            " FROM workflows WHERE owner_id=$1 ORDER BY updated_at DESC LIMIT 100",
        pqxx::params{owner_id});
    std::vector<Workflow> out;
    out.reserve(rows.size());
    for (const auto &row : rows)
        out.push_back(from_row(row));
    return out;
}

Workflow Workflows::update(const std::string &owner_id, const std::string &id,
                           const std::optional<std::string> &name,
                           const std::optional<std::string> &description,
                           const std::optional<Json::Value> &steps,
                           int max_steps)
{
    auto workflow = get(owner_id, id);
    pqxx::params params;
    std::string set = "updated_at=now()";
    int index = 0;
    if (name)
    {
        set += ", name=$" + std::to_string(++index);
        params.append(clean_name(*name));
    }
    if (description)
    {
        set += ", description=$" + std::to_string(++index);
        params.append(clean_description(*description));
    }
    if (steps)
    {
        parse_workflow(*steps, 20, max_steps);
        set += ", steps=$" + std::to_string(++index) + "::jsonb";
        params.append(json_dump(*steps));
    }
    params.append(id);
    int id_index = ++index;
    int owner_index = ++index;
    set += " WHERE id=$" + std::to_string(id_index) + " AND owner_id=$" +
           std::to_string(owner_index);
    params.append(owner_id);
    db_.execute("UPDATE workflows SET " + set, params);
    return get(owner_id, id);
}

Workflow Workflows::duplicate(const std::string &owner_id,
                              const std::string &id, int max_workflows,
                              int max_steps)
{
    auto source = get(owner_id, id);
    auto count = db_.query_one(
        "SELECT count(*)::text AS n FROM workflows WHERE owner_id=$1",
        pqxx::params{owner_id});
    if (count.as_i64("n") >= std::max(1, max_workflows))
        throw ApiError(429, "workflow_limit",
                       "The workflow limit for this account has been reached");
    auto steps = json_parse(source.steps_json);
    parse_workflow(steps, 20, max_steps);
    auto copy_id = uuid4();
    auto name = utf8_prefix(source.name, 110) + " copy";
    db_.execute(
        "INSERT INTO workflows(id, owner_id, name, description, steps) "
        "VALUES ($1,$2,$3,$4,$5::jsonb)",
        pqxx::params{copy_id, owner_id, name, source.description,
                     source.steps_json});
    return get(owner_id, copy_id);
}

void Workflows::remove(const std::string &owner_id, const std::string &id)
{
    get(owner_id, id);
    db_.execute("DELETE FROM workflows WHERE id=$1 AND owner_id=$2",
                pqxx::params{id, owner_id});
}

Json::Value Workflows::to_json(const Workflow &workflow) const
{
    Json::Value out(Json::objectValue);
    out["id"] = workflow.id;
    out["name"] = workflow.name;
    out["description"] = workflow.description;
    try
    {
        out["steps"] = json_parse(workflow.steps_json);
    }
    catch (...)
    {
        out["steps"] = Json::Value(Json::arrayValue);
    }
    out["created_at"] = workflow.created_at;
    out["updated_at"] = workflow.updated_at;
    return out;
}

}  // namespace df
