#!/usr/bin/env bash
# A player with mouse and keyboard who takes one tool after the other and uses it somewhere: a way to find what the windows
# of the game change on one computer only. Runs once for each of the two programs of pair.sh.
#   monkey.sh <a|b> <seconds> [seed]        writes what it does to /opt/px/pair/<a|b>.monkey       ONLY=<number> does one thing again and again, see the list below
w=$1; T=$2; RANDOM=${3:-1}; case $w in a) n=91 ;; b) n=92 ;; esac
export DISPLAY=:$n; L=/opt/px/pair/$w.monkey; : > "$L"; end=$(( $(date +%s) + T )); k=0
X0=${X0:-180} Y0=${Y0:-150} W=${W:-900} H=${H:-520}
p() { echo $((X0 + RANDOM % W)) $((Y0 + RANDOM % H)); }
click() { xdotool mousemove "$1" "$2"; sleep 0.07; xdotool mousedown "${3:-1}"; sleep 0.05; xdotool mouseup "${3:-1}"; sleep 0.12; }
drag() { xdotool mousemove "$1" "$2"; sleep 0.07; xdotool mousedown 1; sleep 0.08; xdotool mousemove $(( ($1 + $3) / 2 )) $(( ($2 + $4) / 2 )); sleep 0.05; xdotool mousemove "$3" "$4"; sleep 0.08; xdotool mouseup 1; sleep 0.15; }
key() { # the program asks for Shift and Ctrl when it gets to the key, so they are held a little longer
  case $1 in shift+*|ctrl+*) xdotool keydown "${1%%+*}"; sleep 0.06; xdotool key "${1#*+}"; sleep 0.1; xdotool keyup "${1%%+*}" ;; *) xdotool key "$1" ;; esac; sleep 0.12
}
# The airport toolbar, its buttons where they are in the window of 960 x 600 that the package's settings give on a screen of 1280 x 800.
air() { local s=(171 171 171 151 211 231 191); key shift+F10; sleep 0.3; click 940 "${s[RANDOM % 7]}"; sleep 0.3; }
at() { click $((X + ($2 - $1) * 32)) $((Y + ($1 + $2) * 16)); }                                      # one tile of the airport begun at X Y
over() { drag $((X + ($2 - $1) * 32)) $((Y + ($1 + $2) * 16)) $((X + ($4 - $3) * 32)) $((Y + ($3 + $4) * 16)); }      # from one tile to another
byhand() { # tile by tile: the surface, a runway, tracks, stands, a helicopter pad, a hangar, buildings
  air; X=$((920 + RANDOM % 120)) Y=$((225 + RANDOM % 250)); click 847 165; over 0 0 5 3; click $((588 + 22 * (RANDOM % 2))) 187; over 0 0 5 0; click 869 165; over 0 1 5 1; over 2 1 2 2; over 3 1 3 2
  click 636 187; at 2 2; at 3 2; click 658 187; at 5 2; click 707 187; at 1 3; [ $((RANDOM % 2)) = 0 ] && { click 680 187; at 5 3; }; click 978 165; at 4 3; click 1000 165; at 0 3
}
change() { # what was just built: surface, looks and ground changed, parts taken away
  case $((RANDOM % 6)) in 0) click 732 187; over 0 0 5 3 ;; 1) click 807 187; over 0 1 5 1 ;; 2) click 942 187; over 0 1 5 3 ;; 3) click 588 187; click 738 165; over 0 0 5 0 ;; 4) click 869 165; click 738 165; over 0 1 5 1 ;; 5) click 847 165; click 738 165; over 4 1 5 3 ;; esac
}
while [ "$(date +%s)" -lt $end ]; do
  k=$((k + 1)); read -r x y <<< "$(p)"; dx=$((RANDOM % 200 - 100)); dy=$((RANDOM % 120 - 60)); what=${ONLY:-$((RANDOM % 36))}; echo "$(date +%T) $what $x $y" >> "$L"
  key Escape; key Delete                                      # Delete closes all windows that are not pinned
  case $what in
    0|1|2) key shift+F7; key 5; for i in 1 2 3; do drag "$x" "$y" $((x + dx)) $((y + dy)); x=$((x + dx)) y=$((y + dy)); done ;;   # rails: automatic direction
    3) key shift+F7; key 9; click "$x" "$y"; drag "$x" "$y" $((x + 60)) $((y + 30)) ;;                                             # rails: station
    4) key shift+F7; key 7; click "$x" "$y"; sleep 0.2; click "$x" "$y"; sleep 0.4; click $((X0 + RANDOM % W)) $((Y0 + RANDOM % H)) ;;   # rails: depot, then into its window
    5) key shift+F7; key s; click "$x" "$y"; drag "$x" "$y" $((x + dx)) $((y + dx / 2)) ;;                                         # rails: signals
    6) key shift+F7; key b; drag "$x" "$y" $((x + 128)) $((y + 64)); sleep 0.3; click 640 400 ;;                                    # rails: bridge
    7) key shift+F7; key t; click "$x" "$y" ;;                                                                                    # rails: tunnel
    8|9) key shift+F8; key 5; drag "$x" "$y" $((x + 128)) $((y + 64)); drag "$x" "$y" $((x + 128)) $((y - 64)) ;;                  # roads
    10) key shift+F8; key 7; click "$x" "$y"; click "$x" "$y" ;;
    11) key shift+F8; key 6; click "$x" "$y"; sleep 0.2; click "$x" "$y"; sleep 0.4; click $((X0 + RANDOM % W)) $((Y0 + RANDOM % H)) ;;
    12) key shift+F10; sleep 0.2; click "$x" "$y"; click "$x" "$y" ;;
    13) key shift+F11; for i in 1 2 3 4 5; do click $((x + i * 20)) "$y"; done ;;                                                  # trees
    14) key l; key e; drag "$x" "$y" $((x + dx)) $((y + dy)) ;;                                                           # land: level
    15) key l; key w; click "$x" "$y" ;;
    16|17|18) click "$x" "$y"; sleep 0.3; for i in 1 2 3; do click $((x - 60 + RANDOM % 240)) $((y - 40 + RANDOM % 200)); done ;;     # whatever is there, and its window
    19) t=$((365 + RANDOM % 600)); click $t 124; sleep 0.2; click $((t + RANDOM % 60)) $((140 + RANDOM % 160)); sleep 0.3; click "$x" "$y" ;;                # the main toolbar, and what opens
    20) click "$x" "$y" 3; xdotool mousemove "$x" "$y"; xdotool mousedown 3; sleep 0.05; xdotool mousemove_relative -- $((dx * 2)) $((dy * 2)); sleep 0.1; xdotool mouseup 3 ;;    # look elsewhere
    21) xdotool mousemove "$x" "$y"; xdotool click 5; sleep 0.3; xdotool click 4 ;;                                             # zoom out and in
    22) key F1; sleep 0.1; key F1 ;;                                                                                        # pause, and on
    23) key ctrl+z ;;
    24|25|26) air; click 596 165; sleep 0.4; for ((i = RANDOM % 4; i > 0; i--)); do click 796 479; done; click $((180 + RANDOM % 400)) "$y"; sleep 0.3 ;;   # a ready-made airport, turned
    27|28|29|30|31) byhand; change ;;
    32|33) [ -n "${X:-}" ] && { air; change; change; } ;;
    34|35) [ -n "${X:-}" ] && { air; click 715 165; over $((RANDOM % 6)) $((RANDOM % 4)) $((RANDOM % 6)) $((RANDOM % 4)); } ;;    # the bomb on some of its tiles
  esac
  # the few windows that end the game, or need an answer
  key Escape
done
echo "$k rounds" >> "$L"
