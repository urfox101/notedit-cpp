#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace notedit {

inline constexpr std::size_t kHexRowWidth = 16;

/// RAII Rule-of-Five read-only memory mapping for large binary files (Win32 & POSIX).
class MappedFile {
  public:
    MappedFile() noexcept = default;
    explicit MappedFile(const std::filesystem::path& path);
    ~MappedFile() noexcept;

    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;

    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;

    const std::uint8_t* data() const noexcept { return data_; }
    std::size_t size() const noexcept { return size_; }
    bool is_open() const noexcept { return data_ != nullptr; }

  private:
    void close() noexcept;

    std::uint8_t* data_{nullptr};
    std::size_t size_{0};
#ifdef _WIN32
    void* file_handle_{nullptr};
    void* mapping_handle_{nullptr};
#endif
};

/// MadEdit-style hex buffer supporting in-memory insert/delete/overwrite
/// and read-only mmap with overlay patches for multi-GB files.
class HexBuf {
  public:
    HexBuf() = default;
    explicit HexBuf(std::vector<std::uint8_t> bytes);

    static HexBuf map_file(const std::filesystem::path& path);

    bool is_mapped() const noexcept { return mapped_.has_value(); }
    std::uint64_t size() const noexcept;

    std::optional<std::uint8_t> get(std::uint64_t pos) const noexcept;
    std::vector<std::uint8_t> read(std::uint64_t start, std::size_t count) const;

    bool set(std::uint64_t pos, std::uint8_t value);
    bool insert(std::uint64_t pos, std::uint8_t value);
    bool erase(std::uint64_t pos);

    bool can_undo() const noexcept { return !undo_stack_.empty(); }
    bool can_redo() const noexcept { return !redo_stack_.empty(); }
    std::optional<std::uint64_t> undo();
    std::optional<std::uint64_t> redo();

    /// Renders a single 16-byte row as "00000000  48 65 6C ...  |Hel...|".
    std::string format_row(std::uint64_t row_offset) const;

    /// Streams the full buffer (with patches applied) to `path` via durable atomic write.
    void save_to(const std::filesystem::path& path) const;

  private:
    enum class OpKind { Set, Insert, Delete };
    struct Op {
        OpKind kind{OpKind::Set};
        std::uint64_t pos{0};
        std::uint8_t old_val{0};
        std::uint8_t new_val{0};
    };

    void set_raw(std::uint64_t pos, std::uint8_t value);
    void push_op(Op op);
    std::uint64_t apply_op(const Op& op, bool reverse);

    std::vector<std::uint8_t> mem_{};
    std::optional<MappedFile> mapped_{};
    std::map<std::uint64_t, std::uint8_t> patches_{};
    std::vector<Op> undo_stack_{};
    std::vector<Op> redo_stack_{};
};

} // namespace notedit
