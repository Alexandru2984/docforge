#pragma once

#include <optional>
#include <string>
#include <vector>

#include <json/json.h>

#include "core/db.h"

namespace df {

struct Draft
{
    std::string id;
    std::string owner_id;
    std::string document_id;
    std::string document_name;
    std::string name;
    std::string payload_json{"{}"};
    int page_count{0};
    int version{1};
    std::string created_at;
    std::string updated_at;
};

class Drafts
{
  public:
    explicit Drafts(Db &db) : db_(db) {}

    Draft create(const std::string &owner_id, const std::string &document_id,
                 const std::string &name, const Json::Value &payload,
                 int page_count, int max_drafts);
    Draft get(const std::string &owner_id, const std::string &id) const;
    std::vector<Draft> list(const std::string &owner_id,
                            const std::string &document_id = {}) const;
    Draft update(const std::string &owner_id, const std::string &id,
                 const std::optional<std::string> &name,
                 const std::optional<Json::Value> &payload,
                 std::optional<int> page_count, int expected_version);
    Draft duplicate(const std::string &owner_id, const std::string &id,
                    int max_drafts);
    void remove(const std::string &owner_id, const std::string &id);
    long long payload_bytes(const std::string &owner_id) const;

    Json::Value to_json(const Draft &draft, bool include_payload = false) const;

  private:
    Db &db_;
};

}  // namespace df
