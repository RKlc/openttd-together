#!/usr/bin/env bash
# Plays a recording of the game again without a screen, as fast as it goes, and says whether it was the same world. What a recording is: playback.md
#   playback.sh <folder with start.sav and steps.log> [until: 1987 6, or 21:35]        PROGRAM=/opt/px/dev, CFG= the settings with the graphics sets of the player
P=/opt/px; G=${PROGRAM:-$P/dev}; F=$(readlink -f "$1"); shift; [ -f "$F/start.sav" ] && [ -f "$F/steps.log" ] || { echo "no recording in $F"; exit 2; }
R=$P/runs/playback-$(basename "$(dirname "$F")")-$(basename "$F"); rm -rf "$R"; mkdir -p "$R"/{newgrf,scripts,save}; C=$P/dev/content_download; [ -d "$F/../content_download" ] && C=$(readlink -f "$F/../content_download"); ln -s "$C" "$R/content_download"; ln -s "$G"/newgrf/* "$R/newgrf/"; tr -d '\r' < "${CFG:-$P/setup/openttd.cfg}" > "$R/openttd.cfg"
echo "playback $F $*" > "$R/scripts/autoexec.scr"; s=$SECONDS; (cd "$R" && ulimit -c 0; timeout "${LIMIT:-600}" "$G/openttd" -c "$R/openttd.cfg" -x -v null:until_exit -s null -m null -d ${DEBUG:-misc=0} > log 2>&1); r=$?
echo "$(du -h "$F/steps.log" | cut -f1) of steps, $(grep -ac '^cmd' "$F/steps.log") orders, played again in $((SECONDS - s)) s, ended with $r"; grep -a "SAME WORLD\|FIRST DIFFERENCE\|breaks off\|refused\|rror" "$R/log" | sed 's/^dbg: .misc:0. //' | tail -8 | cut -c1-300
grep -aq "THE SAME WORLD" "$R/log"
