#!/usr/bin/env bash
# 編譯網頁試玩版 beachtrash.wasm（需要 clang-18、lld-18、wasi-libc、libc++-18-dev-wasm32）
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
OUT="${1:-$ROOT/build/web}"; mkdir -p "$OUT"
clang++-18 --target=wasm32-wasi -std=c++17 -O2 -fno-exceptions -mexec-model=reactor \
  -Wno-unused-function -o "$OUT/beachtrash.wasm" "$ROOT/src/web/web_main.cpp" -lc++abi \
  -Wl,--strip-all -Wl,--export=_initialize
cp "$ROOT/src/android/assets/font.otf" "$OUT/font.otf"
ls -la "$OUT"
