#!/usr/bin/env bash
# Descarga ONNX Runtime para macOS y deja una versión universal (arm64 + x86_64).
# Uso: scripts/fetch-onnxruntime-macos.sh VERSION DESTINO
# Busca los paquetes en el release oficial: usa el universal2 si existe;
# si no, une arm64 y x86_64 con lipo.
set -euo pipefail
VER="${1:-1.20.1}"
DEST="${2:-third_party/onnxruntime}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

AUTH=()
if [ -n "${GITHUB_TOKEN:-}" ]; then AUTH=(-H "Authorization: Bearer ${GITHUB_TOKEN}"); fi
api() { curl -fsSL --retry 3 ${AUTH[@]+"${AUTH[@]}"} -H "Accept: application/vnd.github+json" "https://api.github.com/repos/microsoft/onnxruntime/$1" -o "$TMP/release.json"; }
if ! api "releases/tags/v${VER}"; then
    echo "No encontré el release v${VER}; uso el último publicado"
    api "releases/latest"
fi
VER=$(python3 -c "import json;print(json.load(open('$TMP/release.json'))['tag_name'].lstrip('v'))")
echo "ONNX Runtime ${VER}"
URLS=$(python3 -c "
import json,sys
r=json.load(open('$TMP/release.json'))
for a in r.get('assets',[]):
    n=a['name']
    if 'osx' in n and n.endswith('.tgz'): print(a['browser_download_url'])
")
echo "Paquetes macOS en v${VER}:"; echo "$URLS"

pick() { echo "$URLS" | grep -E "$1" | head -1; }
get() { local url="$1"; local out="$TMP/$(basename "$url")"; curl -fsSL --retry 3 -o "$out" "$url"; mkdir -p "$TMP/x"; tar xzf "$out" -C "$TMP/x"; echo "$TMP/x/$(basename "$url" .tgz)"; }

mkdir -p "$DEST"
LIB="libonnxruntime.${VER}.dylib"
U=$(pick 'osx-universal2-')
if [ -n "$U" ]; then
    D=$(get "$U"); cp -R "$D/." "$DEST/"
else
    A=$(pick 'osx-arm64-'); X=$(pick 'osx-x86_64-')
    [ -n "$A" ] || { echo "No hay paquete osx-arm64 en v${VER}"; exit 1; }
    DA=$(get "$A"); cp -R "$DA/." "$DEST/"
    if [ -n "$X" ]; then
        DX=$(get "$X")
        lipo -create "$DA/lib/$LIB" "$DX/lib/$LIB" -output "$DEST/lib/$LIB"
    else
        echo "Aviso: sin paquete x86_64, la librería queda solo para Apple Silicon"
    fi
fi
lipo -info "$DEST/lib/$LIB"
echo "ONNX Runtime listo en $DEST"
