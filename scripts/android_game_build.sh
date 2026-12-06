#!/usr/bin/env bash
# Builds the S4ep1 game for arm64 Android and copies the libraries into android/app/src/main/jniLibs.
#   libmain.so          the game (SDL_main), built from app/CMakeLists-android.cmake
#   librexgpu-xenos.so  the Xenos GPU plugin (Vulkan)
#   librexruntime.so    the ReXGlue runtime
#   libSDL3.so          SDL3
#   libc++_shared.so    the NDK's C++ runtime
# Requires: ANDROID_NDK_HOME (NDK 28), CMake 3.31+, Ninja, and app/generated from the codegen step.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

: "${ANDROID_NDK_HOME:?Falta ANDROID_NDK_HOME (NDK 28)}"
TOOLCHAIN="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
[ -f "$TOOLCHAIN" ] || { echo "::error::No se encontró el toolchain de Android en $TOOLCHAIN"; exit 1; }
[ -f app/generated/rexglue.cmake ] || { echo "::error::Falta app/generated/rexglue.cmake (ejecutar el codegen primero)"; exit 1; }

mkdir -p out
cmake -S app -B app/build-android -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release \
  -DREXSDK_DIR="$ROOT/sdk" \
  -DBUILD_TYPE=Android \
  -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=THIN \
  > out/android_game_configure.log 2>&1 || { tail -n 80 out/android_game_configure.log; echo "::error::Falló el configure del juego para Android"; exit 1; }

set +e
cmake --build app/build-android --target renut rexgpu-xenos --parallel > out/android_game_build.log 2>&1
code=$?
set -e
grep -n "error:\|FAILED:" out/android_game_build.log | head -40 || true
tail -n 15 out/android_game_build.log
[ "$code" -eq 0 ] || { echo "::error::Falló la compilación del juego para arm64"; exit "$code"; }

NDK_LIBCXX="$(find "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt" -name libc++_shared.so -path "*aarch64-linux-android*" | head -1)"
JNI="android/app/src/main/jniLibs/arm64-v8a"
mkdir -p "$JNI"
# Only the Android build tree is searched: sdk/out holds the host (x86_64) build of the SDK, including the codegen tool.
# A library picked from there is x86_64 and the app dies at dlopen ("is for EM_X86_64 instead of EM_AARCH64").
copy_lib() {
  local name="$1" src="$2"
  [ -n "$src" ] || { echo "::error::No se encontró $name en el build de Android"; exit 1; }
  if ! readelf -h "$src" 2>/dev/null | grep -q "Machine:.*AArch64"; then
    echo "::error::$name no es AArch64: $src"
    readelf -h "$src" 2>/dev/null | grep "Machine" || true
    exit 1
  fi
  cp "$src" "$JNI/$name"
  echo "$name <- $src"
}
copy_lib libmain.so "$(find app/build-android -name libmain.so -type f | head -1)"
copy_lib librexgpu-xenos.so "$(find app-build-android sdk/out/linux-arm64 -name librexgpu-xenos.so -type f | head -1)"
# The SDK's Android build writes to sdk/out/linux-arm64 (the host build is sdk/out/linux-amd64, x86_64).
copy_lib librexruntime.so "$(find app-build-android sdk/out/linux-arm64 -name librexruntime.so -type f | head -1)"
copy_lib libSDL3.so "$(find app-build-android sdk/out/linux-arm64 sdk/build-android -name libSDL3.so -type f | head -1)"
copy_lib libc++_shared.so "$NDK_LIBCXX"
echo "Juego compilado para arm64-v8a."