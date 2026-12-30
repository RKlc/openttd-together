#!/usr/bin/env bash
# The game on a screen nobody sees, always open, to photograph one case at a time. For a program with the hook debug-windows.py. PROGRAM may be a folder with the Windows program, which then runs under Wine.
#   studio.sh start [SIZE=1920x1080 ZOOMGUI=100 LNG=english SAVE=<file> NEWS=full KEYS=<text for hotkeys.cfg> MENU=1 or EDITOR=1 in place of a world]     studio.sh con '<console command>' ...     click <x> <y> [button]     move <x> <y>     key <keys>     type <text>     shot <name> [WxH+X+Y]     log     stop
set -u; P=/opt/px; S=${S:-95}; prog=${PROGRAM:-$P/looks}; run=$P/runs/studio-$S; out=$P/shots/studio; mkdir -p "$out"; export DISPLAY=:$S; c=${1:?}; shift
Z=; W32=$P/win/prefix-$S; program=("$prog/openttd" -v ${DRIVER:-sdl} -d misc=0,grf=0)
[ -e "$prog/openttd" ] || { Z=Z:; program=(env WINEPREFIX=$W32 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" wine "$prog/openttd.exe" -v win32); }      # the Windows program: with -d it would open a second window, for its messages. Each screen has a Windows of its own
alive() { [ -f "$run/pid" ] && kill -0 "$(cat "$run/pid")" 2>/dev/null; }
case $c in
start) alive && { echo "it runs already"; exit 0; }; W=${SIZE:-1920x1080}; H=${W#*x}; W=${W%x*}
	[ -f "$run/xpid" ] && kill "$(cat "$run/xpid")" 2>/dev/null; rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save" "$run/scripts"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2>/dev/null; ln -sf $P/parts/Airport_Parts.grf "$run/newgrf/" 2>/dev/null
	cp "${SAVE:-$prog/baseset/opntitle_together.dat}" "$run/save/world.sav"
	sed -e '/^gui_scale *=/d' -e '/^language *=/d' -e "s/^\[misc\].*/&\ngui_scale = ${ZOOMGUI:--1}\nlanguage = ${LNG:-english}.lng/" -e '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
	[ -z "${KEYS:-}" ] || printf "$KEYS" > "$run/hotkeys.cfg"      # keys of the player's own: KEYS='[railtoolbar]\nremove = K\n'
	[ -z "${NEWS:-}" ] || sed -i "/^\[news_display\]/,/^\[/s/= .*/= $NEWS/" "$run/openttd.cfg"      # they are off, so that they are in no photograph; NEWS=full shows them
	printf '\n[newgrf-static]\nAirport_Parts.grf = \n' >> "$run/openttd.cfg"      # as in the package: without it a turned airport has the coarse pictures of the original game
	setsid nohup Xvfb :$S -screen 0 ${W}x${H}x24 +extension GLX -nolisten tcp > /dev/null 2>&1 & echo $! > "$run/xpid"; sleep 1
	[ -z "$Z" ] || [ -d $W32 ] || cp -r $P/win/prefix $W32; args=(-g "$Z$run/save/world.sav"); many=${MANY:-200}; [ "${MENU:-0}" = 1 ] && args=(); [ "${EDITOR:-}" = 1 ] && { args=(-e); many=5; }      # EDITOR=1: the scenario editor, whose empty land has few colours
	(cd "$run"; SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 setsid nohup "${program[@]}" -c "$Z$run/openttd.cfg" -x "${args[@]}" -r ${W}x${H} -s null -m null > "$run/log" 2>&1 & echo $! > "$run/pid"); sleep ${WAIT:-3}
	for _ in $(seq 180); do alive || break; [ "$(import -window root -crop $((W / 2))x200+$((W / 4))+$((H / 2)) +repage -format %k info: 2>/dev/null || echo 0)" -gt $many ] && { [ "$(import -window root -crop 200x60+0+$((H - 160)) +repage -format %k info: 2>/dev/null || echo 0)" -gt 5 ] || [ "$(import -window root -crop 40x8+$((W / 2 - W / 16))+$((H - 14)) +repage -format '%[fx:mean>0.6]' info: 2>/dev/null)" = 1 ]; } && break; sleep .5; done; sleep 1      # until the world is on the screen, and not the loading screen, which is black at its edges: what is typed before goes into the game as keys, and on a busy machine it takes long. Where the view lies at the edge of the map, the corner is black too, and the bar below tells
	alive && echo "the studio is open: ${W}x${H}, screen $S" || { echo "it ended:"; tail -5 "$run/log"; exit 1; } ;;
con) xdotool key grave; sleep .3; for x in "$@"; do xdotool type --delay 5 -- "$x"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .3 ;;
open) for x in "$@"; do xdotool key grave; sleep .3; xdotool type --delay 5 -- "open $x"; xdotool key Return; sleep .5; done ;;      # opens a window by its name; the console closes by itself
click) xdotool mousemove "$1" "$2"; sleep .15; xdotool click "${3:-1}"; sleep .3 ;;
move) xdotool mousemove "$1" "$2"; sleep .3 ;;
drag) xdotool mousemove "$1" "$2"; sleep .15; xdotool mousedown 1; sleep .15; xdotool mousemove "$3" "$4"; sleep .2; xdotool mouseup 1; sleep .3 ;;
key) xdotool key --clearmodifiers "$@"; sleep .3 ;;
type) xdotool type --delay 15 -- "$*"; sleep .2 ;;
shot) import -window root ${2:+-crop $2 +repage} "$out/$1.png"; identify -format '%f %wx%h\n' "$out/$1.png" ;;
log) tail -${1:-20} "$run/log" ;;
stop) alive && kill "$(cat "$run/pid")"; [ -z "$Z" ] || WINEPREFIX=$W32 wineserver -k; sleep 1; alive && kill -9 "$(cat "$run/pid")"; x=$(cat "$run/xpid"); kill "$x" 2>/dev/null; for _ in $(seq 100); do kill -0 "$x" 2>/dev/null || break; sleep .1; done; rm -f "$run/pid" "$run/xpid"; echo closed ;;      # on a busy computer the screen goes slowly, and until it is gone there is no new one of the same number
esac
