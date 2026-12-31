#!/usr/bin/env bash
# Builds the program from /opt/px/src for Windows (64 bit), on Linux. Safe to run again.
# Needs the build for Linux first (build.sh): its small helper programs are used here too.
# Do not copy a new version over this file while it runs: bash reads a script as it goes.
#   build-windows.sh [jobs, default: as many as there are cores] [libs]     libs: only the libraries
set -euo pipefail
J=${1:-$(nproc)}
SRC=/opt/px/src; HOST=/opt/px/build; B=/opt/px/build-win; W=/opt/px/win; P=$W/deps; T=x86_64-w64-mingw32
need=(g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64 libz-mingw-w64-dev dpkg-dev cmake ninja-build zip)
missing=(); for p in "${need[@]}"; do dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed" || missing+=("$p"); done
if [ ${#missing[@]} -gt 0 ]; then
  sudo dpkg --configure -a; sudo apt-get -o DPkg::Lock::Timeout=300 -qq update
  sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends "${missing[@]}" >/dev/null
fi
mkdir -p "$W/src" "$P"
cat > "$W/toolchain.cmake" <<TC
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(CMAKE_C_COMPILER $T-gcc-posix)
set(CMAKE_CXX_COMPILER $T-g++-posix)
set(CMAKE_RC_COMPILER $T-windres)
set(CMAKE_FIND_ROOT_PATH $P /usr/$T)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
TC
export PKG_CONFIG_LIBDIR=$P/lib/pkgconfig PKG_CONFIG_PATH=
lib() { # Debian source package, folder below it, file it must leave, cmake options
  local pkg=$1 sub=$2 made=$3; shift 3
  [ -f "$P/lib/$made" ] && return
  echo "== $pkg"; cd "$W/src"; rm -rf "$pkg".d; mkdir "$pkg".d; cd "$pkg".d; apt-get -qq source "$pkg" >/dev/null 2>&1   # Debian checks the signature
  local d; d=$(find . -maxdepth 1 -mindepth 1 -type d | head -1)
  cmake -S "$d/$sub" -B b -G Ninja -DCMAKE_TOOLCHAIN_FILE="$W/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$P" -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_SHARED_LIBS=OFF "$@" > cmake.log 2>&1 || { tail -20 cmake.log; exit 1; }
  ninja -C b -j "$J" install > ninja.log 2>&1 || { tail -20 ninja.log; exit 1; }
}
lib xz-utils . liblzma.a -DBUILD_TESTING=OFF
lib lzo2 . liblzo2.a -DENABLE_SHARED=OFF -DENABLE_STATIC=ON
lib libzstd build/cmake libzstd.a -DZSTD_BUILD_PROGRAMS=OFF -DZSTD_BUILD_SHARED=OFF -DZSTD_BUILD_TESTS=OFF
lib libpng1.6 . libpng16.a -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
lib libogg . libogg.a -DBUILD_TESTING=OFF -DINSTALL_DOCS=OFF
lib opus . libopus.a -DOPUS_BUILD_TESTING=OFF -DOPUS_BUILD_PROGRAMS=OFF -DOPUS_STACK_PROTECTOR=OFF -DOPUS_FORTIFY_SOURCE=OFF
if [ ! -f "$P/lib/libopusfile.a" ]; then   # four C files and no CMake: compiled by hand, without its part for web streams
  echo "== opusfile"; cd "$W/src"; rm -rf opusfile.d; mkdir opusfile.d; cd opusfile.d; apt-get -qq source opusfile >/dev/null 2>&1; cd opusfile-*/
  for f in info internal opusfile stream; do $T-gcc-posix -O2 -DNDEBUG -Iinclude -I"$P/include" -I"$P/include/opus" -c "src/$f.c" -o "$f.o"; done
  install -m 644 include/opusfile.h "$P/include/opus/"; $T-ar rcs "$P/lib/libopusfile.a" info.o internal.o opusfile.o stream.o
fi
ls "$P/lib" | tr '\n' ' '; echo; [ "${2:-}" = libs ] && exit 0
export CCACHE_DIR=/opt/px/ccache CCACHE_MAXSIZE=4G; SOURCE_DATE_EPOCH=$(git -C "$SRC" log -1 --format=%ct); export SOURCE_DATE_EPOCH      # what asks for the time gets that of the source, so the same source gives the same program
cmake -S "$SRC" -B "$B" -G Ninja -DCMAKE_DISABLE_FIND_PACKAGE_Grfcodec=ON -DCMAKE_TOOLCHAIN_FILE="$W/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS=-g1 -DCMAKE_CXX_FLAGS=-g1 -DHOST_BINARY_DIR="$HOST" \
  -DCMAKE_EXE_LINKER_FLAGS="-static" -DCMAKE_CXX_COMPILER_LAUNCHER=ccache -DCMAKE_C_COMPILER_LAUNCHER=ccache > "$B.cmake.log" 2>&1 || { tail -40 "$B.cmake.log"; exit 1; }
start=$(date +%s); echo "build starts $(date -Is) with $J jobs"
nice -n 10 ninja -C "$B" -j "$J" openttd
echo "build ends $(date -Is) after $(( $(date +%s) - start )) s"
mkdir -p "$W/ours" "$W/symbols"; $T-strip -o "$W/ours/openttd.exe" "$B/openttd.exe"     # what make.py takes
mkdir -p "$W/ours/lang" "$W/ours/baseset"; cp -u --remove-destination "$B"/lang/*.lng "$W/ours/lang/"; cp -u --remove-destination "$B"/baseset/* "$W/ours/baseset/"     # for tests that start it there: a program refuses the languages of another one
{ cat "$B/generated/rev.cpp"; grep "TOGETHER_PROGRAM = " "$SRC/src/together.h"; } > "$W/ours/rev.cpp"      # what the program calls itself, for net.py
# The same program with the names and lines of its source, under the hash of the one that players get. With it read-crash.sh finds the place of a crash.
zstd -q -f -10 "$B/openttd.exe" -o "$W/symbols/$(sha256sum "$W/ours/openttd.exe" | cut -c1-16).exe.zst"
ls -la "$W/ours/openttd.exe"
# what the program was built with, beside the published one's
for x in "$W/published/openttd.exe" "$B/openttd.exe"; do
  [ -f "$x" ] || { echo "no $x to compare with (try-windows.sh prepare)"; exit 0; }
  n=/tmp/features-$(basename "$(dirname "$x")"); strings -n 40 "$x" > "$n.all"; grep -m1 WITH_ZLIB "$n.all" | tr ' ' '\n' | grep WITH_ | sort > "$n"; rm "$n.all"
done
diff /tmp/features-published "/tmp/features-$(basename "$B")" && echo "the same features as the published program"
