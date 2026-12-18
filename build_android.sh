#!/usr/bin/env bash
# 編譯 Android 版 BeachTrash.apk（純 C++ NativeActivity，不用 Gradle）
# 需要：Android SDK（build-tools + platforms）、Android NDK、JDK（keytool）
#   ANDROID_HOME / ANDROID_SDK_ROOT、ANDROID_NDK_HOME / ANDROID_NDK_LATEST_HOME
# 簽章：設定 KEYSTORE、KS_PASS、KS_ALIAS、KEY_PASS；沒設定就自動產生一把除錯用金鑰
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd)"
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
NDK="${ANDROID_NDK_HOME:-${ANDROID_NDK_LATEST_HOME:-}}"
[ -z "$NDK" ] && NDK="$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)"
[ -d "$SDK" ] || { echo "找不到 Android SDK"; exit 1; }
[ -d "$NDK" ] || { echo "找不到 Android NDK"; exit 1; }
BT="$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)"
PLAT="$(ls -d "$SDK"/platforms/android-* | grep -E 'android-[0-9]+$' | sort -V | tail -1)"
TC="$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin"
GLUE="$NDK/sources/android/native_app_glue"
API=26
VERSION_CODE="${VERSION_CODE:-1}"
VERSION_NAME="${VERSION_NAME:-3.1.0}"
OUT="$ROOT/build/android"
rm -rf "$OUT"; mkdir -p "$OUT/apk/lib"
echo "SDK=$SDK"; echo "NDK=$NDK"; echo "build-tools=$BT"; echo "platform=$PLAT"

for pair in arm64-v8a:aarch64-linux-android armeabi-v7a:armv7a-linux-androideabi x86_64:x86_64-linux-android; do
  abi="${pair%%:*}"; triple="${pair##*:}"
  echo "== $abi"
  mkdir -p "$OUT/obj/$abi" "$OUT/apk/lib/$abi"
  ANDROID_NDK_HOME="$NDK" "$ROOT/tools/build_rtc.sh" android "$abi"   # 多人房間用的 WebRTC 函式庫
  RTC="$ROOT/build/rtc/android-$abi"
  "$TC/${triple}${API}-clang" -c -O2 -fPIC -I"$GLUE" "$GLUE/android_native_app_glue.c" -o "$OUT/obj/$abi/glue.o"
  "$TC/${triple}${API}-clang++" -std=c++17 -O2 -fPIC -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare \
      -DRTC_STATIC -I"$RTC/include" -I"$GLUE" -c "$ROOT/src/android/android_main.cpp" -o "$OUT/obj/$abi/main.o"
  "$TC/${triple}${API}-clang++" -shared -o "$OUT/apk/lib/$abi/libbeachtrash.so" \
      "$OUT/obj/$abi/main.o" "$OUT/obj/$abi/glue.o" \
      "$RTC/lib/libdatachannel-static.a" "$RTC/lib/libjuice-static.a" "$RTC/lib/libusrsctp.a" \
      "$RTC/lib/libmbedtls.a" "$RTC/lib/libmbedx509.a" "$RTC/lib/libmbedcrypto.a" "$RTC/lib/libeverest.a" "$RTC/lib/libp256m.a" \
      -landroid -llog -laaudio -static-libstdc++ -u ANativeActivity_onCreate \
      -Wl,-z,max-page-size=16384 -Wl,--gc-sections -s
done

# 前景服務（多人房間房主在背景時用）：一個小小的 Java 類別
mkdir -p "$OUT/java" "$OUT/dex"
javac -encoding UTF-8 --release 8 -cp "$PLAT/android.jar" -d "$OUT/java" $(find "$ROOT/src/android/java" -name '*.java') 2>&1 | grep -v "warning: \[options\]" || true
"$BT/d8" --release --min-api $API --lib "$PLAT/android.jar" --output "$OUT/dex" $(find "$OUT/java" -name '*.class')
cp "$OUT/dex/classes.dex" "$OUT/apk/"

"$BT/aapt2" compile --dir "$ROOT/src/android/res" -o "$OUT/res.zip"
"$BT/aapt2" link -o "$OUT/base.apk" -I "$PLAT/android.jar" \
  --manifest "$ROOT/src/android/AndroidManifest.xml" -A "$ROOT/src/android/assets" "$OUT/res.zip" \
  --min-sdk-version $API --target-sdk-version 34 --version-code "$VERSION_CODE" --version-name "$VERSION_NAME"
(cd "$OUT/apk" && zip -qr "$OUT/base.apk" lib classes.dex)
"$BT/zipalign" -p -f 4 "$OUT/base.apk" "$OUT/aligned.apk"

KS="${KEYSTORE:-$OUT/debug.keystore}"
if [ ! -f "$KS" ]; then
  echo "（沒有設定簽章金鑰，產生一把臨時除錯金鑰）"
  keytool -genkeypair -keystore "$KS" -storepass android -keypass android -alias beachtrash \
    -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=BeachTrash" >/dev/null
fi
"$BT/apksigner" sign --ks "$KS" --ks-pass "pass:${KS_PASS:-android}" --ks-key-alias "${KS_ALIAS:-beachtrash}" \
  --key-pass "pass:${KEY_PASS:-${KS_PASS:-android}}" --out "$ROOT/build/BeachTrash.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify --print-certs "$ROOT/build/BeachTrash.apk" | head -3
echo "OK: $ROOT/build/BeachTrash.apk"
