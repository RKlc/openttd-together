#!/usr/bin/env bash
# Opens every window of the game, one after the other, in the world behind the main menu, and cuts each out of the screen. For a program with the hook debug-windows.py (../../tests/hooks.sh).
#   PROGRAM=/opt/px/looks all-windows.sh <out folder> [name ...]        "open" alone in the game's console lists the names
# Every text that is hard to read is written to <out folder>/contrast-<display>.txt, and every text that has too little room, behind the name of the window, to cut-<display>.txt. S= the display; run parts side by side with S=81, S=82 ... SIZE=1920x1080 the screen, ZOOMGUI= interface size, LNG= language, SAVE= another world, SET="gui.light_windows=false" one setting. PROGRAM may be a folder with the Windows program (WIN=1 hooks.sh). DRIVER=sdl-opengl as with a graphics card, for a program with the hook debug-opengl.py too. EDITOR=1 in the scenario editor. The program is started again after a window that ends it, and that window is named.
set -u; P=/opt/px; out=$(readlink -m "$1"); shift; S=${S:-81}; W=${SIZE:-1920x1080}; H=${W#*x}; W=${W%x*}; prog=${PROGRAM:-$P/looks}; run=$P/runs/windows-$S; mkdir -p "$out"
names=("$@"); [ $# -gt 0 ] || names=(company finances livery stations trains vehicles ships aircraft groups group-road train bus ship plane orders orders-road timetable dispatch refit tariff depot-train depot-road depot-ship depot-air buy-train buy-road buy-ship buy-air filter-train filter-road filter-ship filter-air replace templates slots counters order-lists station departures tickets station-cargo towns town authority found-town town-graph industries industry chain found-industry industry-graph subsidies graph-profit graph-income graph-cargo graph-rating graph-value graph-rates league rating news about help land cheats players music save load options newgrf newgrf-edit new-game heightmap scenario ai game-script script-debug content network map legend view signs transparency zoning plans screenshot trees objects houses modifiers story goals cities economy blueprints undo-list frames sprites preview scores error error-critical warning question enter)
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save" "$run/scripts"; echo pause > "$run/scripts/game_start.scr"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; ln -sf $P/parts/Airport_Parts.grf "$run/newgrf/" 2>/dev/null; cp "${SAVE:-$prog/baseset/opntitle_together.dat}" "$run/save/world.sav"
sed -e '/^gui_scale *=/d' -e '/^language *=/d' -e "s/^\[misc\].*/&\ngui_scale = ${ZOOMGUI:--1}\nlanguage = ${LNG:-english}.lng/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
[ -z "${SET:-}" ] || { k=${SET%%=*}; sed -i -e "/^${k#*.} *=/d" -e "s/^\[${k%%.*}\].*/&\n${k#*.} = ${SET#*=}/" "$run/openttd.cfg"; }
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 PX_CONTRAST="$out/contrast-$S.txt" PX_CUT="$run/cut.txt" cut="$out/cut-$S.txt" seen=0; rm -f "$PX_CONTRAST" "$cut"; Xvfb :$S -screen 0 ${W}x${H}x24 +extension GLX -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; T=$(mktemp -d); G=0
trap 'kill -9 $G 2>/dev/null; wait $G 2>/dev/null; kill $X 2>/dev/null; rm -rf "$T"' EXIT
Z=; debug=(-d misc=0,grf=0); start=(-g "$run/save/world.sav"); [ -z "${EDITOR:-}" ] || start=(-e); program=("$prog/openttd" -v ${DRIVER:-sdl}); [ -e "$prog/openttd" ] || { Z=Z:; debug=(); W32=$P/win/prefix-$S; [ -d $W32 ] || cp -r $P/win/prefix $W32; program=(env WINEPREFIX=$W32 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" wine "$prog/openttd.exe" -v win32); }     # a folder with the Windows program; each display has a Windows of its own, for Wine mixes up two screens
[ -z "$Z" ] || start=(-g "Z:$run/save/world.sav")
begin() {
(cd "$run"; exec "${program[@]}" -c "$Z$run/openttd.cfg" -x "${start[@]}" -r ${W}x${H} -s null -m null "${debug[@]}") > "$run/log" 2>&1 & G=$!
for i in $(seq 60); do sleep .5; [ "$(import -window root -crop $((W/2))x8+$((W/4))+16 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8
}
begin
con() { xdotool key grave; sleep .25; for c in "$@"; do xdotool type --delay 4 -- "$c"; xdotool key Return; sleep .1; done; xdotool key grave; sleep .3; }
xdotool mousemove 40 $((H - 60)); xdotool key Delete; con "${VIEW:-zoomto 2}"
for n in "${names[@]}"; do
	xdotool mousemove $((W / 2)) $((H - 90)) click 1; xdotool mousemove 40 $((H - 60)); sleep .1; xdotool key Delete Delete; sleep .25; import -window root "$T/a.png"      # a click on the world takes the keyboard back from a text field
	xdotool key grave; sleep .25; xdotool type --delay 4 -- "open $n"; xdotool key Return; sleep .6; import -window root "$T/b.png"
	if ! kill -0 $G 2>/dev/null || grep -aq "^Crash reason\|^Stacktrace\|Assertion.*failed" "$run/log"; then echo "ended by: $n"; grep -a -m3 "Message:\|Assertion" "$run/log"; kill -9 $G 2>/dev/null; wait $G 2>/dev/null; begin; xdotool mousemove 40 $((H - 60)); con "${VIEW:-zoomto 2}"; continue; fi
	python3 - "$T/a.png" "$T/b.png" "$out/$n.png" <<'Q'
import sys, numpy as np
from PIL import Image
a, b = (np.array(Image.open(p).convert("RGB")).astype(int) for p in sys.argv[1:3]); d = np.abs(a - b).max(2) > 0; ys, xs = np.where(d)
if len(ys) < 200: print("nothing opened:", sys.argv[3].split("/")[-1]); sys.exit()
def span(n, low): on = np.where(n > n.max() * low)[0]; return on.min(), on.max() + 1
l, r = span(d.sum(0), .25); t, e = span(d[:, l:r].sum(1), .25); l, r = span(d[t:e].sum(0), .25); m = 6
Image.open(sys.argv[2]).convert("RGB").crop((max(0, l - m), max(0, t - m), r + m, e + m)).save(sys.argv[3])
Q
	[ ! -e "$PX_CUT" ] || { tail -n +$((seen + 1)) "$PX_CUT" | sed "s/^/$n: /" >> "$cut"; seen=$(wc -l < "$PX_CUT"); }
done; ls "$out" | grep -c png; for f in "$PX_CONTRAST" "$cut"; do [ ! -e "$f" ] || wc -l "$f"; done
