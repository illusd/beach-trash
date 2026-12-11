# 海灘撿瓶子 Beach Trash

像素風的淨灘小遊戲，有 **Windows（.exe）** 和 **Android（.apk）** 兩個版本，功能一樣、共用同一份 C++ 遊戲核心。

## 玩法重點
- 每 1.5 秒沖上一個垃圾（12 種，沙灘少於 15 個時更快），會慢慢漂向海；**2 分鐘沒撿就流進海裡，每個扣 $1**
- 拿垃圾袋（電腦：Alt+T+C／手機：右下角按鈕），點垃圾裝袋，拖到回收筒換錢（不用裝滿，裝滿多 20%）
- 四種模式：休閒、限時挑戰 60 秒、分類挑戰（塑膠／玻璃／金屬／一般）、生存模式
- 線上排行榜（限時／生存／分類），官網也看得到；每日幸運轉盤
- 隨機事件：小海龜回家、挖寶藏、海鷗、漲潮、黃金時刻、暴風雨；連擊 15 進入狂熱時間
- 袋子外觀 5 種（黃金袋子丟袋 +5%）、23 個成就、等級稱號
- 海豚、夜晚流星、巨大油桶；漂流瓶裡有 20 則海洋小知識
- 12 月聖誕節活動：下雪、聖誕帽、聖誕禮物、聖誕背景音樂
- 全球淨灘計數：所有玩家一起撿的垃圾總數
- 商店升級、每日任務、圖鑑、成就、每日登入獎勵、三種沙灘主題（可跟著時間切換）
- 隨機事件：海鷗、螃蟹、漲潮、黃金時刻、暴風雨
- 8-bit 背景音樂與音效
- 雲端同步：設定 → 雲端同步，用 12 位數同步碼讓電腦、手機、網頁共用進度
- 電腦版：工作列 + 系統匣圖示、右上角暫停／最小化／關閉、F11 全螢幕、Ctrl+滾輪縮放、Alt+S+P 隱身／Alt+S+T 恢復

## 下載
- 官網：https://beachtrash.huhm.cc（線上試玩 /demo、下載 /download）
- [最新 Release](../../releases/latest)：`BeachTrash.exe`、`BeachTrash.apk`
- 推送 `v*` 標籤時 GitHub Actions 會自動建立 Release。

## 專案結構
| 路徑 | 說明 |
|---|---|
| `src/core.h` | 遊戲核心（規則、畫面、介面），與平台無關 |
| `src/softrender.h` | 軟體繪製 + stb_truetype 中文字（Android 版用） |
| `src/win/` | Windows 平台層（Win32 / GDI） |
| `src/android/` | Android 平台層（NativeActivity，純 C++，不需要 Java） |
| `src/web/` | 網頁版平台層（WebAssembly） |
| `src/audio.h` | 8-bit 背景音樂與音效合成 |
| `tools/preview.cpp` | 在 Linux 上把每個畫面畫成圖片，檢查排版 |
| `tools/make_font.py` | 產生手機版內建字型（只含遊戲用到的字） |

## 自己編譯
```sh
./build_windows.sh   # 需要 g++-mingw-w64-x86-64-posix
./build_android.sh   # 需要 Android SDK + NDK + JDK
./build_web.sh       # 需要 clang-18、lld-18、wasi-libc、libc++-18-dev-wasm32
```

## Android 簽章（建議設定）
沒設定的話每次都用臨時金鑰簽章，更新時要先解除安裝（存檔會不見）。
```sh
keytool -genkeypair -keystore release.keystore -alias beachtrash -keyalg RSA -keysize 2048 -validity 10000
base64 -w0 release.keystore   # 把輸出存成 GitHub Secret：KEYSTORE_BASE64
```
再新增 Secrets：`KEYSTORE_PASSWORD`、`KEY_ALIAS`（beachtrash）、`KEY_PASSWORD`。

## 授權
程式碼：GPL-3.0。`third_party/stb_truetype.h`：Public Domain / MIT。
手機版字型為 Noto Sans CJK TC 子集，SIL Open Font License 1.1（見 `src/android/assets/FONT_LICENSE.txt`）。
