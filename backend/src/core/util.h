#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include <json/json.h>

namespace df {

struct ApiError : std::runtime_error
{
    int status;
    std::string code;
    Json::Value details;

    ApiError(int status, std::string code, std::string message,
             Json::Value details = Json::Value::nullSingleton())
        : std::runtime_error(std::move(message)), status(status),
          code(std::move(code)), details(std::move(details))
    {
    }
};

std::string random_bytes(size_t n);
std::string base64_encode(std::string_view data);
std::optional<std::string> base64_decode(std::string_view text);
std::string base64url_encode(std::string_view data);
std::string sha256_raw(std::string_view data);
std::string sha256_hex(std::string_view data);
std::string hmac_sha256_raw(std::string_view key, std::string_view data);
bool constant_time_equal(std::string_view a, std::string_view b);
std::string uuid4();
bool is_uuid(std::string_view value);

std::string lower(std::string_view value);
// Longest prefix of at most max_bytes that does not split a UTF-8 sequence.
std::string utf8_prefix(std::string_view value, size_t max_bytes);
std::string trim(std::string_view value);
bool starts_with(std::string_view value, std::string_view prefix);
bool ends_with(std::string_view value, std::string_view suffix);
std::vector<std::string> split(std::string_view value, char sep);
std::string join(const std::vector<std::string> &parts, std::string_view sep);
std::string replace_all(std::string value, std::string_view from,
                        std::string_view to);
std::string sanitize_filename(std::string_view name);
// Sanitizes human-readable labels (display names, folders, token names):
// strips control/BiDi chars and trims while preserving punctuation & diacritics.
std::string sanitize_label(std::string_view value, size_t max_bytes = 120);
std::string escape_like(std::string_view value);
bool is_valid_utf8(std::string_view text);
std::string sanitize_utf8(std::string_view text);
bool is_safe_image_data_url(std::string_view url);
std::string safe_hex_color(std::string_view value, std::string_view fallback);
std::string url_encode(std::string_view value);
std::string html_escape(std::string_view value);
std::string printable_error(std::string_view value);

std::string now_iso8601();
std::string sql_timestamp_to_iso(std::string_view value);
std::string iso_from_epoch(long long seconds);
long long epoch_now();
long long epoch_from_sql(std::string_view value);

// AES-256-GCM; returns nonce||ciphertext||tag. Key must be 32 bytes.
std::string aes_gcm_encrypt(std::string_view key, std::string_view plaintext,
                            std::string_view aad = {});
std::optional<std::string> aes_gcm_decrypt(std::string_view key,
                                           std::string_view blob,
                                           std::string_view aad = {});

std::string json_str(const Json::Value &v, const std::string &key,
                     const std::string &fallback = {});
long long json_int(const Json::Value &v, const std::string &key,
                   long long fallback = 0);
bool json_bool(const Json::Value &v, const std::string &key,
               bool fallback = false);
std::string json_dump(const Json::Value &v);
Json::Value json_parse(std::string_view text);
void sanitize_json(Json::Value &value);

struct FileInfo
{
    std::string mime;
    std::string extension;
    bool allowed{false};
    std::string reason;
};

FileInfo sniff_file(const std::string &path, std::string_view filename);
bool is_text_mime(std::string_view mime);
bool is_pdf_mime(std::string_view mime);
bool is_image_mime(std::string_view mime);
bool is_office_mime(std::string_view mime);
std::string extension_for_mime(std::string_view mime);

std::optional<std::pair<int, int>> image_dimensions(const std::string &path);

// Splits a page specification such as "1-3,7,9-z" into explicit 1-based page
// numbers. Throws ApiError(400, "invalid_pages").
std::vector<int> parse_page_selection(std::string_view spec, int page_count);

}  // namespace df
