#!/usr/bin/env bash
# Many worlds, one after the other, each played over the network by several programs (net.py).
# Random players build, buy and order whatever there is (ALL: about every so many frames one command).
#   [OUT=file] [PORT=n] [ALL=n] series.sh [seconds per world, default 60] [worlds...]     results in /opt/px/runs/net-series
set -uo pipefail
cd /opt/px/setup; T=${1:-60}; shift || true; R=/opt/px/runs; OUT=${OUT:-$R/net-series}; : > "$OUT"
declare -A SECTION=([bridges]=1 [trains]=2 [railtypes]=3 [airports]=4 [ships]=5 [industries]=6 [roads]=7 [objects]=8 [towns]=9 [tour]=10 [doubles]=12)
[ $# -gt 0 ] || set -- airports trains doubles bridges railtypes roads ships industries objects towns tour tickets yielding big title
last() { ls -tr "$1"/save/$2 2>/dev/null | tail -1; }
for w in "$@"; do
  play=0; more=()
  case $w in
    tickets)  cfg=$R/soak-b2/openttd.cfg; sav=$(last $R/soak-b2 'm-*.sav'); play=20 ;;     # tickets, fares, automatic yielding, five computer players
    yielding) cfg=$R/soak-c2/openttd.cfg; sav=$(last $R/soak-c2 'm-*.sav'); play=20 ;;
    big)      cfg=$R/soak-l1/openttd.cfg; sav=$(last $R/soak-l1 'm-*.sav'); play=20 ;;     # 512 x 512, 15 years old, six computer players
    title)    cfg=$R/show-net-title/openttd.cfg; mkdir -p $R/show-net-title; sed '/^\[newgrf\]/,/^\[/{/=/d}' /opt/px/setup/openttd.cfg > $cfg; sav=/opt/px/game/baseset/opntitle.dat ;;   # coupling and decoupling
    *) s=${SECTION[$w]}; on=(--set station.allow_modify_airports=true); [ "$s" = 4 ] && play=4; [ "$s" = 12 ] && on+=(--set vehicle.drive_through_train_depot=true)      # doubles: only depots back to back join its lines
       [ -f $R/show-net-$w/save/show.sav ] || python3 show.py "$s" net-$w --no-shots --game /opt/px/dev "${on[@]}" > /dev/null 2>&1
       cfg=$R/show-net-$w/openttd.cfg; sav=$R/show-net-$w/save/show.sav ;;
  esac
  [ -f "$sav" ] || { echo "$w: no saved game" >> "$OUT"; continue; }
  timeout $((T + 100)) python3 net.py "$w" --save "$sav" --cfg "$cfg" --seconds "$T" --players linux,windows,hopper --port "${PORT:-3990}" --all "${ALL:-6}" --play $play --set difficulty.infinite_money=true >> "$OUT" 2>&1
done
n=$(grep -c "server ran to the end\|ENDED EARLY" "$OUT"); w=$(grep -c "ENDED EARLY\|WRONG\|no saved game" "$OUT"); s=$(grep -o "SYNC ERRORS: [0-9]* by the server's log, [0-9]*" "$OUT" | grep -vc ": 0 .* 0$")
echo "end of the series: $n worlds, $([ "$w$s" = 00 ] && echo "ALL RIGHT" || echo "WRONG in $w, out of step in $s")" >> "$OUT"
