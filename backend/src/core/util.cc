#include "core/util.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

#include <magic.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>

namespace df {
namespace {

constexpr char kB64[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string b64url_from_b64(std::string value)
{
    for (auto &c : value)
    {
        if (c == '+')
            c = '-';
        else if (c == '/')
            c = '_';
    }
    while (!value.empty() && value.back() == '=')
        value.pop_back();
    return value;
}

bool is_utf8(std::string_view text)
{
    size_t i = 0;
    while (i < text.size())
    {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80)
        {
            ++i;
            continue;
        }
        size_t extra = 0;
        uint32_t code = 0;
        uint32_t min_code = 0;
        if ((c & 0xE0) == 0xC0)
        {
            extra = 1;
            code = c & 0x1F;
            min_code = 0x80;
        }
        else if ((c & 0xF0) == 0xE0)
        {
            extra = 2;
            code = c & 0x0F;
            min_code = 0x800;
        }
        else if ((c & 0xF8) == 0xF0)
        {
            extra = 3;
            code = c & 0x07;
            min_code = 0x10000;
        }
        else
            return false;
        if (i + extra >= text.size())
            return false;
        for (size_t j = 1; j <= extra; ++j)
        {
            unsigned char cont = static_cast<unsigned char>(text[i + j]);
            if ((cont & 0xC0) != 0x80)
                return false;
            code = (code << 6) | (cont & 0x3F);
        }
        if (code < min_code || code > 0x10FFFFu || (code >= 0xD800u && code <= 0xDFFFu))
            return false;
        i += extra + 1;
    }
    return true;
}

std::string truncate_utf8(std::string value, size_t max_bytes)
{
    if (value.size() <= max_bytes)
        return value;
    size_t cut = max_bytes;
    while (cut > 0 &&
           (static_cast<unsigned char>(value[cut]) & 0xC0) == 0x80)
        --cut;
    value.resize(cut);
    return value;
}

std::string read_head(const std::string &path, size_t limit)
{
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return {};
    std::string data(limit, '\0');
    in.read(data.data(), static_cast<std::streamsize>(limit));
    data.resize(static_cast<size_t>(in.gcount()));
    return data;
}

std::string zip_document_kind(const std::string &head)
{
    if (head.find("word/document.xml") != std::string::npos ||
        head.find("word/") != std::string::npos)
        return "docx";
    if (head.find("xl/workbook.xml") != std::string::npos ||
        head.find("xl/") != std::string::npos)
        return "xlsx";
    if (head.find("ppt/presentation.xml") != std::string::npos ||
        head.find("ppt/") != std::string::npos)
        return "pptx";
    if (head.find("application/vnd.oasis.opendocument.text") !=
        std::string::npos)
        return "odt";
    if (head.find("application/vnd.oasis.opendocument.spreadsheet") !=
        std::string::npos)
        return "ods";
    if (head.find("application/vnd.oasis.opendocument.presentation") !=
        std::string::npos)
        return "odp";
    return {};
}

std::optional<std::pair<int, int>> jpeg_size(const std::string &data)
{
    size_t i = 2;
    while (i + 9 < data.size())
    {
        if (static_cast<unsigned char>(data[i]) != 0xFF)
        {
            ++i;
            continue;
        }
        unsigned char marker = static_cast<unsigned char>(data[i + 1]);
        if (marker == 0xD8 || marker == 0xD9)
        {
            i += 2;
            continue;
        }
        if (i + 4 > data.size())
            break;
        int len = (static_cast<unsigned char>(data[i + 2]) << 8) |
                  static_cast<unsigned char>(data[i + 3]);
        if (len < 2 || i + 2 + static_cast<size_t>(len) > data.size())
            break;
        if ((marker >= 0xC0 && marker <= 0xC3) ||
            (marker >= 0xC5 && marker <= 0xC7) ||
            (marker >= 0xC9 && marker <= 0xCB) ||
            (marker >= 0xCD && marker <= 0xCF))
        {
            int h = (static_cast<unsigned char>(data[i + 5]) << 8) |
                    static_cast<unsigned char>(data[i + 6]);
            int w = (static_cast<unsigned char>(data[i + 7]) << 8) |
                    static_cast<unsigned char>(data[i + 8]);
            return std::make_pair(w, h);
        }
        i += 2 + static_cast<size_t>(len);
    }
    return std::nullopt;
}

}  // namespace

std::string utf8_prefix(std::string_view value, size_t max_bytes)
{
    return truncate_utf8(std::string(value), max_bytes);
}

std::string random_bytes(size_t n)
{
    std::string out(n, '\0');
    if (n > 0 && RAND_bytes(reinterpret_cast<unsigned char *>(out.data()),
                            static_cast<int>(n)) != 1)
        throw std::runtime_error("secure random generation failed");
    return out;
}

std::string base64_encode(std::string_view data)
{
    std::string out(4 * ((data.size() + 2) / 3), '\0');
    int len = EVP_EncodeBlock(
        reinterpret_cast<unsigned char *>(out.data()),
        reinterpret_cast<const unsigned char *>(data.data()),
        static_cast<int>(data.size()));
    out.resize(static_cast<size_t>(len));
    return out;
}

std::optional<std::string> base64_decode(std::string_view text)
{
    std::string cleaned;
    cleaned.reserve(text.size() + 3);
    for (char c : text)
    {
        if (c == '\n' || c == '\r' || c == ' ' || c == '\t')
            continue;
        cleaned.push_back(c);
    }
    while (cleaned.size() % 4 != 0)
        cleaned.push_back('=');
    std::string out(3 * (cleaned.size() / 4), '\0');
    int len = EVP_DecodeBlock(
        reinterpret_cast<unsigned char *>(out.data()),
        reinterpret_cast<const unsigned char *>(cleaned.data()),
        static_cast<int>(cleaned.size()));
    if (len < 0)
        return std::nullopt;
    size_t padded = 0;
    if (!cleaned.empty() && cleaned.back() == '=')
        ++padded;
    if (cleaned.size() > 1 && cleaned[cleaned.size() - 2] == '=')
        ++padded;
    out.resize(static_cast<size_t>(len) - padded);
    return out;
}

std::string base64url_encode(std::string_view data)
{
    return b64url_from_b64(base64_encode(data));
}

std::string sha256_raw(std::string_view data)
{
    std::string out(32, '\0');
    unsigned int len = 0;
    EVP_Digest(data.data(), data.size(),
               reinterpret_cast<unsigned char *>(out.data()), &len,
               EVP_sha256(), nullptr);
    out.resize(len);
    return out;
}

std::string sha256_hex(std::string_view data)
{
    auto raw = sha256_raw(data);
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(raw.size() * 2);
    for (unsigned char c : raw)
    {
        out.push_back(hex[c >> 4]);
        out.push_back(hex[c & 0xF]);
    }
    return out;
}

std::string hmac_sha256_raw(std::string_view key, std::string_view data)
{
    std::string out(32, '\0');
    unsigned int len = 0;
    HMAC(EVP_sha256(), key.data(), static_cast<int>(key.size()),
         reinterpret_cast<const unsigned char *>(data.data()), data.size(),
         reinterpret_cast<unsigned char *>(out.data()), &len);
    out.resize(len);
    return out;
}

bool constant_time_equal(std::string_view a, std::string_view b)
{
    if (a.size() != b.size())
        return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    return diff == 0;
}

std::string uuid4()
{
    auto raw = random_bytes(16);
    raw[6] = static_cast<char>((raw[6] & 0x0F) | 0x40);
    raw[8] = static_cast<char>((raw[8] & 0x3F) | 0x80);
    static constexpr char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(36);
    for (size_t i = 0; i < raw.size(); ++i)
    {
        if (i == 4 || i == 6 || i == 8 || i == 10)
            out.push_back('-');
        unsigned char c = static_cast<unsigned char>(raw[i]);
        out.push_back(hex[c >> 4]);
        out.push_back(hex[c & 0xF]);
    }
    return out;
}

bool is_uuid(std::string_view value)
{
    if (value.size() != 36)
        return false;
    for (size_t i = 0; i < value.size(); ++i)
    {
        if (i == 8 || i == 13 || i == 18 || i == 23)
        {
            if (value[i] != '-')
                return false;
        }
        else if (!std::isxdigit(static_cast<unsigned char>(value[i])))
            return false;
    }
    return true;
}

std::string lower(std::string_view value)
{
    std::string out(value);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return out;
}

std::string trim(std::string_view value)
{
    size_t begin = 0, end = value.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(value[begin])))
        ++begin;
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(value[end - 1])))
        --end;
    return std::string(value.substr(begin, end - begin));
}

bool starts_with(std::string_view value, std::string_view prefix)
{
    return value.size() >= prefix.size() &&
           value.substr(0, prefix.size()) == prefix;
}

bool ends_with(std::string_view value, std::string_view suffix)
{
    return value.size() >= suffix.size() &&
           value.substr(value.size() - suffix.size()) == suffix;
}

std::vector<std::string> split(std::string_view value, char sep)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= value.size())
    {
        size_t pos = value.find(sep, start);
        if (pos == std::string_view::npos)
        {
            out.emplace_back(value.substr(start));
            break;
        }
        out.emplace_back(value.substr(start, pos - start));
        start = pos + 1;
    }
    return out;
}

std::string join(const std::vector<std::string> &parts, std::string_view sep)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i)
    {
        if (i)
            out.append(sep);
        out.append(parts[i]);
    }
    return out;
}

std::string replace_all(std::string value, std::string_view from,
                        std::string_view to)
{
    if (from.empty())
        return value;
    size_t pos = 0;
    while ((pos = value.find(from, pos)) != std::string::npos)
    {
        value.replace(pos, from.size(), to);
        pos += to.size();
    }
    return value;
}

namespace {

std::string strip_bidi_controls(std::string_view input)
{
    std::string out;
    out.reserve(input.size());
    for (size_t i = 0; i < input.size();)
    {
        unsigned char b0 = static_cast<unsigned char>(input[i]);
        if (b0 == 0xE2 && i + 2 < input.size())
        {
            unsigned char b1 = static_cast<unsigned char>(input[i + 1]);
            unsigned char b2 = static_cast<unsigned char>(input[i + 2]);
            if ((b1 == 0x80 && (b2 == 0x8E || b2 == 0x8F || (b2 >= 0xAA && b2 <= 0xAE))) ||
                (b1 == 0x81 && b2 >= 0xA6 && b2 <= 0xA9))
            {
                i += 3;
                continue;
            }
        }
        out.push_back(input[i]);
        ++i;
    }
    return out;
}

int parse_strict_positive(std::string_view token)
{
    if (token.empty() || token.size() > 9)
        throw ApiError(400, "invalid_pages", "Invalid page number");
    long long value = 0;
    for (char c : token)
    {
        if (c < '0' || c > '9')
            throw ApiError(400, "invalid_pages", "Invalid page number");
        value = value * 10 + (c - '0');
    }
    if (value < 1 || value > 1000000)
        throw ApiError(400, "invalid_pages", "Page number out of range");
    return static_cast<int>(value);
}

std::optional<std::pair<int, int>> tiff_size(const std::string &data)
{
    if (data.size() < 8)
        return std::nullopt;
    bool le = (data[0] == 'I' && data[1] == 'I');
    bool be = (data[0] == 'M' && data[1] == 'M');
    if (!le && !be)
        return std::nullopt;
    auto u16 = [&](size_t pos) -> uint16_t {
        auto b0 = static_cast<uint16_t>(static_cast<unsigned char>(data[pos]));
        auto b1 = static_cast<uint16_t>(static_cast<unsigned char>(data[pos + 1]));
        return le ? static_cast<uint16_t>(b0 | (b1 << 8))
                  : static_cast<uint16_t>((b0 << 8) | b1);
    };
    auto u32 = [&](size_t pos) -> uint32_t {
        auto b0 = static_cast<uint32_t>(static_cast<unsigned char>(data[pos]));
        auto b1 = static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 1]));
        auto b2 = static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 2]));
        auto b3 = static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 3]));
        return le ? (b0 | (b1 << 8) | (b2 << 16) | (b3 << 24))
                  : ((b0 << 24) | (b1 << 16) | (b2 << 8) | b3);
    };
    if (u16(2) != 42)
        return std::nullopt;
    size_t offset = u32(4);
    if (offset + 2 > data.size())
        return std::nullopt;
    uint16_t entries = u16(offset);
    offset += 2;
    uint32_t w = 0, h = 0;
    for (uint16_t i = 0; i < entries && offset + 12 <= data.size(); ++i, offset += 12)
    {
        uint16_t tag = u16(offset);
        uint16_t type = u16(offset + 2);
        uint32_t val = (type == 3) ? u16(offset + 8) : u32(offset + 8);
        if (tag == 256)
            w = val;
        else if (tag == 257)
            h = val;
    }
    if (w == 0 || h == 0 || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu)
        return std::nullopt;
    return std::make_pair(static_cast<int>(w), static_cast<int>(h));
}

}  // namespace

std::string sanitize_filename(std::string_view name)
{
    auto clean_bidi = strip_bidi_controls(name);
    std::string out;
    out.reserve(clean_bidi.size());
    for (char c : clean_bidi)
    {
        unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F)
            continue;
        if (c == '/' || c == '\\' || c == ':' || c == ';' || c == '"' ||
            c == '<' || c == '>' || c == '|' || c == '?' || c == '*')
            continue;
        out.push_back(c);
    }
    out = trim(out);
    while (!out.empty() && out.front() == '.')
        out.erase(out.begin());
    while (out.find("  ") != std::string::npos)
        out = replace_all(out, "  ", " ");
    if (out.empty())
        out = "document";
    auto dot = out.find_last_of('.');
    std::string ext;
    std::string stem = out;
    if (dot != std::string::npos && dot > 0 && out.size() - dot <= 12)
    {
        ext = out.substr(dot);
        stem = out.substr(0, dot);
    }
    stem = truncate_utf8(stem, 160);
    if (stem.empty())
        stem = "document";
    out = stem + ext;
    if (out.size() > 180)
        out = truncate_utf8(out, 180);
    return out;
}

std::string sanitize_label(std::string_view value, size_t max_bytes)
{
    auto clean_bidi = strip_bidi_controls(value);
    std::string out;
    out.reserve(clean_bidi.size());
    for (char c : clean_bidi)
    {
        unsigned char u = static_cast<unsigned char>(c);
        if (u < 0x20 || u == 0x7F)
            continue;
        out.push_back(c);
    }
    out = trim(out);
    while (out.find("  ") != std::string::npos)
        out = replace_all(out, "  ", " ");
    return truncate_utf8(out, max_bytes);
}

std::string escape_like(std::string_view value)
{
    std::string escaped;
    escaped.reserve(value.size());
    for (char c : value)
    {
        if (c == '\\' || c == '%' || c == '_')
            escaped.push_back('\\');
        escaped.push_back(c);
    }
    return escaped;
}

bool is_valid_utf8(std::string_view text)
{
    return is_utf8(text);
}

std::string sanitize_utf8(std::string_view text)
{
    if (is_utf8(text))
        return std::string(text);
    std::string out;
    out.reserve(text.size());
    size_t i = 0;
    while (i < text.size())
    {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x80)
        {
            out.push_back(static_cast<char>(c));
            ++i;
            continue;
        }
        size_t len = ((c & 0xE0) == 0xC0) ? 2 : ((c & 0xF0) == 0xE0) ? 3 : ((c & 0xF8) == 0xF0) ? 4 : 0;
        if (len >= 2 && i + len <= text.size() && is_utf8(text.substr(i, len)))
        {
            out.append(text.substr(i, len));
            i += len;
        }
        else
        {
            out.append("\xEF\xBF\xBD");
            ++i;
        }
    }
    return out;
}

bool is_safe_image_data_url(std::string_view url)
{
    static constexpr std::string_view prefixes[] = {
        "data:image/png;base64,",
        "data:image/jpeg;base64,",
        "data:image/jpg;base64,",
        "data:image/webp;base64,",
    };
    auto head = lower(url.substr(0, 32));
    for (auto prefix : prefixes)
    {
        if (starts_with(head, prefix))
            return url.size() > prefix.size();
    }
    return false;
}

std::string safe_hex_color(std::string_view value, std::string_view fallback)
{
    auto trimmed = trim(value);
    if ((trimmed.size() == 4 || trimmed.size() == 7) && trimmed[0] == '#')
    {
        bool ok = true;
        for (size_t i = 1; i < trimmed.size(); ++i)
        {
            if (!std::isxdigit(static_cast<unsigned char>(trimmed[i])))
            {
                ok = false;
                break;
            }
        }
        if (ok)
            return trimmed;
    }
    return std::string(fallback);
}

std::string url_encode(std::string_view value)
{
    static constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value)
    {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')
            out.push_back(static_cast<char>(c));
        else if (c == ' ')
            out.push_back('+');
        else
        {
            out.push_back('%');
            out.push_back(hex[c >> 4]);
            out.push_back(hex[c & 0xF]);
        }
    }
    return out;
}

std::string html_escape(std::string_view value)
{
    std::string out;
    for (char c : value)
    {
        switch (c)
        {
            case '&':
                out += "&amp;";
                break;
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '"':
                out += "&quot;";
                break;
            case '\'':
                out += "&#39;";
                break;
            default:
                out.push_back(c);
        }
    }
    return out;
}

std::string printable_error(std::string_view value)
{
    std::string out;
    for (char c : value)
    {
        if (c == '\n' || c == '\r' || c == '\t')
            out.push_back(' ');
        else if (static_cast<unsigned char>(c) < 0x20)
            continue;
        else
            out.push_back(c);
        if (out.size() >= 400)
            break;
    }
    out = trim(out);
    while (out.find("  ") != std::string::npos)
        out = replace_all(out, "  ", " ");
    return out;
}

std::string now_iso8601()
{
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

std::string sql_timestamp_to_iso(std::string_view value)
{
    std::string s(value);
    if (s.empty())
        return {};
    if (s.size() >= 19 && s[10] == ' ')
        s[10] = 'T';
    if (s.size() > 19)
    {
        auto plus = s.find_first_of("+", 19);
        if (plus != std::string::npos)
            s.resize(plus);
        if (!s.empty() && s.back() == 'Z')
            s.pop_back();
        if (s.size() > 19)
            s.resize(19);
    }
    if (s.size() == 19)
        s.push_back('Z');
    return s;
}

std::string iso_from_epoch(long long seconds)
{
    std::time_t t = static_cast<std::time_t>(seconds);
    std::tm tm{};
    gmtime_r(&t, &tm);
    char buf[32];
    std::strftime(buf, sizeof(buf), "%Y-%m-%dT%H:%M:%SZ", &tm);
    return buf;
}

long long epoch_now()
{
    return static_cast<long long>(std::time(nullptr));
}

long long epoch_from_sql(std::string_view value)
{
    std::string s(value);
    if (s.size() < 19)
        return 0;
    std::tm tm{};
    tm.tm_year = std::stoi(s.substr(0, 4)) - 1900;
    tm.tm_mon = std::stoi(s.substr(5, 2)) - 1;
    tm.tm_mday = std::stoi(s.substr(8, 2));
    tm.tm_hour = std::stoi(s.substr(11, 2));
    tm.tm_min = std::stoi(s.substr(14, 2));
    tm.tm_sec = std::stoi(s.substr(17, 2));
    return static_cast<long long>(timegm(&tm));
}

std::string aes_gcm_encrypt(std::string_view key, std::string_view plaintext,
                            std::string_view aad)
{
    if (key.size() != 32)
        throw std::runtime_error("invalid encryption key length");
    std::string nonce = random_bytes(12);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        throw std::runtime_error("cipher init failed");
    std::string out(plaintext.size() + 16, '\0');
    int len = 0, total = 0;
    bool ok =
        EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) ==
            1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1 &&
        EVP_EncryptInit_ex(
            ctx, nullptr, nullptr,
            reinterpret_cast<const unsigned char *>(key.data()),
            reinterpret_cast<const unsigned char *>(nonce.data())) == 1;
    if (ok && !aad.empty())
        ok = EVP_EncryptUpdate(
                 ctx, nullptr, &len,
                 reinterpret_cast<const unsigned char *>(aad.data()),
                 static_cast<int>(aad.size())) == 1;
    if (ok && !plaintext.empty())
        ok = EVP_EncryptUpdate(
                 ctx, reinterpret_cast<unsigned char *>(out.data()), &len,
                 reinterpret_cast<const unsigned char *>(plaintext.data()),
                 static_cast<int>(plaintext.size())) == 1;
    total = len;
    if (ok)
        ok = EVP_EncryptFinal_ex(
                 ctx, reinterpret_cast<unsigned char *>(out.data()) + total,
                 &len) == 1;
    total += len;
    std::string tag(16, '\0');
    if (ok)
        ok = EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, tag.data()) ==
             1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok)
        throw std::runtime_error("encryption failed");
    out.resize(static_cast<size_t>(total));
    return nonce + out + tag;
}

std::optional<std::string> aes_gcm_decrypt(std::string_view key,
                                           std::string_view blob,
                                           std::string_view aad)
{
    if (key.size() != 32 || blob.size() < 28)
        return std::nullopt;
    std::string_view nonce = blob.substr(0, 12);
    std::string_view cipher = blob.substr(12, blob.size() - 28);
    std::string_view tag = blob.substr(blob.size() - 16);
    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    if (!ctx)
        return std::nullopt;
    std::string out(cipher.size() + 16, '\0');
    int len = 0, total = 0;
    bool ok =
        EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) ==
            1 &&
        EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1 &&
        EVP_DecryptInit_ex(
            ctx, nullptr, nullptr,
            reinterpret_cast<const unsigned char *>(key.data()),
            reinterpret_cast<const unsigned char *>(nonce.data())) == 1;
    if (ok && !aad.empty())
        ok = EVP_DecryptUpdate(
                 ctx, nullptr, &len,
                 reinterpret_cast<const unsigned char *>(aad.data()),
                 static_cast<int>(aad.size())) == 1;
    if (ok && !cipher.empty())
        ok = EVP_DecryptUpdate(
                 ctx, reinterpret_cast<unsigned char *>(out.data()), &len,
                 reinterpret_cast<const unsigned char *>(cipher.data()),
                 static_cast<int>(cipher.size())) == 1;
    total = len;
    if (ok)
        ok = EVP_CIPHER_CTX_ctrl(
                 ctx, EVP_CTRL_GCM_SET_TAG, 16,
                 const_cast<char *>(tag.data())) == 1;
    if (ok)
        ok = EVP_DecryptFinal_ex(
                 ctx, reinterpret_cast<unsigned char *>(out.data()) + total,
                 &len) == 1;
    total += len;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok)
        return std::nullopt;
    out.resize(static_cast<size_t>(total));
    return out;
}

std::string json_str(const Json::Value &v, const std::string &key,
                     const std::string &fallback)
{
    if (!v.isObject() || !v.isMember(key) || !v[key].isString())
        return fallback;
    return v[key].asString();
}

long long json_int(const Json::Value &v, const std::string &key,
                   long long fallback)
{
    if (!v.isObject() || !v.isMember(key))
        return fallback;
    const auto &value = v[key];
    if (value.isInt64())
        return value.asInt64();
    if (value.isUInt64())
        return static_cast<long long>(value.asUInt64());
    if (value.isDouble())
        return static_cast<long long>(value.asDouble());
    if (value.isString())
    {
        try
        {
            return std::stoll(value.asString());
        }
        catch (...)
        {
            return fallback;
        }
    }
    return fallback;
}

bool json_bool(const Json::Value &v, const std::string &key, bool fallback)
{
    if (!v.isObject() || !v.isMember(key))
        return fallback;
    const auto &value = v[key];
    if (value.isBool())
        return value.asBool();
    if (value.isInt())
        return value.asInt() != 0;
    if (value.isString())
        return value.asString() == "true" || value.asString() == "1";
    return fallback;
}

std::string json_dump(const Json::Value &v)
{
    Json::StreamWriterBuilder builder;
    builder["indentation"] = "";
    builder["emitUTF8"] = true;
    return Json::writeString(builder, v);
}

void sanitize_json(Json::Value &value)
{
    if (value.isString())
    {
        auto text = value.asString();
        bool changed = false;
        for (auto &c : text)
            if (c == '\0')
            {
                c = ' ';
                changed = true;
            }
        if (changed)
            value = text;
        return;
    }
    if (value.isArray())
    {
        for (auto &item : value)
            sanitize_json(item);
        return;
    }
    if (value.isObject())
    {
        for (const auto &name : value.getMemberNames())
            sanitize_json(value[name]);
    }
}

Json::Value json_parse(std::string_view text)
{
    Json::CharReaderBuilder builder;
    builder["failIfExtra"] = true;
    std::unique_ptr<Json::CharReader> reader(builder.newCharReader());
    Json::Value value;
    std::string errors;
    if (!reader->parse(text.data(), text.data() + text.size(), &value,
                       &errors))
        throw ApiError(400, "invalid_json", "Malformed JSON body");
    sanitize_json(value);
    return value;
}

FileInfo sniff_file(const std::string &path, std::string_view filename)
{
    FileInfo info;
    std::string head = read_head(path, 8192);
    if (head.empty())
    {
        info.reason = "empty file";
        return info;
    }

    magic_t magic = magic_open(MAGIC_MIME_TYPE);
    std::string mime;
    if (magic && magic_load(magic, nullptr) == 0)
    {
        const char *detected = magic_buffer(magic, head.data(), head.size());
        if (detected)
            mime = lower(detected);
    }
    if (magic)
        magic_close(magic);

    if (mime.empty())
        mime = "application/octet-stream";

    // Some distributions identify OOXML/ODF as generic zip or octet-stream.
    if (mime == "application/zip" || mime == "application/octet-stream" ||
        mime.find("officedocument") == std::string::npos)
    {
        auto kind = zip_document_kind(head);
        if (!kind.empty())
        {
            if (kind == "docx")
                mime = "application/vnd.openxmlformats-officedocument."
                       "wordprocessingml.document";
            else if (kind == "xlsx")
                mime = "application/vnd.openxmlformats-officedocument."
                       "spreadsheetml.sheet";
            else if (kind == "pptx")
                mime = "application/vnd.openxmlformats-officedocument."
                       "presentationml.presentation";
            else if (kind == "odt")
                mime = "application/vnd.oasis.opendocument.text";
            else if (kind == "ods")
                mime = "application/vnd.oasis.opendocument.spreadsheet";
            else if (kind == "odp")
                mime = "application/vnd.oasis.opendocument.presentation";
        }
    }

    if (starts_with(head, "%PDF-"))
        mime = "application/pdf";
    if (mime == "text/rtf")
        mime = "application/rtf";

    if (mime == "application/octet-stream")
    {
        std::string_view trimmed(head);
        if (trimmed.find('\0') == std::string_view::npos && is_utf8(trimmed))
            mime = "text/plain";
    }

    static const std::vector<std::pair<std::string, std::string>> allowed = {
        {"application/pdf", ".pdf"},
        {"image/png", ".png"},
        {"image/jpeg", ".jpg"},
        {"image/tiff", ".tiff"},
        {"image/webp", ".webp"},
        {"text/plain", ".txt"},
        {"application/rtf", ".rtf"},
        {"application/msword", ".doc"},
        {"application/vnd.ms-excel", ".xls"},
        {"application/vnd.ms-powerpoint", ".ppt"},
        {"application/vnd.openxmlformats-officedocument.wordprocessingml."
         "document",
         ".docx"},
        {"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet",
         ".xlsx"},
        {"application/vnd.openxmlformats-officedocument.presentationml."
         "presentation",
         ".pptx"},
        {"application/vnd.oasis.opendocument.text", ".odt"},
        {"application/vnd.oasis.opendocument.spreadsheet", ".ods"},
        {"application/vnd.oasis.opendocument.presentation", ".odp"},
    };

    for (const auto &[candidate, ext] : allowed)
    {
        if (mime == candidate)
        {
            info.mime = mime;
            info.extension = ext;
            info.allowed = true;
            return info;
        }
    }

    info.mime = mime;
    info.reason = "unsupported file type";
    (void)filename;
    return info;
}

bool is_text_mime(std::string_view mime)
{
    return mime == "text/plain";
}
bool is_pdf_mime(std::string_view mime)
{
    return mime == "application/pdf";
}
bool is_image_mime(std::string_view mime)
{
    return mime == "image/png" || mime == "image/jpeg" ||
           mime == "image/tiff" || mime == "image/webp";
}
bool is_office_mime(std::string_view mime)
{
    return mime.find("wordprocessingml") != std::string::npos ||
           mime.find("spreadsheetml") != std::string::npos ||
           mime.find("presentationml") != std::string::npos ||
           mime.find("opendocument") != std::string::npos ||
           mime == "application/msword" || mime == "application/vnd.ms-excel" ||
           mime == "application/vnd.ms-powerpoint";
}

std::string extension_for_mime(std::string_view mime)
{
    if (mime == "application/pdf")
        return ".pdf";
    if (mime == "image/png")
        return ".png";
    if (mime == "image/jpeg")
        return ".jpg";
    if (mime == "image/tiff")
        return ".tiff";
    if (mime == "image/webp")
        return ".webp";
    if (mime == "text/plain")
        return ".txt";
    if (mime == "application/rtf")
        return ".rtf";
    if (mime == "application/msword")
        return ".doc";
    if (mime == "application/vnd.ms-excel")
        return ".xls";
    if (mime == "application/vnd.ms-powerpoint")
        return ".ppt";
    if (mime == "application/zip")
        return ".zip";
    if (mime.find("wordprocessingml") != std::string::npos)
        return ".docx";
    if (mime.find("spreadsheetml") != std::string::npos)
        return ".xlsx";
    if (mime.find("presentationml") != std::string::npos)
        return ".pptx";
    if (mime.find("opendocument.text") != std::string::npos)
        return ".odt";
    if (mime.find("opendocument.spreadsheet") != std::string::npos)
        return ".ods";
    if (mime.find("opendocument.presentation") != std::string::npos)
        return ".odp";
    return ".bin";
}

std::optional<std::pair<int, int>> image_dimensions(const std::string &path)
{
    std::string data = read_head(path, 65536);
    if (data.size() > 24 && data.compare(0, 8, "\x89PNG\r\n\x1a\n", 8) == 0)
    {
        auto be32 = [&](size_t pos) -> uint32_t {
            return (static_cast<uint32_t>(static_cast<unsigned char>(data[pos])) << 24) |
                   (static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 1])) << 16) |
                   (static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 2])) << 8) |
                   static_cast<uint32_t>(static_cast<unsigned char>(data[pos + 3]));
        };
        uint32_t w = be32(16);
        uint32_t h = be32(20);
        if (w == 0 || h == 0 || w > 0x7FFFFFFFu || h > 0x7FFFFFFFu)
            return std::nullopt;
        return std::make_pair(static_cast<int>(w), static_cast<int>(h));
    }
    if (data.size() > 8 &&
        ((data[0] == 'I' && data[1] == 'I') || (data[0] == 'M' && data[1] == 'M')))
        return tiff_size(data);
    if (data.size() > 4 && static_cast<unsigned char>(data[0]) == 0xFF &&
        static_cast<unsigned char>(data[1]) == 0xD8)
        return jpeg_size(data);
    if (data.size() > 30 && data.compare(0, 4, "RIFF") == 0 &&
        data.compare(8, 4, "WEBP") == 0)
    {
        if (data.compare(12, 4, "VP8X") == 0)
        {
            int w = 1 + ((static_cast<unsigned char>(data[24])) |
                         (static_cast<unsigned char>(data[25]) << 8) |
                         (static_cast<unsigned char>(data[26]) << 16));
            int h = 1 + ((static_cast<unsigned char>(data[27])) |
                         (static_cast<unsigned char>(data[28]) << 8) |
                         (static_cast<unsigned char>(data[29]) << 16));
            return std::make_pair(w, h);
        }
        if (data.compare(12, 4, "VP8L") == 0 && data.size() > 25)
        {
            unsigned char b0 = static_cast<unsigned char>(data[21]);
            unsigned char b1 = static_cast<unsigned char>(data[22]);
            unsigned char b2 = static_cast<unsigned char>(data[23]);
            unsigned char b3 = static_cast<unsigned char>(data[24]);
            int w = 1 + (((b1 & 0x3F) << 8) | b0);
            int h = 1 + (((b3 & 0x0F) << 10) | (b2 << 2) | ((b1 & 0xC0) >> 6));
            return std::make_pair(w, h);
        }
        if (data.compare(12, 4, "VP8 ") == 0 && data.size() > 30 &&
            data.compare(23, 3, "\x9d\x01\x2a", 3) == 0)
        {
            int w = (static_cast<unsigned char>(data[26]) |
                     (static_cast<unsigned char>(data[27]) << 8)) & 0x3FFF;
            int h = (static_cast<unsigned char>(data[28]) |
                     (static_cast<unsigned char>(data[29]) << 8)) & 0x3FFF;
            return std::make_pair(w, h);
        }
    }
    return std::nullopt;
}

std::vector<int> parse_page_selection(std::string_view spec, int page_count)
{
    if (page_count <= 0)
        throw ApiError(400, "invalid_pages", "Document has no pages");
    std::vector<int> pages;
    std::string s = lower(trim(spec));
    if (s.empty())
        throw ApiError(400, "invalid_pages", "Page selection is empty");
    if (s == "all" || s == "1-z")
    {
        for (int i = 1; i <= page_count; ++i)
            pages.push_back(i);
        return pages;
    }
    for (const auto &raw : split(s, ','))
    {
        auto token = trim(raw);
        if (token.empty())
            continue;
        if (token.find('-') == std::string::npos)
        {
            if (token == "z")
                pages.push_back(page_count);
            else
            {
                int n = parse_strict_positive(token);
                if (n < 1 || n > page_count)
                    throw ApiError(400, "invalid_pages",
                                   "Page number out of range");
                pages.push_back(n);
            }
            continue;
        }
        auto dash = token.find('-');
        std::string a = trim(token.substr(0, dash));
        std::string b = trim(token.substr(dash + 1));
        int first = (a == "z") ? page_count : parse_strict_positive(a);
        int last = (b == "z") ? page_count : parse_strict_positive(b);
        if (first < 1 || last > page_count || first > last)
            throw ApiError(400, "invalid_pages", "Page range out of bounds");
        for (int i = first; i <= last; ++i)
            pages.push_back(i);
        if (pages.size() > 5000)
            throw ApiError(400, "invalid_pages", "Page selection too large");
    }
    if (pages.empty())
        throw ApiError(400, "invalid_pages", "Page selection is empty");
    return pages;
}

}  // namespace df
