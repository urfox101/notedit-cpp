#include "notedit/file_io.hpp"
#include "notedit/utf8.hpp"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <fstream>
#include <stdexcept>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <iconv.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace notedit::file_io {

namespace {

std::atomic<std::uint64_t> g_temp_counter{0};

std::filesystem::path make_sibling_temp(const std::filesystem::path& path) {
    const std::filesystem::path parent =
        path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
    const std::string name = path.has_filename() ? path.filename().string() : "document";
    const std::uint64_t n = g_temp_counter.fetch_add(1, std::memory_order_relaxed);
#ifdef _WIN32
    const auto pid = static_cast<unsigned long>(::GetCurrentProcessId());
#else
    const auto pid = static_cast<unsigned long>(::getpid());
#endif
    return parent / ("." + name + ".notedit-tmp-" + std::to_string(pid) + "-" + std::to_string(n));
}

#ifdef _WIN32
class WinHandleGuard {
  public:
    explicit WinHandleGuard(HANDLE h) noexcept : handle_(h) {}
    ~WinHandleGuard() noexcept { close(); }
    WinHandleGuard(const WinHandleGuard&) = delete;
    WinHandleGuard& operator=(const WinHandleGuard&) = delete;

    HANDLE get() const noexcept { return handle_; }
    void close() noexcept {
        if (handle_ != INVALID_HANDLE_VALUE && handle_ != nullptr) {
            ::CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }

  private:
    HANDLE handle_{INVALID_HANDLE_VALUE};
};

UINT win_codepage_for(Encoding enc) noexcept {
    switch (enc) {
    case Encoding::Big5:
        return 950;
    case Encoding::Gbk:
        return 936;
    case Encoding::ShiftJis:
        return 932;
    case Encoding::Windows1252:
        return 1252;
    default:
        return CP_UTF8;
    }
}

std::string decode_legacy_codepage(std::span<const std::uint8_t> bytes, Encoding enc) {
    if (bytes.empty()) {
        return {};
    }
    const UINT cp = win_codepage_for(enc);
    const int wlen = ::MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(bytes.data()),
                                           static_cast<int>(bytes.size()), nullptr, 0);
    if (wlen <= 0) {
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    ::MultiByteToWideChar(cp, 0, reinterpret_cast<const char*>(bytes.data()),
                          static_cast<int>(bytes.size()), wide.data(), wlen);
    const int ulen =
        ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, nullptr, 0, nullptr, nullptr);
    if (ulen <= 0) {
        return {};
    }
    std::string out(static_cast<std::size_t>(ulen), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, out.data(), ulen, nullptr, nullptr);
    return out;
}

std::vector<std::uint8_t> encode_legacy_codepage(std::string_view utf8_text, Encoding enc) {
    if (utf8_text.empty()) {
        return {};
    }
    const int wlen = ::MultiByteToWideChar(CP_UTF8, 0, utf8_text.data(),
                                           static_cast<int>(utf8_text.size()), nullptr, 0);
    if (wlen <= 0) {
        return {};
    }
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8_text.data(), static_cast<int>(utf8_text.size()),
                          wide.data(), wlen);
    const UINT cp = win_codepage_for(enc);
    const int mlen = ::WideCharToMultiByte(cp, 0, wide.data(), wlen, nullptr, 0, nullptr, nullptr);
    if (mlen <= 0) {
        return {};
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(mlen));
    ::WideCharToMultiByte(cp, 0, wide.data(), wlen, reinterpret_cast<char*>(out.data()), mlen,
                          nullptr, nullptr);
    return out;
}
#else
class FdGuard {
  public:
    explicit FdGuard(int fd) noexcept : fd_(fd) {}
    ~FdGuard() noexcept { close(); }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;

    int get() const noexcept { return fd_; }
    void close() noexcept {
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
        }
    }

  private:
    int fd_{-1};
};

class IconvGuard {
  public:
    IconvGuard(const char* to_enc, const char* from_enc) noexcept
        : cd_(::iconv_open(to_enc, from_enc)) {}
    ~IconvGuard() noexcept {
        if (valid()) {
            ::iconv_close(cd_);
        }
    }
    IconvGuard(const IconvGuard&) = delete;
    IconvGuard& operator=(const IconvGuard&) = delete;
    bool valid() const noexcept {
        return cd_ != reinterpret_cast<iconv_t>(-1); // NOLINT(performance-no-int-to-ptr)
    }                                                // NOLINT(performance-no-int-to-ptr)
    iconv_t get() const noexcept { return cd_; }

  private:
    iconv_t cd_{reinterpret_cast<iconv_t>(-1)}; // NOLINT(performance-no-int-to-ptr)
};

const char* iconv_name_for(Encoding enc) noexcept {
    switch (enc) {
    case Encoding::Big5:
        return "BIG5";
    case Encoding::Gbk:
        return "GBK";
    case Encoding::ShiftJis:
        return "SHIFT_JIS";
    case Encoding::Windows1252:
        return "WINDOWS-1252";
    default:
        return "UTF-8";
    }
}

std::string run_iconv(const char* to_enc, const char* from_enc, std::string_view input) {
    if (input.empty()) {
        return {};
    }
    IconvGuard cd(to_enc, from_enc);
    if (!cd.valid()) {
        return std::string(input);
    }
    std::string in_copy(input);
    char* in_ptr = in_copy.data();
    std::size_t in_left = in_copy.size();
    std::string out(input.size() * 4 + 16, '\0');
    char* out_ptr = out.data();
    std::size_t out_left = out.size();

    while (in_left > 0) {
        const std::size_t res = ::iconv(cd.get(), &in_ptr, &in_left, &out_ptr, &out_left);
        if (res == static_cast<std::size_t>(-1)) {
            if (errno == E2BIG) {
                const std::size_t used = out.size() - out_left;
                out.resize(out.size() * 2);
                out_ptr = out.data() + used;
                out_left = out.size() - used;
                continue;
            }
            // Skip undecodable byte gracefully
            if (out_left > 0) {
                *out_ptr++ = '?';
                --out_left;
            }
            ++in_ptr;
            --in_left;
        }
    }
    out.resize(out.size() - out_left);
    return out;
}

std::string decode_legacy_codepage(std::span<const std::uint8_t> bytes, Encoding enc) {
    return run_iconv("UTF-8//IGNORE", iconv_name_for(enc),
                     std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()));
}

std::vector<std::uint8_t> encode_legacy_codepage(std::string_view utf8_text, Encoding enc) {
    const std::string encoded = run_iconv(iconv_name_for(enc), "UTF-8", utf8_text);
    return {encoded.begin(), encoded.end()};
}
#endif

std::string decode_utf16(std::span<const std::uint8_t> bytes, bool little_endian) {
    std::string out;
    out.reserve(bytes.size());
    std::size_t i = 0;
    while (i + 1 < bytes.size()) {
        const std::uint16_t u1 = little_endian
                                     ? static_cast<std::uint16_t>(bytes[i] | (bytes[i + 1] << 8U))
                                     : static_cast<std::uint16_t>((bytes[i] << 8U) | bytes[i + 1]);
        i += 2;
        if (u1 >= 0xD800U && u1 <= 0xDBFFU && i + 1 < bytes.size()) {
            const std::uint16_t u2 =
                little_endian ? static_cast<std::uint16_t>(bytes[i] | (bytes[i + 1] << 8U))
                              : static_cast<std::uint16_t>((bytes[i] << 8U) | bytes[i + 1]);
            if (u2 >= 0xDC00U && u2 <= 0xDFFFU) {
                i += 2;
                const char32_t cp = 0x10000U + ((static_cast<char32_t>(u1 - 0xD800U) << 10U) |
                                                static_cast<char32_t>(u2 - 0xDC00U));
                utf8::append_codepoint(out, cp);
                continue;
            }
        }
        utf8::append_codepoint(out, static_cast<char32_t>(u1));
    }
    return out;
}

std::vector<std::uint8_t> encode_utf16(std::string_view utf8_text, bool little_endian) {
    std::vector<std::uint8_t> out;
    out.reserve(utf8_text.size() * 2 + 2);
    if (little_endian) {
        out.push_back(0xFFU);
        out.push_back(0xFEU);
    } else {
        out.push_back(0xFEU);
        out.push_back(0xFFU);
    }
    auto emit16 = [&](std::uint16_t u) {
        if (little_endian) {
            out.push_back(static_cast<std::uint8_t>(u & 0xFFU));
            out.push_back(static_cast<std::uint8_t>((u >> 8U) & 0xFFU));
        } else {
            out.push_back(static_cast<std::uint8_t>((u >> 8U) & 0xFFU));
            out.push_back(static_cast<std::uint8_t>(u & 0xFFU));
        }
    };
    std::size_t pos = 0;
    while (pos < utf8_text.size()) {
        const char32_t cp = utf8::next_codepoint(utf8_text, pos);
        if (cp <= 0xFFFFU) {
            emit16(static_cast<std::uint16_t>(cp));
        } else {
            const char32_t adj = cp - 0x10000U;
            emit16(static_cast<std::uint16_t>(0xD800U + ((adj >> 10U) & 0x3FFU)));
            emit16(static_cast<std::uint16_t>(0xDC00U + (adj & 0x3FFU)));
        }
    }
    return out;
}

/// Heuristic detector for non-UTF-8 legacy encodings (Big5 / GBK / Shift-JIS / Windows-1252).
Encoding guess_legacy_encoding(std::span<const std::uint8_t> bytes) noexcept {
    const std::size_t limit = std::min<std::size_t>(bytes.size(), 16384U);
    std::size_t big5_pairs = 0;
    std::size_t gbk_pairs = 0;
    std::size_t sjis_pairs = 0;
    std::size_t high_bytes = 0;

    for (std::size_t i = 0; i < limit; ++i) {
        const std::uint8_t b0 = bytes[i];
        if (b0 < 0x80U) {
            continue;
        }
        ++high_bytes;
        if (i + 1 >= limit) {
            break;
        }
        const std::uint8_t b1 = bytes[i + 1];
        const bool is_big5 = (b0 >= 0xA1U && b0 <= 0xF9U) &&
                             ((b1 >= 0x40U && b1 <= 0x7EU) || (b1 >= 0xA1U && b1 <= 0xFEU));
        const bool is_gbk =
            (b0 >= 0x81U && b0 <= 0xFEU) && (b1 >= 0x40U && b1 <= 0xFEU && b1 != 0x7FU);
        const bool is_sjis = ((b0 >= 0x81U && b0 <= 0x9FU) || (b0 >= 0xE0U && b0 <= 0xFCU)) &&
                             ((b1 >= 0x40U && b1 <= 0x7EU) || (b1 >= 0x80U && b1 <= 0xFCU));

        if (is_big5) {
            ++big5_pairs;
        }
        if (is_gbk) {
            ++gbk_pairs;
        }
        if (is_sjis) {
            ++sjis_pairs;
        }
        if (is_big5 || is_gbk || is_sjis) {
            ++i;
        }
    }

    if (high_bytes == 0) {
        return Encoding::Utf8;
    }
    if (sjis_pairs > big5_pairs && sjis_pairs > gbk_pairs) {
        return Encoding::ShiftJis;
    }
    if (big5_pairs > 0 && big5_pairs >= gbk_pairs) {
        return Encoding::Big5;
    }
    if (gbk_pairs > 0) {
        return Encoding::Gbk;
    }
    return Encoding::Windows1252;
}

} // namespace

std::string_view eol_label(Eol eol) noexcept {
    switch (eol) {
    case Eol::Crlf:
        return "Windows (CR LF)";
    case Eol::Lf:
        return "Unix (LF)";
    case Eol::Cr:
        return "Macintosh (CR)";
    }
    return "Unix (LF)";
}

std::string_view eol_sequence(Eol eol) noexcept {
    switch (eol) {
    case Eol::Crlf:
        return "\r\n";
    case Eol::Lf:
        return "\n";
    case Eol::Cr:
        return "\r";
    }
    return "\n";
}

std::string_view encoding_label(Encoding enc) noexcept {
    switch (enc) {
    case Encoding::Utf8:
        return "UTF-8";
    case Encoding::Utf8Bom:
        return "UTF-8-BOM";
    case Encoding::Utf16Le:
        return "UTF-16 LE";
    case Encoding::Utf16Be:
        return "UTF-16 BE";
    case Encoding::Big5:
        return "Big5";
    case Encoding::Gbk:
        return "GBK";
    case Encoding::ShiftJis:
        return "Shift-JIS";
    case Encoding::Windows1252:
        return "Windows-1252";
    case Encoding::Binary:
        return "Binary";
    }
    return "UTF-8";
}

Eol detect_eol(std::string_view text) noexcept {
    std::size_t crlf = 0;
    std::size_t lf = 0;
    std::size_t cr = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ++crlf;
                ++i;
            } else {
                ++cr;
            }
        } else if (text[i] == '\n') {
            ++lf;
        }
    }
    if (crlf >= lf && crlf >= cr && crlf > 0) {
        return Eol::Crlf;
    }
    if (cr > lf && cr > 0) {
        return Eol::Cr;
    }
    return Eol::Lf;
}

std::string convert_eol(std::string_view text, Eol target) {
    const std::string_view seq = eol_sequence(target);
    std::string out;
    out.reserve(text.size() + 32);
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\r') {
            if (i + 1 < text.size() && text[i + 1] == '\n') {
                ++i;
            }
            out.append(seq);
        } else if (text[i] == '\n') {
            out.append(seq);
        } else {
            out.push_back(text[i]);
        }
    }
    return out;
}

bool is_binary_bytes(std::span<const std::uint8_t> bytes) noexcept {
    const std::size_t sample = std::min<std::size_t>(bytes.size(), 8192U);
    if (sample == 0) {
        return false;
    }
    if (sample >= 2 &&
        ((bytes[0] == 0xFFU && bytes[1] == 0xFEU) || (bytes[0] == 0xFEU && bytes[1] == 0xFFU))) {
        return false;
    }
    std::size_t control = 0;
    for (std::size_t i = 0; i < sample; ++i) {
        const std::uint8_t b = bytes[i];
        if (b == 0x00U) {
            return true;
        }
        if (b < 0x08U || (b > 0x0DU && b < 0x20U && b != 0x1BU)) {
            ++control;
        }
    }
    return control * 10 > sample;
}

Encoding detect_encoding(std::span<const std::uint8_t> bytes) noexcept {
    if (bytes.size() >= 3 && bytes[0] == 0xEFU && bytes[1] == 0xBBU && bytes[2] == 0xBFU) {
        return Encoding::Utf8Bom;
    }
    if (bytes.size() >= 2 && bytes[0] == 0xFFU && bytes[1] == 0xFEU) {
        return Encoding::Utf16Le;
    }
    if (bytes.size() >= 2 && bytes[0] == 0xFEU && bytes[1] == 0xFFU) {
        return Encoding::Utf16Be;
    }
    if (is_binary_bytes(bytes)) {
        return Encoding::Binary;
    }
    const std::string_view view(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    if (utf8::is_valid_utf8(view)) {
        return Encoding::Utf8;
    }
    return guess_legacy_encoding(bytes);
}

std::string decode_bytes(std::span<const std::uint8_t> bytes, Encoding encoding) {
    switch (encoding) {
    case Encoding::Utf8Bom:
        if (bytes.size() >= 3 && bytes[0] == 0xEFU && bytes[1] == 0xBBU && bytes[2] == 0xBFU) {
            return {reinterpret_cast<const char*>(bytes.data() + 3), bytes.size() - 3};
        }
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    case Encoding::Utf16Le: {
        const auto sub = (bytes.size() >= 2 && bytes[0] == 0xFFU && bytes[1] == 0xFEU)
                             ? bytes.subspan(2)
                             : bytes;
        return decode_utf16(sub, true);
    }
    case Encoding::Utf16Be: {
        const auto sub = (bytes.size() >= 2 && bytes[0] == 0xFEU && bytes[1] == 0xFFU)
                             ? bytes.subspan(2)
                             : bytes;
        return decode_utf16(sub, false);
    }
    case Encoding::Big5:
    case Encoding::Gbk:
    case Encoding::ShiftJis:
    case Encoding::Windows1252:
        return decode_legacy_codepage(bytes, encoding);
    case Encoding::Utf8:
    case Encoding::Binary:
    default:
        return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
    }
}

LoadedDocument load_document(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        throw std::runtime_error("無法開啟檔案：" + path.string());
    }
    std::vector<std::uint8_t> raw((std::istreambuf_iterator<char>(ifs)),
                                  std::istreambuf_iterator<char>());
    LoadedDocument doc;
    doc.encoding = detect_encoding(raw);
    if (doc.encoding == Encoding::Binary) {
        doc.is_binary = true;
        return doc;
    }
    const std::string decoded = decode_bytes(raw, doc.encoding);
    doc.eol = detect_eol(decoded);
    doc.text = convert_eol(decoded, Eol::Lf);
    return doc;
}

std::vector<std::uint8_t> encode_document(std::string_view lf_text, Encoding encoding, Eol eol) {
    const std::string converted = convert_eol(lf_text, eol);
    if (encoding == Encoding::Utf16Le) {
        return encode_utf16(converted, true);
    }
    if (encoding == Encoding::Utf16Be) {
        return encode_utf16(converted, false);
    }
    if (encoding == Encoding::Big5 || encoding == Encoding::Gbk || encoding == Encoding::ShiftJis ||
        encoding == Encoding::Windows1252) {
        return encode_legacy_codepage(converted, encoding);
    }
    std::vector<std::uint8_t> out;
    out.reserve(converted.size() + (encoding == Encoding::Utf8Bom ? 3U : 0U));
    if (encoding == Encoding::Utf8Bom) {
        out.push_back(0xEFU);
        out.push_back(0xBBU);
        out.push_back(0xBFU);
    }
    out.insert(out.end(), converted.begin(), converted.end());
    return out;
}

void durable_write_stream(const std::filesystem::path& path,
                          const std::function<void(const ChunkSink&)>& producer) {
#ifdef _WIN32
    const DWORD attrs = ::GetFileAttributesW(path.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY) != 0) {
        throw std::runtime_error("目標檔案為唯讀：" + path.string());
    }

    std::filesystem::path temp_path;
    HANDLE raw_h = INVALID_HANDLE_VALUE;
    for (int attempt = 0; attempt < 32; ++attempt) {
        temp_path = make_sibling_temp(path);
        raw_h = ::CreateFileW(temp_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
        if (raw_h != INVALID_HANDLE_VALUE) {
            break;
        }
        if (::GetLastError() != ERROR_FILE_EXISTS) {
            throw std::runtime_error("無法建立暫存檔：" + temp_path.string());
        }
    }
    if (raw_h == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("無法分配唯一的暫存檔路徑");
    }

    try {
        WinHandleGuard file(raw_h);
        const ChunkSink sink = [&file](std::span<const std::uint8_t> chunk) {
            std::size_t written = 0;
            while (written < chunk.size()) {
                const DWORD to_write =
                    static_cast<DWORD>(std::min<std::size_t>(chunk.size() - written, 0x40000000U));
                DWORD n = 0;
                if (::WriteFile(file.get(), chunk.data() + written, to_write, &n, nullptr) == 0) {
                    throw std::runtime_error("寫入暫存檔失敗");
                }
                written += static_cast<std::size_t>(n);
            }
        };
        producer(sink);
        if (::FlushFileBuffers(file.get()) == 0) {
            throw std::runtime_error("FlushFileBuffers 失敗");
        }
        file.close();

        if (::MoveFileExW(temp_path.c_str(), path.c_str(),
                          MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
            throw std::runtime_error("原子替換失敗：" + path.string());
        }
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
        throw;
    }
#else
    struct stat old_st {};
    const bool existed = (::stat(path.c_str(), &old_st) == 0);
    if (existed && (old_st.st_mode & S_IWUSR) == 0) {
        throw std::runtime_error("目標檔案為唯讀：" + path.string());
    }

    std::filesystem::path temp_path;
    int fd_raw = -1;
    for (int attempt = 0; attempt < 32; ++attempt) {
        temp_path = make_sibling_temp(path);
        fd_raw = ::open(temp_path.c_str(), O_WRONLY | O_CREAT | O_EXCL,
                        existed ? (old_st.st_mode & 0777U) : 0644U);
        if (fd_raw >= 0) {
            break;
        }
        if (errno != EEXIST) {
            throw std::runtime_error("無法建立暫存檔：" + temp_path.string() + " (" +
                                     std::strerror(errno) + ")");
        }
    }
    if (fd_raw < 0) {
        throw std::runtime_error("無法分配唯一的暫存檔路徑");
    }

    try {
        FdGuard fd(fd_raw);
        const ChunkSink sink = [&fd](std::span<const std::uint8_t> chunk) {
            std::size_t written = 0;
            while (written < chunk.size()) {
                const ssize_t n = ::write(fd.get(), chunk.data() + written, chunk.size() - written);
                if (n < 0) {
                    throw std::runtime_error(std::string("寫入失敗：") + std::strerror(errno));
                }
                written += static_cast<std::size_t>(n);
            }
        };
        producer(sink);
        if (::fsync(fd.get()) != 0) {
            throw std::runtime_error(std::string("fsync 失敗：") + std::strerror(errno));
        }
        if (existed) {
            (void)::fchmod(fd.get(), old_st.st_mode & 07777U);
        }
        fd.close();

        if (::rename(temp_path.c_str(), path.c_str()) != 0) {
            throw std::runtime_error("原子替換失敗：" + path.string() + " (" +
                                     std::strerror(errno) + ")");
        }

        const std::filesystem::path parent =
            path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
        const FdGuard dir_fd(::open(parent.c_str(), O_RDONLY));
        if (dir_fd.get() >= 0) {
            (void)::fsync(dir_fd.get());
        }
    } catch (...) {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
        throw;
    }
#endif
}

void durable_write(const std::filesystem::path& path, std::span<const std::uint8_t> bytes) {
    durable_write_stream(path, [bytes](const ChunkSink& sink) { sink(bytes); });
}

} // namespace notedit::file_io
