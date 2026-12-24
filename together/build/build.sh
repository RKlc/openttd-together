#!/usr/bin/env bash
# Builds the program from /opt/px/src for Linux. Safe to run again: it continues where it stopped. The result runs in /opt/px/dev.
#   build.sh [jobs, default: as many as there are cores]
set -euo pipefail
J=${1:-$(nproc)}
SRC=/opt/px/src; B=/opt/px/build
need=(build-essential cmake ninja-build git pkg-config ccache zlib1g-dev liblzma-dev libpng-dev liblzo2-dev libzstd-dev
      libcurl4-openssl-dev libfreetype-dev libfontconfig-dev libharfbuzz-dev libicu-dev libsdl2-dev zstd gdb)
missing=(); for p in "${need[@]}"; do dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed" || missing+=("$p"); done
if [ ${#missing[@]} -gt 0 ]; then
  sudo dpkg --configure -a; sudo apt-get -o DPkg::Lock::Timeout=300 -qq update
  sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends "${missing[@]}" >/dev/null
fi
[ -e "$SRC/CMakeLists.txt" ] || { echo "no source in $SRC: run together/lay-out.sh first" >&2; exit 1; }
git -C "$SRC" log -1 --format='source: %H %cs %s'
export CCACHE_DIR=/opt/px/ccache CCACHE_MAXSIZE=4G
[ -f "$B/build.ninja" ] || cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_DISABLE_FIND_PACKAGE_Grfcodec=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache > "$B.cmake.log" 2>&1 || { tail -30 "$B.cmake.log"; exit 1; }
start=$(date +%s); echo "build starts $(date -Is) with $J jobs"
nice -n 10 ninja -C "$B" -j "$J" openttd
echo "build ends $(date -Is) after $(( $(date +%s) - start )) s"
# our own build gets a game folder beside the published one: the same files, another program
D=/opt/px/dev; G=/opt/px/game
[ -d "$D" ] || { mkdir "$D"; cp -al "$G"/. "$D"/; rm -rf "$D/save" "$D/openttd.cfg"; }
rm -f "$D/openttd"; cp "$B/openttd" "$D/openttd"
for x in lang baseset ai game; do cp -ru --remove-destination "$B/$x/." "$D/$x/"; done
echo "in $D"
