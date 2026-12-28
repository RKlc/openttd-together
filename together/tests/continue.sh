#!/usr/bin/env bash
# Leaves a game with Ctrl+Q and Yes, without saving it before, and comes back to it with the first button of the main menu, as a player does: alone and as the host of others, in several languages, and with a company without a player.
#   continue.sh [case ...]       cases: alone host slovak arabic nobody small missing guest copied two editor      one line each, pictures for the eyes in /opt/px/shots/continue-<case>-{menu,game}.png
# Each case is right if the program lived, the button is there, and a click on it opens the saved world. In "missing" a graphics set of that world is gone, and in "guest" nobody hosts the game that was joined:
# there the program has to say so and stay in the main menu, which the pictures show. In "copied" somebody puts a newer saved game into the folder after a game with others: it has to open for one player alone.
# In "two" a second game is left after the first, and the last moment of the first has to stay on the disk. In "editor" the scenario editor saves its world when it is left: the main menu must not offer that.
set -u; P=/opt/px; HERE=$(cd "$(dirname "$0")" && pwd); prog=${PROGRAM:-$P/dev}; all=${*:-alone host slovak arabic nobody small missing guest copied two editor}; mkdir -p $P/shots
one() {
	c=$1; S=$2; W=1920; H=1080; [ "$c" = small ] && { W=1024; H=768; }; run=$P/runs/continue-$c; rm -rf "$run"; mkdir -p "$run/newgrf" "$run/save"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/"
	world=$prog/baseset/opntitle_together.dat; [ "$c" = nobody ] && world=$P/runs/show-hero/save/show.sav; cp "$world" "$run/world.sav"; lng=english; case $c in slovak) lng=slovak ;; arabic) lng=arabic_egypt ;; esac
	sed -e "/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}" -e '/^language *=/d' -e "s/^\[misc\].*/&\nlanguage = $lng.lng/" $P/runs/show-hero/openttd.cfg > "$run/openttd.cfg"
	export DISPLAY=:$S SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$S -screen 0 ${W}x${H}x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; G=0
	colours() { import -window root -crop "$1" +repage -format %k info: 2>/dev/null || echo 0; }
	go() { (cd "$run"; exec env PATH=/nowhere "$prog/openttd" -c "$run/openttd.cfg" "$@" -v sdl -r ${W}x${H} -s null -m null -d misc=0) >> "$run/log" 2>&1 & G=$!; for i in $(seq 90); do sleep .5; kill -0 $G 2>/dev/null || return 1; [ "$(colours $((W / 2))x300+$((W / 4))+$((H * 2 / 5)))" -gt 200 ] && [ "$(colours 200x60+0+$((H - 160)))" -gt 5 ] && break; done; sleep 1.5; }      # the loading screen is black at its edges
	say() { echo "$c: $1"; kill -9 $G 2>/dev/null; kill $X; }
	open_to_others() { ss -Hltnp 'sport = :3979' | grep -q "pid=$G,"; }      # this program, not another one on the same machine
	leave() { xdotool mousemove $((W / 2)) $((H - 90)); xdotool key ctrl+q; sleep .8; import -window root $P/shots/continue-$c-leave.png; xdotool key Return; for i in $(seq 20); do sleep .5; kill -0 $G 2>/dev/null || return 0; done; return 1; }
	if [ "$c" = editor ]; then sed -i -e '/^autosave_on_exit *=/d' -e 's/^\[gui\].*/&\nautosave_on_exit = true/' "$run/openttd.cfg"; (cd "$run"; exec env PATH=/nowhere "$prog/openttd" -c "$run/openttd.cfg" -e -v sdl -r ${W}x${H} -s null -m null -d misc=0) >> "$run/log" 2>&1 & G=$!; for i in $(seq 90); do sleep .5; [ "$(colours 200x60+0+$((H - 160)))" -gt 5 ] && break; done; sleep 3; else go -g "$run/world.sav" || { say "WRONG: the program ended while the game was loaded"; return; }; fi
	leave || { say "WRONG: the game could not be left"; return; }; ls "$run"/save/autosave/exit*.sav > /dev/null 2>&1 || { say "WRONG: it was not saved when it was left"; return; }
	[ "$c" = two ] && { go -g "$run/world.sav"; leave; [ "$(ls "$run"/save/autosave/exit*.sav | wc -l)" = 2 ] || { say "WRONG: only the second game is still there: $(ls "$run/save/autosave" | tr '\n' ' ')"; return; }; }
	[ "$c" = copied ] && { cp "$run/world.sav" "$run/save/from a friend.sav"; touch "$run/save/from a friend.sav"; }
	[ "$c" = host -o "$c" = copied ] && sed -i 's/^last_game_role *=.*/last_game_role = host/' "$run/openttd.cfg"      # as if it had been open to others
	[ "$c" = guest ] && { sed -i 's/^last_game_role *=.*/last_game_role = guest/' "$run/openttd.cfg"; sed -i -e '/^last_game_server *=/d' -e 's/^\[network\].*/&\nlast_game_server = 127.0.0.1:3999/' "$run/private.cfg"; }
	[ "$c" = missing ] && { mkdir "$run/prog"; cp -al "$prog/." "$run/prog/"; prog=$run/prog; rm -f "$run/newgrf/CZTR_Bridges_roads.grf" "$run/prog/newgrf/CZTR_Bridges_roads.grf"; }      # the program also looks beside itself
	go || { say "WRONG: the program ended in the main menu: $(grep -m1 "Error:" "$run/log" | cut -c1-120)"; return; }
	xdotool mousemove $((W - 4)) $((H - 4)); sleep .5; import -window root $P/shots/continue-$c-menu.png
	[ "$c" = editor ] && { n=0; while [ "$(python3 "$HERE/first-button.py" $P/shots/continue-$c-menu.png $((n + 1)))" != "0 0" ]; do n=$((n + 1)); done; [ $n = 11 ] && say "the world of the editor is not offered" || say "WRONG: $n buttons instead of the 11 without Continue"; return; }
	read -r x y <<< "$(python3 "$HERE/first-button.py" $P/shots/continue-$c-menu.png)"; [ "$y" -gt 0 ] || { say "WRONG: no button found"; return; }
	xdotool mousemove $x $y click 1; r="WRONG: the main menu is still there"
	case $c in missing|guest) sleep $([ $c = guest ] && echo 2 || echo 9); import -window root $P/shots/continue-$c-game.png; kill -0 $G 2>/dev/null && say "lives and says what is wrong, see the picture" || say "WRONG: the program ended after the click"; return ;; esac
	for i in $(seq 25); do sleep 1; kill -0 $G 2>/dev/null || { say "WRONG: the program ended after the click"; return; }; import -window root $P/shots/continue-$c-game.png; [ "$(python3 "$HERE/first-button.py" $P/shots/continue-$c-game.png 3)" = "0 0" ] && { r="the world is open again"; break; }; done
	[ "$c" = copied ] && r="$r, and $(open_to_others && echo WRONG: it is open to others || echo nobody else can join)"
	[ "$c" = host ] && r="$r, and $(open_to_others && echo open || echo WRONG: not open) to others"; sleep 2; import -window root $P/shots/continue-$c-game.png; say "$r"
}
i=0; for c in $all; do i=$((i + 1)); one $c $((130 + i)) & [ $((i % 3)) = 0 ] && wait; done; wait
