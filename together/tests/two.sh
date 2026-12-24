#!/usr/bin/env bash
# Two worlds at the same time over the network, with the strict test build as server and as players.
#   two.sh <seconds> <every n frames> <world> <world>     worlds as in series.sh (a run of show.py), or a folder in runs
cd /opt/px/setup; T=$1; N=$2; shift 2; R=/opt/px/runs; port=4100
for w in "$@"; do
  port=$((port + 10)); src=$R/show-net-$w; [ -d "$src" ] || src=$R/$w; sav=$(ls -tr "$src"/save/*.sav | tail -1)
  timeout $((T + 80)) python3 net.py "all-$w" --save "$sav" --cfg "$src/openttd.cfg" --seconds "$T" --players "${PLAYERS:-linux,hopper}" --play "${PLAY:-0}" --all "$N" --port $port --linux "${LINUX:-/opt/px/net}" --server /opt/px/net --set difficulty.infinite_money=true > "/tmp/two-$w.txt" 2>&1 &
done
wait
for w in "$@"; do grep -v "^  Client" "/tmp/two-$w.txt"; done
