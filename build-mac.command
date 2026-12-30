#!/bin/bash
# Builds LaserDeck.app. Double-click it, or run: bash build-mac.command
# Downloads openFrameworks 0.12.1 and ofxLaser into this folder the first time.
set -euo pipefail
cd "$(dirname "$0")"; HERE="$(pwd -P)"
OFX=51288b44a2fb0339966a1cdb8e675a3d82ee8a46      # the exact ofxLaser version this was tested with
trap 'echo; echo "Build stopped. The last lines above say why. Full log: $HERE/build.log"' ERR

case "$HERE" in *" "*) echo "Move this folder somewhere without spaces in its path, then run this again."; trap - ERR; exit 1;; esac
if ! xcode-select -p >/dev/null 2>&1; then
  echo "Apple's command line tools are needed. A window will offer to install them."; xcode-select --install || true
  echo "When that finishes, run this again."; trap - ERR; exit 1
fi
SDK="$(xcrun --sdk macosx --show-sdk-path)"

if [ ! -f openFrameworks/.libs-done ]; then
  echo "Getting openFrameworks 0.12.1 (about 1 GB, first time only)"
  rm -rf openFrameworks
  git clone --quiet --depth 1 -b 0.12.1 https://github.com/openframeworks/openFrameworks.git
  bash openFrameworks/scripts/osx/download_libs.sh > build.log 2>&1
  touch openFrameworks/.libs-done
fi
if [ ! -f openFrameworks/addons/ofxLaser/.done ]; then
  echo "Getting ofxLaser"
  rm -rf openFrameworks/addons/ofxLaser; mkdir -p openFrameworks/addons/ofxLaser; cd openFrameworks/addons/ofxLaser
  git init -q; git remote add origin https://github.com/sebleedelisle/ofxLaser.git
  git fetch -q --depth 1 origin "$OFX"; git checkout -q FETCH_HEAD; git submodule update -q --init --recursive --depth 1
  touch .done; cd "$HERE"
fi
# ofxLaser ships two copies of libusb and openFrameworks links both. The second is Intel-only, so on Intel Macs
# they clash ("duplicate symbol _libusb_..."). The first covers Intel and Apple Silicon, so only it is needed.
rm -f openFrameworks/addons/ofxLaser/libs/libusb/lib/osx/usb-1.0.0-latest-superspeed.a
# Newer macOS SDKs no longer include the old AGL framework, which openFrameworks still lists.
if [ ! -d "$SDK/System/Library/Frameworks/AGL.framework" ]; then
  sed -i '' '/PLATFORM_FRAMEWORKS += AGL/d' openFrameworks/libs/openFrameworksCompiled/project/osx/config.osx.default.mk
fi

echo "Compiling. The first time takes a while."
: > build.log; ( while sleep 10; do printf '\r  %s files done' "$(grep -c '^Compiling' build.log || true)"; done ) & TICK=$!
trap 'kill $TICK 2>/dev/null || true' EXIT
make Release -j"$(sysctl -n hw.ncpu)" MAC_OS_SDK_ROOT="$SDK" > build.log 2>&1 || {
  echo; grep -vE '^(c\+\+|cc|clang|New|Old:?) |ld: warning' build.log | grep -E "error|Undefined|duplicate symbol|ld:|\*\*\*" | cut -c1-300 | tail -20; false; }
codesign --force --deep --sign - bin/LaserDeck.app
[ -n "${CI:-}" ] || defaults write cc.openFrameworks.LaserDeck NSAppSleepDisabled -bool YES     # keep output steady when the window is hidden
trap - ERR; kill $TICK 2>/dev/null || true
echo; echo "Done: $HERE/bin/LaserDeck.app"
[ -n "${CI:-}" ] || open bin/LaserDeck.app
