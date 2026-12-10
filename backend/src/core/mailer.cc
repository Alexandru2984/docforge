#include "core/mailer.h"

#include <future>

#include <drogon/drogon.h>

#include "core/json.h"
#include "core/util.h"

namespace df {

Mailer::Mailer(const Config &config, Db &db) : config_(config), db_(db) {}

void Mailer::enqueue(const std::string &recipient, const std::string &subject,
                     const std::string &body)
{
    db_.execute(
        "INSERT INTO email_outbox(recipient, subject, body) VALUES ($1,$2,$3)",
        pqxx::params{lower(trim(recipient)), printable_error(subject), body});
}

void Mailer::send_async(long long id, const std::string &recipient,
                        const std::string &subject, const std::string &body)
{
    Json::Value payload(Json::objectValue);
    payload["from"] = config_.mail_from;
    payload["to"] = Json::Value(Json::arrayValue);
    payload["to"].append(recipient);
    payload["subject"] = subject;
    payload["text"] = body;

    auto req = drogon::HttpRequest::newHttpRequest();
    req->setMethod(drogon::Post);
    req->setPath("/emails");
    req->addHeader("Authorization", "Bearer " + config_.resend_api_key);
    req->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    req->setBody(json_dump(payload));

    auto client = drogon::HttpClient::newHttpClient("https://api.resend.com");
    client->sendRequest(
        req,
        [this, id, client](drogon::ReqResult result,
                           const drogon::HttpResponsePtr &resp) {
            bool ok = result == drogon::ReqResult::Ok && resp &&
                      static_cast<int>(resp->statusCode()) >= 200 &&
                      static_cast<int>(resp->statusCode()) < 300;
            try
            {
                if (ok)
                    db_.execute(
                        "UPDATE email_outbox SET sent_at=now(), last_error=NULL "
                        "WHERE id=$1",
                        pqxx::params{std::to_string(id)});
                else
                {
                    std::string detail =
                        result == drogon::ReqResult::Ok && resp
                            ? "http " + std::to_string(
                                          static_cast<int>(resp->statusCode())) +
                                  " " + printable_error(std::string(resp->body()))
                            : "network_error";
                    db_.execute(
                        "UPDATE email_outbox SET last_error=$2 WHERE id=$1",
                        pqxx::params{std::to_string(id), printable_error(detail)});
                }
            }
            catch (const std::exception &e)
            {
                LOG_WARN << "email status update failed";
            }
        },
        15);
}

void Mailer::process_pending(int max_emails)
{
    if (!configured())
        return;
    auto rows = db_.query(
        "SELECT id, recipient, subject, body FROM email_outbox "
        "WHERE sent_at IS NULL AND attempts < 5 ORDER BY created_at LIMIT $1::int",
        pqxx::params{std::to_string(max_emails)});
    for (const auto &row : rows)
    {
        // Reserve the attempt before dispatching so overlapping timer ticks do
        // not send the same message twice. The HTTP callback records success.
        auto reserved = db_.execute(
            "UPDATE email_outbox SET attempts=attempts+1 "
            "WHERE id=$1 AND sent_at IS NULL AND attempts < 5",
            pqxx::params{row["id"]});
        if (reserved == 0)
            continue;
        send_async(std::stoll(row["id"]), row["recipient"], row["subject"],
                   row["body"]);
    }
}

Json::Value Mailer::status() const
{
    Json::Value out(Json::objectValue);
    out["configured"] = configured();
    auto rows = db_.query(
        "SELECT count(*) FILTER (WHERE sent_at IS NULL) AS pending, "
        "count(*) FILTER (WHERE sent_at IS NOT NULL AND created_at > now()-interval '24 hours') AS sent_24h, "
        "count(*) FILTER (WHERE sent_at IS NULL AND attempts >= 5) AS failed "
        "FROM email_outbox");
    if (!rows.empty())
    {
        out["pending"] = Json::Value::Int64(rows[0].as_i64("pending"));
        out["sent_24h"] = Json::Value::Int64(rows[0].as_i64("sent_24h"));
        out["failed"] = Json::Value::Int64(rows[0].as_i64("failed"));
    }
    return out;
}

}  // namespace df
