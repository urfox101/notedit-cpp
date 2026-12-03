# NotEdit C++20 (Native Windows Win32 GUI)

將 [stevenke1981/notedit](https://github.com/stevenke1981/notedit)（v0.7.1）以 **Modern C++20 + 原生 Windows Win32 API** 重新改寫的輕量文字與十六進位編輯器，具備完整三階段功能對齊、零外部 DLL 相依的單一可執行檔，以及跨平台 `notedit_core` 核心與 GoogleTest / ASan / UBSan 測試套件。

## 核心功能

- **原生 Win32 高 DPI 雙緩衝編輯器**：PerMonitorV2 高 DPI 縮放、`Consolas` + `Microsoft JhengHei` 雙字型對齊網格、動態行號欄、書籤圓點、自動換行、括號與同字醒目提示、多游標與滑鼠拖曳、覆寫模式（`Insert`）、打字機模式與 GitHub Light / One Dark（WCAG AA ≥ 4.5:1）語法上色（含 PowerShell `.ps1`）。
- **完整編碼與十六進位直接編輯**：支援 UTF-8 / UTF-8 BOM / UTF-16 LE & BE / Big5 / GBK / Shift-JIS / Windows-1252 雙向轉換、原子寫入（Atomic Durable Write），以及 `Alt+H` 十六進位檢視與直接編輯。
- **工作區、跨檔搜尋與並排比對**：資料夾工作區樹狀側邊欄、函式清單側邊欄、非同步跨檔尋找／取代面板（`Ctrl+Shift+F`，支援 `.bak` 還原）、分割檢視（`F8`）與並排 Diff（`F7` / `Shift+F7`）、工作階段與當機自動還原。
- **進階工具與系統整合**：單一執行個體 `WM_COPYDATA` 轉送（`--new-instance` 可另開視窗）、Windows 原生 COM 拼字檢查、台灣慣用詞彙 + Win32 NLS 繁簡轉換、OpenRouter AI 文件助手（WinHTTP + Windows DPAPI 金鑰加密），以及免管理員權限的檔案總管右鍵選單（`--install-shell` / `--uninstall-shell`）。

## 內建 SVG 圖示集與高 DPI 工具列

- **28 枚 Fluent 風格 SVG 向量圖示**：收錄於 `assets/icons/`（`app.svg` 為 `64×64` 應用程式圖示，其餘 27 枚為 `24×24` 雙色調工具列圖示），搭配完整中繼資料與視覺來源紀錄 `assets/icons/manifest.json`、支援 GitHub Light / One Dark 即時切換的預覽頁 `assets/icons/preview.html`，以及涵蓋 16 / 24 / 32 / 48 / 64 / 128 / 256 px 的多解析度 `assets/icon.ico`。
- **零外部相依 C++20 SVG 引擎與 GDI+ 工具列**：`notedit_core` 內建 `notedit::svg` 解析器與 `notedit::icons` 圖示封裝驗證模組；Win32 介面透過 `RT_RCDATA` 內嵌全套 SVG 並以 GDI+（`SvgIconRegistry`）雙緩衝繪製 `NotEditToolbar` 工具列，支援 PerMonitorV2 `WM_DPICHANGED` 即時清除快取重繪、Traditional Chinese 工具提示，以及 GitHub Light / One Dark 主題對比自動調色。

## 下載發行版（v0.8.0）

前往 [GitHub Releases (`v0.8.0`)](https://github.com/urfox101/notedit-cpp/releases/tag/v0.8.0) 下載預先編譯的 Windows x64 版本（靜態連結、無需安裝額外執行期 DLL）：

- **單一可執行檔**：`notedit-cpp-v0.8.0-windows-x86_64.exe`（直接執行即可使用）
- **完整可攜封裝包**：`notedit-cpp-v0.8.0-windows-x86_64.zip`（含已最佳化精簡的 `notedit.exe`、`assets/icons/` 28 枚 SVG 圖示與預覽頁、`assets/icon.ico`、`README.md`、`LICENSE` 與 `RELEASE_NOTES.md`）

下載後建議以 PowerShell 核對 `SHA256SUMS.txt`：
```powershell
Get-FileHash .\notedit-cpp-v0.8.0-windows-x86_64.zip -Algorithm SHA256
Get-FileHash .\notedit-cpp-v0.8.0-windows-x86_64.exe -Algorithm SHA256
```

## 自行建置

### Windows (MinGW-w64 / GCC + Ninja，含單元測試)
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DNOTEDIT_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
.\build\notedit.exe
```

### Windows (MSVC / Visual Studio 2022)
```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DNOTEDIT_BUILD_TESTS=OFF
cmake --build build
.\build\notedit.exe
```

### Linux 交叉編譯 Windows x64 (`mingw-w64`)
```bash
cmake -S . -B build-win64 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
  -DCMAKE_BUILD_TYPE=Release -DNOTEDIT_BUILD_TESTS=OFF
cmake --build build-win64
```

### Linux 單元測試與 ASan / UBSan
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build && ctest --test-dir build --output-on-failure
```

## 授權

本專案採用 [MIT License](https://github.com/urfox101/notedit-cpp/blob/v0.8.0/LICENSE)。
