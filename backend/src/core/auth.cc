#include "core/auth.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <regex>

#include <argon2.h>
#include <openssl/hmac.h>

#include "core/json.h"
#include "core/util.h"

namespace df {
namespace {

constexpr int kArgonTime = 3;
constexpr int kArgonMemory = 65536;
constexpr int kArgonParallelism = 2;
constexpr int kSessionTtlSeconds = 14 * 24 * 3600;
constexpr long long kBootstrapQuota = 2147483648LL;

const std::vector<std::string> kCommonPasswords = {
    "password1234", "123456789012", "qwertyuiop12", "administrator",
    "letmein12345",  "welcome12345",  "iloveyou1234",  "password123!",
    "docforge1234",  "changeme1234"};

std::string cookie_name(const Config &config)
{
    return config.secure_cookies ? "__Host-df_session" : "df_session";
}

std::string bearer_token(const drogon::HttpRequestPtr &req)
{
    auto header = req->getHeader("authorization");
    if (header.empty())
        return {};
    auto space = header.find(' ');
    if (space == std::string::npos)
        return {};
    auto scheme = lower(header.substr(0, space));
    if (scheme != "bearer")
        return {};
    return trim(header.substr(space + 1));
}

bool safe_method(const drogon::HttpRequestPtr &req)
{
    auto method = req->method();
    return method == drogon::Get || method == drogon::Head ||
           method == drogon::Options;
}

std::string hotp(std::string_view secret, uint64_t counter)
{
    std::string message(8, '\0');
    for (int i = 7; i >= 0; --i)
    {
        message[static_cast<size_t>(i)] = static_cast<char>(counter & 0xFF);
        counter >>= 8;
    }
    // TOTP (RFC 6238) is defined over HMAC-SHA1 for universal compatibility.
    unsigned char sha1[20];
    unsigned int len = 20;
    HMAC(EVP_sha1(), secret.data(), static_cast<int>(secret.size()),
         reinterpret_cast<const unsigned char *>(message.data()), message.size(),
         sha1, &len);
    int offset = sha1[19] & 0x0F;
    uint32_t binary = ((sha1[offset] & 0x7F) << 24) |
                      ((sha1[offset + 1] & 0xFF) << 16) |
                      ((sha1[offset + 2] & 0xFF) << 8) |
                      (sha1[offset + 3] & 0xFF);
    uint32_t code = binary % 1000000;
    char out[8];
    std::snprintf(out, sizeof(out), "%06u", code);
    return out;
}

// Last-seen is informational; throttle the write to once per five minutes.
void touch_session(Db &db, const std::string &session_id)
{
    try
    {
        db.execute("UPDATE sessions SET last_seen_at=now() WHERE id=$1 AND "
                   "last_seen_at < now() - interval '5 minutes'",
                   pqxx::params{session_id});
    }
    catch (const std::exception &e)
    {
        LOG_WARN << "session activity update failed: " << printable_error(e.what());
    }
}

}  // namespace

Auth::Auth(const Config &config, Db &db, Settings &settings)
    : config_(config), db_(db), settings_(settings)
{
}

bool Auth::valid_email(const std::string &email)
{
    if (email.size() < 5 || email.size() > 254)
        return false;
    static const std::regex pattern(
        R"(^[A-Za-z0-9.!#$%&'*+/=?^_`{|}~-]+@[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?(?:\.[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?)+$)");
    return std::regex_match(email, pattern);
}

std::string Auth::password_error(const std::string &password,
                                 const std::string &email)
{
    if (password.size() < 12)
        return "Password must be at least 12 characters long";
    if (password.size() > 128)
        return "Password must be at most 128 characters long";
    for (unsigned char c : password)
        if (c < 0x20)
            return "Password contains invalid control characters";
    auto lowered = lower(password);
    for (const auto &common : kCommonPasswords)
        if (lowered == common)
            return "Password is too common";
    if (!email.empty())
    {
        auto at = email.find('@');
        if (at != std::string::npos && at >= 3)
        {
            auto local = lower(email.substr(0, at));
            if (lowered.find(local) != std::string::npos)
                return "Password must not contain your email address";
        }
    }
    return {};
}

std::string Auth::hash_password(const std::string &password) const
{
    auto salt = random_bytes(16);
    std::string out(256, '\0');
    int rc = argon2id_hash_encoded(
        kArgonTime, kArgonMemory, kArgonParallelism, password.data(),
        password.size(), salt.data(), salt.size(), 32, out.data(), out.size());
    if (rc != ARGON2_OK)
        throw std::runtime_error("password hashing failed");
    out.resize(std::strlen(out.c_str()));
    return out;
}

bool Auth::verify_password(const std::string &password,
                           const std::string &encoded) const
{
    if (encoded.empty())
        return false;
    return argon2id_verify(encoded.c_str(), password.data(), password.size()) ==
           ARGON2_OK;
}

NewSession Auth::create_session(const std::string &user_id,
                                const std::string &ip,
                                const std::string &user_agent, bool mfa_pending)
{
    NewSession session;
    session.id = uuid4();
    session.token = base64url_encode(random_bytes(32));
    session.csrf = csrf_for_session(session.id);
    db_.execute(
        "INSERT INTO sessions(id, user_id, token_hash, csrf_hash, mfa_pending, ip, "
        "user_agent, expires_at) VALUES ($1,$2,$3,$4,$5,$6::inet,$7, now()+($8 || ' seconds')::interval)",
        pqxx::params{session.id, user_id, sha256_hex(session.token),
                     sha256_hex(session.csrf), mfa_pending,
                     ip.empty() ? "127.0.0.1" : ip, user_agent,
                     std::to_string(mfa_pending ? kMfaPendingTtlSeconds
                                                : kSessionTtlSeconds)});
    return session;
}

std::string Auth::csrf_for_session(const std::string &session_id) const
{
    return base64url_encode(
        hmac_sha256_raw(config_.session_secret, "csrf:" + session_id));
}

void Auth::attach_session_cookie(drogon::HttpResponsePtr resp,
                                 const std::string &token,
                                 int max_age_seconds) const
{
    drogon::Cookie cookie(cookie_name(config_), token);
    cookie.setPath("/");
    cookie.setHttpOnly(true);
    cookie.setSecure(config_.secure_cookies);
    cookie.setSameSite(drogon::Cookie::SameSite::kLax);
    cookie.setMaxAge(max_age_seconds > 0 ? max_age_seconds : kSessionTtlSeconds);
    resp->addCookie(cookie);
}

void Auth::clear_session_cookie(drogon::HttpResponsePtr resp) const
{
    drogon::Cookie cookie(cookie_name(config_), "");
    cookie.setPath("/");
    cookie.setHttpOnly(true);
    cookie.setSecure(config_.secure_cookies);
    cookie.setSameSite(drogon::Cookie::SameSite::kLax);
    cookie.setMaxAge(0);
    resp->addCookie(cookie);
}

std::optional<AuthContext> Auth::authenticate(const drogon::HttpRequestPtr &req,
                                              drogon::HttpResponsePtr &error,
                                              bool require_csrf,
                                              bool allow_mfa_pending)
{
    auto token = bearer_token(req);
    if (!req->getHeader("authorization").empty() && token.empty())
    {
        error = api_error_response(
            ApiError(401, "invalid_authorization", "Invalid authorization header"));
        return std::nullopt;
    }

    if (!token.empty())
    {
        auto rows = db_.query(
            "SELECT t.id AS token_id, to_json(t.scopes)::text AS scopes, "
            "u.id, u.email, u.display_name, u.role, u.status, u.email_verified, "
            "u.totp_enabled, u.storage_quota_bytes "
            "FROM api_tokens t JOIN users u ON u.id=t.user_id "
            "WHERE t.token_hash=$1 AND t.revoked_at IS NULL "
            "AND (t.expires_at IS NULL OR t.expires_at > now())",
            pqxx::params{sha256_hex(token)});
        if (rows.empty())
        {
            error = api_error_response(
                ApiError(401, "invalid_token", "Invalid or expired API token"));
            return std::nullopt;
        }
        const auto &row = rows[0];
        if (row["status"] != "active")
        {
            error = api_error_response(
                ApiError(403, "account_disabled", "Account is disabled"));
            return std::nullopt;
        }
        AuthContext ctx;
        ctx.user.id = row["id"];
        ctx.user.email = row["email"];
        ctx.user.display_name = row["display_name"];
        ctx.user.role = row["role"];
        ctx.user.status = row["status"];
        ctx.user.email_verified = row.as_bool("email_verified");
        ctx.user.totp_enabled = row.as_bool("totp_enabled");
        ctx.user.storage_quota_bytes = row.as_i64("storage_quota_bytes");
        ctx.api_token_id = row["token_id"];
        ctx.ip = client_ip(req);
        ctx.via_bearer = true;
        try
        {
            auto scopes_json = json_parse(row["scopes"]);
            for (const auto &scope : scopes_json)
                ctx.scopes.push_back(scope.asString());
        }
        catch (...)
        {
        }
        db_.execute(
            "UPDATE api_tokens SET last_used_at=now() WHERE id=$1 AND "
            "(last_used_at IS NULL OR last_used_at < now() - interval '5 minutes')",
            pqxx::params{ctx.api_token_id});
        return ctx;
    }

    auto cookie = req->getCookie(cookie_name(config_));
    if (cookie.empty())
    {
        error = api_error_response(
            ApiError(401, "authentication_required", "Authentication required"));
        return std::nullopt;
    }
    auto rows = db_.query(
        "SELECT s.id AS session_id, s.csrf_hash, s.mfa_pending, "
        "u.id, u.email, u.display_name, u.role, u.status, u.email_verified, "
        "u.totp_enabled, u.storage_quota_bytes "
        "FROM sessions s JOIN users u ON u.id=s.user_id "
        "WHERE s.token_hash=$1 AND s.revoked_at IS NULL AND s.expires_at > now()",
        pqxx::params{sha256_hex(cookie)});
    if (rows.empty())
    {
        error = api_error_response(ApiError(401, "session_expired",
                                            "Session is invalid or expired"));
        clear_session_cookie(error);
        return std::nullopt;
    }
    const auto &row = rows[0];
    if (row["status"] != "active")
    {
        error = api_error_response(
            ApiError(403, "account_disabled", "Account is disabled"));
        return std::nullopt;
    }
    bool mfa_pending = row.as_bool("mfa_pending");
    if (mfa_pending && !allow_mfa_pending)
    {
        error = api_error_response(ApiError(403, "mfa_required",
                                            "Two-factor authentication required"));
        return std::nullopt;
    }
    if (require_csrf && !safe_method(req))
    {
        auto header = req->getHeader("x-csrf-token");
        if (header.empty() ||
            !constant_time_equal(sha256_hex(header), row["csrf_hash"]))
        {
            error = api_error_response(
                ApiError(403, "csrf_failed", "CSRF validation failed"));
            return std::nullopt;
        }
        auto origin = req->getHeader("origin");
        if (!origin.empty() && origin != config_.public_base_url)
        {
            error = api_error_response(
                ApiError(403, "origin_rejected", "Cross-origin request rejected"));
            return std::nullopt;
        }
    }

    AuthContext ctx;
    ctx.user.id = row["id"];
    ctx.user.email = row["email"];
    ctx.user.display_name = row["display_name"];
    ctx.user.role = row["role"];
    ctx.user.status = row["status"];
    ctx.user.email_verified = row.as_bool("email_verified");
    ctx.user.totp_enabled = row.as_bool("totp_enabled");
    ctx.user.storage_quota_bytes = row.as_i64("storage_quota_bytes");
    ctx.session_id = row["session_id"];
    ctx.session_token = cookie;
    ctx.ip = client_ip(req);
    ctx.mfa_pending = mfa_pending;
    touch_session(db_, ctx.session_id);
    return ctx;
}

std::optional<AuthContext> Auth::authenticate_session_only(
    const drogon::HttpRequestPtr &req, drogon::HttpResponsePtr &error,
    bool allow_mfa_pending)
{
    auto cookie = req->getCookie(cookie_name(config_));
    if (cookie.empty())
    {
        error = api_error_response(
            ApiError(401, "authentication_required", "Authentication required"));
        return std::nullopt;
    }
    auto rows = db_.query(
        "SELECT s.id AS session_id, s.mfa_pending, "
        "u.id, u.email, u.display_name, u.role, u.status, u.email_verified, "
        "u.totp_enabled, u.storage_quota_bytes "
        "FROM sessions s JOIN users u ON u.id=s.user_id "
        "WHERE s.token_hash=$1 AND s.revoked_at IS NULL AND s.expires_at > now()",
        pqxx::params{sha256_hex(cookie)});
    if (rows.empty())
    {
        clear_session_cookie(error =
                                 api_error_response(ApiError(
                                     401, "session_expired",
                                     "Session is invalid or expired")));
        return std::nullopt;
    }
    if (rows[0].as_bool("mfa_pending") && !allow_mfa_pending)
    {
        error = api_error_response(ApiError(403, "mfa_required",
                                            "Two-factor authentication required"));
        return std::nullopt;
    }
    AuthContext ctx;
    ctx.user = load_user(rows[0]["id"]);
    ctx.session_id = rows[0]["session_id"];
    ctx.session_token = cookie;
    ctx.ip = client_ip(req);
    ctx.mfa_pending = rows[0].as_bool("mfa_pending");
    return ctx;
}

void Auth::revoke_session(const std::string &session_id)
{
    db_.execute("UPDATE sessions SET revoked_at=now() WHERE id=$1",
                pqxx::params{session_id});
}

void Auth::revoke_session_by_token(const std::string &token)
{
    db_.execute("UPDATE sessions SET revoked_at=now() WHERE token_hash=$1",
                pqxx::params{sha256_hex(token)});
}

void Auth::revoke_all_sessions(const std::string &user_id,
                               const std::string &except_session_id)
{
    db_.execute(
        "UPDATE sessions SET revoked_at=now() WHERE user_id=$1 AND revoked_at IS NULL "
        "AND ($2 = '' OR id::text <> $2)",
        pqxx::params{user_id, except_session_id});
}

User Auth::load_user(const std::string &user_id) const
{
    auto rows = db_.query(
        "SELECT id, email, display_name, role, status, email_verified, totp_enabled, "
        "storage_quota_bytes FROM users WHERE id=$1",
        pqxx::params{user_id});
    if (rows.empty())
        throw ApiError(401, "user_missing", "Account no longer exists");
    const auto &row = rows[0];
    User user;
    user.id = row["id"];
    user.email = row["email"];
    user.display_name = row["display_name"];
    user.role = row["role"];
    user.status = row["status"];
    user.email_verified = row.as_bool("email_verified");
    user.totp_enabled = row.as_bool("totp_enabled");
    user.storage_quota_bytes = row.as_i64("storage_quota_bytes");
    return user;
}

Json::Value Auth::user_json(const User &user, bool include_settings) const
{
    Json::Value out(Json::objectValue);
    out["id"] = user.id;
    out["email"] = user.email;
    out["display_name"] = user.display_name;
    out["role"] = user.role;
    out["status"] = user.status;
    out["email_verified"] = user.email_verified;
    out["totp_enabled"] = user.totp_enabled;
    out["storage_quota_bytes"] = Json::Value::Int64(user.storage_quota_bytes);
    if (include_settings)
        out["settings"] = settings_.public_view();
    return out;
}

std::string Auth::create_user(const std::string &email,
                              const std::string &password,
                              const std::string &display_name,
                              const std::string &role, bool verified,
                              long long quota)
{
    auto normalized = lower(trim(email));
    if (!valid_email(normalized))
        throw ApiError(400, "invalid_email", "Enter a valid email address");
    auto error = password_error(password, normalized);
    if (!error.empty())
        throw ApiError(400, "weak_password", error);
    if (quota <= 0)
        quota = settings_.get_int("user_quota_bytes", kBootstrapQuota);
    auto id = uuid4();
    try
    {
        db_.execute(
            "INSERT INTO users(id, email, password_hash, display_name, role, "
            "email_verified, storage_quota_bytes) VALUES ($1,$2,$3,$4,$5,$6,$7)",
            pqxx::params{id, normalized, hash_password(password),
                         sanitize_filename(display_name.empty() ? "User"
                                                               : display_name),
                         role == "admin" ? "admin" : "user", verified, quota});
    }
    catch (const pqxx::unique_violation &)
    {
        throw ApiError(409, "email_taken", "An account with this email exists");
    }
    return id;
}

void Auth::ensure_bootstrap_admin()
{
    auto rows = db_.query("SELECT count(*) AS n FROM users");
    if (!rows.empty() && rows[0].as_i64("n") > 0)
        return;
    if (config_.bootstrap_admin_email.empty() ||
        config_.bootstrap_admin_password.empty())
    {
        LOG_WARN << "No users exist and no bootstrap admin credentials are set. "
                    "Set DOCFORGE_BOOTSTRAP_ADMIN_EMAIL/PASSWORD for the first start.";
        return;
    }
    try
    {
        auto id = create_user(config_.bootstrap_admin_email,
                              config_.bootstrap_admin_password, "Administrator",
                              "admin", true,
                              settings_.get_int("user_quota_bytes", kBootstrapQuota));
        log_event(id, "bootstrap_admin_created", "127.0.0.1", "system",
                  Json::Value(Json::objectValue));
        LOG_INFO << "Bootstrap administrator account created";
    }
    catch (const std::exception &e)
    {
        LOG_ERROR << "Bootstrap administrator creation failed: " << e.what();
    }
}

std::string Auth::create_auth_token(const std::string &user_id,
                                    const std::string &kind, int ttl_seconds)
{
    auto token = base64url_encode(random_bytes(32));
    db_.execute(
        "INSERT INTO auth_tokens(user_id, kind, token_hash, expires_at) "
        "VALUES ($1,$2,$3, now()+($4 || ' seconds')::interval)",
        pqxx::params{user_id, kind, sha256_hex(token),
                     std::to_string(ttl_seconds)});
    return token;
}

std::optional<std::string> Auth::consume_auth_token(const std::string &kind,
                                                    const std::string &token)
{
    auto rows = db_.query(
        "UPDATE auth_tokens SET used_at=now() WHERE token_hash=$1 AND kind=$2 "
        "AND used_at IS NULL AND expires_at > now() RETURNING user_id",
        pqxx::params{sha256_hex(token), kind});
    if (rows.empty())
        return std::nullopt;
    return rows[0]["user_id"];
}

std::string Auth::create_api_token(const std::string &user_id,
                                   const std::string &name,
                                   const std::vector<std::string> &scopes,
                                   std::string *prefix)
{
    auto token = "df_" + base64url_encode(random_bytes(32));
    auto shown_prefix = token.substr(0, 12);
    std::string scope_sql;
    for (size_t i = 0; i < scopes.size(); ++i)
    {
        if (!scope_sql.empty())
            scope_sql += ",";
        scope_sql += scopes[i];
    }
    db_.execute(
        "INSERT INTO api_tokens(user_id, name, prefix, token_hash, scopes) "
        "VALUES ($1,$2,$3,$4, string_to_array($5, ',')::text[])",
        pqxx::params{user_id, sanitize_filename(name), shown_prefix,
                     sha256_hex(token), scope_sql});
    if (prefix)
        *prefix = shown_prefix;
    return token;
}

bool Auth::has_scope(const AuthContext &ctx, const std::string &scope) const
{
    if (!ctx.via_bearer)
        return true;
    return std::find(ctx.scopes.begin(), ctx.scopes.end(), scope) !=
           ctx.scopes.end();
}

std::string Auth::totp_new_secret() const
{
    return base32_encode(random_bytes(20));
}

std::string Auth::totp_uri(const std::string &email,
                           const std::string &secret) const
{
    auto encoded = replace_all(url_encode(email), "+", "%20");
    return "otpauth://totp/DocForge:" + encoded + "?secret=" + secret +
           "&issuer=DocForge&algorithm=SHA1&digits=6&period=30";
}

std::optional<long long> totp_match_step(std::string_view secret_base32,
                                         std::string_view code, long long now)
{
    auto normalized = replace_all(trim(code), " ", "");
    if (normalized.size() != 6 ||
        !std::all_of(normalized.begin(), normalized.end(),
                     [](unsigned char c) { return std::isdigit(c) != 0; }))
        return std::nullopt;
    auto raw = base32_decode(secret_base32);
    if (!raw || raw->empty())
        return std::nullopt;
    long long counter = now / 30;
    std::optional<long long> matched;
    // Compare every candidate so timing does not reveal which step matched.
    for (int offset = -1; offset <= 1; ++offset)
    {
        auto expected = hotp(*raw, static_cast<uint64_t>(counter + offset));
        if (constant_time_equal(expected, normalized) && !matched)
            matched = counter + offset;
    }
    return matched;
}

bool Auth::totp_verify(const std::string &secret, const std::string &code,
                       long long now) const
{
    return totp_match_step(secret, code, now == 0 ? epoch_now() : now)
        .has_value();
}

bool Auth::consume_totp(const std::string &user_id, const std::string &secret,
                        const std::string &code) const
{
    auto step = totp_match_step(secret, code, epoch_now());
    if (!step)
        return false;
    auto rows = db_.query(
        "UPDATE users SET totp_last_step=$2 WHERE id=$1 AND "
        "(totp_last_step IS NULL OR totp_last_step < $2::bigint) RETURNING id",
        pqxx::params{user_id, std::to_string(*step)});
    return !rows.empty();
}

void Auth::log_event(const std::string &user_id, const std::string &kind,
                     const std::string &ip, const std::string &user_agent,
                     const Json::Value &detail) const
{
    try
    {
        db_.execute(
            "INSERT INTO security_events(user_id, kind, ip, user_agent, detail) "
            "VALUES (NULLIF($1,'')::uuid,$2,$3::inet,$4,$5::jsonb)",
            pqxx::params{user_id, kind, ip.empty() ? "127.0.0.1" : ip,
                         user_agent,
                         json_dump(detail.isNull() ? Json::Value(Json::objectValue)
                                                   : detail)});
    }
    catch (...)
    {
    }
}

std::string base32_encode(std::string_view data)
{
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
    std::string out;
    uint32_t buffer = 0;
    int bits = 0;
    for (unsigned char c : data)
    {
        buffer = ((buffer << 8) | c) & 0xFFFFu;
        bits += 8;
        while (bits >= 5)
        {
            out.push_back(alphabet[(buffer >> (bits - 5)) & 31]);
            bits -= 5;
        }
    }
    if (bits > 0)
        out.push_back(alphabet[(buffer << (5 - bits)) & 31]);
    return out;
}

std::optional<std::string> base32_decode(std::string_view value)
{
    uint32_t buffer = 0;
    int bits = 0;
    std::string out;
    for (char c : value)
    {
        if (c == '=' || c == ' ' || c == '-')
            continue;
        int val = -1;
        if (c >= 'A' && c <= 'Z')
            val = c - 'A';
        else if (c >= 'a' && c <= 'z')
            val = c - 'a';
        else if (c >= '2' && c <= '7')
            val = c - '2' + 26;
        else
            return std::nullopt;
        buffer = ((buffer << 5) | static_cast<uint32_t>(val)) & 0xFFFFu;
        bits += 5;
        if (bits >= 8)
        {
            out.push_back(static_cast<char>((buffer >> (bits - 8)) & 0xFF));
            bits -= 8;
        }
    }
    return out;
}

}  // namespace df
