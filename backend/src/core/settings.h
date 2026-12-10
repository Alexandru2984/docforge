#pragma once

#include <string>

#include <json/json.h>

#include "core/db.h"

namespace df {

class Settings
{
  public:
    explicit Settings(Db &db) : db_(db) {}

    Json::Value get_json(const std::string &key,
                         const Json::Value &fallback = Json::Value()) const;
    std::string get_string(const std::string &key,
                           const std::string &fallback = {}) const;
    long long get_int(const std::string &key, long long fallback) const;
    bool get_bool(const std::string &key, bool fallback) const;
    void set(const std::string &key, const Json::Value &value);
    Json::Value all() const;
    Json::Value public_view() const;

  private:
    Db &db_;
};

}  // namespace df
