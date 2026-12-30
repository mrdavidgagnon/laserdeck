#!/bin/bash
# Builds bin/LaserDeck.exe for 64-bit Windows. Install MSYS2 (msys2.org), open its
# "UCRT64" window, go to this folder and run: bash build-windows.sh
set -euo pipefail
cd "$(dirname "$0")"; HERE="$(pwd -P)"
OFX=51288b44a2fb0339966a1cdb8e675a3d82ee8a46      # the exact ofxLaser version this was tested with
OFLIBS=v12.1.1                                    # the library set ofxLaser builds with on Windows
trap 'echo; echo "Build stopped. Full log: $HERE/build.log"' ERR
[ "${MSYSTEM:-}" = UCRT64 ] || { trap - ERR; echo "Run this in the MSYS2 UCRT64 window."; exit 1; }

P=mingw-w64-ucrt-x86_64
pacman -S --needed --noconfirm git unzip make $P-{gcc,python,pkgconf,openssl,assimp,cairo,curl,freeglut,freeimage,glew,glfw,glm,fmt,zlib,brotli,libpng,harfbuzz,libsndfile,libusb,libxml2,mpg123,nlohmann-json,openal,pugixml,rtaudio,uriparser,utf8cpp}

if [ ! -f openFrameworks/.libs-done ]; then
  echo "Getting openFrameworks 0.12.1"
  rm -rf openFrameworks
  git clone --quiet --depth 1 -b 0.12.1 https://github.com/openframeworks/openFrameworks.git
  bash openFrameworks/scripts/msys2/download_libs.sh --silent -a ucrt64 -t $OFLIBS > build.log 2>&1
fi
if [ ! -f openFrameworks/addons/ofxLaser/.done ]; then
  echo "Getting ofxLaser"
  rm -rf openFrameworks/addons/ofxLaser; mkdir -p openFrameworks/addons/ofxLaser; cd openFrameworks/addons/ofxLaser
  git init -q; git remote add origin https://github.com/sebleedelisle/ofxLaser.git
  git fetch -q --depth 1 origin "$OFX"; git checkout -q FETCH_HEAD; git submodule update -q --init --recursive --depth 1
  # Windows limits a command to 32767 characters, and every folder here adds to the compile command. These are not used.
  rm -rf libs/libera-laser/libs/helios_dac/{firmware,hardware,utility,media}
  touch .done; cd "$HERE"
fi
if [ ! -f openFrameworks/.libs-done ]; then
  # Put every library where the makefiles look for it, the way ofxLaser's own Windows build does.
  python - "openFrameworks/libs/download/openFrameworksLibs_${OFLIBS}_msys2_ucrt64.zip" <<'PY'
import sys, zipfile
from pathlib import Path
with zipfile.ZipFile(sys.argv[1]) as z:
    for m in z.infolist():
        if m.is_dir(): continue
        p, data = Path(m.filename), z.read(m)
        to = [Path("openFrameworks/libs") / p]
        if p.parts[0] in ("libxml2", "svgtiny"): to.append(Path("openFrameworks/addons/ofxSvg/libs") / p)
        for t in to: t.parent.mkdir(parents=True, exist_ok=True); t.write_bytes(data)
PY
  SVG=openFrameworks/addons/ofxSvg/libs/svgtiny/lib/msys2/libsvgtiny.a
  ar t $SVG > /dev/null 2>&1 || python openFrameworks/addons/ofxLaser/scripts/repack-ar-archive.py $SVG
  ar t $SVG > /dev/null
  touch openFrameworks/.libs-done
fi

echo "Compiling. The first time takes a while."
make Release -j"$(nproc)" > build.log 2>&1 || { bash scripts/show-errors.sh; false; }
[ -f bin/LaserDeck.exe ]
echo "Copying the libraries it needs"
ldd bin/LaserDeck.exe | awk '$3 ~ /^\/ucrt64\// {print $3}' | sort -u | xargs -I{} cp {} bin/
trap - ERR
echo; echo "Done: $HERE/bin/LaserDeck.exe"
