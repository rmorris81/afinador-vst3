#!/usr/bin/env bash
# Descarga ONNX Runtime (paquete oficial Microsoft.ML.OnnxRuntime de NuGet) y arma
# una librería universal para macOS (arm64 + x86_64) con sus encabezados C/C++.
# Uso: scripts/fetch-onnxruntime-macos.sh VERSION DESTINO
set -euo pipefail
VER="${1:-1.20.1}"
DEST="${2:-third_party/onnxruntime}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

URL="https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/${VER}/microsoft.ml.onnxruntime.${VER}.nupkg"
echo "Descargando ONNX Runtime ${VER} desde NuGet"
curl -fsSL --retry 3 -o "$TMP/ort.nupkg" "$URL"
unzip -q "$TMP/ort.nupkg" 'build/native/include/*' 'runtimes/osx-arm64/native/libonnxruntime.dylib' \
    'runtimes/osx-x64/native/libonnxruntime.dylib' -d "$TMP/x"

mkdir -p "$DEST/include" "$DEST/lib"
cp "$TMP"/x/build/native/include/* "$DEST/include/"
# El install name de la librería es @rpath/libonnxruntime.<versión>.dylib: se conserva ese nombre
LIB="$DEST/lib/libonnxruntime.${VER}.dylib"
lipo -create "$TMP/x/runtimes/osx-arm64/native/libonnxruntime.dylib" \
             "$TMP/x/runtimes/osx-x64/native/libonnxruntime.dylib" -output "$LIB"
# lipo deja la librería sin firma; JUCE firma el bundle y exige sub-componentes firmados
codesign --force -s - "$LIB"
lipo -info "$LIB"
otool -D "$LIB"
echo "ONNX Runtime listo en $DEST"
