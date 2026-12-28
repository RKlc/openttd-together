#!/usr/bin/env bash
# Opens every menu and every building window behind the ribbon in the running game, and the main menu, and cuts each out of the screen.
#   windows.sh <out folder> <size of the ribbon's icons: 30 for version 2, 40 from version 3 on> [name ...]
# One picture each: main, ribbon, options, save, map, ... rail-tools, road-tools, ...   about a minute and a half for all; run two halves side by side with S=76 and S=77. PROGRAM= another program; ZOOMGUI= interface size; LNG= language, such as slovak; W= and H= the screen.
set -u; P=/opt/px; out=$(readlink -m "$1"); I=$2; shift 2; want=" ${*:-all} "; cd $P/ribbon; W=${W:-1920}; H=${H:-1080}; S=${S:-76}; run=$P/runs/ribbon-$S; save=$P/runs/show-hero/save/show.sav; prog=${PROGRAM:-$P/dev}; mkdir -p "$out"
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/ai" "$run/game"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp -f $P/parts/Airport_Parts.grf "$run/newgrf/"; ln -s $P/setup/showcase/idle-ai "$run/ai/idle"; ln -s $P/setup/showcase/game "$run/game/showcase"
sed -e '/^gui_scale *=/d' -e '/^bigger_main_toolbar *=/d' -e "s/^\[misc\].*/&\ngui_scale = ${ZOOMGUI:--1}/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' "$(dirname "$save")/../openttd.cfg" > "$run/openttd.cfg"
[ -z "${LNG:-}" ] || { sed -i '/^language *=/d' "$run/openttd.cfg"; sed -i "s/^\[misc\].*/&\nlanguage = $LNG.lng/" "$run/openttd.cfg"; }
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0; T=$(mktemp -d)
start() { (cd "$run"; exec $prog/openttd -c "$run/openttd.cfg" -x "$@" -v sdl -r ${W}x${H} -s null -m null -d misc=0,grf=0) > "$run/log" 2>&1 & G=$!; for i in $(seq 60); do sleep .5; [ "$(import -window root -crop $((W/2))x${ROWS:-12}+$((W/4))+${TOP:-3} +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8; }
end() { [ $G = 0 ] || { kill -9 $G 2>/dev/null; wait $G 2>/dev/null; }; G=0; }; trap 'end; kill $X 2>/dev/null; rm -rf "$run" "$T"' EXIT
nap() { sleep "$(awk "BEGIN { print $1 * ${SLOW:-1} }")"; }                      # SLOW=2 on a busy machine
asked() { [ "$want" = " all " ] || [[ "$want" == *" $1 "* ]]; }
if asked main; then ROWS=300 TOP=400 start; xdotool mousemove $((W - 4)) $((H - 4)); nap 1.5; import -window root "$out/main-screen.png"; end; fi
start -g "$save"; xdotool key Delete; nap .2; xdotool key grave; nap .3; for c in pause "zoomto 1" "scrollto instant 22 218"; do xdotool type --delay 5 -- "$c"; xdotool key Return; nap .15; done; xdotool key grave; nap .3
eval "$(python3 -c "
from check import places, button; from order import ORDER; print('B=%d' % button($I)); [print('X_%s=%d' % (n.replace('-', '_'), x + button($I) // 2)) for n, x in zip(ORDER, places($W, $I))]")"
rest() { xdotool mousemove 40 $((H / 2 + 200)); nap .35; }
cut() { python3 - "$T/a.png" "$T/b.png" "$out/$1.png" "$B" <<'Q'
import sys, numpy as np
from PIL import Image
a, b = (np.array(Image.open(p).convert("RGB")).astype(int) for p in sys.argv[1:3]); d = np.abs(a - b).max(2) > 0; d[:int(sys.argv[4]) + 1] = False; ys, xs = np.where(d)
if len(ys) < 50: print("nothing opened:", sys.argv[3]); sys.exit()
def span(n): on = np.where(n > n.max() * .5)[0]; return on.min(), on.max() + 1      # a window covers most of its rows and columns; what else has moved on the screen does not
l, r = span(d.sum(0)); t, b = span(d[:, l:r].sum(1)); l, r = span(d[t:b].sum(0)); Image.open(sys.argv[2]).convert("RGB").crop((l, t, r, b)).save(sys.argv[3])
Q
}
click() { local v=X_${1//-/_}; xdotool mousemove ${!v} $((B / 2)); nap .15; xdotool click 1; nap .5; }
clean() { xdotool key Escape; nap .15; xdotool key Delete; nap .3; }
asked ribbon && { clean; rest; import -window root -crop ${W}x$((B + 1))+0+0 +repage "$out/ribbon.png"; }
for n in options save map towns subsidies stations finances company graphs league industries trains rail road tram waterways airport landscape sound news help; do asked $n || continue; clean; rest; import -window root $T/a.png; click $n; rest; import -window root $T/b.png; cut $n; done
tool() { asked $1 || return; clean; rest; import -window root $T/a.png; shift; "$@"; nap .5; rest; import -window root $T/b.png; }
enter() { click $1; local d=14; case $1 in rail|road|tram) d=${FILTER:-46} ;; esac; xdotool mousemove_relative 0 $((B / 2 + d)); nap .2; xdotool click 1; nap .5; }      # the first entry of the menu; three have a line to type in above it
for n in rail road tram waterways airport landscape; do asked $n-tools && { tool $n-tools enter $n; cut $n-tools; }; done
asked copy-tools && { tool copy-tools click copy; cut copy-tools; }; asked undo-tools && { tool undo-tools click undo; cut undo-tools; }
console() { xdotool key grave; nap .3; xdotool type --delay 5 -- "$1"; xdotool key Return; nap .2; xdotool key grave; nap .3; }
asked air-tools && { clean; console "setting station.allow_modify_airports true"; tool air-tools enter airport; cut air-tools; }                    # the airport window for building tile by tile
asked music-tools && { tool music-tools enter sound; cut music-tools; }; asked map-tools && { tool map-tools enter map; cut map-tools; }; asked transparency-tools && { tool transparency-tools xdotool key ctrl+x; cut transparency-tools; }
end; ls "$out" | wc -l
