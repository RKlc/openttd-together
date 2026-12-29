#!/usr/bin/env bash
# Booked track. A robot presses the buttons of trains at random on long lines without signals: stop, turn round, to the depot, next order; it takes out track, bridges and depots, builds signals and dead ends, converts track, sells trains.
# After every step it looks: is a piece of track booked that no train holds? Does a train lack a part of its way? Does one stand still for no reason? Does the button lead to the nearest depot ahead?
#   bash hooks.sh /opt/px/track debug-track.py       the program for it. PROGRAM= for another one
#   track.sh <first seed> <last seed>                seven games for each seed, fourteen at a time; two seeds take a bit more than a minute
#   track.sh one <name> <steps> <command>...         one game with your own commands (they are described in hooks/debug-track.py), its log in /opt/px/runs/track-<name>. SAVE= a saved world, SEED= another new one
#   SAVE=<world> track.sh world <first seed> <last seed>     the robot on all trains of a saved game
# The last line says NOTHING IS WRONG, or what was wrong and in which game. STEPS= how long a game is, WHAT= which buttons (the sum of the numbers in hooks/debug-track.py).
P=/opt/px; G=${PROGRAM:-$P/track}; CFG=${CFG:-$P/setup/openttd.cfg}; R=$P/runs; [ -x "$G/openttd" ] || { echo "no program in $G"; exit 1; }

one() { # <name> <steps> <command>...
	local n=$1 t=$2 d=$R/track-$1 world c kv; shift 2; rm -rf "$d"; mkdir -p "$d"/{save,scripts,newgrf}
	ln -s $P/dev/content_download "$d/content_download"; ln -s "$G"/newgrf/* "$d/newgrf/" 2>/dev/null
	sed -e '/^language *=/d' -e "s/^\[misc\].*/&\nlanguage = english.lng/" -e 's/^autosave_interval *=.*/autosave_interval = 0/' -e '/^autosave_on_exit *=/d' -e "s/^\[gui\].*/&\nautosave_on_exit = false/" "$CFG" > "$d/openttd.cfg"
	if [ -n "$SAVE" ]; then cp "$SAVE" "$d/save/world.sav"; world=(-g "$d/save/world.sav")
	else # a meadow of 512 x 128 squares, without water and nearly without towns
		for kv in map_x=9 map_y=7 terrain_type=0 quantity_sea_lakes=0 number_towns=4 custom_town_number=1 industry_density=0 max_no_competitors=0 amount_of_rivers=0 tree_placer=0 starting_year=2005; do sed -i -e "s/^${kv%=*} *=.*/${kv%=*} = ${kv#*=}/" "$d/openttd.cfg"; done
		world=(-g -G "${SEED:-7}")
	fi
	for c in "$@"; do printf '%s\n' "$c"; done > "$d/scripts/game_start.scr"
	(cd "$d" && ulimit -c 0; timeout "${LIMIT:-300}" "$G/openttd" -c "$d/openttd.cfg" -x "${world[@]}" -v null:ticks="$t" -s null -m null -d "${DEBUG:-misc=0,grf=0}" > "$d/log" 2>&1; echo $? > "$d/end")
}
lines() { # <name> <every> <kind of line> <what> <seed>      five lines with tunnel, bridge and passage below ground
	one "$1" "$T" flat "line 22 20 20 300 $3 985 562 3" "line 22 20 40 300 $3 992 583 5" "line 22 20 60 300 $3 764 266 3" "line 22 20 80 300 $(($3 | 8)) 1538 308 4" "line 22 20 100 300 $(($3 | 16)) 985 562 3" "rob $2 $4 $5"
}
if [ "$1" = one ]; then shift; one "$@"; grep "LINE\|HELD\|ROBOT\|rror" "$R/track-$1/log" | cut -c1-400 | tail -20; exit; fi

names=(); T=${STEPS:-60000}; W=0; [ "$1" = world ] && { W=1; shift; }; n=0
for s in $(seq "$1" "${2:-$1}"); do
	if [ $W = 1 ]; then for e in 40 150; do names+=("world-$e-$s"); one "world-$e-$s" "${STEPS:-12000}" "world $e ${WHAT:-15} $s" & done
	else
		names+=("one-$s" "seldom-$s" "two-$s" "often-$s" "sell-$s" "mouths-$s" "signals-$s")
		lines "one-$s" 150 7 "${WHAT:-4079}" "$s" & lines "seldom-$s" 600 7 "${WHAT:-4079}" "$s" & lines "two-$s" 200 55 "${WHAT:-4079}" "$s" & lines "often-$s" 60 7 "${WHAT:-15}" "$s" & lines "sell-$s" 60 55 "${WHAT:-4175}" "$s" &
		# two passages below ground, mouth to mouth, without signals and with them, and somebody who takes their track away
		lines "mouths-$s" 80 288 "${WHAT:-8203}" "$s" & lines "signals-$s" 80 800 "${WHAT:-8203}" "$s" &
	fi
	n=$((n + 1)); [ $((n % 2)) = 0 ] && wait
done; wait
bad=()
for x in "${names[@]}"; do
	d=$R/track-$x; end=$(cat "$d/end" 2>/dev/null); said=$(grep "ROBOT\|WORLD step" "$d/log" | tail -1 | sed 's/^dbg: .misc:0. //')
	why=""; [ "$end" = 0 ] || why+=" ended with $end;"; ls "$d"/crash* > /dev/null 2>&1 && why+=" crashed;"; [ -n "$said" ] || why+=" the robot did nothing;"
	for w in STUCK HOLE IDLE MIXED; do # a saved world may bring such track with it: the game has 600 steps to free it
		first=$(grep "$w step" "$d/log" | awk -v from=$((W * 600)) '{ for (i = 1; i < NF; i++) if ($i == "step" && $(i + 1) + 0 >= from) { print; exit } }' | sed 's/^dbg: .misc:0. //' | cut -c1-200); [ -n "$first" ] && why+=" $first;"
	done
	echo "$x: $(echo "$said" | cut -c1-330)"; freed=$(grep -h "track:" "$d/session.log" 2>/dev/null | head -3 | cut -c1-160); [ -n "$freed" ] && echo "    the game itself freed: $freed"
	[ -n "$why" ] && bad+=("$x:$why")
done
[ ${#bad[@]} = 0 ] && echo "=== NOTHING IS WRONG in ${#names[@]} games" || { echo "=== WRONG in ${#bad[@]} of ${#names[@]} games:"; printf '  %s\n' "${bad[@]}"; exit 1; }
