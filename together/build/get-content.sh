#!/usr/bin/env bash
# Downloads content the way a player does: the game's own console, "content update" and then "exec <script>".
#   get-content.sh [script in the game folder, default get-graphics.scr]
# Safe to run again: the game skips what it already has.
set -euo pipefail
SCR=${1:-get-graphics.scr}; GAME=/opt/px/game; LOG=/opt/px/content.log; IN=/opt/px/console.in
cd "$GAME"; rm -f "$IN"; mkfifo "$IN"; : > "$LOG"
( ./openttd -D 127.0.0.1:3979 -c "$GAME/openttd.cfg" < "$IN" >> "$LOG" 2>&1 ) & pid=$!
exec 3> "$IN"
trap 'echo quit >&3 2>/dev/null || true; sleep 1; kill $pid 2>/dev/null || true; rm -f "$IN"' EXIT
say() { echo "$*" >&3; }
for _ in $(seq 60); do grep -q "Map generated\|starting game\|Listening on" "$LOG" && break; sleep 1; done
say "content update"; for _ in $(seq 30); do sleep 1; say "content state Semi"; sleep 1; grep -q "Semi Trucks" "$LOG" && break; done
sleep 3; say "exec $SCR"; sleep 3
n=$(sed -n 's/.*Downloading \([0-9]*\) file.*/\1/p' "$LOG" | tail -1); echo "the game says it downloads ${n:-?} files"
last=-1; quiet=0
while :; do
  c=$(grep -c "Completed download of" "$LOG" || true); [ "$c" -ge "${n:-0}" ] && break
  [ "$c" = "$last" ] && quiet=$((quiet+1)) || { quiet=0; last=$c; }; [ $quiet -gt 40 ] && { echo "no progress for 200 s at $c of $n" >&2; exit 1; }
  sleep 5
done
echo "completed: $c of $n"
