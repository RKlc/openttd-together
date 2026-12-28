#!/usr/bin/env bash
# One running game whose window changes its size, as when a player drags its edge, maximises it or goes to full screen; then the option
# Bigger main toolbar on and off, the menus of the ribbon, and the scenario editor. resize.sh   (under a minute)
# After every step the ribbon must be the one for that size (check.py), and back at the first size the picture must be the first one.
set -u; P=/opt/px; cd $P/ribbon; S=${S:-79}; run=$P/runs/ribbon-$S; save=$P/runs/show-hero/save/show.sav; prog=${PROGRAM:-$P/dev}; bad=0; W=1920; H=1080
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/ai" "$run/game" shots; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp -f $P/parts/Airport_Parts.grf "$run/newgrf/"; ln -s $P/setup/showcase/idle-ai "$run/ai/idle"; ln -s $P/setup/showcase/game "$run/game/showcase"
sed -e '/^gui_scale *=/d' -e '/^bigger_main_toolbar *=/d' -e "s/^\[misc\].*/&\ngui_scale = -1/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' "$(dirname "$save")/../openttd.cfg" > "$run/openttd.cfg"
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 3840x2160x24 -nolisten tcp > /dev/null 2>&1 & V=$!; sleep .7
(cd "$run"; exec $prog/openttd -c "$run/openttd.cfg" -x -g "$save" -v sdl -r ${W}x${H} -s null -m null -d misc=0,grf=0) > "$run/log" 2>&1 & G=$!
trap 'kill -9 $G 2>/dev/null; wait $G 2>/dev/null; kill $V 2>/dev/null; rm -rf "$run"' EXIT
for i in $(seq 40); do sleep .5; id=$(xdotool search --onlyvisible --name OpenTTD 2>/dev/null | head -1); [ -n "$id" ] && [ "$(import -window "$id" -crop 900x12+500+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8
xdotool windowmove "$id" 0 0; sleep .5; X=0; Y=0; at() { xdotool mousemove $((X + $1)) $((Y + $2)); }
console() { xdotool key grave; sleep .3; for c in "$@"; do xdotool type --delay 5 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .4; }
shot() { at $((W - 3)) $((H - 60)); sleep .8; import -window "$id" shots/live-$1.png; python3 check.py icons shots/live-$1.png ${2:-} | sed "s/^/$1: /" | tee -a /tmp/live-$S.txt; [ "${PIPESTATUS[0]}" = 0 ] || bad=1; }
size() { W=$1 H=$2; xdotool windowsize "$id" "$W" "$H"; sleep 1.2; }
: > /tmp/live-$S.txt; at 960 500; xdotool click 1; xdotool key Delete; console "pause" "zoomto 1" "scrollto instant 22 218"; shot first
for s in "1200 700" "2560 1440" "3840 2100" "760 560" "1700 1000" "1920 1080"; do size $s; shot ${s/ /x}; done
console "setting bigger_main_toolbar 1"; shot option bigger; size 2560 1440; shot option-2560 bigger; console "setting bigger_main_toolbar 0"; size 1920 1080; console "scrollto instant 22 218"; shot last
python3 - <<'P'
import numpy as np
from PIL import Image
a, b = (np.array(Image.open("shots/live-%s.png" % n).convert("RGB")).astype(int) for n in ("first", "last")); d = np.abs(a - b)[:44].max(2); print("back at the first size: %d pixels of the ribbon's rows differ from the first picture inside the ribbon" % (d[:, 223:1697] > 0).sum())
P
kill -0 $G 2>/dev/null && echo "the game still runs"; grep -i "assert\|crash\|error" "$run/log" | head -3; [ $bad = 0 ] && ! grep -q WRONG /tmp/live-$S.txt && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"
