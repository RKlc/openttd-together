#!/usr/bin/env bash
# One picture of the game with its ribbon, on a screen of any size.
#   screen.sh <out.png> <width> <height> <x> <y>        the spot of the map in the middle of the screen
# SCALE=interface size in percent, -1 is automatic; BIG=true is the option Bigger main toolbar; ICONS=a set with other icons
# PROGRAM=folder of the program; SAVE=a saved game with its openttd.cfg two folders up; ZOOM=0 near, 1 normal, 2 far; S=number of the screen
set -u; P=/opt/px; out=$(readlink -m "$1"); W=$2; H=$3; x=$4; y=$5; S=${S:-71}; prog=${PROGRAM:-$P/dev}; save=${SAVE:-$P/runs/show-hero/save/show.sav}; run=$P/runs/ribbon-$S
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/scripts" "$run/ai" "$run/game" "$(dirname "$out")"
ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp -f $P/parts/Airport_Parts.grf "$run/newgrf/"
ln -s $P/setup/showcase/idle-ai "$run/ai/idle"; ln -s $P/setup/showcase/game "$run/game/showcase"
sed -e '/^gui_scale *=/d' -e '/^bigger_main_toolbar *=/d' -e "s/^\[misc\].*/&\ngui_scale = ${SCALE:--1}/" -e "s/^\[gui\].*/&\nbigger_main_toolbar = ${BIG:-false}/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' "$(dirname "$save")/../openttd.cfg" > "$run/openttd.cfg"
[ -n "${ICONS:-}" ] && { cp "$ICONS" "$run/newgrf/ribbon_icons.grf"; printf '\n[newgrf-static]\nribbon_icons.grf = \n' >> "$run/openttd.cfg"; }
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7
(cd "$run"; exec $prog/openttd -c "$run/openttd.cfg" -x -g "$save" -v sdl -r ${W}x${H} -s null -m null -d misc=0,grf=0) > "$run/log" 2>&1 & G=$!
trap 'kill -9 $G 2>/dev/null; wait $G 2>/dev/null; kill $X 2>/dev/null; rm -rf "$run"' EXIT      # the game first: without its screen it crashes
for i in $(seq 70); do sleep .5; [ "$(import -window root -crop $((W/2))x12+$((W/4))+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt ${COLOURS:-20} ] && break; kill -0 $G 2>/dev/null || { tail -5 "$run/log"; exit 1; }; done; sleep .8
xdotool key Delete; sleep .2; xdotool key grave; sleep .3; for c in "pause" "zoomto ${ZOOM:-1}" "scrollto instant $x $y"; do xdotool type --delay 5 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .3
xdotool mousemove $((W-3)) $((H-60)); sleep ${WAIT:-1.2}; import -window root "$out"; grep -i "ribbon_icons\|assert\|crash" "$run/log" | head -5; identify "$out" | cut -c1-90
