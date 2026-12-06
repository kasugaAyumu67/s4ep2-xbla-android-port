#!/usr/bin/env bash
# Paso 1b.1: compila la herramienta rexglue (host) y corre el codegen sobre default.xex.
# Espera: game_data/default.xex y game_data/data.cpk (los deja fetch_game_data.sh).
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

mkdir -p app/assets out
cp game_data/default.xex app/assets/default.xex
cp game_data/data.cpk app/assets/data.cpk

# 1. Herramienta host rexglue
cmake -S sdk -B sdk/build-host -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-20 -DCMAKE_CXX_COMPILER=clang++-20 -DCMAKE_C_FLAGS=-mssse3 -DCMAKE_CXX_FLAGS=-mssse3
cmake --build sdk/build-host --target rexglue --parallel

REXGLUE="$(find sdk/out sdk/build-host -type f -name rexglue -perm -u+x 2>/dev/null | head -1)"
[ -n "$REXGLUE" ] || { echo "::error::No se encontró el binario rexglue"; exit 1; }
echo "rexglue en $REXGLUE"

# 2. Codegen desde app/ (renut_manifest.toml usa assets/default.xex)
cd app
export REXGLUE_DUMP_IMAGE="$ROOT/out/renut_image.bin"
set +e
"$ROOT/$REXGLUE" codegen renut_manifest.toml > "$ROOT/out/codegen.log" 2>&1
code=$?
set -e
tail -n 20 "$ROOT/out/codegen.log"
[ "$code" -eq 0 ] || { echo "::error::El codegen falló (código $code). Ver out/codegen.log"; exit "$code"; }
echo "Codegen terminado. Archivos generados en app/generated: $(find generated -type f | wc -l)"
