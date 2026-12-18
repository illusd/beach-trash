#!/usr/bin/env bash
# 編譯多人房間用的 WebRTC 函式庫（libdatachannel + mbedTLS，只要 DataChannel，不含影音）
# 用法：tools/build_rtc.sh windows            -> build/rtc/windows/{include,lib}
#       tools/build_rtc.sh android <abi>      -> build/rtc/android-<abi>/{include,lib}（需要 ANDROID_NDK_HOME）
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/build/rtc/src"
LDC_VER=v0.22.6; MBED_VER=v3.6.2
mkdir -p "$SRC"
if [ ! -d "$SRC/libdatachannel" ]; then
  git -c advice.detachedHead=false clone -q --depth 1 --branch $LDC_VER https://github.com/paullouisageneau/libdatachannel.git "$SRC/libdatachannel"
  git -C "$SRC/libdatachannel" submodule update -q --init --depth 1 deps/libjuice deps/usrsctp deps/plog
fi
if [ ! -d "$SRC/mbedtls" ]; then
  git -c advice.detachedHead=false clone -q --depth 1 --branch $MBED_VER https://github.com/Mbed-TLS/mbedtls.git "$SRC/mbedtls"
  git -C "$SRC/mbedtls" submodule update -q --init --depth 1
fi

TARGET="${1:-windows}"
CM=(-G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5)
if [ "$TARGET" = windows ]; then
  OUT="$ROOT/build/rtc/windows"
  CM+=(-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++
       -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER
       -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY -DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY)
elif [ "$TARGET" = linux ]; then
  OUT="$ROOT/build/rtc/linux"
elif [ "$TARGET" = android ]; then
  ABI="$2"; NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}"
  OUT="$ROOT/build/rtc/android-$ABI"
  CM+=(-DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=26
       -DANDROID_STL=c++_static)
else echo "用法：$0 windows | android <abi>"; exit 1; fi
CM+=(-DCMAKE_FIND_ROOT_PATH="$OUT" -DCMAKE_PREFIX_PATH="$OUT" -DCMAKE_INSTALL_PREFIX="$OUT")
[ -f "$OUT/lib/libdatachannel-static.a" ] && { echo "已經編過：$OUT"; exit 0; }

B="$ROOT/build/rtc/obj-$(basename "$OUT")"
# libdatachannel 用 mbedTLS 時需要開 DTLS-SRTP
grep -q "^#define MBEDTLS_SSL_DTLS_SRTP" "$SRC/mbedtls/include/mbedtls/mbedtls_config.h" || python3 "$SRC/mbedtls/scripts/config.py" -f "$SRC/mbedtls/include/mbedtls/mbedtls_config.h" set MBEDTLS_SSL_DTLS_SRTP
cmake -S "$SRC/mbedtls" -B "$B/mbedtls" "${CM[@]}" -DENABLE_TESTING=OFF -DENABLE_PROGRAMS=OFF \
  -DUSE_SHARED_MBEDTLS_LIBRARY=OFF -DMBEDTLS_FATAL_WARNINGS=OFF >/dev/null
cmake --build "$B/mbedtls" >/dev/null && cmake --install "$B/mbedtls" >/dev/null
cmake -S "$SRC/libdatachannel" -B "$B/ldc" "${CM[@]}" -DUSE_MBEDTLS=ON -DNO_MEDIA=ON -DNO_WEBSOCKET=ON -DNO_EXAMPLES=ON \
  -DNO_TESTS=ON -DBUILD_SHARED_LIBS=OFF -DMbedTLS_ROOT="$OUT" -DMbedTLS_DIR="$OUT/lib/cmake/MbedTLS" >/dev/null
cmake --build "$B/ldc" --target datachannel-static | grep -E "error|FAILED" || true
[ -f "$B/ldc/libdatachannel-static.a" ] || { echo "libdatachannel 編譯失敗"; exit 1; }
mkdir -p "$OUT/lib" "$OUT/include"
cp -r "$SRC/libdatachannel/include/rtc" "$OUT/include/"
cp "$B/ldc/libdatachannel-static.a" "$OUT/lib/"
find "$B/ldc" -name 'libjuice-static.a' -exec cp {} "$OUT/lib/" \;
find "$B/ldc" -name 'libusrsctp.a' -exec cp {} "$OUT/lib/" \;
ls -la "$OUT/lib"
