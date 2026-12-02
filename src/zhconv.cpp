#include "notedit/zhconv.hpp"

#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace notedit::zhconv {

namespace {

using PhrasePair = std::pair<std::string_view, std::string_view>;

const std::vector<PhrasePair>& s2t_phrases() {
    static const std::vector<PhrasePair> kPairs = {
        {"操作系统", "作業系統"}, {"应用程序", "應用程式"}, {"源代码", "原始碼"},
        {"文件夹", "資料夾"},     {"数据库", "資料庫"},     {"浏览器", "瀏覽器"},
        {"服务器", "伺服器"},     {"存储器", "記憶體"},     {"显示屏", "顯示器"},
        {"分辨率", "解析度"},     {"快捷键", "快捷鍵"},     {"剪贴板", "剪貼簿"},
        {"对话框", "對話框"},     {"工具栏", "工具列"},     {"状态栏", "狀態列"},
        {"菜单栏", "選單列"},     {"滚动条", "捲動條"},     {"选项卡", "分頁"},
        {"标签页", "分頁"},       {"文件名", "檔名"},       {"软件", "軟體"},
        {"硬件", "硬體"},         {"网络", "網路"},         {"内存", "記憶體"},
        {"硬盘", "硬碟"},         {"代码", "程式碼"},       {"程序", "程式"},
        {"文件", "檔案"},         {"界面", "介面"},         {"默认", "預設"},
        {"信息", "資訊"},         {"视频", "影片"},         {"音频", "音訊"},
        {"鼠标", "滑鼠"},         {"键盘", "鍵盤"},         {"屏幕", "螢幕"},
        {"打印", "列印"},         {"保存", "儲存"},         {"复制", "複製"},
        {"粘贴", "貼上"},         {"剪切", "剪下"},         {"撤销", "復原"},
        {"重做", "取消復原"},     {"查找", "尋找"},         {"替换", "取代"},
        {"设置", "設定"},         {"菜单", "選單"},         {"窗口", "視窗"},
        {"图标", "圖示"},         {"字体", "字型"},         {"插件", "外掛"},
        {"模块", "模組"},         {"函数", "函式"},         {"变量", "變數"},
        {"数组", "陣列"},         {"指针", "指標"},         {"线程", "執行緒"},
        {"进程", "處理程序"},     {"编译", "編譯"},         {"调试", "除錯"},
        {"日志", "日誌"},         {"缓存", "快取"},         {"备份", "備份"},
        {"还原", "還原"},         {"加密", "加密"},         {"验证", "驗證"},
        {"登录", "登入"},         {"注销", "登出"},         {"账号", "帳號"},
        {"密码", "密碼"},         {"项目", "專案"},         {"简体", "簡體"},
        {"繁体", "繁體"},         {"中文", "中文"},
    };
    return kPairs;
}

const std::vector<PhrasePair>& t2s_phrases() {
    static const std::vector<PhrasePair> kPairs = {
        {"作業系統", "操作系统"}, {"應用程式", "应用程序"}, {"原始碼", "源代码"},
        {"資料夾", "文件夹"},     {"資料庫", "数据库"},     {"瀏覽器", "浏览器"},
        {"伺服器", "服务器"},     {"記憶體", "内存"},       {"解析度", "分辨率"},
        {"快捷鍵", "快捷键"},     {"剪貼簿", "剪贴板"},     {"對話框", "对话框"},
        {"工具列", "工具栏"},     {"狀態列", "状态栏"},     {"選單列", "菜单栏"},
        {"捲動條", "滚动条"},     {"處理程序", "进程"},     {"執行緒", "线程"},
        {"程式碼", "代码"},       {"軟體", "软件"},         {"硬體", "硬件"},
        {"網路", "网络"},         {"硬碟", "硬盘"},         {"程式", "程序"},
        {"檔案", "文件"},         {"檔名", "文件名"},       {"介面", "界面"},
        {"預設", "默认"},         {"資訊", "信息"},         {"影片", "视频"},
        {"音訊", "音频"},         {"滑鼠", "鼠标"},         {"鍵盤", "键盘"},
        {"螢幕", "屏幕"},         {"列印", "打印"},         {"儲存", "保存"},
        {"複製", "复制"},         {"貼上", "粘贴"},         {"剪下", "剪切"},
        {"取消復原", "重做"},     {"復原", "撤销"},         {"尋找", "查找"},
        {"取代", "替换"},         {"設定", "设置"},         {"選單", "菜单"},
        {"視窗", "窗口"},         {"圖示", "图标"},         {"字型", "字体"},
        {"外掛", "插件"},         {"模組", "模块"},         {"函式", "函数"},
        {"變數", "变量"},         {"陣列", "数组"},         {"指標", "指针"},
        {"編譯", "编译"},         {"除錯", "调试"},         {"日誌", "日志"},
        {"快取", "缓存"},         {"備份", "备份"},         {"還原", "还原"},
        {"驗證", "验证"},         {"登入", "登录"},         {"登出", "注销"},
        {"帳號", "账号"},         {"密碼", "密码"},         {"專案", "项目"},
        {"簡體", "简体"},         {"繁體", "繁体"},         {"台灣", "台湾"},
    };
    return kPairs;
}

std::string replace_phrases(std::string_view input, const std::vector<PhrasePair>& pairs) {
    std::string out(input);
    for (const auto& [src, dst] : pairs) {
        if (src.empty() || src == dst) {
            continue;
        }
        std::size_t pos = 0;
        while ((pos = out.find(src, pos)) != std::string::npos) {
            out.replace(pos, src.size(), dst);
            pos += dst.size();
        }
    }
    return out;
}

#ifdef _WIN32
std::string win32_lcm_convert(std::string_view utf8_in, DWORD flags) {
    if (utf8_in.empty()) {
        return {};
    }
    const int wlen = ::MultiByteToWideChar(CP_UTF8, 0, utf8_in.data(),
                                           static_cast<int>(utf8_in.size()), nullptr, 0);
    if (wlen <= 0) {
        return std::string(utf8_in);
    }
    std::wstring wide(static_cast<std::size_t>(wlen), L'\0');
    ::MultiByteToWideChar(CP_UTF8, 0, utf8_in.data(), static_cast<int>(utf8_in.size()), wide.data(),
                          wlen);

    const int out_wlen = ::LCMapStringEx(LOCALE_NAME_INVARIANT, flags, wide.data(), wlen, nullptr,
                                         0, nullptr, nullptr, 0);
    if (out_wlen <= 0) {
        return std::string(utf8_in);
    }
    std::wstring mapped(static_cast<std::size_t>(out_wlen), L'\0');
    ::LCMapStringEx(LOCALE_NAME_INVARIANT, flags, wide.data(), wlen, mapped.data(), out_wlen,
                    nullptr, nullptr, 0);

    const int ulen =
        ::WideCharToMultiByte(CP_UTF8, 0, mapped.data(), out_wlen, nullptr, 0, nullptr, nullptr);
    if (ulen <= 0) {
        return std::string(utf8_in);
    }
    std::string out(static_cast<std::size_t>(ulen), '\0');
    ::WideCharToMultiByte(CP_UTF8, 0, mapped.data(), out_wlen, out.data(), ulen, nullptr, nullptr);
    return out;
}
#endif

} // namespace

std::string s2t(std::string_view input) {
    std::string stage1 = replace_phrases(input, s2t_phrases());
#ifdef _WIN32
    return win32_lcm_convert(stage1, LCMAP_TRADITIONAL_CHINESE);
#else
    return stage1;
#endif
}

std::string t2s(std::string_view input) {
    std::string stage1 = replace_phrases(input, t2s_phrases());
#ifdef _WIN32
    return win32_lcm_convert(stage1, LCMAP_SIMPLIFIED_CHINESE);
#else
    return stage1;
#endif
}

} // namespace notedit::zhconv
