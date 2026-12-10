#include "core/config.h"

#include <cstdlib>
#include <stdexcept>

#include "core/util.h"

namespace df {
namespace {

std::string env(const char *name, const std::string &fallback = {})
{
    const char *value = std::getenv(name);
    return value ? std::string(value) : fallback;
}

int env_int(const char *name, int fallback)
{
    auto value = env(name);
    if (value.empty())
        return fallback;
    try
    {
        int parsed = std::stoi(value);
        if (parsed <= 0)
            throw std::invalid_argument("non-positive");
        return parsed;
    }
    catch (...)
    {
        throw std::runtime_error(std::string("invalid integer for ") + name);
    }
}

bool env_bool(const char *name, bool fallback)
{
    auto value = lower(trim(env(name)));
    if (value.empty())
        return fallback;
    if (value == "1" || value == "true" || value == "yes" || value == "on")
        return true;
    if (value == "0" || value == "false" || value == "no" || value == "off")
        return false;
    throw std::runtime_error(std::string("invalid boolean for ") + name);
}

std::string conninfo_quote(const std::string &value)
{
    std::string out = "'";
    for (char c : value)
    {
        if (c == '\\' || c == '\'')
            out.push_back('\\');
        out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

}  // namespace

Config Config::load()
{
    Config cfg;
    cfg.environment = lower(env("DOCFORGE_ENV", "production"));
    cfg.development = cfg.environment != "production";
    cfg.bind_addr = env("DOCFORGE_BIND", "127.0.0.1");
    cfg.port = env_int("DOCFORGE_PORT", 18100);
    cfg.io_threads = env_int("DOCFORGE_IO_THREADS", 4);

    cfg.db_host = env("DOCFORGE_DB_HOST", "/var/run/postgresql");
    cfg.db_port = env_int("DOCFORGE_DB_PORT", 5432);
    cfg.db_name = env("DOCFORGE_DB_NAME", "docforge");
    cfg.db_user = env("DOCFORGE_DB_USER", "docforge_app");
    cfg.db_password = env("DOCFORGE_DB_PASSWORD");
    cfg.api_db_connections = env_int("DOCFORGE_DB_CONNECTIONS", 6);
    cfg.worker_db_connections = env_int("DOCFORGE_WORKER_DB_CONNECTIONS", 3);

    cfg.storage_root = env("DOCFORGE_STORAGE_ROOT", "/var/lib/docforge");
    cfg.temp_root = env("DOCFORGE_TEMP_ROOT", cfg.storage_root + "/tmp");
    cfg.helpers_dir = env("DOCFORGE_HELPERS_DIR", "/opt/docforge/helpers");
    cfg.python_bin = env("DOCFORGE_PYTHON", "/usr/bin/python3");

    cfg.public_base_url = env("DOCFORGE_PUBLIC_URL", "https://docforge.micutu.com");
    while (!cfg.public_base_url.empty() &&
           cfg.public_base_url.back() == '/')
        cfg.public_base_url.pop_back();
    cfg.secure_cookies = env_bool("DOCFORGE_SECURE_COOKIES", true);

    cfg.session_secret = env("DOCFORGE_SESSION_SECRET");
    auto key = env("DOCFORGE_ENCRYPTION_KEY");
    if (!key.empty())
    {
        auto decoded = base64_decode(key);
        if (decoded && decoded->size() == 32)
            cfg.encryption_key = *decoded;
        else if (key.size() == 32)
            cfg.encryption_key = key;
    }

    cfg.resend_api_key = env("DOCFORGE_RESEND_API_KEY");
    cfg.mail_from = env("DOCFORGE_MAIL_FROM", "DocForge <no-reply@micutu.com>");

    cfg.worker_concurrency = env_int("DOCFORGE_WORKER_CONCURRENCY", 2);
    cfg.worker_id = env("DOCFORGE_WORKER_ID", uuid4());
    cfg.job_timeout_seconds = env_int("DOCFORGE_JOB_TIMEOUT", 300);

    cfg.bootstrap_admin_email = lower(trim(env("DOCFORGE_BOOTSTRAP_ADMIN_EMAIL")));
    cfg.bootstrap_admin_password = env("DOCFORGE_BOOTSTRAP_ADMIN_PASSWORD");
    return cfg;
}

void Config::validate(bool for_worker) const
{
    if (db_name.empty() || db_user.empty())
        throw std::runtime_error("database name/user must be configured");
    if (db_password.empty() && db_host.find('/') == std::string::npos)
        throw std::runtime_error("DOCFORGE_DB_PASSWORD is required");
    if (storage_root.empty())
        throw std::runtime_error("storage root must be configured");
    if (session_secret.size() < 32)
        throw std::runtime_error("DOCFORGE_SESSION_SECRET must be at least 32 chars");
    if (encryption_key.size() != 32)
        throw std::runtime_error(
            "DOCFORGE_ENCRYPTION_KEY must be 32 raw bytes or base64 for 32 bytes");
    if (!for_worker && (port < 1024 || port > 65535))
        throw std::runtime_error("invalid API port");
    if (public_base_url.find("https://") != 0 && !development)
        throw std::runtime_error("public URL must use https in production");
    if (worker_concurrency < 1 || worker_concurrency > 8)
        throw std::runtime_error("worker concurrency must be between 1 and 8");
}

std::string Config::db_conninfo(const std::string &application_name) const
{
    std::string out;
    out += "host=" + conninfo_quote(db_host);
    out += " port=" + std::to_string(db_port);
    out += " dbname=" + conninfo_quote(db_name);
    out += " user=" + conninfo_quote(db_user);
    if (!db_password.empty())
        out += " password=" + conninfo_quote(db_password);
    out += " application_name=" + conninfo_quote(application_name);
    out += " connect_timeout=5";
    return out;
}

}  // namespace df
