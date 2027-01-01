#!/usr/bin/env bash
# Two Windows installations of the package play one game, the way the guide says: host, Search LAN, join, a company of one's own, a word in the chat; then a robot builds on both at once (monkey.sh).
# After that both leave the game, the host last, come back with the first button of the main menu, Continue Together and Join Again, and play on. Runs after make.py.
#   pair-game.sh <seconds> [seed] [seconds after coming back, default a fifth]
#   RECORD=1 pair-game.sh ...      the host records the game; afterwards its recordings lie in /opt/px/pair/a/recording and recording-1 and can be played again (playback.md)
# Pictures: /opt/px/shots/pair-{menu,list,joined,town,<minutes>,end,leave,again,back,last}-{a,b}.png; the world: /opt/px/pair/a/save/pair.sav. What went wrong is said with the word WRONG; the pictures are for eyes: the host's
# console lists both players if they are still together. The places of the buttons are those of the window of 960 x 600 that the package's settings give on a screen of 1280 x 800, in the light look.
set -uo pipefail
P=/opt/px; T=$1; R=${2:-1}; T2=${3:-$((T / 5))}; cd "$(dirname "$0")"; bad=0; pair() { bash pair.sh "$@"; }; wrong() { echo "WRONG $*"; bad=1; }
con() { local w=$1 c; shift; pair do $w move 640 420 key grave wait .5; for c in "$@"; do pair do $w type "$c" key Return wait .4; done; }                       # leaves the console open. Without a window manager a key goes to the window under the pointer, so that is put into the game first
say() { pair do $1 move 640 420 key Return wait .5 type "$2" key Return wait .5; }                                                                               # chat
begin() { (setsid bash pair.sh start $1 -X -c "Z:\\opt\\px\\pair\\$1\\openttd.cfg" >> /tmp/pair-$1.out 2>&1 < /dev/null &); }                       # as the shortcut does
button() { local x y i; for i in $(seq 60); do pair do $1 shot button-$1.png; read -r x y <<< "$(python3 first-button.py $P/shots/pair-button-$1.png $2)"; [ "$y" -gt 0 ] && { echo "$x $y"; return; }; sleep 1; done; echo "0 0"; }      # waits for the main menu
fine() { # <when>: both live, together, and without a fault
	local w; for w in a b; do
		ls "$P/pair/$w"/crash*.log > /dev/null 2>&1 && wrong "$1: $w has crashed"
		ls "$P/pair/$w"/desync* > /dev/null 2>&1 && wrong "$1: $w has a file of a sync error"
		tail -1 "$P/pair/$w/session.log" | grep -q "ends as it should" && wrong "$1: $w is not running any more"
	done; bash faults.sh $P/pair/a $P/pair/b | grep -v "^none" | sed "s/^/WRONG $1: /"
}
go_on() { # Now and then the robot clicks on the pause button by chance, and its two presses of F1 leave the game paused from then on: it would test nothing any more. Only a host who records knows it.
	local f=$P/pair/a/recording/steps.log s; [ -f "$f" ] || return 0; s=$(grep CmdPause "$f" | tail -1 | cut -d" " -f 2,9 | tr -d "\n"); case $s in *" 0001") [ "$s" = "${still:-}" ] && { echo "a: the game stood still, it goes on"; pair do a key F1; s=; } ;; esac; still=$s
}
play() { # <seconds> <seed> <name>: both robots, and a look at both every five minutes
	local t0=$SECONDS m
	(bash monkey.sh a "$1" "$2" > /dev/null 2>&1 &); (bash monkey.sh b "$1" $(($2 + 1)) > /dev/null 2>&1 &)
	while [ $((SECONDS - t0)) -lt "$1" ]; do sleep 20; go_on; m=$(((SECONDS - t0) / 60)); [ $((m % 5)) = 0 ] && [ "$m" -gt 0 ] && [ ! -e "$P/shots/pair-$3$m-a.png" ] && { for w in a b; do pair do $w shot $3$m-$w.png; done; fine "after $m minutes"; }; done
	sleep 6; for w in a b; do echo "$w: $(tail -1 $P/pair/$w.monkey) of building"; done
}
rm -f $P/shots/pair-*
for w in a b; do
	WINEPREFIX=$P/pair/windows-$w wineserver -k 2>/dev/null; rm -rf "$P/pair/$w"; mkdir -p "$P/pair/$w"; cp -al $P/package/reference/. "$P/pair/$w/"; : > /tmp/pair-$w.out
	rm -f "$P/pair/$w/openttd.cfg"; cp $P/package/openttd.cfg $P/package/files.txt "$P/pair/$w/"; [ $w = a ] && [ -n "${RECORD:-}" ] && { grep -q '^\[gui\]' "$P/pair/$w/openttd.cfg" && sed -i 's/^\[gui\]\r*$/[gui]\r\nrecord_game = true\r/' "$P/pair/$w/openttd.cfg" || printf '\r\n[gui]\r\nrecord_game = true\r\n' >> "$P/pair/$w/openttd.cfg"; }; begin $w
done
for w in a b; do read -r x y <<< "$(button $w 6)"; pair do $w shot menu-$w.png click $x $y wait 2.5; done                                             # Multiplayer
pair do a click 1025 143 type Host wait .4 click 994 686 wait 1.8 click 630 358 type Brothers wait .4 click 551 449 wait 2.5 shot world-a.png click 640 582 wait 20           # Start server, its name, New Game, Generate
pair do b click 1025 143 type Second wait .5
for i in $(seq 40); do pair do b click 520 686 wait 2.5 shot list-b.png; [ "$(convert $P/shots/pair-list-b.png -crop 300x12+175+176 +repage -format %k info:)" -gt 6 ] && break; done; [ $i -lt 40 ] || wrong "b: no game found by Search LAN"      # until the world of the host is there
pair do b click 340 182 wait 1 click 1053 662 wait 4 shot list-b.png click 943 662 wait 30 shot spectator-b.png      # Refresh server, for a host that was still making its world when the list asked is shown as offline; then Join game
pair do b click ${COMPANY:-352 240} wait 3 shot joined-b.png                                                                                         # a company of its own
say a "Welcome! Shall we build here?"; say b "Yes, I take the east side"; for w in a b; do pair do $w wait 1 shot chat-$w.png; done
con a "setting difficulty.infinite_money true"; pair do a key grave wait .4
for w in a b; do pair do $w move 640 420 key Escape key Delete wait .4 click 393 124 wait .8 click 425 151 wait 1.2 click 260 201 wait 2 key Delete wait .5 shot town-$w.png; done      # both to the same town
fine "before building"; play "$T" "$R" ""
con a clients "save pair"; pair do a wait 3 shot end-a.png key grave wait .4; pair do b move 640 420 key Escape key Delete wait .5 shot end-b.png; fine "after building"
# Both leave, the host last, and come back with the first button of the main menu
for w in b a; do
	for i in $(seq 60); do
		[ $((i % 20)) = 1 ] && pair do $w move 640 420 key Escape key Delete key ctrl+q wait 1.2 shot leave-$w.png key Return
		sleep .5; tail -1 "$P/pair/$w/session.log" | grep -q "ends as it should" && break
	done; tail -1 "$P/pair/$w/session.log" | grep -q "ends as it should" || wrong "$w: the game could not be left"
	ls "$P/pair/$w"/save/autosave/exit*.sav > /dev/null 2>&1 || wrong "$w: it was not saved when it was left"; sleep 1; pair stop $w
done
for w in a b; do begin $w; read -r x y <<< "$(button $w 1)"; pair do $w wait 1.5 shot again-$w.png; [ "$y" -gt 0 ] && pair do $w click "$x" "$y" wait 30 || wrong "$w: no button to continue"; done      # the host first. Its world waits until F1 lets it go
say a "Here we are again"; say b "Same place, same time"; pair do a shot waits-a.png move 640 420 key Escape key F1 wait 1 shot back-a.png; pair do b shot back-b.png; fine "after coming back"; grep -q "back in the former company" "$P/pair/b/session.log" || wrong "b: Join Again did not lead back into its company"      # by itself, without a click
[ "$T2" -gt 0 ] && { play "$T2" $((R + 2)) again; con a clients; pair do a wait 1 shot last-a.png; pair do b move 640 420 key Escape key Delete wait .5 shot last-b.png; fine "at the end"; }
[ -n "${STAY:-}" ] || for w in a b; do pair stop $w; done
n=$(ls $P/pair/a/save/autosave/autosave*.sav 2>/dev/null | wc -l); echo "the host saved by itself $n times"; [ "$n" -ge $((T / 900)) ] || wrong "a: too few automatic saves"      # every ten minutes
for w in a b; do echo "== $w"; cut -c12- "$P/pair/$w/session.log" | grep "network\|saving\|loading\|message\|FAULT" | sed 's/^[0-9:]* *//' | sort | uniq -c | sort -rn | head -12; done
[ $bad = 0 ] && echo "NOTHING IS WRONG" || echo "SOMETHING IS WRONG"
