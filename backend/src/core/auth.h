#pragma once

#include <optional>
#include <string>

#include <drogon/drogon.h>
#include <json/json.h>

#include "core/config.h"
#include "core/db.h"
#include "core/otp.h"
#include "core/settings.h"

namespace df {

struct User
{
    std::string id;
    std::string email;
    std::string display_name;
    std::string role{"user"};
    std::string status{"active"};
    bool email_verified{false};
    bool totp_enabled{false};
    long long storage_quota_bytes{2147483648LL};
};

struct AuthContext
{
    User user;
    std::string session_id;
    std::string session_token;
    std::string api_token_id;
    std::vector<std::string> scopes;
    std::string ip;
    bool via_bearer{false};
    bool mfa_pending{false};
};

struct NewSession
{
    std::string id;
    std::string token;
    std::string csrf;
};

class Auth
{
  public:
    Auth(const Config &config, Db &db, Settings &settings);

    static bool valid_email(const std::string &email);
    static std::string password_error(const std::string &password,
                                      const std::string &email = {});

    std::string hash_password(const std::string &password) const;
    bool verify_password(const std::string &password,
                         const std::string &encoded) const;

    NewSession create_session(const std::string &user_id, const std::string &ip,
                              const std::string &user_agent, bool mfa_pending);
    std::string csrf_for_session(const std::string &session_id) const;
    void attach_session_cookie(drogon::HttpResponsePtr resp,
                               const std::string &token,
                               int max_age_seconds = 0) const;
    void clear_session_cookie(drogon::HttpResponsePtr resp) const;

    std::optional<AuthContext> authenticate(const drogon::HttpRequestPtr &req,
                                            drogon::HttpResponsePtr &error,
                                            bool require_csrf,
                                            bool allow_mfa_pending = false);
    std::optional<AuthContext> authenticate_session_only(
        const drogon::HttpRequestPtr &req, drogon::HttpResponsePtr &error,
        bool allow_mfa_pending = false, bool require_csrf = false);

    void revoke_session(const std::string &session_id);
    void revoke_session_by_token(const std::string &token);
    void revoke_all_sessions(const std::string &user_id,
                             const std::string &except_session_id = {});

    User load_user(const std::string &user_id) const;
    Json::Value user_json(const User &user, bool include_settings = true) const;

    std::string create_user(const std::string &email,
                            const std::string &password,
                            const std::string &display_name,
                            const std::string &role, bool verified,
                            long long quota);
    void ensure_bootstrap_admin();

    std::string create_auth_token(const std::string &user_id,
                                  const std::string &kind, int ttl_seconds);
    std::optional<std::string> consume_auth_token(const std::string &kind,
                                                   const std::string &token);

    std::string create_api_token(const std::string &user_id,
                                 const std::string &name,
                                 const std::vector<std::string> &scopes,
                                 std::string *prefix);
    bool has_scope(const AuthContext &ctx, const std::string &scope) const;

    std::string totp_new_secret() const;
    std::string totp_uri(const std::string &email,
                         const std::string &secret) const;
    bool totp_verify(const std::string &secret, const std::string &code,
                     long long now = 0) const;
    // Verifies a code and atomically records its time step so the same code
    // cannot be used twice (RFC 6238 section 5.2).
    bool consume_totp(const std::string &user_id, const std::string &secret,
                      const std::string &code) const;

    // Replaces all recovery codes of a user and returns the new plaintext
    // codes (shown once). Only keyed hashes are stored.
    std::vector<std::string> issue_recovery_codes(pqxx::work &tx,
                                                  const std::string &user_id) const;
    bool consume_recovery_code(const std::string &user_id,
                               const std::string &code) const;
    long long recovery_codes_remaining(const std::string &user_id) const;

    void log_event(const std::string &user_id, const std::string &kind,
                   const std::string &ip, const std::string &user_agent,
                   const Json::Value &detail = Json::Value()) const;

    const Config &config() const { return config_; }

  private:
    const Config &config_;
    Db &db_;
    Settings &settings_;
};

inline constexpr int kMfaPendingTtlSeconds = 600;

}  // namespace df
