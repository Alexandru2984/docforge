#pragma once

#include <optional>
#include <string>
#include <string_view>

// Pure one-time-password helpers. Kept free of database headers so they can be
// unit tested in isolation.
namespace df {

std::string base32_encode(std::string_view data);
std::optional<std::string> base32_decode(std::string_view value);
// Returns the matching TOTP time step within the +/-1 step window.
std::optional<long long> totp_match_step(std::string_view secret_base32,
                                         std::string_view code, long long now);
// Normalizes a recovery code ("ABCDE-FGHIJ", "abcde fghij") to 10 base32
// characters, or returns an empty string when the input cannot be one.
std::string normalize_recovery_code(std::string_view code);

}  // namespace df
