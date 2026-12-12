#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
: "${ANDROID_HOME:?Set ANDROID_HOME}"
SDK="$ANDROID_HOME"
BT="$SDK/build-tools/35.0.0"
JAR="$SDK/platforms/android-35/android.jar"
NDK="$SDK/ndk/27.2.12479018"
OUT="$PWD/build/apk"
mkdir -p "$OUT/classes" "$OUT/dex" "$OUT/staging/lib/arm64-v8a"
cmake -S . -B build/android-app -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DANDROID_STL=c++_static -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/android-app --parallel
cp build/android-app/libdon_al64.so "$OUT/staging/lib/arm64-v8a/"
javac -encoding UTF-8 -source 8 -target 8 -bootclasspath "$JAR" -d "$OUT/classes" android/src/org/androidlegacy/don/MainActivity.java
"$BT/d8" --lib "$JAR" --min-api 24 --output "$OUT/dex" $(find "$OUT/classes" -name '*.class')
"$BT/aapt2" link -o "$OUT/base.apk" --manifest android/AndroidManifest.xml -I "$JAR"
cp "$OUT/dex/classes.dex" "$OUT/staging/"
(cd "$OUT/staging" && zip -q -r "$OUT/base.apk" classes.dex lib)
"$BT/zipalign" -P 16 -f 4 "$OUT/base.apk" "$OUT/aligned.apk"
KEY="$OUT/debug.keystore"
if [[ ! -f "$KEY" ]]; then
    keytool -genkeypair -keystore "$KEY" -storepass android -keypass android -alias androiddebugkey -dname "CN=AL64 Diagnostic Debug" -keyalg RSA -keysize 2048 -validity 10000
fi
"$BT/apksigner" sign --ks "$KEY" --ks-pass pass:android --key-pass pass:android --out "$OUT/DON-AL64-v0.0.14-diagnostic-arm64.apk" "$OUT/aligned.apk"
"$BT/apksigner" verify --verbose "$OUT/DON-AL64-v0.0.14-diagnostic-arm64.apk"
"$BT/aapt2" dump badging "$OUT/DON-AL64-v0.0.14-diagnostic-arm64.apk"
