#!/bin/bash
# Puts a finished build into dist/, ready to hand out: bash scripts/package.sh <name>
# <name> is mac-intel, mac-apple-silicon, windows-x64 or raspberry-pi-4-5-<OS release>.
set -euo pipefail
cd "$(dirname "$0")/.."; NAME="LaserDeck-$1"; D="dist/$NAME"
rm -rf "$D"; mkdir -p "$D"
cp LICENSE.txt README.md "$D/"
data() { mkdir -p "$1"; git -c safe.directory='*' ls-files bin/data | while read -r f; do mkdir -p "$1/$(dirname "${f#bin/data/}")"; cp "$f" "$1/${f#bin/data/}"; done; }   # never your own settings
case "$1" in
mac-*)
  cp -R bin/LaserDeck.app "$D/"; data "$D/data"
  # Anything from Homebrew would be missing on other Macs.
  if otool -L "$D/LaserDeck.app/Contents/MacOS/LaserDeck" | grep -E '/opt/homebrew|/usr/local'; then echo "It depends on libraries other Macs do not have"; exit 1; fi
  (cd dist && ditto -c -k --keepParent "$NAME" "$NAME.zip");;
windows-*)
  cp bin/LaserDeck.exe bin/*.dll "$D/"; data "$D/data"
  (cd dist && python -c 'import shutil, sys; shutil.make_archive(sys.argv[1], "zip", ".", sys.argv[1])' "$NAME");;
raspberry-pi-*)
  mkdir "$D/bin"; cp bin/LaserDeck "$D/bin/"; [ ! -d bin/libs ] || cp -R bin/libs "$D/bin/"; data "$D/bin/data"; cp install-pi.sh "$D/"
  ! ldd bin/LaserDeck | grep "not found"
  (. /etc/os-release; echo "$VERSION_CODENAME") > "$D/built-for.txt"
  ldd bin/LaserDeck | awk '$3 ~ /^\// {print $3}' | while read -r f; do dpkg -S "*/$(basename "$f")" 2>/dev/null | grep -v '^diversion' | head -1 | cut -d: -f1; done | sort -u > "$D/packages.txt"
  [ "$(wc -l < "$D/packages.txt")" -gt 10 ]
  tar -C dist -czf "dist/$NAME.tar.gz" "$NAME";;
*) echo "Unknown platform $1"; exit 1;;
esac
ls -lh dist/"$NAME".*
