#!/usr/bin/env bash
# Is the light look as fast as the old one? The same world with the same seven windows open and the view gliding over the city, once in each look; the game's own window *Frame Rate* says how long it takes.
#   speed.sh [display]        for a program with the hook debug-windows.py; pictures: /opt/px/shots/speed-{light,old}.png, the numbers are in the window at the upper left. A minute, on a machine that does nothing else.
P=/opt/px; S=${1:-141}; prog=${PROGRAM:-$P/looks}; mkdir -p $P/shots
for look in light old; do
	run=$P/runs/speed-$look; rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/"; cp "$prog/baseset/opntitle_together.dat" "$run/save/world.sav"
	sed -e "/^light_windows *=/d" -e "s/^\[gui\].*/&\nlight_windows = $([ $look = light ] && echo true || echo false)/" -e "/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}" $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
	export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 1920x1080x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7
	(cd "$run"; exec env PATH=/nowhere "$prog/openttd" -c "$run/openttd.cfg" -x -g "$run/save/world.sav" -v sdl -r 1920x1080 -s null -m null -d misc=0) > "$run/log" 2>&1 & G=$!
	for i in $(seq 60); do sleep .5; [ "$(import -window root -crop 960x12+480+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep 1
	con() { xdotool key grave; sleep .25; for c in "$@"; do xdotool type --delay 4 -- "$c"; xdotool key Return; sleep .1; done; xdotool key grave; sleep .15; }
	opened() { xdotool key grave; sleep .25; xdotool type --delay 4 -- "open $1"; xdotool key Return; sleep .4; con "place $2"; }
	xdotool mousemove 1900 1060; xdotool key Delete; opened trains "20 420"; opened finances "1240 60"; opened vehicles "700 640"; opened towns "1300 700"; opened stations "560 90"; opened graph-rates "950 330"; opened frames "20 60"
	for i in 1 2 3 4 5 6; do xdotool keydown Right; sleep 1; xdotool keyup Right; xdotool keydown Left; sleep 1; xdotool keyup Left; done; import -window root $P/shots/speed-$look.png; kill -9 $G; kill $X; wait $G $X 2>/dev/null
done 2>/dev/null; echo "see /opt/px/shots/speed-light.png and speed-old.png"
