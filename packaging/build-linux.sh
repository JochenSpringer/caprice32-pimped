#!/usr/bin/env bash
# Baut Caprice32 (pimped) für Linux und packt einen portablen Programmordner.
# Einmalig (Debian/Ubuntu/Mint):
#   sudo apt install build-essential pkg-config libsdl2-dev libfreetype6-dev zlib1g-dev libpng-dev
# Aufruf (im Repository-Ordner):  bash packaging/build-linux.sh
#   -> out/caprice32-pimped-<version>-linux-<arch>.tar.gz (+ .sha256)
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/out"
VERSION="${VERSION:-$(sed -n 's/^#define VERSION_STRING "\(.*\)"/\1/p' "$ROOT/src/cap32.h" | head -n1)}"
VERSION="${VERSION:-$(date +%Y%m%d)}"
NAME="caprice32-pimped-${VERSION}-linux-$(uname -m)"

rm -rf "$OUT"
mkdir -p "$OUT"

echo "==> Kompilieren"
make -C "$ROOT" -j"$(nproc)" WITHOUT_GL=1 cap32

echo "==> Paket $NAME"
PKG="$OUT/$NAME"
mkdir -p "$PKG/doc"
cp "$ROOT/cap32" "$PKG/cap32.bin"
cp -r "$ROOT/resources" "$ROOT/rom" "$ROOT/licenses" "$PKG/"
cp "$ROOT/cap32.cfg" "$ROOT/cap32.cfg.tmpl" "$ROOT/COPYING.txt" "$ROOT/README.md" "$ROOT/LIESMICH.md" "$PKG/"
cp "$ROOT"/doc/*.md "$PKG/doc/"
install -m 755 "$ROOT/packaging/cap32.sh" "$PKG/cap32"
install -m 755 "$ROOT/packaging/install-desktop.sh" "$PKG/install-desktop.sh"
tar -C "$OUT" -czf "$OUT/$NAME.tar.gz" "$NAME"
( cd "$OUT" && sha256sum "$NAME.tar.gz" > "$NAME.tar.gz.sha256" && rm -rf "$NAME" )
echo "Fertig: $OUT/$NAME.tar.gz"
