#!/usr/bin/env bash
# Builds the world behind the main menu:  make-scene.sh <out folder> [seed]        three minutes
#   The one in media/baseset was built with the seed 42.
#   WORLD=a finished world: the city in it stays as it is, and the script only puts right what Mend() in scene/main.nut does anew: the ground beside the rings, the rings, the trams
#   PROGRAM=folder of the program (default /opt/px/dev), SHOTS="x:y ..." photographs these places as the start screen shows them, YEAR=the year of the world
# 1. A new, flat world of 128 x 128 with the settings of the package and the game script in scene/, which builds everything and sets the signs for the camera.
# 2. The same world loaded once more where that script is not to be found, so that the saved file does not ask for it: <out folder>/opntitle_together.dat.
set -uo pipefail
P=/opt/px; H=$(cd "$(dirname "$(readlink -f "$0")")" && pwd); out=$(readlink -m "$1"); seed=${2:-1}; prog=${PROGRAM:-$P/dev}; run=$P/runs/start-screen-$seed; D=${S:-$((300 + seed))}; Y=${YEAR:-2010}; mkdir -p "$out"
rm -rf "$run"; mkdir -p "$run/game" "$run/scripts" "$run/save" "$run/newgrf"; ln -s $P/dev/content_download "$run/content_download"; ln -s $P/dev/newgrf/* "$run/newgrf/" 2> /dev/null; cp -f $P/parts/Airport_Parts.grf "$run/newgrf/"; cp -r "$H/scene" "$run/game/start-screen"; cp "$H/scene/pieces.scr" "$run/scripts/"
python3 - "$P/package/PX-Together/files/openttd.cfg" "$run/openttd.cfg" "$Y" <<'Q'
import re, sys
d, cur = {}, None
for l in open(sys.argv[1], encoding="utf-8"):
    m = re.match(r"\[(.+)\]\s*$", l)
    if m: cur = m.group(1); d[cur] = []
    elif cur and l.strip() and not l.startswith(";"): d[cur].append(l.rstrip("\r\n"))
def put(k, v): s, n = k.split(".", 1); d.setdefault(s, []); d[s] = [l for l in d[s] if l.split("=")[0].strip() != n] + ["%s = %s" % (n, v)]
for k, v in {"game_creation.starting_year": sys.argv[3], "game_creation.map_x": 7, "game_creation.map_y": 7, "difficulty.terrain_type": 0, "game_creation.variety": 0, "game_creation.amount_of_rivers": 0, "difficulty.quantity_sea_lakes": 4, "game_creation.custom_sea_level": 1, "difficulty.number_towns": 4,
             "game_creation.custom_town_number": 1, "difficulty.industry_density": 0, "economy.initial_city_size": 6, "economy.larger_towns": 0, "game_creation.tree_placer": 2, "gui.autosave_interval": 0, "difficulty.vehicle_breakdowns": 0, "difficulty.rain": "false", "construction.road_stop_on_town_road": "true", "difficulty.max_no_competitors": 0,
             "difficulty.town_council_tolerance": 3, "difficulty.infinite_money": "true", "station.never_expire_airports": "true", "order.gradual_loading": "true", "vehicle.never_expire_vehicles": "true", "difficulty.disasters": "false", "economy.inflation": "false"}.items(): put(k, v)
d["game_scripts"] = ["StartScreen = "]; d.pop("ai_players", None)
d["news_display"] = ["%s = off" % n for n in "arrival_player arrival_other accident accident_other company_info open close economy production_player production_other production_nobody advice new_vehicles acceptance subsidies general".split()]
open(sys.argv[2], "w", encoding="utf-8").write("".join("[%s]\n%s\n\n" % (s, "\n".join(v)) for s, v in d.items()))
Q
export DISPLAY=:$D SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :$D -screen 0 1920x1080x24 -nolisten tcp > /dev/null 2>&1 & X=$!; G=; trap '[ -n "$G" ] && kill -9 $G 2> /dev/null; kill $X 2> /dev/null' EXIT; sleep .8
con() { xdotool key grave; sleep .3; for c in "$@"; do xdotool type --delay 6 -- "$c"; xdotool key Return; sleep .15; done; xdotool key grave; sleep .3; }
play() { (cd "$run"; exec "$prog/openttd" -c "$run/openttd.cfg" -x "$@" -v sdl -r 1920x1080 -s null -m null -d misc=0,script=4) > "$run/log$N" 2>&1 & G=$!; }
store() { local i; for i in $(seq 12); do con "save $1"; sleep 1.5; [ -s "$run/save/$1.sav" ] && { sleep 1; return 0; }; done; echo "the game did not save $1"; return 1; }      # on a busy machine a world takes a while until it listens
end() { kill -9 $G; wait $G 2> /dev/null; G=; }
if [ -n "${SCAN:-}" ]; then N=1; play -g -G "$seed"; for i in $(seq 60); do sleep .4; grep -q "tiles of water" "$run/log1" && break; done; end; echo "$seed: $(grep -h "village\|tiles of water" "$run/log1" | sed "s/.*\[I\] //" | tr "\n" ";")"; exit; fi      # only where the village and the water of a seed lie
first=(-G "$seed"); if [ -n "${WORLD:-}" ]; then python3 -I "$H/add-script.py" "$WORLD" "$run/save/start.sav" StartScreen || exit 1; first=("$run/save/start.sav"); fi
N=1; play -g "${first[@]}"; for i in $(seq 60); do sleep .5; grep -q "\[I\] company" "$run/log1" && break; done; sleep 1; xdotool key Delete; sleep .3; xdotool keydown Tab
laid=; for i in $(seq 700); do sleep .5; grep -q "\[I\] DONE\|script died" "$run/log1" && break; kill -0 $G 2> /dev/null || break
	[ -z "$laid" ] && grep -q "\[I\] PIECES" "$run/log1" && { laid=1; xdotool keyup Tab; sleep .5; con "exec scripts/pieces.scr"; xdotool keydown Tab; }; done; sleep "${RUN:-6}"; xdotool keyup Tab; sleep .3; store built; end
grep -h "\[I\]\|\[S\]\|\[E\]" "$run/log1" | sed 's/.*\[\([ISE]\)\] /\1 /' | sort | uniq -c | sort -rn | cut -c1-150 | head -${LINES_:-40}; grep -ah "SCENE no" "$run/log1" | sed 's/.*SCENE //' 
[ -f "$run/save/built.sav" ] || { echo "nothing was built"; tail -5 "$run/log1"; exit 1; }
rm -rf "$run/game/start-screen"; N=2; play -g "$run/save/built.sav"; sleep 5; xdotool key Escape; sleep .2; xdotool key Delete; sleep .3
rm -f "$out/opntitle_together.dat"; store bare
for s in ${SHOTS:-}; do con "zoomto 2" "scrollto instant ${s%:*} ${s#*:}"; xdotool mousemove 1915 1075; sleep .6; import -window root -quality 90 "$out/scene-${s/:/-}.jpg"; done
end; cp "$run/save/bare.sav" "$out/opntitle_together.dat" && ls -la "$out/opntitle_together.dat"
