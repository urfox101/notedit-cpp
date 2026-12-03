#pragma once

#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

namespace notedit::hash {

enum class Algorithm { Md5, Sha1, Sha256, Sha512 };

/// Lower-case hex digest of `bytes`.
std::string hex_digest(Algorithm algo, std::span<const std::uint8_t> bytes);

/// Convenience overload hashing the raw bytes of a UTF-8 string.
std::string hex_digest(Algorithm algo, std::string_view text);

/// Hashes a file by streaming it in 64 KiB chunks (throws std::runtime_error if it cannot be read).
std::string hex_digest_file(Algorithm algo, const std::filesystem::path& path);

/// "MD5", "SHA-1", "SHA-256", "SHA-512"
std::string_view algorithm_name(Algorithm algo) noexcept;

} // namespace notedit::hash
