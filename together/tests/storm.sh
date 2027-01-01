#!/usr/bin/env bash
# A storm of windows, to see whether the program ends by itself: windows open, move, change their size and close many times a second, look, size and language of the interface change, and a mouse
# clicks, drags and types everywhere. For a program with the hook debug-windows.py (hooks.sh).
#   PROGRAM=/opt/px/looks storm.sh <seconds> <display> [seed]        SIZE=1920x1080 the screen, SAVE= another world, FROM=menu or FROM=editor begins there with the wild mouse alone, any program will do; FROM=guest is a player in the network game of a server with the same world, in company 2 or COMPANY=<n>; writes /opt/px/runs/storm-<display>/report
# PROGRAM may be a folder with the Windows program: WIN=1 hooks.sh /opt/px/win/looks debug-windows.py. DRIVER=sdl-opengl draws as with a graphics card.
# Now and then the wild mouse takes a graphics set out of the running game and confirms the warning; the game itself says there that this may end it. With the Linux program that is not counted. With the Windows program look with read-crash.sh: ReloadNewGRFData in the list of callers means just that.
# A crash is what the report is about, and every check of the interface that failed and did not end the game. That the wild mouse ends the game properly now and then is no fault: it is started again.
set -u; P=/opt/px; T=$1; S=$2; RANDOM=${3:-1}; W=${SIZE:-1920x1080}; H=${W#*x}; W=${W%x*}; prog=${PROGRAM:-$P/looks}; run=$P/runs/storm-$S; rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save" "$run/bin"; printf "#!/bin/sh\n" > "$run/bin/xdg-open"; chmod +x "$run/bin/xdg-open"      # no web page opens, and a crash report is written without slow tools
ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; cp "${SAVE:-$prog/baseset/opntitle_together.dat}" "$run/save/world.sav"; sed -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0; starts=0; crashes=0; end=$(( $(date +%s) + T )); trap 'kill -9 $G 2>/dev/null; kill $X 2>/dev/null' EXIT
Z=; debug=(-d misc=0); program=(env PATH="$run/bin" "$prog/openttd" -v ${DRIVER:-sdl})
[ -e "$prog/openttd" ] || { Z=Z:; debug=(); W32=$P/win/prefix-$S; [ -d $W32 ] || cp -r $P/win/prefix $W32; program=(env WINEPREFIX=$W32 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" wine "$prog/openttd.exe" -v win32); }     # a folder with the Windows program; with -d it would open a second window, for its messages. Each display has a Windows of its own, for Wine mixes up two screens
from=(-g "$Z$run/save/world.sav"); net=(); case ${FROM:-game} in menu) from=(); net=(unshare -rn) ;; editor) from=(-e); net=(unshare -rn) ;; guest) PORT=$((3300 + S)); from=(-n "127.0.0.1:$PORT#${COMPANY:-2}") ;; esac      # from the menu the mouse finds the ways to the internet: this one has none
start() {
	starts=$((starts + 1)); [ "${FROM:-}" != guest ] || before=$(grep -a -c "has joined" "$V/log"); (cd "$run"; exec "${net[@]}" "${program[@]}" -c "$Z$run/openttd.cfg" -x "${from[@]}" -r ${W}x${H} -s null -m null "${debug[@]}") > "$run/log-$starts" 2>&1 & G=$!
	for i in $(seq 60); do sleep .5; [ "$(import -window root -crop $((W/2))x8+$((W/4))+16 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep .8
	[ ${#net[@]} = 0 ] || return 0
	[ "${FROM:-}" != guest ] || { for i in $(seq 120); do [ "$(grep -a -c "has joined" "$V/log")" -gt "$before" ] && break; sleep .5; done; sleep 2; }      # what is typed before belongs to the main menu
	xdotool mousemove $((W / 2)) $((H / 3)) click 1; sleep .3; xdotool key grave; sleep .3; xdotool type --delay 4 -- "storm 100000"; xdotool key Return; sleep .1; xdotool key grave
}
if [ "${FROM:-}" = guest ]; then
	V="$run/server"; mkdir -p "$V/newgrf"; ln -s $P/dev/content_download "$V/content_download"; ln -s $P/dev/newgrf/* "$V/newgrf/"; sed -e '/^\[network\]/,/^\[/{/^\[network\]/d;/^\[/!d}' "$run/openttd.cfg" > "$V/openttd.cfg"; printf '[network]\nserver_name = storm\nserver_game_type = local\nmin_active_clients = 0\npause_on_join = true\n' >> "$V/openttd.cfg"
	(cd "$V"; exec "${SERVER:-$prog}/openttd" -c "$V/openttd.cfg" -x -D 127.0.0.1:$PORT -g "$run/save/world.sav" -d misc=0,net=1 < /dev/null) > "$V/log" 2>&1 & Y=$!; trap 'kill -9 $G $Y 2>/dev/null; kill $X 2>/dev/null' EXIT
	printf '[private]\nini_version = 8\n\n[network]\nclient_name = Storm\nserver_name = storm\n' > "$run/private.cfg"; cp "$run/private.cfg" "$V/private.cfg"
	for i in $(seq 120); do ss -ltn | grep -q ":$PORT " && break; sleep .5; done
fi
look=$((SECONDS + 25)); steps=-1; start
while [ "$(date +%s)" -lt $end ]; do
	if [ -n "$Z" ] && compgen -G "$run/crash-*.log" > /dev/null; then sleep 3; crashes=$((crashes + 1)); echo "crash in run $starts, after: $(grep STORM "$run/session.log" | tail -3 | cut -d" " -f5- | tr '\n' ';')"; mkdir -p "$run/crashes"; for f in "$run"/crash-*.log; do bash $P/setup/read-crash.sh "$f" 2>/dev/null | grep "^\[" | grep openttd | head -8 | cut -c1-170; done; mv "$run"/crash-* "$run/crashes/"; kill -9 $G; wait $G 2>/dev/null; start; continue; fi     # Windows shows a window about it and waits
	if ! kill -0 $G 2>/dev/null; then wait $G; code=$?; [ $code -gt 1 ] && [ -z "$Z" ] && if grep -q "ReloadNewGRFData" "$run/log-$starts"; then echo "run $starts ended because the mouse changed the graphics sets of a running game, which the game warns about"; else crashes=$((crashes + 1)); echo "crash in run $starts, exit $code, after: $(grep STORM "$run/session.log" | tail -3 | cut -d" " -f5- | tr '\n' ';')"; grep "^ *\[[0-9][0-9]\] " "$run/log-$starts" | sed -n 6,18p | cut -c1-170; fi; start; continue; fi
	if [ $SECONDS -ge $look ]; then       # every ten seconds: how much memory, and does the storm still blow? In the main menu or in the editor it does not: then again from the start
		look=$((SECONDS + 10)); ps -eo rss,args | awk -v c="$run/openttd.cfg" 'index($0, c) && !/awk/ && $1 > m {m = $1} END {printf "%d ", m / 1024}' >> "$run/memory"
		n=$(cat "$run"/session.log | grep -c STORM); [ ${#net[@]} = 0 ] && [ "$n" = "$steps" ] && { kill -9 $G; wait $G 2>/dev/null; echo "| " >> "$run/memory"; start; }; steps=$n
	fi
	x=$((RANDOM % W)); y=$((RANDOM % H))
	case $((RANDOM % 14)) in 0|1|2|3|4|5) xdotool mousemove $x $y click 1 ;; 6|7) xdotool mousemove $x $y mousedown 1 mousemove $((RANDOM % W)) $((RANDOM % H)) mouseup 1 ;; 8) xdotool mousemove $x $y click 3 ;; 9) xdotool mousemove $x $y click $((4 + RANDOM % 2)) ;; 10) xdotool key "$(printf 'a\nTab\nEscape\nReturn\nDown\nUp\nshift+F7\nl\nctrl+x\nF9' | sed -n $((1 + RANDOM % 10))p)" ;; 11) xdotool mousemove $x $y click --repeat 2 --delay 40 1 ;;
		12) xdotool mousemove $x $y keydown ctrl click $((2 + RANDOM % 4)) click $((4 + RANDOM % 2)) keyup ctrl ;; 13) [ $((RANDOM % 4)) = 0 ] && xdotool mousemove $x $y click 2 ;; esac      # the ground is opened below the pointer, higher and deeper, and now and then the view goes back to the surface
	sleep .03
done
{ echo "$T seconds on ${W}x${H}: $starts starts, $(cat "$run"/session*.log | grep -c STORM) steps, $(grep -h "STORM [0-9]* open" "$run"/session*.log | awk '{print $NF}' | sort -u | wc -l) kinds of windows, $crashes crashes"; echo "memory in MB, every ten seconds: $(cat "$run/memory" 2>/dev/null)"; echo "in use in MB, pictures/everything (Linux): $(cat "$run"/session*.log | awk '/MEMORY/ {n = split($0, q, " "); v[++k] = q[n - 1] "/" q[n]} END {s = k > 16 ? k / 16 : 1; for (i = 1; i <= k; i += s) printf "%s ", v[int(i)]}')"; ls "$run"/crash*/* "$run"/crash*.log 2>/dev/null | head; grep -h "FAULT IN THE INTERFACE" "$run"/session*.log | cut -d" " -f4- | sort | uniq -c
	[ "${FROM:-}" != guest ] || echo "the server: $(kill -0 $Y 2>/dev/null && echo runs || echo HAS ENDED), $(grep -a -c "has joined" "$V/log") joins, out of step $(grep -a -c -i "desync" "$V/log") times; how the guest left: $(grep -a -o "has left the game (.*)" "$V/log" | sort | uniq -c | tr '\n' ';')"; } | tee "$run/report"
