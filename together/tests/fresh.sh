#!/usr/bin/env bash
# Which start values were forgotten? Runs saved worlds in the test build with all new memory filled with one byte and lists
# what still holds it after the first frame of a new thing.   fresh.sh <seconds> <play> <world>...
# BYTE=<n> is the fill byte, 90 if not given. A world is the name of a run of show.py (net-airports ...) or a folder in runs with openttd.cfg and save/*.sav.
T=$1; P=$2; shift 2; R=/opt/px/runs; B=${BYTE:-90}; port=$((4200 + B))
for w in "$@"; do
  port=$((port + 2)); d=$R/fresh$B-$w; rm -rf "$d"; mkdir -p "$d"
  src=$R/show-net-$w; [ -d "$src" ] || src=$R/$w
  sav=$(ls -tr "$src"/save/*.sav 2>/dev/null | tail -1); [ -n "${SAVE:-}" ] && sav=$SAVE
  cp "$src/openttd.cfg" "$d/"; ln -s /opt/px/dev/content_download "$d/content_download"
  for s in game ai; do [ -d "$src/$s" ] && cp -r "$src/$s" "$d/$s"; done
  printf '[private]\nini_version = 8\n\n[network]\nclient_name = x\nserver_name = Test\n' > "$d/private.cfg"
  (cd "$d"; sleep $((T + 12)) | PX_FAST=1 PX_REV=x PX_PLAY=$P PX_FRESH=$B PX_TABLES=1 MALLOC_PERTURB_=$((255 - B)) timeout $((T + 10)) "${PROG:-/opt/px/net2}/openttd" -D 127.0.0.1:$port -c "$d/openttd.cfg" -x -g "$sav" -d misc=0 > log 2>&1) &
done
wait
for w in "$@"; do echo "== $w: $(sed 's/[^[:print:]]//g' "$R/fresh$B-$w/log" | grep -c 'FRESH\|TABLE') places"; done
