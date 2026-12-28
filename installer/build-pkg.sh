#!/bin/bash
# Crea el instalador universal de macOS (.pkg) con el VST3.
# Uso: installer/build-pkg.sh <carpeta de artefactos> <versión> <salida.pkg>
set -euo pipefail
SRC="$1"; VER="$2"; OUT="$3"
ID=com.theheadquarters.voxsyth
TMP=$(mktemp -d)
HERE="$(cd "$(dirname "$0")" && pwd)"

part() {   # nombre  bundle  carpeta de destino
  local root="$TMP/$1-root"
  mkdir -p "$root/$3" "$TMP/parts"
  ditto "$2" "$root/$3/$(basename "$2")"
  pkgbuild --analyze --root "$root" "$TMP/$1.plist" > /dev/null
  # Sin esto macOS podría instalarlo encima de una copia que tengas en otra carpeta
  plutil -replace 0.BundleIsRelocatable -bool NO "$TMP/$1.plist"
  pkgbuild --root "$root" --component-plist "$TMP/$1.plist" --identifier "$ID.$1" --version "$VER" --ownership recommended "$TMP/parts/$1.pkg"
}
part vst3 "$SRC/VOX-SYTH.vst3" "Library/Audio/Plug-Ins/VST3"

sed "s/@VER@/$VER/g" "$HERE/distribution.xml" > "$TMP/distribution.xml"
mkdir -p "$(dirname "$OUT")"
productbuild --distribution "$TMP/distribution.xml" --package-path "$TMP/parts" --resources "$HERE/mac" "$OUT"
rm -rf "$TMP"
