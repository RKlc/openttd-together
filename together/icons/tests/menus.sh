#!/usr/bin/env bash
# Clicks buttons of the ribbon in the running game and takes a picture of what opens; then the scenario editor. For the eyes.
#   menus.sh [width height]     pictures in shots/menu-*.png, all of them on one sheet shots/menus.png   (half a minute)
set -u; P=/opt/px; cd $P/ribbon; W=${1:-1920}; H=${2:-1080}; S=${S:-78}; run=$P/runs/ribbon-$S; save=$P/runs/show-hero/save/show.sav; prog=${PROGRAM:-$P/dev}
rm -rf "$run"; mkdir -p "$run/newgrf" "$run/ai" "$run/game" shots; rm -f shots/menu-*.png; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp -f $P/parts/Airport_Parts.grf "$run/newgrf/"; ln -s $P/setup/showcase/idle-ai "$run/ai/idle"; ln -s $P/setup/showcase/game "$run/game/showcase"
sed -e '/^gui_scale *=/d' -e '/^bigger_main_toolbar *=/d' -e "s/^\[misc\].*/&\ngui_scale = -1/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' "$(dirname "$save")/../openttd.cfg" > "$run/openttd.cfg"
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0
start() { (cd "$run"; exec $prog/openttd -c "$run/openttd.cfg" -x "$@" -v sdl -r ${W}x${H} -s null -m null -d misc=0,grf=0) > "$run/log" 2>&1 & G=$!; for i in $(seq 40); do sleep .5; [ "$(import -window root -crop $((W/2))x12+$((W/4))+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8; }
end() { kill -9 $G 2>/dev/null; wait $G 2>/dev/null; }; trap 'end; kill $X 2>/dev/null; rm -rf "$run"' EXIT
start -g "$save"; xdotool key Delete; sleep .2; xdotool key grave; sleep .3; for c in pause "zoomto 1" "scrollto instant 22 218"; do xdotool type --delay 5 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .3
eval "$(python3 -c "
from check import places, expected, button; from order import RIBBON; s = expected($W, $H, False); print('B=%d' % button(s)); [print('X_%s=%d' % (n.replace('-', '_'), x + button(s) // 2)) for n, x in zip(RIBBON, places($W, s))]")"
for n in landscape waterways airport rail tram company news; do v=X_$n; xdotool mousemove ${!v} $((B / 2)); sleep .2; xdotool click 1; sleep .7; import -window root -crop 420x300+$(( ${!v} - 210 > 0 ? (${!v} + 210 < W ? ${!v} - 210 : W - 420) : 0 ))+0 +repage shots/menu-$n.png; xdotool key Escape; sleep .3; xdotool key Delete; sleep .3; done
for n in save ticket pause; do v=X_$n; xdotool mousemove ${!v} $((B / 2)); sleep .2; xdotool mousedown 1; sleep .25; import -window root -crop 420x300+$(( ${!v} + 210 < W ? ${!v} - 210 : W - 420 ))+0 +repage shots/menu-$n-down.png; xdotool mouseup 1; sleep .5; xdotool key Escape; sleep .2; xdotool key Delete; sleep .3; done
xdotool mousemove $X_ticket $((B / 2)); xdotool click 1; sleep 1; import -window root shots/menu-ticket-window.png; end
start -e; xdotool mousemove $((W - 5)) $((H - 60)); sleep 1; import -window root shots/menu-editor.png; end; ls shots/menu-*.png | wc -l
