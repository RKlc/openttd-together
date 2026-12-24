#!/usr/bin/env bash
# One long test of a world with computer players: it runs, checks its own bookkeeping every month, and every monthly save
# is loaded again. Runs with our own build unless GAME says otherwise.
# MONTHLY=3 saves every third month, for a long run.
#   soak.sh <name> <seed> <first year> <last year> <AI>[,<AI>...] [section.key=value ...]
# Ends with a short report in /opt/px/runs/<name>/report. A folder of that name is emptied first.
set -uo pipefail
export GAME=${GAME:-/opt/px/dev} MONTHLY=${MONTHLY:-1}; S=/opt/px/setup; n=${1:?}; R=/opt/px/runs/$n
[ -d "$R" ] && rm -rf "$R"; mkdir -p "$R"; ln -s "$GAME/content_download" "$R/content_download"
sim=$(python3 $S/sim.py "$@" difficulty.vehicle_breakdowns=1 | sed 's/; \[.*//')
{ echo "$sim"
  find "$R" -maxdepth 2 -name "crash*" | sed 's/^/crash file: /'
  echo "bookkeeping: $(grep -ci "mismatch\|cache.*wrong\|warning:" "$R/log") lines"; grep -i "mismatch\|cache.*wrong\|warning:" "$R/log" | sed 's/[0-9]\{1,\}/N/g' | sort | uniq -c | sort -rn | head -6 | cut -c1-220
  echo "computer players that stopped: $(grep -c "script died\|crashed" "$R/log")"; grep -i "assert\|error:" "$R/log" | sort | uniq -c | sort -rn | head -4 | cut -c1-220
  python3 $S/saves.py --files "$R"/save/m-*.sav --cfg "$R/openttd.cfg" --game "$GAME" --jobs 1
} > "$R/report" 2>&1
