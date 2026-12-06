#!/usr/bin/env bash
# S4ep1-nx (2026-12-03): puts the shipped shader storage (made by a play session, see docs/shipped-shaders.md) into the
# APK's assets, so the phone creates the game's pipelines at start-up and does not stop to make them during play.
# The files come from a zip whose URL is the secret SHIPPED_SHADERS_URL (never in the repo; the zip is game-derived,
# like default.xex). Without the secret the APK is built without them, as before.
# The zip may hold the .xpso and .xsh files at any depth; they are copied flat into the assets folder.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="$ROOT/android/app/src/main/assets/shipped_shaders"
rm -rf "$DEST"
mkdir -p "$DEST"

if [ -z "${SHIPPED_SHADERS_URL:-}" ]; then
  echo "Sin SHIPPED_SHADERS_URL: el APK se compila sin shaders precompilados."
  exit 0
fi

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
curl -fsSL --retry 3 --retry-delay 5 -o "$TMP/shaders.zip" "$SHIPPED_SHADERS_URL" >/dev/null 2>&1 \
  || { echo "::error::No se pudo descargar el zip de shaders precompilados"; exit 1; }
mkdir -p "$TMP/x"
unzip -q "$TMP/shaders.zip" -d "$TMP/x" || { echo "::error::El zip de shaders no se puede abrir"; exit 1; }

count=0
while IFS= read -r -d '' f; do
  cp "$f" "$DEST/"
  count=$((count + 1))
done < <(find "$TMP/x" -type f \( -name '*.xpso' -o -name '*.xsh' \) -print0)

if [ "$count" -eq 0 ]; then
  echo "::error::El zip de shaders no trae archivos .xpso ni .xsh"
  exit 1
fi
echo "Shaders precompilados en los assets del APK: $count archivos."
