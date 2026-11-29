#!/bin/sh
# Baut Caprice32 (pimped) auf OpenBSD (wie das Original unter Unix: GNU make + SDL2).
# Einmalig als root:  pkg_add gmake sdl2 freetype libpng
# Aufruf (im Repository-Ordner):  sh packaging/build-openbsd.sh
#   -> out/caprice32-pimped-<version>-openbsd-<arch>/cap32
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/out"
VERSION="$(sed -n 's/^#define VERSION_STRING "\(.*\)"/\1/p' "$ROOT/src/cap32.h" | head -n1)"
VERSION="${VERSION:-$(date +%Y%m%d)}"
NAME="caprice32-pimped-${VERSION}-openbsd-$(uname -m)"
JOBS="$(sysctl -n hw.ncpuonline 2>/dev/null || echo 2)"

for t in gmake sdl2-config pkg-config; do
  command -v "$t" >/dev/null 2>&1 || { echo "Fehlt: $t  (pkg_add gmake sdl2 freetype png)" >&2; exit 1; }
done

rm -rf "$OUT"
mkdir -p "$OUT"

echo "==> Kompilieren"
export PKG_CONFIG_PATH="/usr/local/lib/pkgconfig:/usr/X11R6/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
if ! pkg-config --exists libpng 2>/dev/null; then
  # OpenBSD liefert libpng im Basissystem; ohne .pc-Datei eine eigene anlegen
  PCDIR="$OUT/pc"; mkdir -p "$PCDIR"
  INC="$(dirname "$(find /usr/include /usr/X11R6/include /usr/local/include -name png.h 2>/dev/null | head -n1)")"
  LIBDIR="$(dirname "$(find /usr/lib /usr/X11R6/lib /usr/local/lib -name 'libpng*.so*' 2>/dev/null | head -n1)")"
  printf 'Name: libpng\nDescription: libpng\nVersion: 1.6\nLibs: -L%s -lpng -lz\nCflags: -I%s\n' "$LIBDIR" "$INC" > "$PCDIR/libpng.pc"
  PKG_CONFIG_PATH="$PCDIR:$PKG_CONFIG_PATH"; export PKG_CONFIG_PATH
fi
gmake -C "$ROOT" -j"$JOBS" WITHOUT_GL=1 CXX=c++ CC=cc \
  CFLAGS="-I/usr/local/include -I/usr/X11R6/include" \
  LDFLAGS="-L/usr/local/lib -L/usr/X11R6/lib" cap32

echo "==> Paket $NAME"
PKG="$OUT/$NAME"
mkdir -p "$PKG/doc"
cp "$ROOT/cap32" "$PKG/cap32.bin"
cp -R "$ROOT/resources" "$ROOT/rom" "$ROOT/licenses" "$PKG/"
cp "$ROOT/cap32.cfg" "$ROOT/cap32.cfg.tmpl" "$ROOT/COPYING.txt" "$ROOT/README.md" "$ROOT/LIESMICH.md" "$PKG/"
cp "$ROOT"/doc/*.md "$PKG/doc/"
cp "$ROOT/packaging/cap32.sh" "$PKG/cap32" && chmod 755 "$PKG/cap32"
( cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME" && sha256 "$NAME.tar.gz" > "$NAME.tar.gz.sha256" && rm -rf "$NAME" )
echo "Fertig: $OUT/$NAME.tar.gz"
