#!/usr/bin/env bash
# Places train depots in one of the two Windows games of pair-game.sh, as wildly as a player can: another track by key, another building, another direction, on tracks it lays itself, beside them and on open land,
# with Ctrl, with shift, double clicks, over what stands there, undo.
#   STAY=1 bash pair-game.sh 600; then for both at once:  depot-robot.sh <a|b> <seconds> [seed]      afterwards: faults.sh /opt/px/pair/a /opt/px/pair/b, and are both still in the same game?
w=$1; T=$2; RANDOM=${3:-1}; case $w in a) n=91 ;; b) n=92 ;; esac; export DISPLAY=:$n; L=/opt/px/pair/$w.depots; : > $L; end=$(( $(date +%s) + T )); k=0
click() { xdotool mousemove "$1" "$2"; sleep .06; xdotool mousedown 1; sleep .05; xdotool mouseup 1; sleep .1; }
drag() { xdotool mousemove "$1" "$2"; sleep .06; xdotool mousedown 1; sleep .08; xdotool mousemove "$3" "$4"; sleep .12; xdotool mouseup 1; sleep .12; }
key() { case $1 in shift+*) xdotool keydown shift; sleep .06; xdotool key "${1#*+}"; sleep .1; xdotool keyup shift ;; *) xdotool key "$1" ;; esac; sleep .1; }
WX=${WX:-573} WY=${WY:-178}      # the left upper corner of the depot window, in the window of 960 x 600 on a screen of 1280 x 800, at an interface of 100 %
while [ "$(date +%s)" -lt $end ]; do
	k=$((k + 1)); key Escape; key Delete; key shift+F7; for ((i = RANDOM % 9; i > 0; i--)); do xdotool key bracketright; sleep .05; done; sleep .25
	x=$((220 + RANDOM % 420)); y=$((400 + RANDOM % 200)); s=$((RANDOM % 2 * 2 - 1)); key $((s > 0 ? 4 : 2)); drag $x $y $((x + 192)) $((y + s * 96))      # a line of track, along one axis or the other
	key 7; sleep .25
	for j in 1 2 3 4 5; do
		[ $((RANDOM % 3)) = 0 ] && click $((WX + 43 + 84 * (RANDOM % 2))) $((WY + 54 + 73 * (RANDOM % 2)))                 # another building
		[ $((RANDOM % 3)) = 0 ] && click $((WX + 221 + 84 * (RANDOM % 2))) $((WY + 54 + 73 * (RANDOM % 2)))                # another direction
		m=$((RANDOM % 200)); cx=$((x + m + RANDOM % 40 - 20)); cy=$((y + s * m / 2 + RANDOM % 60 - 30)); [ $((RANDOM % 5)) = 0 ] && { cx=$((200 + RANDOM % 600)); cy=$((300 + RANDOM % 330)); }
		case $((RANDOM % 6)) in 0) xdotool keydown ctrl; sleep .05; click $cx $cy; xdotool keyup ctrl ;; 1) xdotool keydown shift; sleep .05; click $cx $cy; xdotool keyup shift ;; 2) click $cx $cy; xdotool click 1; sleep .02; xdotool click 1 ;; *) click $cx $cy ;; esac
	done; echo "$(date +%T) $k" >> $L
	[ $((k % 5)) = 0 ] && key z
	[ $((k % 6)) = 0 ] && { key Escape; key Delete; xdotool mousemove 480 450; for i in 1 2; do xdotool key --delay 200 $([ $((RANDOM % 2)) = 0 ] && echo Left || echo Down); done; }
done; echo "$k rounds" >> $L
