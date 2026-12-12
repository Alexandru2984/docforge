#include "core/settings.h"

#include "core/util.h"

namespace df {

Json::Value Settings::get_json(const std::string &key,
                               const Json::Value &fallback) const
{
    auto rows = db_.query("SELECT value::text AS value FROM settings WHERE key=$1",
                          pqxx::params{key});
    if (rows.empty() || rows[0]["value"].empty())
        return fallback;
    try
    {
        return json_parse(rows[0]["value"]);
    }
    catch (...)
    {
        return fallback;
    }
}

std::string Settings::get_string(const std::string &key,
                                 const std::string &fallback) const
{
    auto value = get_json(key);
    return value.isString() ? value.asString() : fallback;
}

long long Settings::get_int(const std::string &key, long long fallback) const
{
    auto value = get_json(key);
    if (value.isInt64())
        return value.asInt64();
    if (value.isUInt64())
        return static_cast<long long>(value.asUInt64());
    if (value.isDouble())
        return static_cast<long long>(value.asDouble());
    if (value.isString())
    {
        try
        {
            return std::stoll(value.asString());
        }
        catch (...)
        {
            return fallback;
        }
    }
    return fallback;
}

bool Settings::get_bool(const std::string &key, bool fallback) const
{
    auto value = get_json(key);
    return value.isBool() ? value.asBool() : fallback;
}

void Settings::set(const Json::Value &values)
{
    db_.run([&](pqxx::work &tx) {
        for (const auto &key : values.getMemberNames())
            tx.exec(
                "INSERT INTO settings(key, value, updated_at) VALUES ($1, $2::jsonb, now()) "
                "ON CONFLICT (key) DO UPDATE SET value=EXCLUDED.value, updated_at=now()",
                pqxx::params{key, json_dump(values[key])});
    });
}

Json::Value Settings::all() const
{
    auto rows = db_.query("SELECT key, value::text AS value FROM settings ORDER BY key");
    Json::Value out(Json::objectValue);
    for (const auto &row : rows)
    {
        try
        {
            out[row["key"]] = json_parse(row["value"]);
        }
        catch (...)
        {
            out[row["key"]] = Json::Value();
        }
    }
    return out;
}

Json::Value Settings::public_view() const
{
    Json::Value out(Json::objectValue);
    out["registration_mode"] =
        get_json("registration_mode", Json::Value("invite"));
    out["require_email_verification"] =
        get_json("require_email_verification", Json::Value(false));
    out["max_upload_bytes"] =
        get_json("max_upload_bytes", Json::Value(104857600));
    out["user_quota_bytes"] =
        get_json("user_quota_bytes", Json::Value::Int64(2147483648LL));
    out["max_pages"] = get_json("max_pages", Json::Value(2000));
    out["features"] = get_json("features", Json::Value(Json::objectValue));
    return out;
}

}  // namespace df
