#!/bin/sh
# Arma el instalador de Windows desde el zip de observatorium/windows/make-app.sh:
#   sh tools/windows-installer.sh …/mechanica-win7-i686.zip [carpeta-de-salida]
# Deja <salida>/mechanica-<versión>-win7-i686-setup.exe. Necesita makensis (Debian/Ubuntu: apt install nsis).
# La versión es la de src/version.h; si no es una versión cerrada, lleva además el commit (0.1-dev+decb195).
set -eu
APP=mechanica
NAME=Mechanica
ZIP=$1
OUT=${2:-.}
HERE=$(cd "$(dirname "$0")/.." && pwd)
VERSION=$(sed -n 's/.*_VERSION "\(.*\)".*/\1/p' "$HERE/src/version.h")
case $VERSION in
    *-*) REV=$(git -C "$HERE" rev-parse --short HEAD 2>/dev/null || true); [ -z "$REV" ] || VERSION="$VERSION+$REV" ;;
esac
command -v makensis >/dev/null || { echo "Falta makensis (Debian/Ubuntu: apt install nsis)"; exit 1; }
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
unzip -q "$ZIP" -d "$TMP"
SRC=$(find "$TMP" -mindepth 1 -maxdepth 1 -type d | head -n 1)
# la licencia con fin de línea de Windows (la muestra el instalador y queda en la carpeta del programa)
sed 's/$/\r/' "$HERE/LICENSE" > "$SRC/LICENSE.txt"
cp "$HERE/art/icon/$APP.ico" "$SRC/share/$APP/$APP.ico"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)
EXE="$OUT/$APP-$VERSION-win7-i686-setup.exe"
makensis -V2 -DAPP=$APP -DNAME=$NAME -DVERSION="$VERSION" -DSRC="$SRC" -DOUT="$EXE" "$HERE/tools/windows-installer.nsi"
echo "$EXE ($(du -h "$EXE" | cut -f1))"
