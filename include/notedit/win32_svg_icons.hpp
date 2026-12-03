#pragma once

#ifdef _WIN32

#include "notedit/icon_pack.hpp"
#include "notedit/svg_parser.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>

namespace notedit::win32 {

/// Move-only RAII wrapper for a Win32 HBITMAP.
class UniqueBitmap {
  public:
    UniqueBitmap() noexcept = default;
    explicit UniqueBitmap(HBITMAP handle) noexcept : handle_(handle) {}
    ~UniqueBitmap() noexcept { reset(); }

    UniqueBitmap(const UniqueBitmap&) = delete;
    UniqueBitmap& operator=(const UniqueBitmap&) = delete;

    UniqueBitmap(UniqueBitmap&& other) noexcept : handle_(other.release()) {}
    UniqueBitmap& operator=(UniqueBitmap&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HBITMAP get() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return handle_ != nullptr; }

    HBITMAP release() noexcept {
        HBITMAP out = handle_;
        handle_ = nullptr;
        return out;
    }

    void reset(HBITMAP handle = nullptr) noexcept {
        if (handle_ != nullptr) {
            ::DeleteObject(handle_);
        }
        handle_ = handle;
    }

  private:
    HBITMAP handle_{nullptr};
};

/// Move-only RAII wrapper for a Win32 HICON.
class UniqueIcon {
  public:
    UniqueIcon() noexcept = default;
    explicit UniqueIcon(HICON handle) noexcept : handle_(handle) {}
    ~UniqueIcon() noexcept { reset(); }

    UniqueIcon(const UniqueIcon&) = delete;
    UniqueIcon& operator=(const UniqueIcon&) = delete;

    UniqueIcon(UniqueIcon&& other) noexcept : handle_(other.release()) {}
    UniqueIcon& operator=(UniqueIcon&& other) noexcept {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    HICON get() const noexcept { return handle_; }
    explicit operator bool() const noexcept { return handle_ != nullptr; }

    HICON release() noexcept {
        HICON out = handle_;
        handle_ = nullptr;
        return out;
    }

    void reset(HICON handle = nullptr) noexcept {
        if (handle_ != nullptr) {
            ::DestroyIcon(handle_);
        }
        handle_ = handle;
    }

  private:
    HICON handle_{nullptr};
};

/// Registry and GDI+ high-DPI renderer for NotEdit's 42 embedded or overridden SVG icons.
class SvgIconRegistry final {
  public:
    SvgIconRegistry() noexcept;
    ~SvgIconRegistry() noexcept;

    SvgIconRegistry(const SvgIconRegistry&) = delete;
    SvgIconRegistry& operator=(const SvgIconRegistry&) = delete;

    SvgIconRegistry(SvgIconRegistry&& other) noexcept;
    SvgIconRegistry& operator=(SvgIconRegistry&& other) noexcept;

    /// Reloads all 42 SVGs from embedded Win32 RT_RCDATA resources in `module` (null = current exe).
    /// Returns true if all 42 icons were found and parsed cleanly.
    bool load_from_resources(HMODULE module = nullptr);

    /// Overrides all 42 icons from an in-memory/disk IconPack. Clears cached bitmaps/icons.
    bool load_override_pack(const icons::IconPack& pack);

    /// Returns the parsed SvgDocument for `id`, or nullptr if not loaded.
    const svg::SvgDocument* get_document(icons::IconId id) const noexcept;

    /// Draws icon `id` scaled proportionally into `rc` using GDI+ high-quality antialiasing.
    bool draw(HDC hdc, icons::IconId id, RECT rc, std::optional<COLORREF> tint = std::nullopt,
              std::uint8_t alpha = 255) const;

    /// Renders icon `id` into a standalone 32-bpp premultiplied ARGB HBITMAP of size `px` x `px`.
    UniqueBitmap render_bitmap(icons::IconId id, int px,
                               std::optional<COLORREF> tint = std::nullopt) const;

    /// Renders icon `id` into a standalone 32-bpp ARGB HICON of size `px` x `px`.
    UniqueIcon render_icon(icons::IconId id, int px,
                           std::optional<COLORREF> tint = std::nullopt) const;

    /// Returns a cached HBITMAP owned by this registry (invalidated on clear_cache / override).
    HBITMAP cached_bitmap(icons::IconId id, int px, std::optional<COLORREF> tint = std::nullopt);

    /// Returns a cached HICON owned by this registry (invalidated on clear_cache / override).
    HICON cached_icon(icons::IconId id, int px, std::optional<COLORREF> tint = std::nullopt);

    /// Clears all cached HBITMAP and HICON handles (e.g. on WM_DPICHANGED).
    void clear_cache() noexcept;

  private:
    static std::optional<std::uint64_t> make_cache_key(icons::IconId id, int px,
                                                       std::optional<COLORREF> tint) noexcept;

    std::array<std::optional<svg::SvgDocument>, icons::kIconCount> docs_{};
    std::unordered_map<std::uint64_t, UniqueBitmap> bitmap_cache_{};
    std::unordered_map<std::uint64_t, UniqueIcon> icon_cache_{};
    bool owns_gdiplus_ref_{false};
};

} // namespace notedit::win32

#endif
