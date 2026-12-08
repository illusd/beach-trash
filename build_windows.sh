#!/usr/bin/env bash
# 編譯 Windows 版 BeachTrash.exe（在 Linux 上用 MinGW-w64 交叉編譯）
# 需要：g++-mingw-w64-x86-64-posix
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
OUT="$ROOT/build"; mkdir -p "$OUT"
cd "$ROOT/src/win"
x86_64-w64-mingw32-windres app.rc -O coff -o "$OUT/app.res"
x86_64-w64-mingw32-g++ -std=c++17 -O2 -municode -mwindows -static -static-libgcc -static-libstdc++ \
  main.cpp "$OUT/app.res" -o "$OUT/BeachTrash.exe" \
  -lgdiplus -lwinmm -lwinhttp -lole32 -loleaut32 -luuid -lshell32 -lshlwapi -lgdi32 -luser32 -ladvapi32
x86_64-w64-mingw32-strip "$OUT/BeachTrash.exe"
echo "OK: $OUT/BeachTrash.exe"
