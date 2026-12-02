# Rust (`stevenke1981/notedit`) → Modern C++20 對應表

原始專案：[https://github.com/stevenke1981/notedit](https://github.com/stevenke1981/notedit) (v0.7.1)

| 原版 Rust 模組 | C++20 對應模組 | 實作狀態與說明 |
|---|---|---|
| `src/editor.rs` | `include/notedit/buffer.hpp`, `src/buffer.cpp`, `utf8.hpp/.cpp` | 完整實作多游標、Undo/Redo、Markdown 清單延續、括號配對、CJK 寬度、換行排版與摺疊偵測 |
| `src/bookmarks.rs` | `include/notedit/bookmarks.hpp`, `src/bookmarks.cpp` | 完整對應 `invert`、`collect`、`deletions`，並移植窮舉子集單元測試 |
| `src/textops.rs` / `src/madops.rs` | `include/notedit/textops.hpp`, `src/textops.cpp` | 完整對應自然排序、反轉、去重、全半形、Tab/空白、欄位對齊、Hex 互轉與 CJK 字數統計（OpenCC 詞彙繁簡轉換需額外連結 `libopencc`） |
| `src/fmt.rs` | `include/notedit/fmt.hpp`, `src/fmt.cpp` | 零外部相依 JSON/XML 驗證與格式化，保留鍵順序並回報行／欄錯誤 |
| `src/search.rs` / `src/fif.rs` | `include/notedit/search.hpp`, `src/search.cpp` | 支援 regex、`$1` 群組取代、glob 篩選、在檔案中尋找與含 `.bak` 備份之原子取代 |
| `src/hex.rs` | `include/notedit/hex.hpp`, `src/hex.cpp` | 完整實作記憶體編輯與 RAII Rule-of-Five `MappedFile` (`mmap`) 覆寫補丁與 Undo/Redo |
| `src/file_io.rs` | `include/notedit/file_io.hpp`, `src/file_io.cpp` | 完整實作 `durable_write`（暫存檔 + `fsync` + `rename`）、BOM/UTF-16 與 EOL 轉換 |
| `src/workspace.rs` / `src/panels.rs` | `include/notedit/workspace.hpp`, `src/workspace.cpp` | 資料夾工作區樹、多語言函式清單擷取、雙檔 LCS 行差異比對 |
| `src/highlight.rs` | `include/notedit/highlight.hpp`, `src/highlight.cpp` | 語言偵測、輕量詞法分析與 WCAG AA (≥ 4.5:1) GitHub Light / One Dark 配色驗證 |
| `src/preview.rs` | `include/notedit/preview.hpp`, `src/preview.cpp` | Markdown 區塊模型與 HTML 預覽輸出 |
| `src/settings.rs` | `include/notedit/settings.hpp`, `src/settings.cpp` | `settings.json` 序列化與原子儲存 |
| `src/ui/*` (AcmeUI-Native) | `src/main.cpp` (CLI + `ncurses` TUI) | 改以解耦的 `notedit_core` 靜態庫驅動 CLI 與終端介面；後續可直接掛接 Qt6 / GTK3 / Win32 Direct2D 桌面視窗 |
