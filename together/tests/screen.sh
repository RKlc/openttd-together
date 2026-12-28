#!/usr/bin/env bash
# A screen nobody sees, and the game on it. N=9 by default: several screens can run at once.
#   screen.sh start [args for the game]   start the screen and the game; without args, from its own folder as a player does
#   screen.sh shot <name>                 save what the screen shows to /opt/px/shots/<name>.png
#   screen.sh click <x> <y> [button]      move the mouse and click
#   screen.sh key <keysym>... | type <text> | con <console command>...
#   screen.sh stop                        stop the game this script started on that screen, and nothing else
# GAME=<folder> takes another program, such as /opt/px/dev.
set -euo pipefail
N=${N:-9}; export DISPLAY=:$N
GAME=${GAME:-/opt/px/game}; OUT=/opt/px/shots; PID=/opt/px/screen-$N.pid; LOG=/opt/px/screen-$N.log; mkdir -p "$OUT"
c=${1:?}; shift
running() { [ -f "$PID" ] && kill -0 "$(cat "$PID")" 2>/dev/null; }
case $c in
  start) xdpyinfo >/dev/null 2>&1 || xdotool getmouselocation >/dev/null 2>&1 || { nohup Xvfb ":$N" -screen 0 "${SIZE:-1920x1080}x24" -nolisten tcp >/dev/null 2>&1 & sleep 1; }
         running && { echo "a game already runs on screen $N"; exit 1; }
         cd "$GAME"; SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 nohup ./openttd -v sdl -r "${SIZE:-1920x1080}" "$@" > "$LOG" 2>&1 & echo $! > "$PID"; sleep "${WAIT:-8}"
         running && echo "the game runs on screen $N" || { echo "the game ended:"; tail -20 "$LOG"; exit 1; } ;;
  shot) import -window root "$OUT/$1.png" ;;
  click) xdotool mousemove "$1" "$2"; sleep 0.15; xdotool click "${3:-1}"; sleep 0.3 ;;
  key) xdotool key --clearmodifiers "$@"; sleep 0.3 ;;
  type) xdotool type --delay 20 -- "$*"; sleep 0.2 ;;
  con) xdotool key grave; sleep 0.3; for x in "$@"; do xdotool type --delay 15 -- "$x"; xdotool key Return; sleep 0.25; done; xdotool key grave; sleep 0.3 ;;
  stop) running && { kill "$(cat "$PID")"; sleep 1; running && kill -9 "$(cat "$PID")"; } || true; rm -f "$PID" ;;
esac
