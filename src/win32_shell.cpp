#ifdef _WIN32

#include "notedit/win32_gui.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace notedit::win32 {

namespace {

bool set_reg_string(HKEY root, const wchar_t* subkey, const wchar_t* name,
                    const std::wstring& value) {
    HKEY hkey = nullptr;
    if (::RegCreateKeyExW(root, subkey, 0, nullptr, 0, KEY_WRITE, nullptr, &hkey, nullptr) !=
        ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG rc = ::RegSetValueExW(hkey, name, 0, REG_SZ,
                                     reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    ::RegCloseKey(hkey);
    return rc == ERROR_SUCCESS;
}

std::wstring current_exe_path() {
    std::wstring buf(MAX_PATH, L'\0');
    const DWORD len = ::GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    buf.resize(len);
    return buf;
}

} // namespace

bool install_shell_context_menu(std::string& error_out) {
    const std::wstring exe = current_exe_path();
    if (exe.empty()) {
        error_out = "無法取得 notedit.exe 執行檔路徑";
        return false;
    }
    const std::wstring label = L"使用 NotEdit 開啟";
    const std::wstring file_cmd = L"\"" + exe + L"\" \"%1\"";
    const std::wstring dir_cmd = L"\"" + exe + L"\" \"%V\"";

    const bool ok =
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\*\\shell\\NotEdit", nullptr,
                       label) &&
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\*\\shell\\NotEdit", L"Icon", exe) &&
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\*\\shell\\NotEdit\\command", nullptr,
                       file_cmd) &&
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\Directory\\shell\\NotEdit", nullptr,
                       label) &&
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\Directory\\shell\\NotEdit", L"Icon",
                       exe) &&
        set_reg_string(HKEY_CURRENT_USER, L"Software\\Classes\\Directory\\shell\\NotEdit\\command",
                       nullptr, dir_cmd);

    if (!ok) {
        error_out = "寫入 HKCU 登錄檔失敗";
    }
    return ok;
}

bool uninstall_shell_context_menu(std::string& error_out) {
    const LONG r1 = ::RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\*\\shell\\NotEdit");
    const LONG r2 =
        ::RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Directory\\shell\\NotEdit");
    if ((r1 != ERROR_SUCCESS && r1 != ERROR_FILE_NOT_FOUND) ||
        (r2 != ERROR_SUCCESS && r2 != ERROR_FILE_NOT_FOUND)) {
        error_out = "移除 HKCU 登錄檔機碼失敗";
        return false;
    }
    return true;
}

} // namespace notedit::win32

#endif
