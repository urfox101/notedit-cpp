#pragma once

#ifdef _WIN32

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace notedit::win32 {

struct AiRequest {
    std::string api_key{};
    std::string model{"openrouter/free"};
    std::string role{"通用助手"};
    std::string prompt{};
    std::string document_text{};
    bool include_document{true};
};

struct AiResponse {
    bool ok{false};
    std::string content{};
    std::string error{};
};

/// Encrypts and stores the OpenRouter API key using Windows DPAPI (current user scope).
bool save_dpapi_api_key(const std::filesystem::path& key_file, std::string_view api_key,
                        std::string& error_out);

/// Loads and decrypts the OpenRouter API key from DPAPI file (or falls back to OPENROUTER_API_KEY).
std::optional<std::string> load_dpapi_api_key(const std::filesystem::path& key_file);

/// Deletes the saved DPAPI API key file.
void delete_dpapi_api_key(const std::filesystem::path& key_file);

/// Sends a synchronous HTTPS chat completion request to OpenRouter via WinHTTP.
AiResponse query_openrouter(const AiRequest& req);

/// Checks if another instance is already running; if so, forwards paths via WM_COPYDATA and returns
/// true.
bool try_forward_to_existing_instance(const std::vector<std::filesystem::path>& paths);

} // namespace notedit::win32

#endif
