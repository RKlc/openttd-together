#!/usr/bin/env bash
# The markers on the map at the stops of a vehicle and the lines between them: does anything of them stay behind when they go away, change or scroll? For a program with three hooks:
#   hooks.sh /opt/px/stops debug-windows.py debug-orders.py debug-stops.py          once
#   S=96 SAVE=<a saved game with trains> stops.sh [interface sizes, default 100 150 175 200]          OUT=<folder> for the pictures, ROUTE= the look of the way: 0 straight lines, 1 white arcs, 2 yellow arcs
# The game stands still, and after every step its screen is compared with the same one drawn wholly anew. As a proof that this finds something, the last round draws too little anew: it has to differ.
export S=${S:-96} PROGRAM=${PROGRAM:-/opt/px/stops} SIZE=${SIZE:-1920x1080} SAVE=${SAVE:?a saved game with trains}; P=/opt/px; H=$(cd "$(dirname "$0")" && pwd); run=$P/runs/studio-$S; O=${OUT:-$P/shots/stops-$S}; mkdir -p "$O"; export PX_COMMANDS=/tmp/stops-$S.do DISPLAY=:$S; bad=0; steps=0
st() { bash "$H/studio.sh" "$@" > /dev/null; }
put() { printf '%s\n' "$@" > "$PX_COMMANDS.new"; mv "$PX_COMMANDS.new" "$PX_COMMANDS"; for _ in $(seq 400); do [ -e "$PX_COMMANDS" ] || return 0; sleep .05; done; echo "WRONG  the game does not listen"; exit 1; }      # without the console
say() { put "$@"; put "# drawn"; sleep .3; }      # The game takes commands before it draws a picture. When it takes the next ones, that picture is on the screen, however busy the computer is.
still() {     # <file>      a picture of the screen once it no longer changes: from far away a busy computer draws the map for a while
	local i; import -window root "$1"; for i in $(seq 20); do sleep .3; mv "$1" "$1.old"; import -window root "$1"; cmp -s "$1" "$1.old" && break; done; rm "$1.old"
}
same() {     # <name>      how large is what differs from the same screen drawn anew: the pixels of every spot of 14 x 6 pixels or more, either way. Thinner ones are there without markers too, at the seams of tiles, at poles beside the track and where a scrolled map was cut. That the shadow of a marker is not too narrow by a pixel is for the unit tests.
	sleep 1; still "$O/$1-a.png"; say repaint; still "$O/$1-b.png"; steps=$((steps + 1)); D=$(python3 - "$O/$1-a.png" "$O/$1-b.png" <<'E'
import sys, numpy as np
from PIL import Image
a, b = (np.asarray(Image.open(f).convert("RGB")).astype(int) for f in sys.argv[1:])
left = set(zip(*(v.tolist() for v in np.nonzero(abs(a - b).max(2))))); found = 0
while left:
    todo = [left.pop()]; spot = []
    while todo:
        y, x = todo.pop(); spot.append((y, x))
        for n in ((y + i, x + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
            if n in left: left.remove(n); todo.append(n)
    short, long = sorted(max(v) - min(v) + 1 for v in zip(*spot))
    if long >= 14 and short >= 6 and len(spot) >= 1.5 * long: found += len(spot)      # a sloping line that is one pixel thin is the seam of two tiles
print(found)
E
	) || D=unknown
}
check() { same "$1"; if [ "$D" = 0 ]; then rm "$O/$1-a.png" "$O/$1-b.png"; else echo "WRONG  $1: $D pixels, $O/$1-a.png and -b.png"; bad=1; fi; }
trap 'st stop 2> /dev/null' EXIT
for look in 1 0; do for z in ${*:-100 150 175 200}; do
	ZOOMGUI=$z st start || { echo "WRONG  no game"; exit 1; }
	say pause "set gui.light_windows $look" "set gui.show_vehicle_route_mode 1" "set gui.show_vehicle_route_steps 1" "set gui.show_vehicle_route 1" "set gui.vehicle_route_look ${ROUTE:-2}" "zoomto 2" "stops-scene train"
	read -r x1 y1 x2 y2 < <(grep -a "STOPS vehicle" "$run/log" | tail -2 | awk '{for (i = 1; i < NF; i++) if ($i == "window") printf "%d %d ", $(i + 1) + $(i + 3) / 2, $(i + 2) + 8}'); [ -n "${y2:-}" ] || { echo "WRONG  no two trains"; exit 1; }
	one() { xdotool mousemove "$x1" "$y1" click 1; sleep .2; xdotool mousemove 4 400; sleep .3; }; two() { xdotool mousemove "$x2" "$y2" click 1; sleep .2; xdotool mousemove 4 400; sleep .3; }
	n=look$look-$z
	one; import -window root "$O/$n-first.png"; two; import -window root "$O/$n-second.png"; cmp -s "$O/$n-first.png" "$O/$n-second.png" && { echo "WRONG  $n: the way does not change with the window"; bad=1; }
	check "$n-other-window"; one; check "$n-first-window"
	for near in 0 1 3 4 5; do say "zoomto $near" "stops-scene train"; one; two; check "$n-zoom$near"; done
	say "zoomto 2" "stops-scene train"; one
	for k in Right Down Left Up; do xdotool mousemove 960 500 keydown $k; sleep .4; xdotool keyup $k; sleep .4; check "$n-scroll-$k"; done
	say "zoomto 3" "stops-tall 9" "stops-scene train"; one; two; check "$n-tall"; one; check "$n-tall-other"; say "stops-tall 0"; two; check "$n-tall-gone"
	say "zoomto 2" "stops-scene train"; say "stops-ways 4 6 fixed"; check "$n-two-ways"; say "stops-ways 14 14"; check "$n-ways-gone"
	say "stops-route"; check "$n-route"; say "stops-route off"; check "$n-route-gone"
	say "set gui.show_vehicle_route_steps 0"; check "$n-switched-off"
	[ "$look" = 1 ] && [ "$z" = 175 ] && { say "set gui.show_vehicle_route_steps 1" "stops-narrow 1" "stops-tall 9" "zoomto 3" "stops-scene train"; two; one; same narrow; [ "$D" -gt 0 ] 2> /dev/null && echo "right  too little drawn anew is found: $D pixels" || { echo "WRONG  too little drawn anew is not found"; bad=1; }; }
	st stop
done; done
[ $bad = 0 ] && echo "right  $steps steps, nothing stays behind" || echo "WRONG  something stays behind"; exit $bad
