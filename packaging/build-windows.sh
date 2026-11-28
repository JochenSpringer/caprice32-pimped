#!/usr/bin/env bash
# Baut Caprice32 (pimped) für Windows und packt einen Programmordner mit allen DLLs als ZIP.
# Ausführen in einer MSYS2-Shell: MINGW64 (läuft auch auf älteren Windows-Versionen), UCRT64 oder MINGW32.
# Einmalig (Beispiel MINGW64):
#   pacman -S --needed git make zip mingw-w64-x86_64-toolchain mingw-w64-x86_64-SDL2 \
#       mingw-w64-x86_64-freetype mingw-w64-x86_64-libpng mingw-w64-x86_64-zlib mingw-w64-x86_64-pkg-config
# Aufruf (im Repository-Ordner):  bash packaging/build-windows.sh
#   -> out/caprice32-pimped-<version>-windows-<x64|x86>.zip (+ .sha256)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/out"
VERSION="${VERSION:-$(sed -n 's/^#define VERSION_STRING "\(.*\)"/\1/p' "$ROOT/src/cap32.h" | head -n1)}"
VERSION="${VERSION:-$(date +%Y%m%d)}"

case "${MSYSTEM:-}" in
  MINGW64|UCRT64) ARCH=win64; TAG=x64 ;;
  MINGW32)        ARCH=win32; TAG=x86 ;;
  *) echo "Bitte in einer MSYS2-Shell MINGW64, UCRT64 oder MINGW32 ausführen, nicht in '${MSYSTEM:-?}'." >&2; exit 1 ;;
esac
NAME="caprice32-pimped-${VERSION}-windows-${TAG}"

rm -rf "$OUT"
mkdir -p "$OUT"

echo "==> Kompilieren ($ARCH, $MSYSTEM)"
INC="$(cygpath -m "$MINGW_PREFIX")/include"      # zlib.h wird sonst nicht gefunden (pkg-config liefert keine Pfade)
make -C "$ROOT" -j"$(nproc)" ARCH="$ARCH" CXX=g++ WINE="" MINGW_PATH="$MINGW_PREFIX" CFLAGS="-I$INC" distrib

echo "==> Paket $NAME"
PKG="$ROOT/release/cap32-$ARCH"
# distrib legt die direkt benötigten DLLs bereits dazu; hier zusätzlich alles, was ldd (auch indirekt) findet.
# Neuere MSYS2-Pakete liefern SDL2.dll als "sdl2-compat", das SDL3.dll erst zur Laufzeit nachlädt -> explizit mitnehmen.
if [ -f "$MINGW_PREFIX/bin/SDL3.dll" ]; then cp -n "$MINGW_PREFIX/bin/SDL3.dll" "$PKG/"; fi
for bin in "$PKG/cap32.exe" "$PKG"/SDL3.dll; do
  [ -f "$bin" ] || continue
  ldd "$bin" | awk '/=> \/(mingw|ucrt|clang)[0-9]*\/bin\//{print $3}' | while read -r dll; do
    cp -n "$dll" "$PKG/"
  done
done
echo "DLLs im Paket:"; ls "$PKG"/*.dll
mkdir -p "$PKG/doc" && cp "$ROOT"/doc/*.md "$PKG/doc/"
cp "$ROOT/LIESMICH.md" "$PKG/"
cat > "$PKG/START-HIER.txt" <<'TXT'
cap32.exe starten (Doppelklick). F1 = Einstellungen und Befehle (Reiter Commands).
Alles liegt im Programmordner (cap32.cfg, rom\, m4sd\ = M4-"SD-Karte", PDF-Ausgabe).
M4-Board: M4ROM.BIN nach rom\ legen, siehe doc\m4.md.
TXT
rm -rf "$OUT/$NAME" && cp -r "$PKG" "$OUT/$NAME"
( cd "$OUT" && zip -qr "$NAME.zip" "$NAME" && sha256sum "$NAME.zip" > "$NAME.zip.sha256" && rm -rf "$NAME" )
echo "Fertig: $OUT/$NAME.zip"
