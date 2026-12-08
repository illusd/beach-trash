# 海灘撿瓶子 Beach Trash

像素風的淨灘小遊戲，有 **Windows（.exe）** 和 **Android（.apk）** 兩個版本，功能一樣、共用同一份 C++ 遊戲核心。

## 下載
到 [Actions](../../actions) 最新一次成功的 Build，下載 `BeachTrash-windows`（exe）或 `BeachTrash-android`（apk）。
推送 `v*` 標籤時會自動建立 Release。

## 專案結構
| 路徑 | 說明 |
|---|---|
| `src/core.h` | 遊戲核心（規則、畫面、介面），與平台無關 |
| `src/softrender.h` | 軟體繪製 + stb_truetype 中文字（Android 版用） |
| `src/win/` | Windows 平台層（Win32 / GDI） |
| `src/android/` | Android 平台層（NativeActivity，純 C++，不需要 Java） |
| `tools/preview.cpp` | 在 Linux 上把每個畫面畫成圖片，檢查排版 |
| `tools/make_font.py` | 產生手機版內建字型（只含遊戲用到的字） |

## 自己編譯
```sh
./build_windows.sh   # 需要 g++-mingw-w64-x86-64-posix
./build_android.sh   # 需要 Android SDK + NDK + JDK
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
