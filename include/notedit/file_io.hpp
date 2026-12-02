#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::file_io {

enum class Eol {
    Crlf,
    Lf,
    Cr,
};

enum class Encoding {
    Utf8,
    Utf8Bom,
    Utf16Le,
    Utf16Be,
    Big5,
    Gbk,
    ShiftJis,
    Windows1252,
    Binary,
};

struct LoadedDocument {
    std::string text{};
    Encoding encoding{Encoding::Utf8};
    Eol eol{Eol::Lf};
    bool is_binary{false};
};

using ChunkSink = std::function<void(std::span<const std::uint8_t>)>;

std::string_view eol_label(Eol eol) noexcept;
std::string_view eol_sequence(Eol eol) noexcept;
std::string_view encoding_label(Encoding enc) noexcept;

/// Detects EOL style from raw text.
Eol detect_eol(std::string_view text) noexcept;

/// Converts all line endings in `text` to `target`.
std::string convert_eol(std::string_view text, Eol target);

/// Detects whether raw bytes likely represent a binary file.
bool is_binary_bytes(std::span<const std::uint8_t> bytes) noexcept;

/// Detects encoding from BOM / UTF-8 validation / legacy East Asian & Latin heuristics.
Encoding detect_encoding(std::span<const std::uint8_t> bytes) noexcept;

/// Decodes raw bytes with the specified encoding into UTF-8 text.
std::string decode_bytes(std::span<const std::uint8_t> bytes, Encoding encoding);

/// Reads a file from disk, decoding into UTF-8 and normalizing line endings to LF.
LoadedDocument load_document(const std::filesystem::path& path);

/// Encodes internal LF text back to bytes using `encoding` and `eol`.
std::vector<std::uint8_t> encode_document(std::string_view lf_text, Encoding encoding, Eol eol);

/// Atomically writes `bytes` to `path` via sibling temp file + flush/fsync + atomic replace.
void durable_write(const std::filesystem::path& path, std::span<const std::uint8_t> bytes);

/// Atomically writes streamed bytes produced by `producer(sink)` via sibling temp file.
void durable_write_stream(const std::filesystem::path& path,
                          const std::function<void(const ChunkSink&)>& producer);

} // namespace notedit::file_io
