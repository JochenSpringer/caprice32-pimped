#!/usr/bin/env bash
# Baut Caprice32 (pimped) auf dem Mac (Intel und Apple Silicon) als portablen Programmordner.
# Einmalig:  Xcode-Kommandozeilentools (xcode-select --install) und Homebrew, dann
#            brew install sdl2 freetype libpng pkg-config
# Aufruf (im Repository-Ordner):  bash packaging/build-macos.sh
#   -> out/caprice32-pimped-<version>-macos-<arch>/cap32
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/out"
VERSION="${VERSION:-$(sed -n 's/^#define VERSION_STRING "\(.*\)"/\1/p' "$ROOT/src/cap32.h" | head -n1)}"
VERSION="${VERSION:-$(date +%Y%m%d)}"
NAME="caprice32-pimped-${VERSION}-macos-$(uname -m)"

for t in make pkg-config sdl2-config c++; do
  command -v "$t" >/dev/null 2>&1 || { echo "Fehlt: $t  (brew install sdl2 freetype libpng pkg-config)" >&2; exit 1; }
done
BREW="$(brew --prefix 2>/dev/null || echo /opt/homebrew)"
export PKG_CONFIG_PATH="$BREW/lib/pkgconfig:$BREW/share/pkgconfig:${PKG_CONFIG_PATH:-}"

rm -rf "$OUT"
mkdir -p "$OUT"

echo "==> Kompilieren"
make -C "$ROOT" -j"$(sysctl -n hw.ncpu)" ARCH=macos WITHOUT_GL=1 CXX=c++ CC=cc \
  CFLAGS="-I$BREW/include" LDFLAGS="-L$BREW/lib" cap32

echo "==> Paket $NAME"
PKG="$OUT/$NAME"
mkdir -p "$PKG/doc"
cp "$ROOT/cap32" "$PKG/cap32.bin"
cp -R "$ROOT/resources" "$ROOT/rom" "$ROOT/licenses" "$PKG/"
cp "$ROOT/cap32.cfg" "$ROOT/cap32.cfg.tmpl" "$ROOT/COPYING.txt" "$ROOT/README.md" "$ROOT/LIESMICH.md" "$PKG/"
cp "$ROOT"/doc/*.md "$PKG/doc/"
cp "$ROOT/packaging/cap32.sh" "$PKG/cap32" && chmod 755 "$PKG/cap32"
# Homebrew-Bibliotheken ins Paket legen, damit es auch ohne Homebrew läuft (brew install dylibbundler)
if command -v dylibbundler >/dev/null 2>&1; then
  ( cd "$PKG" && dylibbundler -of -b -cd -x ./cap32.bin -d ./libs -p @executable_path/libs >/dev/null )
  for f in "$PKG"/libs/*.dylib "$PKG/cap32.bin"; do codesign --force -s - "$f" 2>/dev/null || true; done
else
  echo "Hinweis: dylibbundler fehlt - das Paket läuft nur mit installiertem Homebrew (sdl2, freetype, libpng)."
fi
( cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME" && shasum -a 256 "$NAME.tar.gz" > "$NAME.tar.gz.sha256" && rm -rf "$NAME" )
echo "Fertig: $OUT/$NAME.tar.gz"
