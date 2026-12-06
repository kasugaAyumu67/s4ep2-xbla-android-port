#!/usr/bin/env bash
# Descarga default.xex y data.cpk del release v1 del repo privado salchipotato78-hue/s4ep2-game-data.
# Necesita el secreto GAME_DATA_TOKEN (token de grano fino, solo lectura sobre ese repo). Nunca se imprime.
set -euo pipefail

DEST="${1:-game_data}"
GAME_DATA_REPO="salchipotato78-hue/s4ep2-game-data"
GAME_DATA_TAG="v1"
# SHA-256 de default.xex de Sonic 4 Episodio II (XBLA), el mismo que el README del repo de Switch.
XEX_SHA256="30583685039e56080bb69d0856a9a938862ea05340a3e0faa9dd96eb424d8c90"

: "${GAME_DATA_TOKEN:?Falta el secreto GAME_DATA_TOKEN}"

mkdir -p "$DEST"

GH_TOKEN="$GAME_DATA_TOKEN" gh release download "$GAME_DATA_TAG" \
  -R "$GAME_DATA_REPO" -p default.xex -p data.cpk -D "$DEST" --clobber >/dev/null 2>&1 \
  || { echo "::error::No se pudieron descargar los archivos del release $GAME_DATA_TAG"; exit 1; }

got=$(sha256sum "$DEST/default.xex" | cut -d' ' -f1)
if [ "$got" != "$XEX_SHA256" ]; then
  echo "::error::default.xex no coincide con el SHA-256 de Ep. II (copia distinta o incompleta)"
  exit 1
fi

[ -s "$DEST/data.cpk" ] || { echo "::error::data.cpk está vacío"; exit 1; }
echo "Datos del juego listos en $DEST (default.xex verificado)."
