#include <algorithm>
#include <cctype>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace df {
namespace {

std::string normalized_email(const Json::Value &body)
{
    return lower(trim(json_str(body, "email")));
}

void send_verification(AppState &state, const std::string &user_id,
                       const std::string &email, bool development,
                       Json::Value *debug)
{
    auto token = state.auth.create_auth_token(user_id, "verify_email", 24 * 3600);
    auto link = public_link(state, "/verify-email?token=" +
                                       url_encode(token));
    state.mailer.enqueue(
        email, "Verify your DocForge account",
        "Welcome to DocForge.\n\nVerify your email address by opening:\n" +
            link +
            "\n\nThis link expires in 24 hours. If you did not create an "
            "account, ignore this message.\n");
    if (development && !state.mailer.configured() && debug)
        (*debug)["verification_token"] = token;
}

std::string decrypt_totp_secret(AppState &state, const std::string &user_id,
                                const std::string &encrypted)
{
    if (encrypted.empty())
        throw ApiError(400, "totp_not_setup", "Two-factor setup was not started");
    auto raw = base64_decode(encrypted);
    if (!raw)
        throw ApiError(500, "totp_error", "Two-factor secret is unreadable");
    auto plain = aes_gcm_decrypt(state.config.encryption_key, *raw,
                                 "totp:" + user_id);
    if (!plain)
        throw ApiError(500, "totp_error", "Two-factor secret is unreadable");
    return *plain;
}

std::string totp_secret_for(AppState &state, const std::string &user_id)
{
    auto row = state.db.query_one(
        "SELECT COALESCE(totp_secret_enc,'') AS secret FROM users WHERE id=$1",
        pqxx::params{user_id});
    return decrypt_totp_secret(state, user_id, row["secret"]);
}

// Password re-verification is rate limited per account so a stolen session
// cannot be used as a password-guessing oracle (each guess also costs an
// Argon2id evaluation).
void require_password(AppState &state, const AuthContext &ctx,
                      const HttpRequestPtr &req, const std::string &password,
                      const char *message = "Password is incorrect")
{
    enforce_rate(state, "reauth:" + ctx.user.id, 10, 900);
    auto rows = state.db.query("SELECT password_hash FROM users WHERE id=$1",
                               pqxx::params{ctx.user.id});
    if (rows.empty() || password.empty() ||
        !state.auth.verify_password(password, rows[0]["password_hash"]))
    {
        state.auth.log_event(ctx.user.id, "reauth_failed", client_ip(req),
                             request_user_agent(req));
        throw ApiError(401, "invalid_password", message);
    }
}

// Second-factor attempts are limited per account in addition to per IP, so a
// distributed attacker cannot keep guessing against one account.
// Accepts a current authenticator code or an unused recovery code.
bool verify_second_factor(AppState &state, const std::string &user_id,
                          const std::string &code, const HttpRequestPtr &req)
{
    auto compact = replace_all(trim(code), " ", "");
    if (compact.empty())
        return false;
    enforce_rate(state, "totp-user:" + user_id, 10, 900);
    bool numeric = compact.size() == 6 &&
                   std::all_of(compact.begin(), compact.end(), [](unsigned char c) {
                       return std::isdigit(c) != 0;
                   });
    if (numeric)
    {
        auto secret = totp_secret_for(state, user_id);
        return state.auth.consume_totp(user_id, secret, compact);
    }
    if (!state.auth.consume_recovery_code(user_id, compact))
        return false;
    Json::Value detail(Json::objectValue);
    detail["remaining"] =
        Json::Value::Int64(state.auth.recovery_codes_remaining(user_id));
    state.auth.log_event(user_id, "recovery_code_used", client_ip(req),
                         request_user_agent(req), detail);
    return true;
}

Json::Value codes_json(const std::vector<std::string> &codes)
{
    Json::Value out(Json::arrayValue);
    for (const auto &code : codes)
        out.append(code);
    return out;
}

}  // namespace

void register_auth_routes(AppState &state);

void register_auth_routes(AppState &state)
{
    route(state, "/api/v1/auth/register", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "register:" + client_ip(req), 5, 3600);
              auto body = request_json(req);
              auto email = normalized_email(body);
              auto password = json_str(body, "password");
              auto display = trim(json_str(body, "display_name"));
              auto invite = trim(json_str(body, "invite"));
              if (!Auth::valid_email(email))
                  throw ApiError(400, "invalid_email",
                                 "Enter a valid email address");
              auto mode = state.settings.get_string("registration_mode", "invite");
              if (mode == "closed" && invite.empty())
                  throw ApiError(403, "registration_closed",
                                 "Registration is currently closed");

              std::string invite_id;
              bool verified = false;
              std::string user_id;
              auto display_name =
                  display.empty() ? email.substr(0, email.find('@')) : display;
              if (!invite.empty())
              {
                  // Consume the invitation atomically with user lookup to avoid
                  // double-use races.
                  auto rows = state.db.query(
                      "SELECT id::text AS id, email::text AS email FROM invitations "
                      "WHERE token_hash=$1 AND used_at IS NULL AND expires_at > now()",
                      pqxx::params{sha256_hex(invite)});
                  if (rows.empty())
                      throw ApiError(400, "invalid_invite",
                                     "This invitation is invalid or expired");
                  if (lower(trim(rows[0]["email"])) != email)
                      throw ApiError(400, "invite_email_mismatch",
                                     "The invitation was issued for another email");
                  invite_id = rows[0]["id"];
                  verified = true;
              }
              else if (mode == "invite")
                  throw ApiError(403, "invite_required",
                                 "An invitation is required to register");

              user_id = state.auth.create_user(
                  email, password, display_name, "user", verified,
                  state.settings.get_int("user_quota_bytes", 2147483648LL));
              if (!invite_id.empty())
              {
                  auto consumed = state.db.execute(
                      "UPDATE invitations SET used_at=now(), used_by=$2 "
                      "WHERE id=$1 AND used_at IS NULL AND expires_at > now()",
                      pqxx::params{invite_id, user_id});
                  if (consumed == 0)
                  {
                      state.db.execute("DELETE FROM users WHERE id=$1",
                                       pqxx::params{user_id});
                      throw ApiError(400, "invalid_invite",
                                     "This invitation is invalid or expired");
                  }
              }

              bool require_verification =
                  state.settings.get_bool("require_email_verification", false);
              Json::Value debug(Json::objectValue);
              if (!verified && require_verification)
                  send_verification(state, user_id, email, state.config.development,
                                    &debug);

              auto ctx = AuthContext{};
              ctx.user = state.auth.load_user(user_id);
              audit(state, &ctx, "account_registered", "user", user_id,
                    Json::Value(Json::objectValue));
              state.auth.log_event(user_id, "account_registered", client_ip(req),
                                   request_user_agent(req));

              Json::Value out(Json::objectValue);
              out["user"] = state.auth.user_json(ctx.user);
              if (verified || !require_verification)
              {
                  auto session = state.auth.create_session(
                      user_id, client_ip(req), request_user_agent(req), false);
                  ctx.session_id = session.id;
                  auto response = json_response(session_json(state, ctx), 201);
                  state.auth.attach_session_cookie(response, session.token);
                  state.db.execute(
                      "UPDATE users SET last_login_at=now() WHERE id=$1",
                      pqxx::params{user_id});
                  return response;
              }
              out["verification_required"] = true;
              out["email"] = email;
              if (!debug.empty())
                  out["debug"] = debug;
              return json_response(out, 201);
          });

    route(state, "/api/v1/auth/login", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              auto ip = client_ip(req);
              enforce_rate(state, "login-ip:" + ip, 15, 900);
              auto body = request_json(req);
              auto email = normalized_email(body);
              auto password = json_str(body, "password");
              auto code = trim(json_str(body, "totp"));
              // Limit tightly per (email, ip) and generously per email so a single
              // remote IP cannot easily lock out another user's account.
              enforce_rate(state, "login-email-ip:" + email + ":" + ip, 15, 900);
              enforce_rate(state, "login-email:" + email, 60, 900);
              if (!Auth::valid_email(email) || password.empty() || password.size() > 1024)
                  throw ApiError(401, "invalid_credentials",
                                 "Invalid email or password");

              auto rows = state.db.query(
                  "SELECT id::text AS id, password_hash, status, email_verified, "
                  "totp_enabled FROM users WHERE email=$1",
                  pqxx::params{email});
              if (rows.empty())
              {
                  // Keep the response time comparable to a real password check.
                  state.auth.hash_password(password);
                  state.auth.log_event("", "login_failed", ip,
                                       request_user_agent(req),
                                       Json::Value(Json::objectValue));
                  throw ApiError(401, "invalid_credentials",
                                 "Invalid email or password");
              }
              const auto &row = rows[0];
              if (!state.auth.verify_password(password, row["password_hash"]) ||
                  row["status"] != "active")
              {
                  state.auth.log_event(row["id"], "login_failed", ip,
                                       request_user_agent(req));
                  throw ApiError(401, "invalid_credentials",
                                 "Invalid email or password");
              }
              bool require_verification =
                  state.settings.get_bool("require_email_verification", false);
              if (require_verification && !row.as_bool("email_verified"))
                  throw ApiError(403, "email_unverified",
                                 "Verify your email address before signing in");
              bool totp_enabled = row.as_bool("totp_enabled");
              if (totp_enabled && code.empty())
              {
                  auto session = state.auth.create_session(
                      row["id"], ip, request_user_agent(req), true);
                  auto ctx = AuthContext{};
                  ctx.user = state.auth.load_user(row["id"]);
                  ctx.session_id = session.id;
                  Json::Value out(Json::objectValue);
                  out["totp_required"] = true;
                  out["csrf_token"] = state.auth.csrf_for_session(session.id);
                  auto response = json_response(out);
                  state.auth.attach_session_cookie(response, session.token,
                                                   kMfaPendingTtlSeconds);
                  return response;
              }
              if (totp_enabled)
              {
                  if (!verify_second_factor(state, row["id"], code, req))
                  {
                      state.auth.log_event(row["id"], "totp_failed", ip,
                                           request_user_agent(req));
                      throw ApiError(401, "invalid_credentials",
                                     "Invalid email or password");
                  }
              }
              auto session = state.auth.create_session(
                  row["id"], ip, request_user_agent(req), false);
              AuthContext ctx;
              ctx.user = state.auth.load_user(row["id"]);
              ctx.session_id = session.id;
              state.db.execute("UPDATE users SET last_login_at=now() WHERE id=$1",
                               pqxx::params{row["id"]});
              state.auth.log_event(row["id"], "login_success", ip,
                                   request_user_agent(req));
              auto response = json_response(session_json(state, ctx));
              state.auth.attach_session_cookie(response, session.token);
              return response;
          });

    route(state, "/api/v1/auth/totp/verify", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "totp:" + client_ip(req), 15, 900);
              HttpResponsePtr error;
              auto ctx = state.auth.authenticate_session_only(req, error, true, true);
              if (!ctx)
                  return error;
              if (!ctx->mfa_pending)
                  throw ApiError(409, "mfa_not_pending",
                                 "This session is already verified");
              auto body = request_json(req);
              auto code = json_str(body, "code");
              if (!verify_second_factor(state, ctx->user.id, code, req))
              {
                  state.auth.log_event(ctx->user.id, "totp_failed",
                                       client_ip(req), request_user_agent(req));
                  auto failures = state.db.query(
                      "UPDATE sessions SET mfa_failures=mfa_failures+1 WHERE id=$1 "
                      "RETURNING mfa_failures",
                      pqxx::params{ctx->session_id});
                  if (!failures.empty() && failures[0].as_i64("mfa_failures") >= 5)
                  {
                      state.auth.revoke_session(ctx->session_id);
                      auto response = api_error_response(ApiError(
                          401, "mfa_locked",
                          "Too many invalid codes. Sign in again."));
                      state.auth.clear_session_cookie(response);
                      return response;
                  }
                  throw ApiError(401, "invalid_code",
                                 "The verification code is invalid");
              }
              // Rotate the session atomically so concurrent requests cannot
              // mint two full sessions from one MFA-pending token.
              auto revoked = state.db.execute(
                  "UPDATE sessions SET revoked_at=now() WHERE id=$1 "
                  "AND revoked_at IS NULL AND mfa_pending=true",
                  pqxx::params{ctx->session_id});
              if (revoked == 0)
                  throw ApiError(401, "session_expired",
                                 "Session is invalid or expired");
              auto session = state.auth.create_session(
                  ctx->user.id, client_ip(req), request_user_agent(req), false);
              ctx->session_id = session.id;
              ctx->session_token = session.token;
              ctx->mfa_pending = false;
              state.db.execute("UPDATE users SET last_login_at=now() WHERE id=$1",
                               pqxx::params{ctx->user.id});
              state.auth.log_event(ctx->user.id, "login_success", client_ip(req),
                                   request_user_agent(req),
                                   Json::Value(Json::objectValue));
              auto response = json_response(session_json(state, *ctx));
              state.auth.attach_session_cookie(response, session.token);
              return response;
          });

    route(state, "/api/v1/auth/logout", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              auto cookie = req->getCookie(state.config.secure_cookies
                                               ? "__Host-df_session"
                                               : "df_session");
              if (!cookie.empty())
                  state.auth.revoke_session_by_token(cookie);
              auto response = empty_response(204);
              state.auth.clear_session_cookie(response);
              return response;
          });

    route(state, "/api/v1/auth/me", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              return json_response(session_json(state, *ctx));
          });

    route(state, "/api/v1/auth/verify-email", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "verify-email:" + client_ip(req), 20, 3600);
              auto body = request_json(req);
              auto token = json_str(body, "token");
              auto user_id =
                  state.auth.consume_auth_token("verify_email", token);
              if (!user_id)
                  throw ApiError(400, "invalid_token",
                                 "The verification link is invalid or expired");
              state.db.execute(
                  "UPDATE users SET email_verified=true, updated_at=now() WHERE id=$1",
                  pqxx::params{*user_id});
              state.auth.log_event(*user_id, "email_verified", client_ip(req),
                                   request_user_agent(req));
              return json_response(Json::Value(Json::objectValue));
          });

    route(state, "/api/v1/auth/forgot-password", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "forgot:" + client_ip(req), 5, 3600);
              auto body = request_json(req);
              auto email = normalized_email(body);
              if (Auth::valid_email(email))
              {
                  auto rows = state.db.query(
                      "SELECT id::text AS id FROM users WHERE email=$1 AND status='active'",
                      pqxx::params{email});
                  if (!rows.empty())
                  {
                      auto token = state.auth.create_auth_token(
                          rows[0]["id"], "reset_password", 3600);
                      auto link = public_link(
                          state, "/reset-password?token=" + url_encode(token));
                      state.mailer.enqueue(
                          email, "Reset your DocForge password",
                          "A password reset was requested for your DocForge "
                          "account.\n\nOpen this link within one hour:\n" +
                              link +
                              "\n\nIf you did not request this, ignore this "
                              "message.\n");
                      state.auth.log_event(rows[0]["id"], "password_reset_requested",
                                           client_ip(req), request_user_agent(req));
                  }
              }
              Json::Value out(Json::objectValue);
              out["ok"] = true;
              return json_response(out, 202);
          });

    route(state, "/api/v1/auth/reset-password", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              check_origin(state, req);
              enforce_rate(state, "reset:" + client_ip(req), 10, 3600);
              auto body = request_json(req);
              auto token = json_str(body, "token");
              auto password = json_str(body, "password");
              auto token_hash = sha256_hex(token);
              auto rows = state.db.query(
                  "SELECT u.id, u.email::text AS email FROM auth_tokens t "
                  "JOIN users u ON u.id=t.user_id WHERE t.token_hash=$1 "
                  "AND t.kind='reset_password' AND t.used_at IS NULL AND t.expires_at>now() "
                  "AND u.status='active'", pqxx::params{token_hash});
              if (rows.empty())
                  throw ApiError(400, "invalid_token",
                                 "The reset link is invalid or expired");
              auto error = Auth::password_error(password, rows[0]["email"]);
              if (!error.empty())
                  throw ApiError(400, "weak_password", error);
              auto user_id = rows[0]["id"];
              auto password_hash = state.auth.hash_password(password);
              state.db.run([&](pqxx::work &tx) {
                  auto user = tx.exec("SELECT id FROM users WHERE id=$1 AND status='active' FOR UPDATE",
                                      pqxx::params{user_id});
                  auto consumed = tx.exec(
                      "UPDATE auth_tokens SET used_at=now() WHERE user_id=$1 AND token_hash=$2 "
                      "AND kind='reset_password' AND used_at IS NULL AND expires_at>now()",
                      pqxx::params{user_id, token_hash});
                  if (user.empty() || consumed.affected_rows() == 0)
                      throw ApiError(400, "invalid_token",
                                     "The reset link is invalid or expired");
                  tx.exec("UPDATE users SET password_hash=$2, updated_at=now() WHERE id=$1",
                          pqxx::params{user_id, password_hash});
                  tx.exec("UPDATE sessions SET revoked_at=now() WHERE user_id=$1 AND revoked_at IS NULL",
                          pqxx::params{user_id});
                  // Recovery must also cut off credentials an attacker created.
                  tx.exec("UPDATE api_tokens SET revoked_at=now() WHERE user_id=$1 AND revoked_at IS NULL",
                          pqxx::params{user_id});
                  tx.exec("UPDATE auth_tokens SET used_at=now() WHERE user_id=$1 "
                          "AND kind='reset_password' AND used_at IS NULL",
                          pqxx::params{user_id});
              });
              state.auth.log_event(user_id, "password_reset_completed",
                                   client_ip(req), request_user_agent(req));
              return json_response(Json::Value(Json::objectValue));
          });

    route(state, "/api/v1/auth/change-password", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Account changes require a browser session");
              auto body = request_json(req);
              auto current = json_str(body, "current_password");
              auto next = json_str(body, "new_password");
              require_password(state, *ctx, req, current,
                               "Current password is incorrect");
              auto error_text =
                  Auth::password_error(next, ctx->user.email);
              if (!error_text.empty())
                  throw ApiError(400, "weak_password", error_text);
              state.db.execute(
                  "UPDATE users SET password_hash=$2, updated_at=now() WHERE id=$1",
                  pqxx::params{ctx->user.id, state.auth.hash_password(next)});
              state.auth.revoke_all_sessions(ctx->user.id, ctx->session_id);
              if (json_bool(body, "revoke_api_tokens", false))
                  state.db.execute(
                      "UPDATE api_tokens SET revoked_at=now() WHERE user_id=$1 "
                      "AND revoked_at IS NULL",
                      pqxx::params{ctx->user.id});
              state.auth.log_event(ctx->user.id, "password_changed",
                                   client_ip(req), request_user_agent(req));
              return json_response(Json::Value(Json::objectValue));
          });

    // Machine-readable copy of the account's personal data and metadata.
    // File contents are excluded; they are downloaded from the library.
    route(state, "/api/v1/auth/export", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Data export requires a browser session");
              auto body = request_json(req, 4096);
              require_password(state, *ctx, req, json_str(body, "password"),
                               "Password is incorrect");
              enforce_rate(state, "export:" + ctx->user.id, 5, 3600);
              auto row = state.db.query_one(
                  "SELECT json_build_object("
                  " 'format', 'docforge-account-export', 'version', 1,"
                  " 'generated_at', now(),"
                  " 'profile', (SELECT json_build_object('id', u.id, 'email', u.email::text,"
                  "   'display_name', u.display_name, 'role', u.role, 'status', u.status,"
                  "   'email_verified', u.email_verified, 'two_factor_enabled', u.totp_enabled,"
                  "   'storage_quota_bytes', u.storage_quota_bytes, 'created_at', u.created_at,"
                  "   'last_login_at', u.last_login_at) FROM users u WHERE u.id=$1),"
                  " 'folders', COALESCE((SELECT json_agg(json_build_object('id', id, 'name', name,"
                  "   'created_at', created_at) ORDER BY created_at) FROM folders WHERE owner_id=$1), '[]'),"
                  " 'documents', COALESCE((SELECT json_agg(json_build_object('id', id,"
                  "   'name', name, 'mime', mime, 'size_bytes', size_bytes, 'sha256', sha256,"
                  "   'kind', kind, 'folder_id', folder_id, 'page_count', page_count,"
                  "   'tags', tags, 'is_favorite', is_favorite, 'temporary', temporary,"
                  "   'version_group_id', version_group_id, 'version_number', version_number,"
                  "   'version_name', version_name, 'version_note', version_note,"
                  "   'created_at', created_at, 'updated_at', updated_at, 'trashed_at', trashed_at)"
                  "   ORDER BY created_at) FROM documents WHERE owner_id=$1), '[]'),"
                  " 'workflows', COALESCE((SELECT json_agg(json_build_object('id', id, 'name', name,"
                  "   'description', description, 'steps', steps, 'created_at', created_at,"
                  "   'updated_at', updated_at) ORDER BY created_at) FROM workflows WHERE owner_id=$1), '[]'),"
                  " 'editor_drafts', COALESCE((SELECT json_agg(json_build_object('id', id,"
                  "   'document_id', document_id, 'name', name, 'page_count', page_count,"
                  "   'created_at', created_at, 'updated_at', updated_at) ORDER BY created_at)"
                  "   FROM editor_drafts WHERE owner_id=$1), '[]'),"
                  " 'jobs', COALESCE((SELECT json_agg(j ORDER BY j.created_at) FROM ("
                  "   SELECT id, kind, status, error_code, input_ids, output_ids, created_at,"
                  "   finished_at FROM jobs WHERE owner_id=$1 AND NOT internal"
                  "   ORDER BY created_at DESC LIMIT 1000) j), '[]'),"
                  " 'share_links', COALESCE((SELECT json_agg(json_build_object('id', id,"
                  "   'document_id', document_id, 'password_protected', password_hash IS NOT NULL,"
                  "   'max_downloads', max_downloads, 'download_count', download_count,"
                  "   'expires_at', expires_at, 'revoked_at', revoked_at, 'created_at', created_at)"
                  "   ORDER BY created_at) FROM share_links WHERE user_id=$1), '[]'),"
                  " 'api_tokens', COALESCE((SELECT json_agg(json_build_object('id', id, 'name', name,"
                  "   'prefix', prefix, 'scopes', scopes, 'created_at', created_at,"
                  "   'last_used_at', last_used_at, 'expires_at', expires_at,"
                  "   'revoked_at', revoked_at) ORDER BY created_at) FROM api_tokens"
                  "   WHERE user_id=$1), '[]'),"
                  " 'sessions', COALESCE((SELECT json_agg(json_build_object('ip', host(ip),"
                  "   'user_agent', user_agent, 'created_at', created_at,"
                  "   'last_seen_at', last_seen_at, 'expires_at', expires_at,"
                  "   'revoked_at', revoked_at) ORDER BY created_at) FROM sessions"
                  "   WHERE user_id=$1), '[]'),"
                  " 'security_events', COALESCE((SELECT json_agg(e ORDER BY e.created_at) FROM ("
                  "   SELECT kind, host(ip) AS ip, user_agent, created_at FROM security_events"
                  "   WHERE user_id=$1 ORDER BY created_at DESC LIMIT 1000) e), '[]')"
                  ")::text AS export",
                  pqxx::params{ctx->user.id});
              state.auth.log_event(ctx->user.id, "data_exported", client_ip(req),
                                   request_user_agent(req));
              audit(state, &*ctx, "account_exported", "user", ctx->user.id);
              auto response = drogon::HttpResponse::newHttpResponse();
              response->setContentTypeString("application/json; charset=utf-8");
              response->setBody(row["export"]);
              response->addHeader("Content-Disposition",
                                  "attachment; filename=\"docforge-account-export.json\"");
              response->addHeader("Cache-Control", "no-store, max-age=0");
              return response;
          });

    route(state, "/api/v1/auth/sessions", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Session management requires a browser session");
              auto rows = state.db.query(
                  "SELECT id::text AS id, COALESCE(host(ip),'') AS ip, "
                  "user_agent, to_char(created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                  "to_char(last_seen_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS last_seen_at "
                  "FROM sessions WHERE user_id=$1 AND revoked_at IS NULL "
                  "AND expires_at > now() ORDER BY created_at DESC",
                  pqxx::params{ctx->user.id});
              Json::Value sessions(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["id"] = row["id"];
                  entry["ip"] = row["ip"];
                  entry["user_agent"] = printable_error(row["user_agent"]);
                  entry["created_at"] = row["created_at"];
                  entry["last_seen_at"] = row["last_seen_at"];
                  entry["current"] = row["id"] == ctx->session_id;
                  sessions.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["sessions"] = sessions;
              return json_response(out);
          });

    route1(state, "/api/v1/auth/sessions/{1}", {drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (ctx->via_bearer)
                   throw ApiError(403, "forbidden",
                                  "Session management requires a browser session");
               if (!is_uuid(id))
                   throw ApiError(404, "session_missing", "Session not found");
               auto changed = state.db.execute(
                   "UPDATE sessions SET revoked_at=now() WHERE id=$1 AND user_id=$2 "
                   "AND revoked_at IS NULL",
                   pqxx::params{id, ctx->user.id});
               if (changed == 0)
                   throw ApiError(404, "session_missing", "Session not found");
               auto response = empty_response(204);
               if (id == ctx->session_id)
                   state.auth.clear_session_cookie(response);
               state.auth.log_event(ctx->user.id, "session_revoked", client_ip(req),
                                    request_user_agent(req));
               return response;
           });

    route(state, "/api/v1/auth/totp/setup", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Two-factor setup requires a browser session");
              auto setup_body = request_json(req);
              require_password(state, *ctx, req, json_str(setup_body, "password"));
              auto secret = state.auth.totp_new_secret();
              auto encrypted = aes_gcm_encrypt(state.config.encryption_key, secret,
                                                "totp:" + ctx->user.id);
              auto changed = state.db.execute(
                  "UPDATE users SET totp_secret_enc=$2, updated_at=now() "
                  "WHERE id=$1 AND NOT totp_enabled",
                  pqxx::params{ctx->user.id, base64_encode(encrypted)});
              if (changed == 0)
                  throw ApiError(409, "totp_already_enabled",
                                 "Two-factor authentication is already enabled");
              Json::Value out(Json::objectValue);
              out["secret"] = secret;
              out["otpauth_uri"] = state.auth.totp_uri(ctx->user.email, secret);
              return json_response(out);
          });

    route(state, "/api/v1/auth/totp/enable", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Two-factor setup requires a browser session");
              auto body = request_json(req);
              auto code = json_str(body, "code");
              enforce_rate(state, "totp-user:" + ctx->user.id, 10, 900);
              std::vector<std::string> recovery_codes;
              state.db.run([&](pqxx::work &tx) {
                  auto row = tx.exec(
                      "SELECT COALESCE(totp_secret_enc,'') AS secret FROM users "
                      "WHERE id=$1 AND NOT totp_enabled FOR UPDATE",
                      pqxx::params{ctx->user.id});
                  if (row.empty())
                      throw ApiError(409, "totp_already_enabled",
                                     "Two-factor authentication is already enabled");
                  auto encrypted = row[0]["secret"].as<std::string>();
                  auto secret = decrypt_totp_secret(state, ctx->user.id, encrypted);
                  auto step = totp_match_step(secret, code, epoch_now());
                  if (!step)
                      throw ApiError(400, "invalid_code",
                                     "The verification code is invalid");
                  tx.exec("UPDATE users SET totp_enabled=true, totp_last_step=$2, "
                          "updated_at=now() WHERE id=$1",
                          pqxx::params{ctx->user.id, std::to_string(*step)});
                  recovery_codes = state.auth.issue_recovery_codes(tx, ctx->user.id);
              });
              state.auth.log_event(ctx->user.id, "totp_enabled", client_ip(req),
                                   request_user_agent(req));
              Json::Value out(Json::objectValue);
              out["recovery_codes"] = codes_json(recovery_codes);
              return json_response(out);
          });

    route(state, "/api/v1/auth/totp/disable", {drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Two-factor setup requires a browser session");
              auto body = request_json(req);
              if (!ctx->user.totp_enabled)
                  throw ApiError(409, "totp_not_enabled",
                                 "Two-factor authentication is not enabled");
              require_password(state, *ctx, req, json_str(body, "password"));
              if (!verify_second_factor(state, ctx->user.id,
                                        json_str(body, "code"), req))
              {
                  state.auth.log_event(ctx->user.id, "totp_failed",
                                       client_ip(req), request_user_agent(req));
                  throw ApiError(401, "invalid_code",
                                 "The verification code is invalid");
              }
              state.db.run([&](pqxx::work &tx) {
                  tx.exec("UPDATE users SET totp_enabled=false, totp_secret_enc=NULL, "
                          "totp_last_step=NULL, updated_at=now() WHERE id=$1",
                          pqxx::params{ctx->user.id});
                  tx.exec("DELETE FROM mfa_recovery_codes WHERE user_id=$1",
                          pqxx::params{ctx->user.id});
              });
              state.auth.log_event(ctx->user.id, "totp_disabled", client_ip(req),
                                   request_user_agent(req));
              return json_response(Json::Value(Json::objectValue));
          });

    route(state, "/api/v1/auth/totp/recovery-codes", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Two-factor setup requires a browser session");
              if (!ctx->user.totp_enabled)
                  throw ApiError(409, "totp_not_enabled",
                                 "Two-factor authentication is not enabled");
              Json::Value out(Json::objectValue);
              if (req->method() == drogon::Get)
              {
                  out["remaining"] = Json::Value::Int64(
                      state.auth.recovery_codes_remaining(ctx->user.id));
                  return json_response(out);
              }
              auto body = request_json(req);
              require_password(state, *ctx, req, json_str(body, "password"));
              if (!verify_second_factor(state, ctx->user.id,
                                        json_str(body, "code"), req))
              {
                  state.auth.log_event(ctx->user.id, "totp_failed",
                                       client_ip(req), request_user_agent(req));
                  throw ApiError(401, "invalid_code",
                                 "The verification code is invalid");
              }
              std::vector<std::string> codes;
              state.db.run([&](pqxx::work &tx) {
                  codes = state.auth.issue_recovery_codes(tx, ctx->user.id);
              });
              state.auth.log_event(ctx->user.id, "recovery_codes_regenerated",
                                   client_ip(req), request_user_agent(req));
              out["recovery_codes"] = codes_json(codes);
              return json_response(out);
          });

    route(state, "/api/v1/auth/api-tokens", {drogon::Get, drogon::Post},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "API token management requires a browser session");
              if (req->method() == drogon::Get)
              {
                  auto rows = state.db.query(
                      "SELECT id::text AS id, name, prefix, to_json(scopes)::text AS scopes, "
                      "to_char(created_at AT TIME ZONE 'UTC',"
                      "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at, "
                      "COALESCE(to_char(last_used_at AT TIME ZONE 'UTC',"
                      "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"'),'') AS last_used_at "
                      "FROM api_tokens WHERE user_id=$1 AND revoked_at IS NULL "
                      "ORDER BY created_at DESC",
                      pqxx::params{ctx->user.id});
                  Json::Value tokens(Json::arrayValue);
                  for (const auto &row : rows)
                  {
                      Json::Value entry(Json::objectValue);
                      entry["id"] = row["id"];
                      entry["name"] = row["name"];
                      entry["prefix"] = row["prefix"];
                      try
                      {
                          entry["scopes"] = json_parse(row["scopes"]);
                      }
                      catch (...)
                      {
                          entry["scopes"] = Json::Value(Json::arrayValue);
                      }
                      entry["created_at"] = row["created_at"];
                      entry["last_used_at"] = row["last_used_at"];
                      tokens.append(entry);
                  }
                  Json::Value out(Json::objectValue);
                  out["tokens"] = tokens;
                  return json_response(out);
              }
              auto body = request_json(req);
              auto name = trim(json_str(body, "name", "API token"));
              if (name.empty() || name.size() > 80)
                  throw ApiError(400, "invalid_name", "Token name is invalid");
              const std::vector<std::string> supported = {
                  "documents:read", "documents:write", "jobs:read", "jobs:write"};
              auto scopes = supported;
              if (body.isMember("scopes"))
              {
                  const auto &requested = body["scopes"];
                  if (!requested.isArray() || requested.empty() ||
                      requested.size() > supported.size())
                      throw ApiError(400, "invalid_scopes", "Select one or more supported scopes");
                  scopes.clear();
                  for (const auto &scope : requested)
                  {
                      if (!scope.isString() ||
                          std::find(supported.begin(), supported.end(), scope.asString()) ==
                              supported.end() ||
                          std::find(scopes.begin(), scopes.end(), scope.asString()) != scopes.end())
                          throw ApiError(400, "invalid_scopes", "Token scopes must be supported and unique");
                      scopes.push_back(scope.asString());
                  }
              }
              std::string prefix;
              auto token = state.auth.create_api_token(ctx->user.id, name, scopes, &prefix);
              state.auth.log_event(ctx->user.id, "api_token_created",
                                   client_ip(req), request_user_agent(req));
              Json::Value out(Json::objectValue);
              out["token"] = token;
              out["prefix"] = prefix;
              out["name"] = name;
              return json_response(out, 201);
          });

    route1(state, "/api/v1/auth/api-tokens/{1}", {drogon::Delete},
           [&state](const HttpRequestPtr &req, const std::string &id) {
               HttpResponsePtr error;
               auto ctx = require_auth(state, req, error);
               if (!ctx)
                   return error;
               if (ctx->via_bearer)
                   throw ApiError(403, "forbidden",
                                  "API token management requires a browser session");
               if (!is_uuid(id))
                   throw ApiError(404, "token_missing", "Token not found");
               auto changed = state.db.execute(
                   "UPDATE api_tokens SET revoked_at=now() WHERE id=$1 AND user_id=$2 "
                   "AND revoked_at IS NULL",
                   pqxx::params{id, ctx->user.id});
               if (changed == 0)
                   throw ApiError(404, "token_missing", "Token not found");
               state.auth.log_event(ctx->user.id, "api_token_revoked", client_ip(req),
                                    request_user_agent(req));
               return empty_response(204);
           });

    route(state, "/api/v1/auth/events", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Security events require a browser session");
              auto limit = query_int(req, "limit", 30, 1, 100);
              auto rows = state.db.query(
                  "SELECT kind, COALESCE(host(ip),'') AS ip, "
                  "to_char(created_at AT TIME ZONE 'UTC',"
                  "'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') AS created_at "
                  "FROM security_events WHERE user_id=$1 ORDER BY created_at DESC "
                  "LIMIT $2::int",
                  pqxx::params{ctx->user.id, std::to_string(limit)});
              Json::Value events(Json::arrayValue);
              for (const auto &row : rows)
              {
                  Json::Value entry(Json::objectValue);
                  entry["kind"] = row["kind"];
                  entry["ip"] = row["ip"];
                  entry["created_at"] = row["created_at"];
                  events.append(entry);
              }
              Json::Value out(Json::objectValue);
              out["events"] = events;
              return json_response(out);
          });

    route(state, "/api/v1/auth/profile", {drogon::Patch},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Profile changes require a browser session");
              auto body = request_json(req);
              auto name = sanitize_label(json_str(body, "display_name"), 80);
              if (name.empty())
                  throw ApiError(400, "invalid_name",
                                 "Display name must be 1-80 characters");
              state.db.execute(
                  "UPDATE users SET display_name=$2, updated_at=now() WHERE id=$1",
                  pqxx::params{ctx->user.id, name});
              auto user = state.auth.load_user(ctx->user.id);
              Json::Value out(Json::objectValue);
              out["user"] = state.auth.user_json(user);
              return json_response(out);
          });

    route(state, "/api/v1/auth/account", {drogon::Delete},
          [&state](const HttpRequestPtr &req) {
              HttpResponsePtr error;
              auto ctx = require_auth(state, req, error);
              if (!ctx)
                  return error;
              if (ctx->via_bearer)
                  throw ApiError(403, "forbidden",
                                 "Account deletion requires a browser session");
              auto body = request_json(req);
              require_password(state, *ctx, req, json_str(body, "password"));
              state.documents.delete_account(ctx->user.id);
              state.auth.log_event({}, "account_deleted", client_ip(req),
                                   request_user_agent(req));
              auto response = empty_response(204);
              state.auth.clear_session_cookie(response);
              return response;
          });
}

}  // namespace df
