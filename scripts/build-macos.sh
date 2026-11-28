#!/usr/bin/env bash
# Baut Caprice32 + WinApe-Erweiterungen auf dem Mac (Intel und Apple Silicon).
# Einmalig:  Xcode-Kommandozeilentools (xcode-select --install) und Homebrew, dann
#            brew install sdl2 freetype libpng pkg-config git
# Aufruf (im Repo-Ordner):  bash scripts/build-macos.sh   -> out/cap32-winape-<version>-macos-<arch>/cap32
set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"
REPO="${CAP32_REPO:-https://github.com/ColinPitrat/caprice32.git}"
COMMIT="$(tr -d '[:space:]' < "$HERE/UPSTREAM_COMMIT")"
WORK="$HERE/build"
OUT="$HERE/out"
VERSION="$(sed -n 's/^+#define VERSION_STRING "\(.*\)"/\1/p' "$HERE/patches/0001-winape-erweiterungen.patch" | head -n1 || true)"
VERSION="${VERSION:-$(date +%Y%m%d)}"
NAME="cap32-winape-${VERSION}-macos-$(uname -m)"

for t in git make pkg-config sdl2-config c++; do
  command -v "$t" >/dev/null 2>&1 || { echo "Fehlt: $t  (brew install sdl2 freetype libpng pkg-config git)" >&2; exit 1; }
done
BREW="$(brew --prefix 2>/dev/null || echo /opt/homebrew)"
export PKG_CONFIG_PATH="$BREW/lib/pkgconfig:$BREW/share/pkgconfig:${PKG_CONFIG_PATH:-}"

rm -rf "$WORK" "$OUT"
mkdir -p "$OUT"

echo "==> Caprice32 holen ($COMMIT)"
git clone --quiet "$REPO" "$WORK"
git -C "$WORK" checkout --quiet "$COMMIT"

echo "==> Patch anwenden"
git -C "$WORK" apply --check "$HERE/patches/0001-winape-erweiterungen.patch"
git -C "$WORK" apply "$HERE/patches/0001-winape-erweiterungen.patch"

echo "==> Kompilieren"
make -C "$WORK" -j"$(sysctl -n hw.ncpu)" ARCH=macos WITHOUT_GL=1 CXX=c++ CC=cc \
  CFLAGS="-I$BREW/include" LDFLAGS="-L$BREW/lib" cap32

echo "==> Paket $NAME"
PKG="$OUT/$NAME"
mkdir -p "$PKG/doc"
cp "$WORK/cap32" "$PKG/cap32.bin"
cp -R "$WORK/resources" "$WORK/rom" "$WORK/licenses" "$PKG/"
cp "$WORK/cap32.cfg" "$WORK/cap32.cfg.tmpl" "$WORK/COPYING.txt" "$WORK/README.md" "$PKG/"
cp "$HERE"/doc/*.md "$PKG/doc/"
cp "$HERE/scripts/cap32.sh" "$PKG/cap32" && chmod 755 "$PKG/cap32"
# Homebrew-Bibliotheken ins Paket legen (dann laeuft es auch ohne Homebrew): brew install dylibbundler
if command -v dylibbundler >/dev/null 2>&1; then
  ( cd "$PKG" && dylibbundler -of -b -cd -x ./cap32.bin -d ./libs -p @executable_path/libs >/dev/null )
  for f in "$PKG"/libs/*.dylib "$PKG/cap32.bin"; do codesign --force -s - "$f" 2>/dev/null || true; done
else
  echo "Hinweis: dylibbundler fehlt - das Paket laeuft nur mit installiertem Homebrew (sdl2, freetype, libpng)."
fi
( cd "$OUT" && tar czf "$NAME.tar.gz" "$NAME" && shasum -a 256 "$NAME.tar.gz" > "$NAME.tar.gz.sha256" )
echo "Fertig: $PKG   (starten: $PKG/cap32)  Archiv: $OUT/$NAME.tar.gz"
