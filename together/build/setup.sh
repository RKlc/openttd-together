#!/usr/bin/env bash
# Sets up the work folder /opt/px: the published PX patch with the graphics of this edition, and the two programs it stands on, to compare with.
# Safe to run again after a stop at any step: a step that is done is skipped.
#
#   together/lay-out.sh                    first: copies this file and the settings to where they belong
#   sudo bash /opt/px/setup/setup.sh
set -euo pipefail

PX=pxp-2612.1-p4
PX_FILE=openttd-$PX-linux-generic-amd64.tar.xz
PX_URL=https://github.com/pulsexlb/OpenTTD-patches/releases/download/$PX/$PX_FILE
PX_SHA=d1f894684dee22b7b18272fd3604d94b799568fc2c2cb773ca5cc3cffd9e5b4c
JGR_FILE=openttd-jgrpp-0.73.5-linux-generic-amd64.tar.xz     # what the PX patch stands on, to tell whose fault a flaw is
JGR_URL=https://github.com/JGRennison/OpenTTD-patches/releases/download/jgrpp-0.73.5/$JGR_FILE
JGR_SHA=2de4dc6fa93115ddc4c2ff58f6a70e78056e726a182d2f986a06c0f07227097d
TTD_FILE=openttd-16.0-linux-generic-amd64.tar.xz              # the plain game, for the same reason
TTD_URL=https://cdn.openttd.org/openttd-releases/16.0/$TTD_FILE
TTD_SHA=a9d5e76a4fd202b1674640cba185dc42cb4032865e8c21da5d1ec931bc629edb
GFX_FILE=OpenGFX2_HighDef-20261202-main-ge51dbe9556.tar
GFX_URL=https://github.com/OpenTTD/OpenGFX2/releases/download/0.9/$GFX_FILE
GFX_SHA=3615a542fa22799c90d6740f2340737274c05c84e5ec7a7227424b192670ee87

ROOT=/opt/px; SETUP=$ROOT/setup; ME=${SUDO_USER:-root}; GAME=$ROOT/game; DL=$ROOT/downloads
[ "$(id -u)" = 0 ] || { echo "run as root" >&2; exit 1; }
[ -f "$SETUP/openttd.cfg" ] && [ -f "$SETUP/get-graphics.scr" ] || { echo "the settings are not in $SETUP: run together/lay-out.sh first" >&2; exit 1; }

echo "== packages"
need=(xz-utils curl ca-certificates python3 imagemagick xvfb xdotool xauth)   # the last three: a screen nobody sees
missing=(); for p in "${need[@]}"; do dpkg-query -W -f='${Status}' "$p" 2>/dev/null | grep -q "install ok installed" || missing+=("$p"); done
if [ ${#missing[@]} -gt 0 ]; then
  cloud-init status --wait >/dev/null 2>&1 || true        # the first boot holds apt's lock
  dpkg --configure -a
  apt-get -o DPkg::Lock::Timeout=300 -qq update
  DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends "${missing[@]}" >/dev/null
fi

fetch() { # file url sha256
  local f=$DL/$1
  if [ -f "$f" ] && echo "$3  $f" | sha256sum -c --status; then echo "   have $1"; return; fi
  echo "   fetch $1"
  curl -fsSL --retry 3 -o "$f.part" "$2"
  echo "$3  $f.part" | sha256sum -c --status || { echo "$1: the fingerprint is not the published one" >&2; rm -f "$f.part"; exit 1; }
  mv "$f.part" "$f"
}
echo "== downloads"
install -d -o "$ME" "$DL"
fetch "$PX_FILE" "$PX_URL" "$PX_SHA" & a=$!
fetch "$GFX_FILE" "$GFX_URL" "$GFX_SHA" & b=$!
fetch "$JGR_FILE" "$JGR_URL" "$JGR_SHA" & c=$!
fetch "$TTD_FILE" "$TTD_URL" "$TTD_SHA" & d=$!
wait $a; wait $b; wait $c; wait $d

echo "== the game"
if [ "$(cat "$GAME/.installed" 2>/dev/null)" != "$PX_SHA" ]; then
  rm -rf "$GAME.new"; install -d "$GAME.new"
  tar -xJf "$DL/$PX_FILE" -C "$GAME.new" --strip-components=1
  [ ! -d "$GAME/content_download" ] || mv "$GAME/content_download" "$GAME.new/"
  echo "$PX_SHA" > "$GAME.new/.installed"
  rm -rf "$GAME"; mv "$GAME.new" "$GAME"
fi
ln -f "$DL/$GFX_FILE" "$GAME/baseset/$GFX_FILE" 2>/dev/null || cp -u "$DL/$GFX_FILE" "$GAME/baseset/"
[ -f "$GAME/openttd.cfg" ] || cp "$SETUP/openttd.cfg" "$GAME/openttd.cfg"   # the game rewrites it, so never overwrite
cp "$SETUP/get-graphics.scr" "$GAME/get-graphics.scr"
chown -R "$ME": "$GAME" "$DL"

echo "== the two programs to compare with"
for r in "jgrpp-0.73.5 $JGR_FILE $JGR_SHA" "openttd-16.0 $TTD_FILE $TTD_SHA"; do
  set -- $r; R=$ROOT/ref/$1
  [ "$(cat "$R/.installed" 2>/dev/null)" = "$3" ] && continue
  rm -rf "$R"; install -d "$R"; tar -xJf "$DL/$2" -C "$R" --strip-components=1
  ln -f "$DL/$GFX_FILE" "$R/baseset/$GFX_FILE"; echo "$3" > "$R/.installed"
done
chown -R "$ME": "$ROOT/ref"
echo "== done: $GAME"
