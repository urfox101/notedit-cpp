#pragma once

#ifdef _WIN32

#include <filesystem>
#include <string>
#include <vector>

namespace notedit::win32 {

/// Registers "使用 NotEdit 開啟" in HKCU Explorer context menu (no admin required).
bool install_shell_context_menu(std::string& error_out);

/// Removes "使用 NotEdit 開啟" from HKCU Explorer context menu.
bool uninstall_shell_context_menu(std::string& error_out);

/// Launches the Native Windows Win32 GUI application.
int run_gui(const std::vector<std::filesystem::path>& initial_files);

} // namespace notedit::win32

#endif
