# NotEdit 安裝程式（Inno Setup 6）

`notedit.iss` 是 NotEdit 的 Windows 安裝程式腳本，使用 Inno Setup 6 編譯。安裝程式支援英文與繁體中文，預設為每位使用者安裝（不需系統管理員權限），也可在安裝對話框中選擇所有使用者安裝。

## 編譯指令

先建置應用程式（見專案根目錄 README），然後在專案根目錄執行：

```powershell
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" `
  /DAppVersion=0.9.1 `
  /DSourceExe=..\build\notedit.exe `
  /DOutputDir=..\dist `
  installer\notedit.iss
```

可覆寫的 `/D` 參數與預設值：

| 參數 | 預設值 | 說明 |
| --- | --- | --- |
| `AppVersion` | `0.9.1` | 版本號，會用於安裝檔檔名與版本資訊 |
| `SourceExe` | `..\build\notedit.exe` | 要打包的主程式 |
| `OutputDir` | `..\dist` | 安裝檔輸出目錄 |

輸出檔名為 `notedit-cpp-v{AppVersion}-windows-x86_64-setup.exe`。腳本中的路徑都相對於 `installer\` 資料夾。

預設安裝資料夾是 `NotEdit-Cpp`（每位使用者安裝時為 `%LOCALAPPDATA%\Programs\NotEdit-Cpp`），不會覆蓋 Rust 版 NotEdit 的 `NotEdit` 資料夾。右鍵選單的登錄機碼名稱（`NotEdit`）則與 Rust 版相同：兩者都安裝時，勾選 `contextmenu` 會讓「使用 NotEdit 開啟」改指向這一版，解除安裝這一版時該選單項目會被移除。

## 安裝選項（Tasks）

| 選項 | 預設 | 作用 |
| --- | --- | --- |
| `contextmenu` | 勾選 | 在檔案總管右鍵選單加入「使用 NotEdit 開啟」，涵蓋一般檔案（`*\shell\NotEdit`）、資料夾（`Directory\shell\NotEdit`）與資料夾背景（`Directory\Background\shell\NotEdit`）。 |
| `openwith` | 勾選 | 在「開啟檔案的應用程式」清單中登錄 NotEdit（`Applications\notedit.exe`），並列出常見文字與程式碼副檔名。 |
| `associate` | 不勾選 | 建立 `NotEdit.TextFile` 程式識別碼，並把它加入 `.txt`、`.log`、`.ini`、`.md`、`.json`、`.xml`、`.yaml`、`.yml`、`.toml`、`.csv`、`.cfg`、`.conf` 的 `OpenWithProgids`。不會強制改變預設應用程式。 |
| `desktopicon` | 不勾選 | 建立桌面捷徑。開始功能表群組一律會建立 NotEdit 與解除安裝捷徑。 |
| `addtopath` | 不勾選 | 把安裝目錄加入 PATH：每位使用者安裝寫入使用者 PATH，所有使用者安裝寫入系統 PATH。不會重複加入，解除安裝時會移除。 |

安裝完成頁面有「啟動 NotEdit」選項（靜默安裝時不會執行）。

## 靜默安裝

```powershell
# 每位使用者安裝，只勾選右鍵選單與「開啟方式」
notedit-cpp-v0.9.1-windows-x86_64-setup.exe /VERYSILENT /TASKS="contextmenu,openwith" /CURRENTUSER

# 所有使用者安裝（需系統管理員權限），並加入 PATH
notedit-cpp-v0.9.1-windows-x86_64-setup.exe /VERYSILENT /ALLUSERS /TASKS="contextmenu,openwith,addtopath"
```

- `/TASKS` 會取代預設勾選狀態，只有列出的選項會啟用。
- `/CURRENTUSER` 與 `/ALLUSERS` 分別指定每位使用者或所有使用者安裝。

## 解除安裝

- 解除安裝時會移除安裝程式寫入的右鍵選單、開啟方式與 PATH 項目，也會清除 NotEdit 自己寫入的 `HKCU` 右鍵選單機碼。
- 會詢問是否刪除設定與工作階段資料（`%APPDATA%\notedit`），預設為「否」。靜默解除安裝時不會詢問，也不會刪除這些資料。

## Windows 11 注意事項

Windows 11 的右鍵選單預設會收合，NotEdit 項目會出現在「顯示其他選項」（或按 Shift + F10）之下。這是系統行為，並非安裝失敗。
