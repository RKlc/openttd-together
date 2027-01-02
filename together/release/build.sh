#!/usr/bin/env bash
# Builds everything that belongs to a release, out of the source alone. GitHub runs it for each tag (.github/workflows/release.yml), in a new Debian 13, as root. It needs nothing but /opt/px/src, a clone of this
# repository at the tag, with all tags; the rest it installs and fetches. Everywhere the same files come out, byte for byte, as long as Debian gives the same tools: so whoever wants can check that a program comes from this source.
#   build.sh <folder for the files>          four cores need about an hour, 6 GB of disk and 8 GB of memory
set -euo pipefail
OUT=$(readlink -f "$1"); mkdir -p "$OUT"; P=/opt/px; S=$P/src; J=$(nproc); export LC_ALL=C.UTF-8 TZ=UTC DEBIAN_FRONTEND=noninteractive
[ -e "$S/CMakeLists.txt" ] || { echo "no source in $S" >&2; exit 1; }
[ "$(readlink -f "$S")" = "$S" ] || { echo "$S is a link: the program names the places of its source, so it has to lie there itself" >&2; exit 1; }
git config --global --get-all safe.directory | grep -q -x "$S" || git config --global --add safe.directory "$S"
step() { echo "== $(date +%H:%M:%S) $*"; }

step "what the build needs"
need=(build-essential ca-certificates ccache cmake dpkg-dev git libcurl4-openssl-dev liblzma-dev liblzo2-dev libpng-dev libz-mingw-w64-dev libzstd-dev ninja-build nsis openssl pkg-config python3 python3-numpy python3-pil xz-utils zip
      zlib1g-dev zstd g++-mingw-w64-x86-64-posix gcc-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64)
grep -rqs '^Types:.*deb-src\|^deb-src' /etc/apt/sources.list /etc/apt/sources.list.d/ || sed -i 's/^Types: deb$/Types: deb deb-src/' /etc/apt/sources.list.d/*.sources          # the libraries are built from Debian's own source
missing=(); for p in "${need[@]}"; do dpkg-query -W -f='${Status}' "$p" 2> /dev/null | grep -q "install ok installed" || missing+=("$p"); done
if [ ${#missing[@]} -gt 0 ]; then apt-get -qq update; apt-get -qq -y install --no-install-recommends "${missing[@]}" > /dev/null; fi

VERSION=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["version"])' "$S/together/installer/version.json"); DAY=$(python3 -c 'import json, sys, time; print(time.strftime("%Y-%m-%d", time.strptime(json.load(open(sys.argv[1]))["date"], "%d %B %Y")))' "$S/together/installer/version.json")
TAG=$(git -C "$S" describe --tags --exact-match --match 'together-*' HEAD); [ "$TAG" = "together-$VERSION" ] || { echo "the tag says $TAG, and version.json says $VERSION" >&2; exit 1; }
[ -z "$(git -C "$S" status --porcelain)" ] || { echo "the source has changes that are not in the tag" >&2; exit 1; }
SOURCE_DATE_EPOCH=$(git -C "$S" log -1 --format=%ct); export SOURCE_DATE_EPOCH          # what asks for the time gets that of the source

echo "the tools:"; dpkg-query -W -f='  ${Package} ${Version}\n' g++ g++-mingw-w64-x86-64-posix binutils-mingw-w64-x86-64 mingw-w64-common cmake nsis python3 python3-numpy python3-pil liblzma5 zlib1g zstd          # another version of one of them may give other bytes

step "its small helper programs"
mkdir -p $P/build; cmake -S "$S" -B $P/build -G Ninja -DOPTION_TOOLS_ONLY=ON -DCMAKE_BUILD_TYPE=Release > $P/build.cmake.log 2>&1 || { tail -30 $P/build.cmake.log; exit 1; }
ninja -C $P/build -j "$J" tools > $P/build.log 2>&1 || { tail -30 $P/build.log; exit 1; }

step "the program, with $J jobs"
bash "$S/together/build/build-windows.sh" "$J" > $P/build-windows.log 2>&1 || { grep -a -A8 'error:\|FAILED' $P/build-windows.log | head -60; tail -20 $P/build-windows.log; exit 1; }

step "the finished game"
python3 "$S/together/installer/fetch.py" --needed; python3 "$S/together/installer/make.py" $P/package

step "the files of the release"
last=$(python3 - "$S/together/release/versions" <<'PY'
import glob, sys
lists = [(int(next(l for l in open(f, encoding="utf-8") if l.startswith("serial ")).split()[1]), f) for f in glob.glob(sys.argv[1] + "/*.txt")]
print(max(lists)[1] if lists else "")
PY
)        # the newest version that was handed out: a path that was a file there may not be a folder now
python3 "$S/together/release/release.py" files $P/package/reference $P/package/files.csv $P/package/sources.csv "$OUT" --version "$VERSION" --date "$DAY" --news "$S/together/release/news.txt" ${last:+--before "$last"}
python3 "$S/together/release/release.py" check "$OUT" --game $P/package/reference

cp "$OUT/files-win64.txt" $P/package/files.txt          # the tests put it into the finished game, as the setup file does

n=$(sha256sum < $P/win/ours/openttd.exe | cut -c1-16)          # the program with the names of its functions: whoever reads a crash report needs it, nobody else
cp "$P/win/symbols/$n.exe.zst" "$OUT/for-crash-reports-$n.exe.zst"

step "the setup file"
python3 "$S/together/installer/setup/make-setup.py" $P/package/reference "$OUT/files-win64.txt" $P/package/openttd.cfg "$OUT/OpenTTD-Together-$VERSION.exe"
(cd "$OUT" && sha256sum * > "$P/checksums.txt"); step "done"; cat "$P/checksums.txt"; echo "$(sha256sum < $P/win/ours/openttd.exe | cut -d" " -f1)  the program"
