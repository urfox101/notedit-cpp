#include "notedit/hex.hpp"
#include "notedit/file_io.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace notedit {

#ifndef _WIN32
namespace {

class FdGuard {
  public:
    explicit FdGuard(int fd) noexcept : fd_(fd) {}
    ~FdGuard() noexcept {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;
    int get() const noexcept { return fd_; }

  private:
    int fd_{-1};
};

} // namespace
#endif

MappedFile::MappedFile(const std::filesystem::path& path) {
#ifdef _WIN32
    HANDLE fh = ::CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fh == INVALID_HANDLE_VALUE) {
        throw std::runtime_error("無法開啟檔案以進行記憶體映射：" + path.string());
    }
    LARGE_INTEGER li{};
    if (::GetFileSizeEx(fh, &li) == 0) {
        ::CloseHandle(fh);
        throw std::runtime_error("無法取得檔案大小：" + path.string());
    }
    size_ = static_cast<std::size_t>(std::max<LONGLONG>(0, li.QuadPart));
    if (size_ == 0) {
        ::CloseHandle(fh);
        return;
    }
    HANDLE mh = ::CreateFileMappingW(fh, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (mh == nullptr) {
        ::CloseHandle(fh);
        throw std::runtime_error("CreateFileMappingW 失敗：" + path.string());
    }
    void* ptr = ::MapViewOfFile(mh, FILE_MAP_READ, 0, 0, 0);
    if (ptr == nullptr) {
        ::CloseHandle(mh);
        ::CloseHandle(fh);
        throw std::runtime_error("MapViewOfFile 失敗：" + path.string());
    }
    file_handle_ = fh;
    mapping_handle_ = mh;
    data_ = static_cast<std::uint8_t*>(ptr);
#else
    const FdGuard fd(::open(path.c_str(), O_RDONLY));
    if (fd.get() < 0) {
        throw std::runtime_error("無法開啟檔案以進行記憶體映射：" + path.string() + " (" +
                                 std::strerror(errno) + ")");
    }
    struct stat st {};
    if (::fstat(fd.get(), &st) != 0) {
        throw std::runtime_error("無法取得檔案大小：" + path.string());
    }
    size_ = static_cast<std::size_t>(std::max<off_t>(0, st.st_size));
    if (size_ == 0) {
        data_ = nullptr;
        return;
    }
    void* ptr = ::mmap(nullptr, size_, PROT_READ, MAP_PRIVATE, fd.get(), 0);
    if (ptr == MAP_FAILED) {
        throw std::runtime_error("mmap 失敗：" + path.string() + " (" + std::strerror(errno) + ")");
    }
    data_ = static_cast<std::uint8_t*>(ptr);
#endif
}

MappedFile::~MappedFile() noexcept {
    close();
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : data_(std::exchange(other.data_, nullptr)), size_(std::exchange(other.size_, 0))
#ifdef _WIN32
      ,
      file_handle_(std::exchange(other.file_handle_, nullptr)),
      mapping_handle_(std::exchange(other.mapping_handle_, nullptr))
#endif
{
}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        close();
        data_ = std::exchange(other.data_, nullptr);
        size_ = std::exchange(other.size_, 0);
#ifdef _WIN32
        file_handle_ = std::exchange(other.file_handle_, nullptr);
        mapping_handle_ = std::exchange(other.mapping_handle_, nullptr);
#endif
    }
    return *this;
}

void MappedFile::close() noexcept {
#ifdef _WIN32
    if (data_ != nullptr) {
        ::UnmapViewOfFile(data_);
    }
    if (mapping_handle_ != nullptr) {
        ::CloseHandle(mapping_handle_);
    }
    if (file_handle_ != nullptr) {
        ::CloseHandle(file_handle_);
    }
    file_handle_ = nullptr;
    mapping_handle_ = nullptr;
#else
    if (data_ != nullptr && size_ > 0) {
        ::munmap(data_, size_);
    }
#endif
    data_ = nullptr;
    size_ = 0;
}

HexBuf::HexBuf(std::vector<std::uint8_t> bytes) : mem_(std::move(bytes)) {}

HexBuf HexBuf::map_file(const std::filesystem::path& path) {
    HexBuf buf;
    buf.mapped_.emplace(path);
    return buf;
}

std::uint64_t HexBuf::size() const noexcept {
    if (mapped_.has_value()) {
        return static_cast<std::uint64_t>(mapped_->size());
    }
    return static_cast<std::uint64_t>(mem_.size());
}

std::optional<std::uint8_t> HexBuf::get(std::uint64_t pos) const noexcept {
    if (const auto it = patches_.find(pos); it != patches_.end()) {
        return it->second;
    }
    if (mapped_.has_value()) {
        if (pos >= mapped_->size()) {
            return std::nullopt;
        }
        return mapped_->data()[pos];
    }
    if (pos >= mem_.size()) {
        return std::nullopt;
    }
    return mem_[static_cast<std::size_t>(pos)];
}

std::vector<std::uint8_t> HexBuf::read(std::uint64_t start, std::size_t count) const {
    const std::uint64_t total = size();
    if (start >= total) {
        return {};
    }
    const std::uint64_t end = std::min(total, start + static_cast<std::uint64_t>(count));
    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(end - start));
    for (std::uint64_t p = start; p < end; ++p) {
        if (const auto b = get(p); b.has_value()) {
            out.push_back(*b);
        }
    }
    return out;
}

void HexBuf::set_raw(std::uint64_t pos, std::uint8_t value) {
    if (mapped_.has_value()) {
        patches_[pos] = value;
    } else {
        mem_[static_cast<std::size_t>(pos)] = value;
    }
}

bool HexBuf::set(std::uint64_t pos, std::uint8_t value) {
    if (pos == size()) {
        return insert(pos, value);
    }
    const auto old = get(pos);
    if (!old.has_value()) {
        return false;
    }
    set_raw(pos, value);
    push_op(Op{OpKind::Set, pos, *old, value});
    return true;
}

bool HexBuf::insert(std::uint64_t pos, std::uint8_t value) {
    if (mapped_.has_value() || pos > mem_.size()) {
        return false;
    }
    mem_.insert(mem_.begin() + static_cast<std::ptrdiff_t>(pos), value);
    push_op(Op{OpKind::Insert, pos, 0, value});
    return true;
}

bool HexBuf::erase(std::uint64_t pos) {
    if (mapped_.has_value() || pos >= mem_.size()) {
        return false;
    }
    const std::uint8_t old = mem_[static_cast<std::size_t>(pos)];
    mem_.erase(mem_.begin() + static_cast<std::ptrdiff_t>(pos));
    push_op(Op{OpKind::Delete, pos, old, 0});
    return true;
}

void HexBuf::push_op(Op op) {
    static constexpr std::size_t kMaxUndo = 100'000;
    undo_stack_.push_back(op);
    redo_stack_.clear();
    if (undo_stack_.size() > kMaxUndo) {
        undo_stack_.erase(undo_stack_.begin());
    }
}

std::uint64_t HexBuf::apply_op(const Op& op, bool reverse) {
    switch (op.kind) {
    case OpKind::Set:
        set_raw(op.pos, reverse ? op.old_val : op.new_val);
        return op.pos;
    case OpKind::Insert:
        if (reverse) {
            mem_.erase(mem_.begin() + static_cast<std::ptrdiff_t>(op.pos));
        } else {
            mem_.insert(mem_.begin() + static_cast<std::ptrdiff_t>(op.pos), op.new_val);
        }
        return op.pos;
    case OpKind::Delete:
        if (reverse) {
            mem_.insert(mem_.begin() + static_cast<std::ptrdiff_t>(op.pos), op.old_val);
        } else {
            mem_.erase(mem_.begin() + static_cast<std::ptrdiff_t>(op.pos));
        }
        return op.pos;
    }
    return op.pos;
}

std::optional<std::uint64_t> HexBuf::undo() {
    if (undo_stack_.empty()) {
        return std::nullopt;
    }
    const Op op = undo_stack_.back();
    undo_stack_.pop_back();
    const std::uint64_t pos = apply_op(op, true);
    redo_stack_.push_back(op);
    return pos;
}

std::optional<std::uint64_t> HexBuf::redo() {
    if (redo_stack_.empty()) {
        return std::nullopt;
    }
    const Op op = redo_stack_.back();
    redo_stack_.pop_back();
    const std::uint64_t pos = apply_op(op, false);
    undo_stack_.push_back(op);
    return pos;
}

std::string HexBuf::format_row(std::uint64_t row_offset) const {
    const auto bytes = read(row_offset, kHexRowWidth);
    std::ostringstream oss;
    oss << std::uppercase << std::hex << std::setfill('0') << std::setw(8) << row_offset << "  ";

    for (std::size_t i = 0; i < kHexRowWidth; ++i) {
        if (i == 8) {
            oss << ' ';
        }
        if (i < bytes.size()) {
            oss << std::setw(2) << static_cast<unsigned int>(bytes[i]) << ' ';
        } else {
            oss << "   ";
        }
    }

    oss << " |";
    for (const std::uint8_t b : bytes) {
        oss << (b >= 0x20U && b <= 0x7EU ? static_cast<char>(b) : '.');
    }
    for (std::size_t i = bytes.size(); i < kHexRowWidth; ++i) {
        oss << ' ';
    }
    oss << '|';
    return oss.str();
}

void HexBuf::save_to(const std::filesystem::path& path) const {
    if (!mapped_.has_value()) {
        file_io::durable_write(path, mem_);
        return;
    }
    file_io::durable_write_stream(path, [this](const file_io::ChunkSink& sink) {
        static constexpr std::size_t kChunk = std::size_t{64} * std::size_t{1024};
        const std::uint64_t total = size();
        for (std::uint64_t offset = 0; offset < total; offset += kChunk) {
            const std::size_t len =
                static_cast<std::size_t>(std::min<std::uint64_t>(kChunk, total - offset));
            const auto chunk = read(offset, len);
            sink(chunk);
        }
    });
}

} // namespace notedit
