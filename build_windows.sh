#!/usr/bin/env bash
# 編譯 Windows 版 BeachTrash.exe（在 Linux 上用 MinGW-w64 交叉編譯）
# 需要：g++-mingw-w64-x86-64-posix
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
OUT="$ROOT/build"; mkdir -p "$OUT"
"$ROOT/tools/build_rtc.sh" windows   # 多人房間用的 WebRTC 函式庫（第一次要編，之後會沿用）
RTC="$OUT/rtc/windows"
cd "$ROOT/src/win"
x86_64-w64-mingw32-windres app.rc -O coff -o "$OUT/app.res"
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  -DRTC_STATIC -I"$RTC/include" \
  main.cpp "$OUT/app.res" -o "$OUT/BeachTrash.exe" \
  "$RTC/lib/libdatachannel-static.a" "$RTC/lib/libjuice-static.a" "$RTC/lib/libusrsctp.a" \
  "$RTC/lib/libmbedtls.a" "$RTC/lib/libmbedx509.a" "$RTC/lib/libmbedcrypto.a" "$RTC/lib/libeverest.a" "$RTC/lib/libp256m.a" \
  -lws2_32 -liphlpapi -lbcrypt \
  -lgdiplus -lwinmm -lwinhttp -lole32 -loleaut32 -luuid -lshell32 -lshlwapi -lgdi32 -luser32 -ladvapi32
x86_64-w64-mingw32-strip "$OUT/BeachTrash.exe"
echo "OK: $OUT/BeachTrash.exe"
