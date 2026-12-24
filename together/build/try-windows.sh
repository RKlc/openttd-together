#!/usr/bin/env bash
# Tries our Windows program (build-windows.sh) inside the published Windows package, with Wine.
# Safe to run again.
#   try-windows.sh prepare          Wine, the published package, the play setup beside it
#   try-windows.sh ours             our openttd.exe into its own copy of the package; says whether the language files fit
#   try-windows.sh load <which> <config> <saves...>   which: published or ours; says of each save: loaded or refused
#   try-windows.sh shot <config> <save> <picture>     our program on the unseen screen, one picture
set -euo pipefail
W=/opt/px/win; G=/opt/px/game; V=pxp-2612.1-p4; N=openttd-$V-windows-win64
export WINEPREFIX=$W/prefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:97
what=${1:?}; shift
screen() { xdotool getmouselocation >/dev/null 2>&1 || { nohup Xvfb "$DISPLAY" -screen 0 1600x900x24 -nolisten tcp >/dev/null 2>&1 & sleep 1; }; }
case $what in
prepare)
  if ! command -v wine >/dev/null; then
    sudo apt-get -o DPkg::Lock::Timeout=300 -qq update
    sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends wine wine64 unzip >/dev/null
  fi
  Z=/opt/px/downloads/$N.zip
  [ -f "$Z" ] || { curl -fsSL -o "$Z.part" "https://github.com/pulsexlb/OpenTTD-patches/releases/download/$V/$N.zip"; mv "$Z.part" "$Z"; }
  sha256sum "$Z"
  if [ ! -d "$W/published" ]; then
    rm -rf "$W/unpack"; mkdir "$W/unpack"; unzip -q "$Z" -d "$W/unpack"
    for d in content_download newgrf; do mkdir -p "$W/unpack/$N/$d"; cp -al "$G/$d/." "$W/unpack/$N/$d/"; done
    mv "$W/unpack/$N" "$W/published"; rmdir "$W/unpack"
  fi
  cp -lu "$G"/baseset/OpenGFX2_HighDef-*.tar "$W/published/baseset/"
  [ -d "$WINEPREFIX" ] || timeout 90 wineboot -i >/dev/null 2>&1 || true
  ls "$W/published" | tr '\n' ' '; echo; wine --version ;;
ours)
  [ -d "$W/ours" ] || cp -al "$W/published" "$W/ours"
  rm -f "$W/ours/openttd.exe"; x86_64-w64-mingw32-strip -o "$W/ours/openttd.exe" /opt/px/build-win/openttd.exe
  ls -la "$W/published/openttd.exe" "$W/ours/openttd.exe"
  same=0; other=0; for f in "$W"/published/lang/*.lng; do cmp -s "$f" "/opt/px/build-win/lang/$(basename "$f")" && same=$((same+1)) || other=$((other+1)); done
  echo "language files: $same the same, $other different" ;;
load)
  # A Windows program has no output to read, and a refused game falls back to the title screen, which can be saved too.
  # So a script saves on a new day, but only in the years of the test worlds. The control is the published program, which
  # must refuse the games that were saved while a helicopter was landing.
  g=$W/$1; c=$2; shift 2; cd "$g"; screen
  T=$(mktemp -d "$W/load.XXXX"); cp "$c" "$T/openttd.cfg"; ln -s "$(readlink -f "$(dirname "$c")/content_download")" "$T/content_download"
  mkdir "$T/scripts"; echo "if_year 2006 2099 save loaded" > "$T/scripts/on_newday.scr"
  for f in "$@"; do
    rm -f "$T/save/loaded.sav"; timeout 50 wine ./openttd.exe -c "Z:$T/openttd.cfg" -x -g "Z:$f" -v null:ticks=400 -s null -m null >/dev/null 2>&1 && rc=0 || rc=$?
    [ -f "$T/save/loaded.sav" ] && echo "loaded $(basename "$f")" || echo "refused $(basename "$f") (exit $rc)"
  done; rm -rf "$T" ;;
shot)
  c=$1; f=$2; out=/opt/px/shots/$3.png; screen
  cd "$W/ours"; nohup wine ./openttd.exe -c "Z:$c" -x -g "Z:$f" -r 1600x900 -s null -m null > "$W/shot.log" 2>&1 & p=$!
  sleep "${WAIT:-25}"; kill -0 $p 2>/dev/null && echo "it runs" || { echo "it ended:"; tail -5 "$W/shot.log"; exit 1; }
  import -window root "$out"; wineserver -k || true; echo "$out" ;;
*) echo "unknown: $what" >&2; exit 1 ;;
esac
