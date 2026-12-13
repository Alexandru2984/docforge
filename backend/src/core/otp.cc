#include "core/otp.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include <openssl/evp.h>
#include <openssl/hmac.h>

#include "core/util.h"

namespace df {
namespace {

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

}  // namespace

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

std::string normalize_recovery_code(std::string_view code)
{
    std::string out;
    for (char c : code)
    {
        if (c == '-' || c == ' ')
            continue;
        auto lowered = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (!((lowered >= 'a' && lowered <= 'z') || (lowered >= '2' && lowered <= '7')))
            return {};
        out.push_back(lowered);
        if (out.size() > 10)
            return {};
    }
    return out.size() == 10 ? out : std::string{};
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
