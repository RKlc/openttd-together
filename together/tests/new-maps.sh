#!/usr/bin/env bash
# Generates new worlds with the settings of the package, as a player does with "New Game", and lists what the game complains about in its red windows:
#   new-maps.sh <program folder> <settings file> <seed>...      about 25 seconds a world, JOBS=3 side by side
P=/opt/px; prog=$1; cfg=$2; shift 2; out=$(mktemp -d)
world() {
  local seed=$1 r=$P/runs/maps-$1 d=$((200 + $1 % 90)) X G i; rm -rf "$r"; mkdir -p "$r/newgrf" "$r/save" "$r/scripts"; ln -s $P/dev/content_download "$r/content_download"; ln -s $P/dev/newgrf/* "$r/newgrf/" 2>/dev/null; cp -f $P/parts/Airport_Parts.grf "$r/newgrf/"
  grep -v '@STATIC@' "$cfg" > "$r/openttd.cfg"; echo "script $r/console.txt" > "$r/scripts/autoexec.scr"; printf 'echo STARTED\n%s\n' "${EXTRA:-}" > "$r/scripts/game_start.scr"
  Xvfb :$d -screen 0 1280x720x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7
  (cd "$r"; DISPLAY=:$d SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 exec "$prog/openttd" -c "$r/openttd.cfg" -x -g -G "$seed" -v sdl -r 1280x720 -s null -m null -d misc=0,grf=0) > "$r/log" 2>&1 & G=$!
  for i in $(seq 90); do sleep 1; kill -0 $G 2>/dev/null || break; grep -q "STARTED" "$r/console.txt" 2>/dev/null && break; done; sleep ${STAY:-3}; DISPLAY=:$d import -window root -resize 50% "$out/$seed.png" 2>/dev/null; kill -9 $G $X 2>/dev/null; wait $G $X 2>/dev/null
  { echo "world $seed: $(grep -q STARTED "$r/console.txt" 2>/dev/null && echo "begun after $i s" || echo "NOT BEGUN"), $(grep -c 'no suitable' "$r/console.txt") messages"; grep -v "STARTED\|^$" "$r/console.txt" | grep -v "file output" | sed 's/^/    /' | cut -c1-200 | head -${LINES_:-8}; } > "$out/$seed.txt"; [ -n "${PICTURES:-}" ] && cp "$out/$seed.png" "$PICTURES/"; [ -n "${KEEP:-}" ] || rm -rf "$r"
}
i=0; for s in "$@"; do world "$s" & i=$((i + 1)); [ $((i % ${JOBS:-3})) = 0 ] && wait; done; wait; cat "$out"/*.txt; rm -rf "$out"
