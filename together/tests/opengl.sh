#!/usr/bin/env bash
# The way every real computer takes: the game draws with OpenGL, the mouse pointer apart from everything else. This machine has no graphics card, so a program is needed that takes a simulated one:
#   hooks.sh /opt/px/gl debug-windows.py debug-opengl.py          once
#   opengl.sh [seconds of storm, default 60]                      the same world with and without OpenGL at once: pointer and windows in five sizes, compared pixel by pixel; then a storm of windows
P=/opt/px; O=$P/shots; H=$(cd "$(dirname "$0")" && pwd); T=${1:-60}; bad=0
say() { [ "$1" = 0 ] && echo "right  $2" || { echo "WRONG  $2"; bad=1; }; }
grep -q PX_WINDOWS "$P/gl/openttd" 2>/dev/null || [ -x $P/gl/openttd ] || { echo "first: hooks.sh $P/gl debug-windows.py debug-opengl.py"; exit 1; }
play() {     # <driver> <display> <name of the pictures>
	local d=$1 S=$2 o=$3 run=$P/runs/gl-$2 X G i; rm -rf $run; mkdir -p $run/newgrf $run/save $run/scripts; echo pause > $run/scripts/game_start.scr; ln -s $P/dev/content_download $run/content_download; ln -s $P/dev/newgrf/* $run/newgrf/; cp $P/dev/baseset/opntitle_together.dat $run/save/world.sav
	sed -e "/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}" -e '/^gui_scale *=/d' -e "s/^\[misc\].*/&\ngui_scale = 100/" $P/runs/show-hero/openttd.cfg > $run/openttd.cfg
	export DISPLAY=:$S SDL_AUDIODRIVER=dummy; Xvfb :$S -screen 0 1920x1080x24 +extension GLX -nolisten tcp > /dev/null 2>&1 & X=$!; sleep 1
	(cd $run; exec $P/gl/openttd -c $run/openttd.cfg -x -g $run/save/world.sav -v $d -r 1920x1080 -s null -m null -d misc=0) > $run/log 2>&1 & G=$!
	for i in $(seq 80); do sleep .5; [ "$(import -window root -crop 960x12+480+3 +repage -format %k info: 2>/dev/null || echo 0)" -gt 20 ] && break; done; sleep 1.5
	con() { xdotool key grave; sleep .35; local c; for c in "$@"; do xdotool type --delay 6 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .4; }
	con "zoomto 2" "scrollto instant 40 90"
	for z in 100 125 150 200 300; do
		xdotool key Escape Delete; sleep .3; con "scale $z"; xdotool mousemove 700 420; sleep .2; xdotool mousemove 960 640; sleep .8; import -window root $O/$o-$z-arrow.png
		xdotool key shift+F7; sleep .7; xdotool key 5; sleep .5; xdotool mousemove 640 700; sleep .2; xdotool mousemove 620 720; sleep .8; import -window root $O/$o-$z-tool.png
	done
	xdotool key Escape Delete; con "scale 150"; xdotool key grave; sleep .35; xdotool type --delay 6 "open trains"; xdotool key Return; sleep .6; xdotool mousemove 700 420; sleep .2; xdotool mousemove 500 300; sleep .6; import -window root $O/$o-150-window.png
	kill -0 $G 2>/dev/null && touch $run/lives; kill -9 $G 2>/dev/null; kill $X
}
play sdl-opengl 161 gl > /dev/null 2>&1 & play sdl 162 sw > /dev/null 2>&1; wait
[ -e $P/runs/gl-161/lives ]; say $? "the game with OpenGL is still there at the end"; grep -q "video sdl-opengl" $P/runs/gl-161/session.log; say $? "$(grep -o 'video [a-z-]*' $P/runs/gl-161/session.log | head -1)"
python3 - $O <<'E'; say $? "pointers and windows look the same with OpenGL and without"
import sys, numpy as np
from PIL import Image
bad = 0
for z in (100, 125, 150, 200, 300):
    for w, x, y in (("arrow", 960, 640), ("tool", 620, 720)) + ((("window", 500, 300),) if z == 150 else ()):
        a, b = (np.array(Image.open("%s/%s-%d-%s.png" % (sys.argv[1], p, z, w)).convert("RGB")).astype(int) for p in ("gl", "sw")); d = np.abs(a - b).max(2) > 3
        n = 200 if w == "window" else 60; near = d[y - n:y + n + 70, x - n:x + n + 70].sum(); far = d.mean() * 100; ok = near < 40 and far < 1.5; bad |= not ok     # both stop in the first moment of the game, so the trains stand at the same places; water and lights move
        print("       %3d %% %-7s %4d pixels differ around the pointer, %.2f %% of the screen%s" % (z, w, near, far, "" if ok else "   WRONG"))
sys.exit(bad)
E
sed "s/-v sdl -r/-v sdl-opengl -r/; s#runs/storm-#runs/storm-gl-#g" "$H/storm.sh" > /tmp/storm-gl.sh; out=$(PROGRAM=$P/gl SIZE=${SIZE:-1600x900} bash /tmp/storm-gl.sh "$T" 163 "${SEED:-91}" 2>&1 | tail -1); [[ $out == *" 0 crashes"* ]]; say $? "storm with OpenGL: $out"
[ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
