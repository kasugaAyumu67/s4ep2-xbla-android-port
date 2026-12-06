#!/usr/bin/env bash
# Descarga default.xex y data.cpk desde URLs guardadas como secretos de GitHub.
# Las URLs nunca van en el repo. El script no imprime la URL.
set -euo pipefail

DEST="${1:-game_data}"
XEX_SHA256="0a2525018d23e908cdcefd779e350d49f632f5773baf248108435cc8dac00a7b"

: "${GAME_XEX_URL:?Falta el secreto GAME_XEX_URL}"
: "${GAME_CPK_URL:?Falta el secreto GAME_CPK_URL}"

mkdir -p "$DEST"

fetch() {
  local url="$1" out="$2"
  curl -fsSL --retry 3 --retry-delay 5 -o "$out" "$url" >/dev/null 2>&1 \
    || { echo "::error::No se pudo descargar $(basename "$out")"; exit 1; }
}

fetch "$GAME_XEX_URL" "$DEST/default.xex"
fetch "$GAME_CPK_URL" "$DEST/data.cpk"

got=$(sha256sum "$DEST/default.xex" | cut -d' ' -f1)
if [ "$got" != "$XEX_SHA256" ]; then
  echo "::error::default.xex no coincide con el SHA-256 esperado (copia distinta o incompleta)"
  exit 1
fi

[ -s "$DEST/data.cpk" ] || { echo "::error::data.cpk está vacío"; exit 1; }
echo "Datos del juego listos en $DEST (default.xex verificado)."
