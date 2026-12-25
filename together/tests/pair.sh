#!/usr/bin/env bash
# Two Windows programs side by side, as on two computers: each its own installation (/opt/px/pair/a and b), its own Windows
# (a Wine prefix) and its own screen.
#   pair.sh start <a|b|c|hand>     starts it the way the shortcut does: in its own folder; hand is the one of by-hand.sh, c that of crash.sh
#   pair.sh stop <a|b>           ends that one only
#   pair.sh do <a|b> <what>...   click X Y | rclick X Y | move X Y | key NAME | type TEXT | wait SECONDS | shot NAME, or NAME.png for a picture without any loss
set -uo pipefail
c=$1; w=$2; shift 2; case $w in a) n=91 ;; b) n=92 ;; hand) n=93 ;; c) n=94 ;; *) exit 2 ;; esac
D=/opt/px/pair/$w; export DISPLAY=:$n WINEPREFIX=/opt/px/pair/windows-$w WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="
case $c in
start)
  [ -d "$WINEPREFIX" ] || cp -r /opt/px/win/prefix "$WINEPREFIX"
  xdotool getmouselocation >/dev/null 2>&1 || { nohup Xvfb :$n -screen 0 1280x800x24 >/dev/null 2>&1 & sleep 1; }
  cd "$D"; nohup wine "$D/openttd-together.exe" "$@" > "$D.log" 2>&1 & echo $! > "$D.pid"; sleep 6 ;;
stop) wineserver -k; sleep 1 ;;
do)
  while [ $# -gt 0 ]; do
    case $1 in
      click) xdotool mousemove "$2" "$3"; sleep 0.15; xdotool mousedown 1; sleep 0.08; xdotool mouseup 1; sleep 0.35; shift 3 ;;
      rclick) xdotool mousemove "$2" "$3"; sleep 0.15; xdotool mousedown 3; sleep 0.08; xdotool mouseup 3; sleep 0.35; shift 3 ;;
      move) xdotool mousemove "$2" "$3"; sleep 0.4; shift 3 ;;
      key) xdotool key --delay 160 "$2"; sleep 0.25; shift 2 ;;      # as long as a finger: a busy program asks for Ctrl only when it comes to the letter
      type) xdotool type --delay 60 "$2"; sleep 0.3; shift 2 ;;
      wait) sleep "$2"; shift 2 ;;
      shot) f=/opt/px/shots/pair-$2; case $2 in *.png) import -window root "$f" ;; *) import -window root -quality 90 "$f.jpg" ;; esac; shift 2 ;;
      *) echo "unknown: $1"; exit 2 ;;
    esac
  done ;;
esac
