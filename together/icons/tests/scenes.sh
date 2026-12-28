#!/usr/bin/env bash
# What all-windows.sh and windows.sh do not reach: windows that only open while something is being done. Pictures for the eyes, whole screens. For a program with the hook debug-windows.py.
#   scenes.sh <out folder> [name ...]        names: rail-station signals bridge road-station airport dock tunnel sort-list options-list tooltip keyboard details newspaper two-windows
# S= the display, SIZE=1920x1080, ZOOMGUI= interface size, LNG= language, SET="gui.light_windows=false" the old look
set -u; P=/opt/px; out=$(readlink -m "$1"); shift; S=${S:-161}; W=${SIZE:-1920x1080}; H=${W#*x}; W=${W%x*}; prog=${PROGRAM:-$P/looks}; run=$P/runs/scenes-$S; mkdir -p "$out"; want=" ${*:-all} "
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save" "$run/bin"; printf "#!/bin/sh\n" > "$run/bin/xdg-open"; chmod +x "$run/bin/xdg-open"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/"; cp "${SAVE:-$prog/baseset/opntitle_together.dat}" "$run/save/world.sav"
sed -e '/^gui_scale *=/d' -e '/^language *=/d' -e "s/^\[misc\].*/&\ngui_scale = ${ZOOMGUI:-150}\nlanguage = ${LNG:-english}.lng/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
put() { local k=${1%%=*}; sed -i -e "/^${k#*.} *=/d" -e "s/^\[${k%%.*}\].*/&\n${k#*.} = ${1#*=}/" "$run/openttd.cfg"; grep -q "^\[${k%%.*}\]" "$run/openttd.cfg" || printf '[%s]\n%s = %s\n' "${k%%.*}" "${k#*.}" "${1#*=}" >> "$run/openttd.cfg"; }
[ -z "${SET:-}" ] || put "$SET"
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0; trap 'kill -9 $G 2>/dev/null; kill $X 2>/dev/null' EXIT
start() { (cd "$run"; exec env PATH="$run/bin" "$prog/openttd" -c "$run/openttd.cfg" -x -g "$run/save/world.sav" -v sdl -r ${W}x${H} -s null -m null -d misc=0) > "$run/log" 2>&1 & G=$!; for i in $(seq 80); do sleep .5; [ "$(import -window root -crop $((W/2))x12+$((W/4))+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep 1; }
end() { kill -9 $G 2>/dev/null; wait $G 2>/dev/null; }
con() { xdotool key grave; sleep .3; for c in "$@"; do xdotool type --delay 4 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .3; }
opened() { xdotool key grave; sleep .3; xdotool type --delay 4 -- "open $1"; xdotool key Return; sleep .6; [ -z "${2:-}" ] || con "place $2"; }
clean() { xdotool key Escape; sleep .15; xdotool key Delete; sleep .3; }
at() { xdotool mousemove "$1" "$2"; sleep .25; xdotool click "${3:-1}"; sleep .5; }
shot() { sleep .5; kill -0 $G 2>/dev/null || { echo "the program has ended at $1: $(grep -m1 'Error:' "$run/log")"; start; con pause; }; import -window root "$out/$1.png"; echo "$1"; }
asked() { [ "$want" = " all " ] || [[ "$want" == *" $1 "* ]]; }
mx=$((W / 2)); my=$((H / 2)); far() { xdotool mousemove $((W - 3)) $((H - 60)); sleep .3; }
start; con pause "zoomto 2" "scrollto instant 40 90"
asked rail-station && { clean; xdotool key shift+F7; sleep .6; xdotool key 9; sleep .8; xdotool mousemove $mx $((my + 100)); shot rail-station; }
asked signals && { clean; xdotool key shift+F7; sleep .6; xdotool key s; sleep .8; xdotool mousemove $mx $((my + 100)); shot signals; }
asked bridge && { clean; xdotool key shift+F7; sleep .6; xdotool key b; sleep .4; xdotool mousemove $((mx - 160)) $((my + 60)) mousedown 1; sleep .2; xdotool mousemove $((mx + 96)) $((my + 188)); sleep .3; xdotool mouseup 1; sleep .8; shot bridge; }
asked tunnel && { clean; xdotool key shift+F7; sleep .6; xdotool key t; sleep .4; xdotool mousemove $mx $((my + 100)); shot tunnel; }
asked road-station && { clean; xdotool key shift+F8; sleep .6; xdotool key 7; sleep .8; xdotool mousemove $mx $((my + 100)); shot road-station; }
asked airport && { clean; con "setting station.allow_modify_airports false"; xdotool key shift+F10; sleep .6; at $((mx + 489)) 69; sleep .6; xdotool key 1; sleep .8; xdotool mousemove $mx $((my + 100)); shot airport; }
asked dock && { clean; xdotool key shift+F9; sleep .6; xdotool key 4; sleep .8; xdotool mousemove $mx $((my + 100)); shot dock; }
asked sort-list && { clean; opened trains "100 160"; at $((100 + 700)) $((160 + 62)); far; shot sort-list; }
asked options-list && { clean; opened options "100 100"; at 480 233; far; shot options-list; }
asked tooltip && { clean; opened trains "100 160"; xdotool mousemove $((mx - 220)) 22; sleep .2; xdotool mousemove_relative 2 1; sleep 1.8; shot tooltip; }
asked details && { clean; opened train "100 160"; at 463 309; far; shot details; }
asked two-windows && { clean; opened trains "100 160"; opened company "420 330"; opened map "760 260"; far; shot two-windows; }
end
asked keyboard && { put gui.osk_activation=immediately; start; con pause "zoomto 2"; opened stations "300 200"; at 700 262; far; shot keyboard; end; }
asked newspaper && { for k in arrival_player accident openclose economy advice new_vehicles general subsidies production_player production_nobody; do put "news_display.$k=full"; done; put gui.news_message_timeout=30      # a new world of 1985, for new vehicles make the newspaper
	(cd "$run"; exec env PATH="$run/bin" "$prog/openttd" -c "$run/openttd.cfg" -x -t 1985 -G 42 -g -v sdl -r ${W}x${H} -s null -m null -d misc=0) > "$run/log" 2>&1 & G=$!; for i in $(seq 60); do sleep 1; [ "$(import -window root -crop $((W/2))x12+$((W/4))+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep 2; xdotool keydown Tab
	for i in $(seq 40); do sleep 1; [ "$(import -window root -crop $((W/6))x$((H/6))+$((W*5/12))+$((H*3/5)) +repage -format %k info:)" -lt 900 ] && break; done; xdotool keyup Tab; shot newspaper; end; }
ls "$out" | wc -l
