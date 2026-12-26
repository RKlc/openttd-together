#!/usr/bin/env bash
# Places train depots in one of the two Windows games of pair-game.sh, as wildly as a player can: another track by key, another direction, whole or alone, double clicks, with shift, over what stands there.
#   STAY=1 bash pair-game.sh 600; then for both at once:  depot-robot.sh <a|b> <seconds> [seed]      afterwards: faults.sh /opt/px/pair/a /opt/px/pair/b, and are both still in the same game?
w=$1; T=$2; RANDOM=${3:-1}; case $w in a) n=91 ;; b) n=92 ;; esac; export DISPLAY=:$n; L=/opt/px/pair/$w.depots; : > $L; end=$(( $(date +%s) + T )); k=0
click() { xdotool mousemove "$1" "$2"; sleep .06; xdotool mousedown 1; sleep .05; xdotool mouseup 1; sleep .1; }
key() { case $1 in shift+*) xdotool keydown shift; sleep .06; xdotool key "${1#*+}"; sleep .1; xdotool keyup shift ;; *) xdotool key "$1" ;; esac; sleep .1; }
WX=${WX:-573} WY=${WY:-178}      # the left upper corner of the depot window, in the window of 960 x 600 on a screen of 1280 x 800
while [ "$(date +%s)" -lt $end ]; do
	k=$((k + 1)); key Escape; key Delete; key shift+F7; key 7; for ((i = RANDOM % 9; i > 0; i--)); do xdotool key bracketright; sleep .05; done; sleep .25
	for j in 1 2 3 4; do
		case $((RANDOM % 8)) in 0) click $((WX + 45)) $((WY + 207)) ;; 1) click $((WX + 135)) $((WY + 207)) ;; *) click $((WX + 45 + 90 * (RANDOM % 2))) $((WY + 50 + 92 * (RANDOM % 2))) ;; esac
		x=$((200 + RANDOM % 600)); y=$((300 + RANDOM % 330)); click $x $y; case $((RANDOM % 5)) in 0) xdotool click 1; sleep .02; xdotool click 1 ;; 1) xdotool keydown shift; sleep .05; xdotool click 1; sleep .1; xdotool keyup shift ;; 2) click $((x + 32)) $((y + 16)) ;; esac
	done; echo "$(date +%T) $k" >> $L
	[ $((k % 6)) = 0 ] && { key Escape; key Delete; xdotool mousemove 480 450; for i in 1 2; do xdotool key --delay 200 $([ $((RANDOM % 2)) = 0 ] && echo Left || echo Down); done; }
done; echo "$k rounds" >> $L
