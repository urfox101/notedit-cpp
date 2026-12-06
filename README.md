# NotEdit C++20 (Native Windows Win32 GUI)

以 **Modern C++20 + 原生 Windows Win32 API** 撰寫的輕量文字與十六進位編輯器，介面與常用功能對齊 Notepad++：單一可執行檔、零外部 DLL 相依，另有跨平台的 `notedit_core` 核心與 GoogleTest 測試套件。本專案是 [stevenke1981/notedit](https://github.com/stevenke1981/notedit)（Rust）的 C++ 改寫版。

> NotEdit 是獨立實作，未使用 Notepad++ 的原始碼或圖示。

## 功能

### Notepad++ 式介面
- **選單列**：檔案／編輯／搜尋／檢視／編碼／語言／設定／工具／巨集／執行／視窗／？，採用 Notepad++ 的預設快捷鍵。
- **工具列**：與 Notepad++ 相同的順序與分組，42 枚自繪 SVG 圖示，支援大圖示與高 DPI，視窗過窄時以 » 收納。
- **分頁列**：橘色作用中標示、關閉鈕、儲存狀態圖示（已存藍、未存紅、唯讀灰）、中鍵關閉、拖曳排序、溢位捲動與文件清單。
- **狀態列**：文件類型、長度／行數、Ln／Col／Pos／Sel、換行格式、編碼、INS／OVR；可按兩下或按右鍵切換。
- **右鍵選單**：編輯區、分頁、邊界、狀態列、工具列、側邊欄與搜尋結果。
- **佈景主題**：Notepad++ 預設、Notepad++ 深色、GitHub Light、One Dark（含深色標題列、選單列與狀態列）。

### 編輯
- 47 種語言的語法上色（含多行註解、原始字串、三引號字串等跨行結構）、依語言的程式碼摺疊、函式清單、文件地圖。
- 顯示空白／行尾／縮排參考線／換行符號、垂直邊線、目前行醒目提示、智慧醒目提示、對應括號、五色樣式標記、書籤、隱藏行。
- 直行（Alt+拖曳、Alt+Shift+方向鍵）與多游標編輯、直行編輯器、自動縮排、括號與引號自動補齊、文字自動完成（Ctrl+Enter）。
- 大小寫轉換、行操作（移動、複製、合併、分割、排序、移除重複行）、單行／區塊註解、空白字元操作、插入日期時間。
- 十六進位檢視與直接編輯（`Ctrl+Alt+H`）、分割檢視與同步捲動、並排 Diff。

### 搜尋
- 分頁式「尋找／取代／在檔案中尋找／標記」對話框：一般／延伸（`\n`、`\t`、`\x..`）／正規表示式，計數、全部尋找、選取範圍內取代、取代所有已開啟文件、標記行為書籤。
- 漸進式搜尋（`Ctrl+Alt+I`）、分組顯示的搜尋結果面板（`F7`）、到行／位移（`Ctrl+G`）、到對應括號（`Ctrl+B`）。

### 檔案與工具
- UTF-8／UTF-8 BOM／UTF-16 LE・BE／Big5／GBK／Shift-JIS／Windows-1252 編碼與換行格式轉換、原子寫入。
- 關閉前詢問儲存、全部儲存／全部關閉、重新命名、移至資源回收筒、列印、最近開啟的檔案、磁碟上檔案變更偵測、工作階段與當機自動還原、單一執行個體。
- 巨集錄製／播放／儲存／多次執行、「執行…」（`F5`，支援 `$(FULL_CURRENT_PATH)` 等變數）、MD5／SHA-1／SHA-256／SHA-512 產生工具、偏好設定與快捷鍵對應表。
- 資料夾工作區、拼字檢查、繁簡轉換、JSON／XML 格式化、Markdown 匯出 HTML、OpenRouter AI 文件助手（金鑰以 Windows DPAPI 加密）。
- 檔案總管右鍵選單「使用 NotEdit 開啟」（安裝程式選項，或 `notedit --install-shell`／`--uninstall-shell`）。

## 下載發行版（v0.9.1）

前往 [GitHub Releases (`v0.9.1`)](https://github.com/urfox101/notedit-cpp/releases/tag/v0.9.1) 下載 Windows x64 版本（靜態連結，不需額外執行期 DLL）：

- **安裝程式**：`notedit-cpp-v0.9.1-windows-x86_64-setup.exe`（Inno Setup；預設安裝給目前使用者，可選擇加入檔案總管右鍵選單、「開啟檔案的應用程式」清單、桌面捷徑與 PATH，詳見 [`installer/README.md`](https://github.com/urfox101/notedit-cpp/blob/v0.9.1/installer/README.md)）
- **單一可執行檔**：`notedit-cpp-v0.9.1-windows-x86_64.exe`
- **可攜封裝包**：`notedit-cpp-v0.9.1-windows-x86_64.zip`（含 `notedit.exe`、`assets/icons/` SVG 圖示、`assets/icon.ico`、`README.md`、`LICENSE` 與 `RELEASE_NOTES.md`）

下載後建議以 PowerShell 核對 `SHA256SUMS.txt`：
```powershell
Get-FileHash .\notedit-cpp-v0.9.1-windows-x86_64-setup.exe -Algorithm SHA256
Get-FileHash .\notedit-cpp-v0.9.1-windows-x86_64.zip -Algorithm SHA256
Get-FileHash .\notedit-cpp-v0.9.1-windows-x86_64.exe -Algorithm SHA256
```

執行檔未經 Authenticode 簽章，Windows SmartScreen 可能顯示未知發行者提示。

## 與 v0.8.0 不同的快捷鍵

| 功能 | v0.8.0 | v0.9.0 |
|---|---|---|
| 十六進位模式 | `Alt+H` | `Ctrl+Alt+H`（`Alt+H` 為隱藏行） |
| 下一個／上一個差異 | `F7`／`Shift+F7` | `Alt+F7`／`Alt+Shift+F7`（`F7` 為搜尋結果視窗） |
| 另存新檔 | `Ctrl+Shift+S` | `Ctrl+Alt+S`（`Ctrl+Shift+S` 為全部儲存） |

完整清單見程式內「設定 → 快捷鍵對應表」。

## 自行建置

### Windows (MinGW-w64 / GCC + Ninja，含單元測試)
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DNOTEDIT_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
.\build\notedit.exe
```

### 安裝程式（Inno Setup 6）
```powershell
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" /DAppVersion=0.9.1 /DSourceExe=..\build\notedit.exe /DOutputDir=..\dist installer\notedit.iss
```

### Linux 交叉編譯 Windows x64 (`mingw-w64`)
```bash
cmake -S . -B build-win64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DNOTEDIT_BUILD_TESTS=OFF
cmake --build build-win64
```

MSVC 與 Linux 原生建置在此版本未經驗證。

## 授權

本專案採用 [MIT License](https://github.com/urfox101/notedit-cpp/blob/v0.9.1/LICENSE)。安裝程式內含的繁體中文訊息檔來自 Inno Setup 專案的非官方翻譯。
