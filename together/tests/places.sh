#!/usr/bin/env bash
# Do the windows open where the player left them, and those of a vehicle beside its window? With a real mouse, in three minutes. For a program with the hooks debug-windows.py and debug-places.py (hooks.sh).
#   PROGRAM=/opt/px/looks places.sh [display]        SIZE=1920x1080 ZOOMGUI=150 the screen and the size of the interface. Every line says "right" or "WRONG"; the pictures of the map before and after lie in /opt/px/shots/places
set -u; export S=${1:-77} PROGRAM=${PROGRAM:-/opt/px/looks} SIZE=${SIZE:-1920x1080} ZOOMGUI=${ZOOMGUI:-150}; export DISPLAY=:$S; H=$(cd "$(dirname "$0")" && pwd); ST=$H/studio.sh; RUN=/opt/px/runs/studio-$S; O=/opt/px/shots/places/$ZOOMGUI; mkdir -p $O; W=${SIZE%x*}; HH=${SIZE#*x}
key() { bash "$ST" key "$@"; }; con() { bash "$ST" con "$@"; }; away() { xdotool mousemove $((W - 90)) $((HH * 7 / 10)); sleep .4; }
wins() { local n; n=$(wc -l < $RUN/log); con windows; sleep .15; tail -n +$((n + 1)) $RUN/log | grep "WINDOW open" | sed 's/.*WINDOW open //'; }      # all windows that are open now
rect() { wins | grep "key $1\$" | tail -1 | sed -E 's/.* at (-?[0-9]+) (-?[0-9]+) size ([0-9]+) ([0-9]+) .*/\1 \2 \3 \4/'; }      # one of them, by its name in windows.cfg: left, top, width, height
moveto() { local x y w h g; read -r x y w h <<< "$(rect $1)"; g=$((x + w / 2)); y=$((y + 12)); xdotool mousemove $g $y; sleep .1; xdotool mousedown 1; sleep .1; xdotool mousemove $((g + ($2 - x) / 2)) $((y + ($3 + 12 - y) / 2)); sleep .1; xdotool mousemove $((g + $2 - x)) $(($3 + 12)); sleep .12; xdotool mouseup 1; sleep .15; }
same() { [ "$2" = "$3" ] && [ -n "$2" ] && echo "right  $1: $2" || echo "WRONG  $1: ${2:-nothing was measured} instead of $3"; }
until_said() { local n=$1 i; for i in $(seq 90); do sleep 1; tail -n +"$n" $RUN/log | grep -q "$2" && break; done; }
left() { local before; key $2; sleep .6; before=$(rect $1); key Delete; key $2; sleep .5; same "$1, never moved" "$(rect $1)" "$before"; moveto $1 $3 $4; before=$(rect $1); key Delete; key $2; sleep .6; same "$1, moved" "$(rect $1)" "$before"; }

WAIT=${WAIT:-8} bash "$ST" start | tee /dev/stderr | grep -q "is open" || { echo "WRONG  screen $S is in use, or the program did not start"; exit 1; }; key Escape; key Delete; con pause
# the map with what it shows, the tools, a window at an edge
left smallmap F4 420 330; read -r x y w h <<< "$(rect smallmap)"; xdotool mousemove $((x + w / 3)) $((y + h / 3)); for i in 1 2 3; do xdotool click 5; sleep .15; done; xdotool mousedown 3; for i in $(seq 12); do xdotool mousemove_relative -- 6 4; sleep .03; done; xdotool mouseup 3
away; import -window root -crop ${w}x$h+$x+$y +repage $O/map-left.png; for i in 1 2 3 4 5; do key Delete; key F4; sleep .4; done; away; import -window root -crop ${w}x$h+$x+$y +repage $O/map-again.png; same "points of the map that are different after five times" "$(compare -metric AE $O/map-left.png $O/map-again.png null: 2>&1 | cut -d' ' -f1)" 0
moveto smallmap $((W - 200)) $((HH - 60)); key Delete; key F4; sleep .5; read -r x y w h <<< "$(rect smallmap)"; [ $((x + w)) -le $W ] && [ $((y + h)) -le $HH ] && echo "right  left at the edge, it moves in: $x $y" || echo "WRONG  left at the edge, it stays outside: $x $y"; key Delete
left build_tree shift+F11 $((W - 800)) $((HH / 2 - 140)); key Delete; left toolbar_rail shift+F7 300 $((HH / 2)); key Delete
# every window of the game, left at a corner. After it the game takes no key for two seconds, because the program itself has closed windows in which somebody could have been writing
n=$(($(wc -l < $RUN/log) + 1)); con "tryplaces $((W - 20)) $((HH - 20))"; until_said $n "PLACES over"; sleep 2.5; tail -n +$n $RUN/log | grep "single true" > $O/every.txt; out=$(grep "OUTSIDE\|placed false" $O/every.txt); [ -s $O/every.txt ] || out="no window was opened"; same "windows that do not move in, of $(wc -l < $O/every.txt)" "$(printf '%s' "$out" | grep -c .)" 0; [ -z "$out" ] || echo "$out"
# orders and details of every kind of vehicle, everywhere on the screen
for v in train "train first" bus ship plane; do n=$(($(wc -l < $RUN/log) + 1)); con "tryvehicle $v"; until_said $n "VEHICLES over\|VEHICLE none"; r=$(tail -n +$n $RUN/log | grep "VEHICLES over\|VEHICLE none" | tail -1 | sed -E 's/.*VEHICLES? / /'); [[ $r = *" 0 bad" ]] && echo "right  $v$r" || { echo "WRONG  $v$r"; tail -n +$n $RUN/log | grep "COVERED\|NOT THREE" | head -3; }; done
bash "$ST" stop > /dev/null; f=$(bash "$H/faults.sh" $RUN); [ "$f" = none ] && echo "right  no check failed" || echo "WRONG  $f"
