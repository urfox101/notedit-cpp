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
    const std::wstring file_label = L"使用 NotEdit 開啟";
    const std::wstring dir_label = L"使用 NotEdit 開啟資料夾";
    const std::wstring icon = L"\"" + exe + L"\",0";
    const std::wstring file_cmd = L"\"" + exe + L"\" \"%1\"";
    const std::wstring dir_cmd = L"\"" + exe + L"\" \"%V\"";

    struct Entry {
        const wchar_t* key;
        const std::wstring* label;
        const std::wstring* command;
    };
    const Entry entries[] = {
        {L"Software\\Classes\\*\\shell\\NotEdit", &file_label, &file_cmd},
        {L"Software\\Classes\\Directory\\shell\\NotEdit", &dir_label, &dir_cmd},
        {L"Software\\Classes\\Directory\\Background\\shell\\NotEdit", &dir_label, &dir_cmd},
    };

    for (const auto& e : entries) {
        const std::wstring cmd_key = std::wstring(e.key) + L"\\command";
        if (!set_reg_string(HKEY_CURRENT_USER, e.key, nullptr, *e.label) ||
            !set_reg_string(HKEY_CURRENT_USER, e.key, L"Icon", icon) ||
            !set_reg_string(HKEY_CURRENT_USER, cmd_key.c_str(), nullptr, *e.command)) {
            error_out = "寫入 HKCU 登錄檔失敗";
            return false;
        }
    }
    return true;
}

bool uninstall_shell_context_menu(std::string& error_out) {
    const wchar_t* keys[] = {
        L"Software\\Classes\\*\\shell\\NotEdit",
        L"Software\\Classes\\Directory\\shell\\NotEdit",
        L"Software\\Classes\\Directory\\Background\\shell\\NotEdit",
    };
    for (const auto* key : keys) {
        const LONG rc = ::RegDeleteTreeW(HKEY_CURRENT_USER, key);
        if (rc != ERROR_SUCCESS && rc != ERROR_FILE_NOT_FOUND) {
            error_out = "移除 HKCU 登錄檔機碼失敗";
            return false;
        }
    }
    return true;
}

} // namespace notedit::win32

#endif
