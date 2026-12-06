#!/usr/bin/env bash
# Paso 1b.2: compila el runtime del SDK (rexruntime) para arm64 Android con el NDK.
# Requiere: ANDROID_NDK_HOME apuntando al NDK 27.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

: "${ANDROID_NDK_HOME:?Falta ANDROID_NDK_HOME (NDK 27)}"
TOOLCHAIN="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake"
[ -f "$TOOLCHAIN" ] || { echo "::error::No se encontró el toolchain de Android en $TOOLCHAIN"; exit 1; }

cmake -S sdk -B sdk/build-android -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$TOOLCHAIN" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-29 \
  -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release \
  > out/android_configure.log 2>&1 || { tail -n 80 out/android_configure.log; echo "::error::Falló el configure para Android"; exit 1; }

set +e
cmake --build sdk/build-android --target rexruntime --parallel > out/android_build.log 2>&1
code=$?
set -e
grep -n "error:\|FAILED:" out/android_build.log | head -40 || true
tail -n 15 out/android_build.log
[ "$code" -eq 0 ] || { echo "::error::Falló la compilación de rexruntime para arm64"; exit "$code"; }
echo "rexruntime compilado para arm64-v8a."
