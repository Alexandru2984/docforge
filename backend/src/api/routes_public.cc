#include <unistd.h>

#include <filesystem>
#include <fstream>

#include <drogon/drogon.h>

#include "api/helpers.h"

namespace fs = std::filesystem;

namespace df {
namespace {

bool command_available(const std::string &name)
{
    const char *paths[] = {"/usr/local/bin", "/usr/bin", "/bin",
                           "/usr/local/sbin", "/usr/sbin", "/sbin"};
    for (auto directory : paths)
    {
        std::error_code ec;
        if (fs::exists(std::string(directory) + "/" + name, ec))
            return true;
    }
    return false;
}

Json::Value tool_capabilities()
{
    Json::Value tools(Json::objectValue);
    const std::pair<const char *, const char *> entries[] = {
        {"qpdf", "qpdf"},          {"poppler", "pdfinfo"},
        {"ghostscript", "gs"},     {"tesseract", "tesseract"},
        {"ocrmypdf", "ocrmypdf"},  {"libreoffice", "soffice"},
        {"img2pdf", "img2pdf"},    {"pdfimages", "pdfimages"},
        {"pdfsig", "pdfsig"},      {"zip", "zip"},
    };
    for (const auto &[name, binary] : entries)
        tools[name] = command_available(binary);
    return tools;
}

Json::Value capabilities(AppState &state)
{
    Json::Value out(Json::objectValue);
    out["name"] = "DocForge";
    out["version"] = DOCFORGE_VERSION;
    out["public_url"] = state.config.public_base_url;
    auto public_settings = state.settings.public_view();
    out["registration_mode"] = public_settings["registration_mode"];
    out["require_email_verification"] =
        public_settings["require_email_verification"];
    out["max_upload_bytes"] = public_settings["max_upload_bytes"];
    out["user_quota_bytes"] = public_settings["user_quota_bytes"];
    out["max_pages"] = public_settings["max_pages"];
    out["features"] = public_settings["features"];
    out["mail_configured"] = state.mailer.configured();
    out["email_delivery_note"] =
        state.mailer.configured()
            ? "Transactional email is delivered through Resend."
            : "Email delivery is not configured; invitations and reset links "
              "must be shared by an administrator.";
    out["tools"] = tool_capabilities();
    Json::Value formats(Json::arrayValue);
    for (const auto &format : {"pdf", "png", "jpeg", "tiff", "webp", "docx",
                               "xlsx", "pptx", "odt", "ods", "odp", "txt",
                               "rtf"})
        formats.append(format);
    out["input_formats"] = formats;
    out["ocr_languages"] = Json::Value(Json::arrayValue);
    std::error_code ec;
    if (fs::exists("/usr/share/tesseract-ocr/5/tessdata/ron.traineddata", ec))
        out["ocr_languages"].append("ron");
    if (fs::exists("/usr/share/tesseract-ocr/5/tessdata/eng.traineddata", ec))
        out["ocr_languages"].append("eng");
    return out;
}

}  // namespace

void register_public_routes(AppState &state);

void register_public_routes(AppState &state)
{
    route(state, "/health", {drogon::Get}, [&state](const HttpRequestPtr &req) {
        bool database = false;
        try
        {
            database = state.db.healthy();
        }
        catch (...)
        {
        }
        bool storage = ::access(state.storage.root().c_str(), W_OK) == 0;
        Json::Value out(Json::objectValue);
        out["status"] = database && storage ? "ok" : "degraded";
        out["service"] = "docforge";
        out["version"] = DOCFORGE_VERSION;
        out["time"] = now_iso8601();
        out["checks"] = Json::Value(Json::objectValue);
        out["checks"]["database"] = database;
        out["checks"]["storage"] = storage;
        return json_response(out, database && storage ? 200 : 503);
    });

    route(state, "/ready", {drogon::Get}, [&state](const HttpRequestPtr &req) {
        bool database = false;
        try
        {
            database = state.db.healthy();
        }
        catch (...)
        {
        }
        bool storage = ::access(state.storage.root().c_str(), W_OK) == 0;
        bool helpers = fs::exists(state.config.helpers_dir + "/overlay.py");
        Json::Value out(Json::objectValue);
        out["ready"] = database && storage && helpers;
        out["database"] = database;
        out["storage"] = storage;
        out["helpers"] = helpers;
        return json_response(out, out["ready"].asBool() ? 200 : 503);
    });

    route(state, "/api/v1/capabilities", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              return json_response(capabilities(state));
          });

    route(state, "/api/v1/openapi.yaml", {drogon::Get},
          [&state](const HttpRequestPtr &req) {
              auto path = state.config.helpers_dir +
                          "/../share/docforge/openapi.yaml";
              std::ifstream in(path, std::ios::binary);
              if (!in)
                  throw ApiError(404, "not_found",
                                 "API specification is not installed");
              std::string data((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
              auto response = drogon::HttpResponse::newHttpResponse();
              response->setStatusCode(drogon::k200OK);
              response->setContentTypeString("application/yaml; charset=utf-8");
              response->setBody(data);
              response->addHeader("Cache-Control", "public, max-age=300");
              return response;
          });
}

}  // namespace df
