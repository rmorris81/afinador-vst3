#!/usr/bin/env bash
# Descarga ONNX Runtime para macOS y deja una versión universal (arm64 + x86_64).
# Uso: scripts/fetch-onnxruntime-macos.sh VERSION DESTINO
# Si el release trae paquete universal2 lo usa; si no, une arm64 y x86_64 con lipo.
set -euo pipefail
VER="${1:-1.20.1}"
DEST="${2:-third_party/onnxruntime}"
BASE="https://github.com/microsoft/onnxruntime/releases/download/v${VER}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

fetch() { curl -fsSL --retry 3 -o "$TMP/$1" "$BASE/$1"; }

mkdir -p "$DEST"
if fetch "onnxruntime-osx-universal2-${VER}.tgz" 2>/dev/null; then
    tar xzf "$TMP/onnxruntime-osx-universal2-${VER}.tgz" -C "$TMP"
    cp -R "$TMP/onnxruntime-osx-universal2-${VER}/." "$DEST/"
else
    echo "Sin paquete universal2; uniendo arm64 y x86_64"
    fetch "onnxruntime-osx-arm64-${VER}.tgz"
    fetch "onnxruntime-osx-x86_64-${VER}.tgz"
    tar xzf "$TMP/onnxruntime-osx-arm64-${VER}.tgz" -C "$TMP"
    tar xzf "$TMP/onnxruntime-osx-x86_64-${VER}.tgz" -C "$TMP"
    A="$TMP/onnxruntime-osx-arm64-${VER}"
    X="$TMP/onnxruntime-osx-x86_64-${VER}"
    cp -R "$A/." "$DEST/"
    LIB="libonnxruntime.${VER}.dylib"
    lipo -create "$A/lib/$LIB" "$X/lib/$LIB" -output "$DEST/lib/$LIB"
fi
lipo -info "$DEST/lib/libonnxruntime.${VER}.dylib"
echo "ONNX Runtime listo en $DEST"
