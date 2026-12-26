#!/bin/bash
# Builds the Android app. With a phone connected, installs and starts it too.
#
#   android/run.sh              build, install and start the dog game
#   android/run.sh --build      only build
#   android/run.sh --log        also show what it logs, until you press Ctrl-C
#   android/run.sh --hello      the colored screen instead of the game
#
# With more than one phone connected, choose with ANDROID_SERIAL=<serial>, as
# listed by `adb devices`.
set -euo pipefail
cd "$(dirname "$0")/.."

ONLY_BUILD=false
SHOW_LOG=false
PROGRAM=game
for option in "$@"; do
  case $option in
    --build) ONLY_BUILD=true ;;
    --log) SHOW_LOG=true ;;
    --hello) PROGRAM=hello ;;
    *) echo "Unknown option $option" >&2; exit 2 ;;
  esac
done

newest() { ls -d "$1"/* 2>/dev/null | sort -V | tail -1; }
SDK=${ANDROID_HOME:-$HOME/Library/Android/sdk}
export ANDROID_NDK_HOME=${ANDROID_NDK_HOME:-$(newest "$SDK/ndk")}
TOOLS=$(newest "$SDK/build-tools")
PLATFORM=$(newest "$SDK/platforms")/android.jar

APP=dev.playground.engine
OUT=android/out
APK=$OUT/playground.apk

# 1. Compile our C++ and shaders, and find SDL's two files.
TARGETS=("//android:$PROGRAM/libmain.so" @sdl_android//:java @sdl_android//:native
  //gpu:spirv //assets:sprites)
bazel build --config=android --noshow_progress "${TARGETS[@]}"
ROOT=$(bazel info --config=android execution_root 2>/dev/null)
FILES=$(bazel cquery --config=android --output=files --noshow_progress \
  "set(${TARGETS[*]})" 2>/dev/null)
file() { echo "$ROOT/$(grep "$1\$" <<< "$FILES")"; }

# The tools below need Java. Android Studio brings its own. (Set only now, since
# Bazel restarts its server whenever JAVA_HOME changes.)
if [[ -z ${JAVA_HOME:-} ]]; then
  export JAVA_HOME="/Applications/Android Studio.app/Contents/jbr/Contents/Home"
fi
export PATH="$JAVA_HOME/bin:$PATH"

# 2. An APK is a zip: the manifest, the Java code, the native libraries, and the
# files we load at run time. SDL looks for those under assets/.
rm -rf "$OUT/stage"
mkdir -p "$OUT/stage/lib/arm64-v8a"
cp "$(file libmain.so)" "$(file libSDL3.so)" "$OUT/stage/lib/arm64-v8a/"
mkdir -p "$OUT/stage/assets/gpu" "$OUT/stage/assets/assets"
grep "\.spv$" <<< "$FILES" | while read -r shader; do
  cp "$ROOT/$shader" "$OUT/stage/assets/gpu/"
done
cp assets/sprites.png "$OUT/stage/assets/assets/"
chmod -R u+w "$OUT/stage"
"$TOOLS/d8" --release --min-api 36 --lib "$PLATFORM" --output "$OUT/stage" \
  "$(file classes.jar)"
"$TOOLS/aapt2" compile --dir android/res -o "$OUT/res.zip"  # The icon.
"$TOOLS/aapt2" link -o "$OUT/unaligned.apk" -I "$PLATFORM" \
  --manifest android/AndroidManifest.xml "$OUT/res.zip"
# -0: libraries are stored uncompressed, so Android can load them straight from
# the APK.
(cd "$OUT/stage" && zip -q -r -0 ../unaligned.apk lib && zip -q -r ../unaligned.apk classes*.dex assets)
# Libraries must start at a multiple of 16 KB, the memory page size of new phones.
"$TOOLS/zipalign" -f -P 16 4 "$OUT/unaligned.apk" "$APK"

# 3. Android only installs signed apps. This key is for development only.
KEY=$OUT/debug.keystore
if [[ ! -f $KEY ]]; then
  keytool -genkeypair -keystore "$KEY" -storepass android -alias debug \
    -keyalg RSA -validity 10000 -dname "CN=Debug" 2>/dev/null
fi
"$TOOLS/apksigner" -J-enable-native-access=ALL-UNNAMED sign --ks "$KEY" --ks-pass pass:android "$APK"
echo "Built $APK"

if $ONLY_BUILD; then exit 0; fi
ADB="$SDK/platform-tools/adb"
"$ADB" install -r "$APK"
"$ADB" logcat -c
"$ADB" shell am start -n "$APP/org.libsdl.app.SDLActivity"
if $SHOW_LOG; then "$ADB" logcat -s SDL/APP SDL/GPU AndroidRuntime; fi
