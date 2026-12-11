#pragma once

#include <optional>
#include <string>
#include <vector>

#include <json/json.h>

#include "core/db.h"

namespace df {

struct Workflow
{
    std::string id;
    std::string owner_id;
    std::string name;
    std::string description;
    std::string steps_json{"[]"};
    std::string created_at;
    std::string updated_at;
};

class Workflows
{
  public:
    explicit Workflows(Db &db) : db_(db) {}

    Workflow create(const std::string &owner_id, const std::string &name,
                    const std::string &description, const Json::Value &steps,
                    int max_workflows, int max_steps = 10);
    Workflow get(const std::string &owner_id, const std::string &id) const;
    std::vector<Workflow> list(const std::string &owner_id) const;
    Workflow update(const std::string &owner_id, const std::string &id,
                    const std::optional<std::string> &name,
                    const std::optional<std::string> &description,
                    const std::optional<Json::Value> &steps, int max_steps = 10);
    Workflow duplicate(const std::string &owner_id, const std::string &id,
                       int max_workflows, int max_steps = 10);
    void remove(const std::string &owner_id, const std::string &id);

    Json::Value to_json(const Workflow &workflow) const;

  private:
    static std::string clean_name(const std::string &name);
    static std::string clean_description(const std::string &description);
    Db &db_;
};

}  // namespace df
