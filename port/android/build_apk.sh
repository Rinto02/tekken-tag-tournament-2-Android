#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
OUT="${1:-$ROOT/ttt2-android.apk}"
NDK="${ANDROID_NDK_LATEST_HOME:-${ANDROID_NDK_ROOT:-}}"
SDK="${ANDROID_SDK_ROOT:-${ANDROID_HOME:-}}"
[ -n "$NDK" ] && [ -d "$NDK" ] || { echo "NDK not found" >&2; exit 1; }
[ -n "$SDK" ] && [ -d "$SDK" ] || { echo "SDK not found" >&2; exit 1; }
BT="$(ls -d "$SDK"/build-tools/* | sort -V | tail -1)"
ANDROID_JAR="$(ls "$SDK"/platforms/android-*/android.jar | sort -V | tail -1)"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
cmake -S "$ROOT/port/android" -B "$WORK/native" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 >/dev/null
cmake --build "$WORK/native" -j --target ttt2
mkdir -p "$WORK/classes" "$WORK/apk/lib/arm64-v8a"
cp "$WORK/native/libttt2.so" "$WORK/apk/lib/arm64-v8a/"
javac -source 17 -target 17 -cp "$ANDROID_JAR" -d "$WORK/classes" \
  "$ROOT/port/android/app/src/com/rinto02/ttt2/MainActivity.java"
"$BT/d8" --lib "$ANDROID_JAR" --min-api 29 --output "$WORK/apk" $(find "$WORK/classes" -name '*.class')
"$BT/aapt2" link -o "$WORK/unsigned.apk" -I "$ANDROID_JAR" \
  --manifest "$ROOT/port/android/app/AndroidManifest.xml" \
  --min-sdk-version 29 --target-sdk-version 34 --version-code 1 --version-name 0.1.0-native
cd "$WORK/apk" && zip -q -r "$WORK/unsigned.apk" classes.dex lib
"$BT/zipalign" -f 4 "$WORK/unsigned.apk" "$WORK/aligned.apk"
if [ ! -f "$WORK/debug.keystore" ]; then
  keytool -genkeypair -keystore "$WORK/debug.keystore" -storepass android -keypass android \
    -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=TTT2 Android" >/dev/null 2>&1
fi
"$BT/apksigner" sign --ks "$WORK/debug.keystore" --ks-pass pass:android --key-pass pass:android \
  --out "$OUT" "$WORK/aligned.apk"
"$BT/apksigner" verify --verbose "$OUT"
"$BT/aapt2" dump badging "$OUT" | head -5
ls -l "$OUT"; sha256sum "$OUT"
