#!/bin/bash
# Installs LaserDeck on a Raspberry Pi 4 or 5 (64-bit Raspberry Pi OS with desktop).
#   bash install-pi.sh              build it and add it to the menu
#   bash install-pi.sh --autostart  also start it when the Pi boots
# Safe to run again: it carries on from where it stopped.
# In a ready-made download (it has packages.txt), nothing is compiled.
set -euo pipefail
cd "$(dirname "$0")"; HERE="$(pwd -P)"; LOG="$HERE/build.log"
OFX=51288b44a2fb0339966a1cdb8e675a3d82ee8a46      # the exact ofxLaser version this was tested with
stop() { echo; echo "$1"; exit 1; }
trap 'echo; echo "Stopped. The lines above say why. Build log: $LOG"' ERR

[ "$(uname -m)" = aarch64 ] || { trap - ERR; stop "This needs the 64-bit Raspberry Pi OS. This system is $(uname -m)."; }
PREBUILT=; [ -f packages.txt ] && PREBUILT=1
SUDO=sudo; [ -n "${CI:-}" ] && SUDO=
[ -n "${CI:-}" ] || [ "$EUID" != 0 ] || { trap - ERR; stop "Run this as your normal user, without sudo. It asks for your password when needed."; }
case "$HERE" in *" "*) trap - ERR; stop "Move this folder somewhere without spaces in its path, then run this again.";; esac
[ "$(df --output=avail -BG "$HERE" | tail -1 | tr -dc 0-9)" -ge 5 ] || [ -n "$PREBUILT" ] || { trap - ERR; stop "This needs about 5 GB free on the card."; }

if [ -n "$PREBUILT" ]; then
  MADE_FOR="$(cat built-for.txt)"; THIS="$(. /etc/os-release; echo "$VERSION_CODENAME")"
  [ "$MADE_FOR" = "$THIS" ] || { trap - ERR; stop "This download is for Raspberry Pi OS $MADE_FOR, but this Pi runs $THIS. Get the $THIS one."; }
  echo "Installing libraries"
  sudo apt-get update -qq
  xargs sudo apt-get install -y --no-install-recommends < packages.txt
elif [ -z "${SKIP_SYSTEM:-}" ]; then
  echo "1/4  Installing libraries"
  $SUDO apt-get update -qq
  $SUDO apt-get install -y --no-install-recommends build-essential pkg-config git curl ca-certificates bzip2 \
    libssl-dev libcurl4-openssl-dev libjack-jackd2-dev freeglut3-dev libasound2-dev libx11-dev libxmu-dev libxrandr-dev \
    libxxf86vm-dev libxcursor-dev libxi-dev libxinerama-dev libgl1-mesa-dev libglu1-mesa-dev libgles-dev libegl-dev \
    libraw1394-dev libudev-dev libdrm-dev libglew-dev libopenal-dev libsndfile1-dev libfreeimage-dev libcairo2-dev \
    libfreetype-dev libfontconfig-dev libharfbuzz-dev libpulse-dev libusb-1.0-0-dev libgtk-3-dev libassimp-dev \
    librtaudio-dev libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev libglfw3-dev liburiparser-dev libpugixml-dev \
    libxml2-dev libmpg123-dev zlib1g-dev
fi
if [ -z "${SKIP_SYSTEM:-}${CI:-}" ]; then
  sudo usermod -aG input,audio "$USER"             # touchscreen and APC40
  command -v raspi-config >/dev/null && sudo raspi-config nonint do_blanking 1 || true      # keep the screen on
fi

if [ -z "$PREBUILT" ]; then
echo "2/4  Getting openFrameworks and ofxLaser"
if [ ! -f openFrameworks/.libs-done ]; then
  rm -rf openFrameworks
  git clone --quiet --depth 1 -b 0.12.1 https://github.com/openframeworks/openFrameworks.git
  bash openFrameworks/scripts/dev/download_libs.sh -p linux -a aarch64 > "$LOG" 2>&1
  touch openFrameworks/.libs-done
fi
if [ ! -f openFrameworks/addons/ofxLaser/.done ]; then
  rm -rf openFrameworks/addons/ofxLaser; mkdir -p openFrameworks/addons/ofxLaser; cd openFrameworks/addons/ofxLaser
  git init -q; git remote add origin https://github.com/sebleedelisle/ofxLaser.git
  git fetch -q --depth 1 origin "$OFX"; git checkout -q FETCH_HEAD; git submodule update -q --init --recursive --depth 1
  # ofxLaser has build settings for a PC but not for the Pi, so it would try to compile a Windows file
  printf '\n\tlinuxaarch64:\n\t\tADDON_PKG_CONFIG_LIBRARIES += libusb-1.0\n\t\tADDON_SOURCES_EXCLUDE += libs/libera-laser/libs/helios_dac/sdk/cpp/idn/plt-windows.cpp\n' >> addon_config.mk
  touch .done; cd "$HERE"
fi

GB=$(( $(awk '/MemTotal/ {print $2}' /proc/meminfo) / 1000000 )); J=$(( GB / 2 )); [ $J -lt 1 ] && J=1; [ $J -gt "$(nproc)" ] && J=$(nproc)
echo "3/4  Compiling with $J at a time. The first time is slow: leave it running"
make Release -j$J > "$LOG" 2>&1 || { grep -E "error|undefined|Killed" "$LOG" | head -20; false; }
fi
[ -x bin/LaserDeck ]
[ -z "${CI:-}" ] || exit 0

echo "4/4  Adding it to the menu"
cat > start-laserdeck.sh <<S
#!/bin/bash
# The touchscreen is read directly, so ask for plain X11 even on a Wayland desktop.
cd "$HERE/bin" && exec env -u WAYLAND_DISPLAY XDG_SESSION_TYPE=x11 DISPLAY="\${DISPLAY:-:0}" ./LaserDeck --fullscreen "\$@"
S
chmod +x start-laserdeck.sh; mkdir -p ~/.local/share/applications bin/data/ilda
printf '[Desktop Entry]\nType=Application\nName=LaserDeck\nComment=Live laser control\nExec=%s/start-laserdeck.sh\nTerminal=false\nCategories=AudioVideo;\n' "$HERE" > ~/.local/share/applications/laserdeck.desktop
if [ "${1:-}" = --autostart ]; then mkdir -p ~/.config/autostart; cp ~/.local/share/applications/laserdeck.desktop ~/.config/autostart/; echo "It will start when the Pi boots. It always starts disarmed."; fi
trap - ERR
echo; echo "Done. Restart the Pi once so touch works, then open LaserDeck from the Sound & Video menu."
