#include "core/json.h"

#include <arpa/inet.h>

#include <regex>

#include "core/util.h"

namespace df {

HttpResponsePtr json_response(const Json::Value &body, int status)
{
    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    resp->setStatusCode(static_cast<drogon::HttpStatusCode>(status));
    resp->setContentTypeCode(drogon::CT_APPLICATION_JSON);
    return resp;
}

HttpResponsePtr api_error_response(const ApiError &error)
{
    Json::Value body(Json::objectValue);
    body["error"] = Json::Value(Json::objectValue);
    body["error"]["code"] = error.code;
    body["error"]["message"] = error.what();
    if (!error.details.isNull())
        body["error"]["details"] = error.details;
    return json_response(body, error.status);
}

HttpResponsePtr empty_response(int status)
{
    auto resp = drogon::HttpResponse::newHttpResponse();
    resp->setStatusCode(static_cast<drogon::HttpStatusCode>(status));
    return resp;
}

void apply_common_headers(const HttpRequestPtr &req,
                          const HttpResponsePtr &resp)
{
    if (!resp)
        return;
    resp->addHeader("X-Content-Type-Options", "nosniff");
    resp->addHeader("X-Frame-Options", "DENY");
    resp->addHeader("Referrer-Policy", "no-referrer");
    if (resp->getHeader("cache-control").empty())
        resp->addHeader("Cache-Control", "no-store, max-age=0");
    resp->addHeader("Pragma", "no-cache");
    resp->addHeader("X-Robots-Tag", "noindex, nofollow");
    resp->addHeader("Content-Security-Policy",
                    "default-src 'none'; frame-ancestors 'none'; base-uri 'none'");
    resp->addHeader("X-Request-ID", request_id(req));
}

std::string client_ip(const HttpRequestPtr &req)
{
    std::string candidate;
    if (req)
    {
        auto header = req->getHeader("x-real-ip");
        if (!header.empty())
            candidate = header;
        else if (req->getHeader("x-forwarded-for").empty())
            candidate = req->peerAddr().toIp();
    }
    candidate = trim(candidate);
    if (candidate.empty())
        return "127.0.0.1";
    in_addr v4{};
    in6_addr v6{};
    if (::inet_pton(AF_INET, candidate.c_str(), &v4) == 1 ||
        ::inet_pton(AF_INET6, candidate.c_str(), &v6) == 1)
        return candidate;
    return "127.0.0.1";
}

std::string request_id(const HttpRequestPtr &req)
{
    if (req)
    {
        auto candidate = req->getHeader("x-request-id");
        static const std::regex pattern("^[A-Za-z0-9_-]{8,64}$");
        if (std::regex_match(candidate, pattern))
            return candidate;
    }
    return uuid4();
}

Json::Value request_json(const HttpRequestPtr &req, size_t max_bytes)
{
    if (!req)
        throw ApiError(400, "invalid_request", "Missing request");
    const auto &body = req->body();
    if (body.empty())
        return Json::Value(Json::objectValue);
    if (body.size() > max_bytes)
        throw ApiError(413, "body_too_large", "Request body is too large");
    auto value = json_parse(body);
    if (!value.isObject())
        throw ApiError(400, "invalid_json", "Request body must be a JSON object");
    return value;
}

std::string request_user_agent(const HttpRequestPtr &req)
{
    if (!req)
        return {};
    auto value = req->getHeader("user-agent");
    if (value.size() > 300)
        value = utf8_prefix(value, 300);
    return printable_error(value);
}

}  // namespace df
