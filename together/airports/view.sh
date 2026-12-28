#!/bin/bash
# Pictures of a scene in the game.  bash view.sh <scene file> <out folder> <spot>...   a spot is name:x:y:zoom
# PROGRAM=folder of the program (default: the test program with the building hook), SET=0 leaves our set out, SAVE=a saved game, PARTS=another file of the set
# WORLD=desert starts a new, flat world in the subtropical climate instead, with desert wherever the game allows it
P=/opt/px; scene=$(readlink -f "$1"); out=$2; shift 2; prog=${PROGRAM:-$P/dbg}; run=$P/runs/parts-${NAME:-view}; save=${SAVE:-$P/runs/show-looks-0/save/looks-on.sav}; S=${SCREEN:-61}
rm -rf "$run"; mkdir -p "$run" "$out"; ln -s $prog/content_download "$run/content_download"; mkdir -p "$run/newgrf"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp "${PARTS:-$P/parts/Airport_Parts.grf}" "$run/newgrf/Airport_Parts.grf" 
sed '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-looks-0/openttd.cfg > "$run/openttd.cfg"; [ "${SET:-1}" = 1 ] && printf '\n[newgrf-static]\nAirport_Parts.grf = \n' >> "$run/openttd.cfg"
mkdir -p "$run/scripts" "$run/ai" "$run/game"; ln -s $P/setup/showcase/idle-ai "$run/ai/idle"; ln -s $P/setup/showcase/game "$run/game/showcase"   # else another computer player takes the company over
if [ "${WORLD:-}" = desert ]; then sed -i -e "/^\(landscape\|desert_coverage\|variety\|map_x\|map_y\) *=/d" -e "s/^\[game_creation\].*/&\nlandscape = tropic\ndesert_coverage = 100\nmap_x = 8\nmap_y = 8/" -e "/^allow_modify_airports *=/d" -e "s/^\[station\].*/&\nallow_modify_airports = true/" -e "/^infinite_money *=/d" -e "s/^\[difficulty\].*/&\ninfinite_money = true/" "$run/openttd.cfg"; game=(-g -G 4711); else game=(-g "$save"); fi
 echo unpause > "$run/scripts/game_start.scr"     # a saved game may be paused, and then nothing is built
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 PX_PARTS="$scene"; Xvfb :$S -screen 0 1920x1080x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep 1
(cd "$run"; exec $prog/openttd -c "$run/openttd.cfg" -x "${game[@]}" -v sdl -r 1920x1080 -s null -m null -d misc=0,grf=0) > "$run/log" 2>&1 & G=$!; trap 'kill -9 $G 2>/dev/null; wait $G 2>/dev/null; kill $X 2>/dev/null' EXIT   # at once: asked politely, the game shows a question, and without its screen it crashes and fills the memory
con() { xdotool key grave; sleep .25; for c in "$@"; do xdotool type --delay 6 -- "$c"; xdotool key Return; sleep .12; done; xdotool key grave; sleep .25; }
for i in $(seq 120); do grep -q "PARTS done" "$run/log" && break; kill -0 $G 2>/dev/null || break; sleep .5; done; sleep 2; sleep .5; xdotool key Delete; con pause; [ -n "${FIRST:-}" ] && eval "$FIRST"
for s in "$@"; do IFS=: read -r n x y z <<< "$s"; con "zoomto $z" "scrollto instant 200 200" "scrollto instant $x $y"; xdotool mousemove 1915 1000; sleep .4; import -window root "$out/$n.png"; done
[ -n "${SAVEAS:-}" ] && con "save $SAVEAS" && sleep 2; grep -i "PARTS\|error\|assert\|crash" "$run/log" | head -40
