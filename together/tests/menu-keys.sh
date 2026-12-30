#!/usr/bin/env bash
# Does each key that a menu names open the same as its entry? Opens everything twice, by the key and by the mouse, and compares the windows.   menu-keys.sh <program folder> <screen> [part]
# The places are those of the ribbon at 175 percent on a screen of 2560x1369, in a game alone. For a program with the hooks debug-windows.py and debug-places.py. The window for saving takes the keys for itself: look at its photograph
set -u; export PROGRAM=$1 S=$2 SIZE=2560x1369 ZOOMGUI=175 SAVE=${SAVE:?a saved world with a company of the player} DISPLAY=:$2; ST=$(dirname "$(readlink -f "$0")")/studio.sh; RUN=/opt/px/runs/studio-$S
rows=(options:467:89:F2 music:467:293:shift+F12 sandbox:467:328:ctrl+alt+c zoning:467:363:ctrl+n transparency:467:398:ctrl+x save:523:89:F3 abandon:523:159:ctrl+w exit:523:216:ctrl+q
	map:585:89:F4 viewport:585:124:v legend:585:159:y plans:585:229:p towns:642:89:F5 subsidies:699:89:F6 stations:756:81:F7 finances:816:81:F8 company:873:81:F9 profit:1045:89:F10 league:1101:89:F11 fund:1160:159:F12
	trains:1218:81:shift+F1 vehicles:1277:81:shift+F2 ships:1333:81:shift+F3 aircraft:1392:81:shift+F4 water:1801:89:shift+F9 landscape:1914:89:l trees:1914:124:shift+F11)
bash $ST start | grep -q "is open" || { echo "it did not start"; exit 1; }; bash $ST con pause
seen() { b=$(wc -l < $RUN/log); xdotool key grave; sleep .2; xdotool type --delay 6 -- windows; xdotool key Return; sleep .2; xdotool key grave; sleep .15; tail -n +$((b + 1)) $RUN/log | grep -a "WINDOW open" | grep -v " class 16 " | sed -E 's/.*class ([0-9]+) number ([0-9]+).* key (.*)/\1 \3/' | sort | tr '\n' ';'; }
clean() { xdotool key --clearmodifiers Delete; sleep .15; xdotool key --clearmodifiers shift+Delete; sleep .15; xdotool key --clearmodifiers Escape; sleep .15; }
right=0; wrong=0; i=0
for r in "${rows[@]}"; do i=$((i + 1)); [ -z "${3:-}" ] || [ $((i % 2)) = $3 ] || continue; IFS=: read n x y k <<< "$r"
	xdotool mousemove 1280 900; clean; xdotool key --clearmodifiers $k; sleep .5; a=$(seen); clean
	xdotool mousemove $x 33; sleep .1; xdotool click 1; sleep .4; xdotool mousemove $((x + 60)) $y; sleep .15; xdotool click 1; sleep .5; b=$(seen); clean
	if [ -n "$a" ] && [ "$a" = "$b" ]; then right=$((right + 1)); else wrong=$((wrong + 1)); echo "$n ($k): by the key [$a], by the menu [$b]"; import -window root /opt/px/shots/studio/menu-key-$n.png; fi
done; bash $ST stop > /dev/null 2>&1; echo "menu keys: $right the same, $wrong not"
