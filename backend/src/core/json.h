#pragma once

#include <string>

#include <drogon/drogon.h>
#include <json/json.h>

namespace df {

using drogon::HttpRequestPtr;
using drogon::HttpResponsePtr;

HttpResponsePtr json_response(const Json::Value &body, int status = 200);
HttpResponsePtr api_error_response(const class ApiError &error);
HttpResponsePtr empty_response(int status = 204);
void apply_common_headers(const HttpRequestPtr &req,
                          const HttpResponsePtr &resp);
std::string client_ip(const HttpRequestPtr &req);
std::string request_id(const HttpRequestPtr &req);
Json::Value request_json(const HttpRequestPtr &req, size_t max_bytes = 1048576);
std::string request_user_agent(const HttpRequestPtr &req);

}  // namespace df
