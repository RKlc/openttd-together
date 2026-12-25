#!/usr/bin/env bash
# A storm of windows, to see whether the program ends by itself: windows open, move, change their size and close many times a second, look, size and language of the interface change, and a mouse
# clicks, drags and types everywhere. For a program with the hook debug-windows.py (hooks.sh).
#   PROGRAM=/opt/px/looks storm.sh <seconds> <display> [seed]        SIZE=1920x1080 the screen, SAVE= another world, FROM=menu or FROM=editor begins there with the wild mouse alone, any program will do; writes /opt/px/runs/storm-<display>/report
# A crash is what the report is about, and every check of the interface that failed and did not end the game. That the wild mouse ends the game properly now and then is no fault: it is started again.
set -u; P=/opt/px; T=$1; S=$2; RANDOM=${3:-1}; W=${SIZE:-1920x1080}; H=${W#*x}; W=${W%x*}; prog=${PROGRAM:-$P/looks}; run=$P/runs/storm-$S; rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save" "$run/bin"; printf "#!/bin/sh\n" > "$run/bin/xdg-open"; chmod +x "$run/bin/xdg-open"      # no web page opens, and a crash report is written without slow tools
ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp "${SAVE:-$prog/baseset/opntitle_together.dat}" "$run/save/world.sav"; sed -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
export DISPLAY=:$S SDL_AUDIODRIVER=dummy; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0; starts=0; crashes=0; end=$(( $(date +%s) + T )); trap 'kill -9 $G 2>/dev/null; kill $X 2>/dev/null' EXIT
from=(-g "$run/save/world.sav"); net=(); case ${FROM:-game} in menu) from=(); net=(unshare -rn) ;; editor) from=(-e); net=(unshare -rn) ;; esac      # from the menu the mouse finds the ways to the internet: this one has none
start() {
	starts=$((starts + 1)); (cd "$run"; exec "${net[@]}" env PATH="$run/bin" "$prog/openttd" -c "$run/openttd.cfg" -x "${from[@]}" -v sdl -r ${W}x${H} -s null -m null -d misc=0) > "$run/log-$starts" 2>&1 & G=$!
	for i in $(seq 60); do sleep .5; [ "$(import -window root -crop $((W/2))x12+$((W/4))+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8
	[ ${#net[@]} = 0 ] || return 0
	xdotool key grave; sleep .3; xdotool type --delay 4 -- "storm 100000"; xdotool key Return; sleep .1; xdotool key grave
}
start
while [ "$(date +%s)" -lt $end ]; do
	if ! kill -0 $G 2>/dev/null; then wait $G; code=$?; [ $code -gt 1 ] && if grep -q "ReloadNewGRFData" "$run/log-$starts"; then echo "run $starts ended because the mouse changed the graphics sets of a running game, which the game warns about"; else crashes=$((crashes + 1)); echo "crash in run $starts, exit $code, after: $(grep "STORM" "$run/log-$starts" | tail -3 | cut -d" " -f4- | tr '\n' ';')"; grep "^ *\[[0-9][0-9]\] " "$run/log-$starts" | sed -n 6,18p | cut -c1-170; fi; start; continue; fi
	x=$((RANDOM % W)); y=$((RANDOM % H))
	case $((RANDOM % 12)) in 0|1|2|3|4|5) xdotool mousemove $x $y click 1 ;; 6|7) xdotool mousemove $x $y mousedown 1 mousemove $((RANDOM % W)) $((RANDOM % H)) mouseup 1 ;; 8) xdotool mousemove $x $y click 3 ;; 9) xdotool mousemove $x $y click $((4 + RANDOM % 2)) ;; 10) xdotool key "$(printf 'a\nTab\nEscape\nReturn\nDown\nUp\nshift+F7\nl\nctrl+x\nF9' | sed -n $((1 + RANDOM % 10))p)" ;; 11) xdotool mousemove $x $y click --repeat 2 --delay 40 1 ;; esac
	sleep .03
done
{ echo "$T seconds on ${W}x${H}: $starts starts, $(cat "$run"/log-* | grep -c STORM) steps, $(grep -h "STORM [0-9]* open" "$run"/log-* | awk '{print $NF}' | sort -u | wc -l) kinds of windows, $crashes crashes"; ls "$run"/crash*/* "$run"/crash*.log 2>/dev/null | head; grep -h "FAULT IN THE INTERFACE" "$run"/log-* | sort | uniq -c; } | tee "$run/report"
