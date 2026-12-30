#!/usr/bin/env bash
# What does every window of the game measure? The program opens all of them by itself, one after the other, a good minute.
#   window-sizes.sh <program folder> <name> <screen>     SIZE=2560x1369 ZOOMGUI=175 LNG=english the screen, SAVE= the world. The list: /tmp/sizes/<name>.txt
# With two programs at the same time, on two screens:  diff /tmp/sizes/<one>.txt /tmp/sizes/<other>.txt      Each line that differs has to be wanted.
# Nothing else beside them: on a busy machine the word that pauses the game gets lost, the world goes on, and many windows differ by their numbers.
# For a program with the hooks debug-windows.py, debug-places.py and debug-catalogue.py.
set -u; export PROGRAM=$1 S=$3 SIZE=${SIZE:-2560x1369} ZOOMGUI=${ZOOMGUI:-175} DISPLAY=:$3; ST=$(dirname "$(readlink -f "$0")")/studio.sh; RUN=/opt/px/runs/studio-$S; mkdir -p /tmp/sizes
bash $ST start | grep -q "is open" || { echo "$2: it did not start"; exit 1; }
bash $ST con pause "tryplaces 0 $((ZOOMGUI * 45 / 100))"
for _ in $(seq 150); do grep -aq "PLACES over" $RUN/log && break; kill -0 "$(cat $RUN/pid)" 2>/dev/null || break; sleep 1; done
grep -aq "PLACES over" $RUN/log && end="to the end" || end="NOT TO THE END, the last one: $(grep -a "WINDOW " $RUN/log | tail -1 | cut -c1-120)"
grep -a "WINDOW " $RUN/log | sed -E 's/.*WINDOW //; s/ at -?[0-9]+ -?[0-9]+ / /; s/ number [0-9]+//; s/ (placed|single|inside) [a-z]+//g; s/ class [0-9]+/:/' | sort -u > /tmp/sizes/$2.txt
bash $ST stop > /dev/null 2>&1; echo "$2: $end, $(cut -d: -f1 /tmp/sizes/$2.txt | sort -u | wc -l) names, $(wc -l < /tmp/sizes/$2.txt) windows"
