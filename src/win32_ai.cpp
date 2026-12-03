#ifdef _WIN32

#include "notedit/win32_ai.hpp"
#include "notedit/version.hpp"
#include "notedit/file_io.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// clang-format off
#include <windows.h>
#include <wincrypt.h>
#include <winhttp.h>
// clang-format on

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <vector>

namespace notedit::win32 {

namespace {

class WinHttpGuard {
  public:
    explicit WinHttpGuard(HINTERNET h) noexcept : handle_(h) {}
    ~WinHttpGuard() noexcept {
        if (handle_ != nullptr) {
            ::WinHttpCloseHandle(handle_);
        }
    }
    WinHttpGuard(const WinHttpGuard&) = delete;
    WinHttpGuard& operator=(const WinHttpGuard&) = delete;
    HINTERNET get() const noexcept { return handle_; }

  private:
    HINTERNET handle_{nullptr};
};

std::string json_escape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 16);
    for (const char ch : s) {
        switch (ch) {
        case '"':
            out.append("\\\"");
            break;
        case '\\':
            out.append("\\\\");
            break;
        case '\n':
            out.append("\\n");
            break;
        case '\r':
            out.append("\\r");
            break;
        case '\t':
            out.append("\\t");
            break;
        default:
            if (static_cast<unsigned char>(ch) >= 0x20U) {
                out.push_back(ch);
            }
            break;
        }
    }
    return out;
}

/// Extracts the first `"content":"..."` string value from OpenRouter JSON response.
std::optional<std::string> extract_json_content_field(std::string_view json) {
    const std::string_view key = "\"content\"";
    const std::size_t kpos = json.find(key);
    if (kpos == std::string_view::npos) {
        return std::nullopt;
    }
    std::size_t i = json.find(':', kpos + key.size());
    if (i == std::string_view::npos) {
        return std::nullopt;
    }
    ++i;
    while (i < json.size() &&
           (json[i] == ' ' || json[i] == '\t' || json[i] == '\n' || json[i] == '\r')) {
        ++i;
    }
    if (i >= json.size() || json[i] != '"') {
        return std::nullopt;
    }
    ++i;
    std::string out;
    while (i < json.size()) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            ++i;
            if (json[i] == 'n') {
                out.push_back('\n');
            } else if (json[i] == 'r') {
                out.push_back('\r');
            } else if (json[i] == 't') {
                out.push_back('\t');
            } else {
                out.push_back(json[i]);
            }
            ++i;
        } else if (json[i] == '"') {
            return out;
        } else {
            out.push_back(json[i++]);
        }
    }
    return std::nullopt;
}

std::string system_prompt_for_role(std::string_view role) {
    if (role == "校稿") {
        return "你是專業中文校稿編輯，請修正錯別字、標點與語病並直接輸出修正後的完整內容。";
    }
    if (role == "翻譯") {
        return "你是專業翻譯，請將以下內容翻譯為流暢自然的台灣繁體中文。";
    }
    if (role == "文字潤飾") {
        return "你是專業文字編輯，請在不改變原意下潤飾文章，使其更清晰自然。";
    }
    if (role == "摘要") {
        return "請以台灣繁體中文條列重點摘要以下文件。";
    }
    if (role == "格式整理") {
        return "請協助整理以下文件的排版與結構，保持原始資料正確。";
    }
    return "你是實用的文件助手，請以台灣繁體中文回應使用者的要求。";
}

} // namespace

bool save_dpapi_api_key(const std::filesystem::path& key_file, std::string_view api_key,
                        std::string& error_out) {
    if (api_key.empty()) {
        error_out = "API 金鑰不可為空";
        return false;
    }
    DATA_BLOB in_blob{};
    in_blob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(api_key.data()));
    in_blob.cbData = static_cast<DWORD>(api_key.size());
    DATA_BLOB out_blob{};
    if (::CryptProtectData(&in_blob, L"NotEdit OpenRouter Key", nullptr, nullptr, nullptr,
                           CRYPTPROTECT_UI_FORBIDDEN, &out_blob) == 0) {
        error_out = "DPAPI 加密失敗";
        return false;
    }
    try {
        if (key_file.has_parent_path()) {
            std::error_code ec;
            std::filesystem::create_directories(key_file.parent_path(), ec);
        }
        const std::span<const std::uint8_t> bytes(out_blob.pbData, out_blob.cbData);
        file_io::durable_write(key_file, bytes);
        ::LocalFree(out_blob.pbData);
        return true;
    } catch (const std::exception& e) {
        ::LocalFree(out_blob.pbData);
        error_out = e.what();
        return false;
    }
}

std::optional<std::string> load_dpapi_api_key(const std::filesystem::path& key_file) {
    if (std::filesystem::is_regular_file(key_file)) {
        std::ifstream ifs(key_file, std::ios::binary);
        if (ifs) {
            std::vector<BYTE> enc((std::istreambuf_iterator<char>(ifs)),
                                  std::istreambuf_iterator<char>());
            if (!enc.empty()) {
                DATA_BLOB in_blob{static_cast<DWORD>(enc.size()), enc.data()};
                DATA_BLOB out_blob{};
                if (::CryptUnprotectData(&in_blob, nullptr, nullptr, nullptr, nullptr,
                                         CRYPTPROTECT_UI_FORBIDDEN, &out_blob) != 0) {
                    std::string plain(reinterpret_cast<const char*>(out_blob.pbData),
                                      out_blob.cbData);
                    ::SecureZeroMemory(out_blob.pbData, out_blob.cbData);
                    ::LocalFree(out_blob.pbData);
                    return plain;
                }
            }
        }
    }
    if (const char* env_key = std::getenv("OPENROUTER_API_KEY");
        env_key != nullptr && env_key[0] != '\0') {
        return std::string(env_key);
    }
    return std::nullopt;
}

void delete_dpapi_api_key(const std::filesystem::path& key_file) {
    std::error_code ec;
    std::filesystem::remove(key_file, ec);
}

AiResponse query_openrouter(const AiRequest& req) {
    if (req.api_key.empty()) {
        return AiResponse{
            false,
            {},
            "請先輸入或儲存 OpenRouter API 金鑰（或設定 OPENROUTER_API_KEY 環境變數）。"};
    }

    std::string user_content = req.prompt;
    if (req.include_document && !req.document_text.empty()) {
        if (!user_content.empty()) {
            user_content += "\n\n---\n";
        }
        user_content += req.document_text;
    }
    if (user_content.empty()) {
        return AiResponse{false, {}, "請輸入指令或勾選傳送目前文件內容。"};
    }

    const std::string body = std::string("{\"model\":\"") + json_escape(req.model) +
                             "\",\"messages\":[{\"role\":\"system\",\"content\":\"" +
                             json_escape(system_prompt_for_role(req.role)) +
                             "\"},{\"role\":\"user\",\"content\":\"" + json_escape(user_content) +
                             "\"}]}";

    const WinHttpGuard session(::WinHttpOpen(L"NotEdit-Cpp/" NOTEDIT_VERSION_WSTR,
                                             WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                             WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (session.get() == nullptr) {
        return AiResponse{false, {}, "WinHttpOpen 初始化失敗"};
    }
    const WinHttpGuard conn(
        ::WinHttpConnect(session.get(), L"openrouter.ai", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (conn.get() == nullptr) {
        return AiResponse{false, {}, "無法連線至 openrouter.ai"};
    }
    const WinHttpGuard request(::WinHttpOpenRequest(
        conn.get(), L"POST", L"/api/v1/chat/completions", nullptr, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (request.get() == nullptr) {
        return AiResponse{false, {}, "WinHttpOpenRequest 失敗"};
    }

    std::wstring headers = L"Content-Type: application/json\r\nAuthorization: Bearer ";
    for (const char ch : req.api_key) {
        headers.push_back(static_cast<wchar_t>(static_cast<unsigned char>(ch)));
    }
    headers +=
        L"\r\nHTTP-Referer: https://github.com/stevenke1981/notedit\r\nX-Title: NotEdit C++20\r\n";

    if (::WinHttpSendRequest(request.get(), headers.c_str(), static_cast<DWORD>(headers.size()),
                             const_cast<char*>(body.data()), static_cast<DWORD>(body.size()),
                             static_cast<DWORD>(body.size()), 0) == 0 ||
        ::WinHttpReceiveResponse(request.get(), nullptr) == 0) {
        return AiResponse{false, {}, "傳送 HTTPS 請求至 OpenRouter 失敗（請檢查網路連線或金鑰）"};
    }

    DWORD status_code = 0;
    DWORD status_size = sizeof(status_code);
    ::WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                          WINHTTP_HEADER_NAME_BY_INDEX, &status_code, &status_size,
                          WINHTTP_NO_HEADER_INDEX);

    std::string resp_body;
    DWORD avail = 0;
    while (::WinHttpQueryDataAvailable(request.get(), &avail) != 0 && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (::WinHttpReadData(request.get(), chunk.data(), avail, &read) == 0) {
            break;
        }
        resp_body.append(chunk.data(), read);
    }

    if (status_code < 200 || status_code >= 300) {
        return AiResponse{false,
                          {},
                          "OpenRouter 回傳 HTTP " + std::to_string(status_code) + "：\n" +
                              resp_body.substr(0, 400)};
    }
    const auto content = extract_json_content_field(resp_body);
    if (!content.has_value()) {
        return AiResponse{false, {}, "無法解析模型回覆內容"};
    }
    return AiResponse{true, *content, {}};
}

bool try_forward_to_existing_instance(const std::vector<std::filesystem::path>& paths) {
    HWND existing = ::FindWindowW(L"NotEditMainWindow", nullptr);
    if (existing == nullptr) {
        return false;
    }
    std::string payload;
    for (const auto& p : paths) {
        std::error_code ec;
        const auto abs_p = std::filesystem::absolute(p, ec);
        payload += (ec ? p.string() : abs_p.string()) + "\n";
    }
    COPYDATASTRUCT cds{};
    cds.dwData = 0x4E454454U; // 'NEDT'
    cds.cbData = static_cast<DWORD>(payload.size());
    cds.lpData = payload.empty() ? nullptr : const_cast<char*>(payload.data());
    ::SendMessageW(existing, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds));
    if (::IsIconic(existing) != 0) {
        ::ShowWindow(existing, SW_RESTORE);
    }
    ::SetForegroundWindow(existing);
    return true;
}

} // namespace notedit::win32

#endif
