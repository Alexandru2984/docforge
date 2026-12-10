#pragma once

#include <string>

namespace df {

struct Config
{
    std::string environment{"production"};
    bool development{false};
    std::string bind_addr{"127.0.0.1"};
    int port{18100};
    int io_threads{4};

    std::string db_host{"/var/run/postgresql"};
    int db_port{5432};
    std::string db_name{"docforge"};
    std::string db_user{"docforge_app"};
    std::string db_password;
    int api_db_connections{6};
    int worker_db_connections{3};

    std::string storage_root{"/var/lib/docforge"};
    std::string temp_root{"/var/lib/docforge/tmp"};
    std::string helpers_dir{"/opt/docforge/helpers"};
    std::string python_bin{"/usr/bin/python3"};

    std::string public_base_url{"https://docforge.micutu.com"};
    bool secure_cookies{true};

    std::string session_secret;
    std::string encryption_key;  // 32 raw bytes
    std::string resend_api_key;
    std::string mail_from{"DocForge <no-reply@micutu.com>"};

    int worker_concurrency{2};
    std::string worker_id;
    int job_timeout_seconds{300};

    std::string bootstrap_admin_email;
    std::string bootstrap_admin_password;

    static Config load();
    void validate(bool for_worker) const;
    std::string db_conninfo(const std::string &application_name) const;
    bool mail_enabled() const { return !resend_api_key.empty(); }
};

}  // namespace df
