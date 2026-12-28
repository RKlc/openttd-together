#!/usr/bin/env bash
# A player who does nothing but work in the depots of a saved world, on the surface and below the ground, mostly with trains: buys, drags, sells, turns, copies, refits, replaces. After every order every
# train and every road vehicle of the world is looked at, and the clicked wagons must have gone where they were dropped, and nothing else may have moved. What exactly is looked at: hooks/debug-trains.py
#   depots.sh "<seeds>" <orders> <world> ...        for example  depots.sh "1 2 3 4" 20000 /opt/px/keep/*.sav        needs /opt/px/depots: hooks.sh /opt/px/depots debug-trains.py
#   PROGRAM=<folder>  CFG=<openttd.cfg with the graphics sets of the world; else one beside it with the same name>  EACH=<orders in a step, 5>  TRAINS=2 checks what the game keeps ready as well, slowly
#   KINDS=2,3,4 only these orders  LIMIT=<seconds>  JOBS=<how many at a time, 12>  LINES=<of each fault list, 12>
P=/opt/px; seeds=$1; orders=$2; shift 2; all=0; bad=0; export P orders PROGRAM=${PROGRAM:-$P/depots} EACH=${EACH:-5} TRAINS=${TRAINS:-1} KINDS LIMIT=${LIMIT:-300} CFG
one() { w=$1; s=$2; n=$(basename "$w" .sav)-$s; R=$P/runs/depots-$(basename "$PROGRAM")-$n; rm -rf "$R"; mkdir -p "$R"/{newgrf,save}; ln -s $P/dev/content_download "$R/content_download"; ln -s "$PROGRAM"/newgrf/* "$R/newgrf/" 2> /dev/null
	c=${CFG:-${w%.sav}.cfg}; [ -f "$c" ] || c=$P/setup/openttd.cfg; tr -d '\r' < "$c" > "$R/openttd.cfg"
	(cd "$R" && ulimit -c 0; PX_TRAINS=$TRAINS PX_DEPOTS=$EACH PX_DEPOTS_END=$orders PX_DEPOT_KINDS=$KINDS PX_SEED=$s timeout "$LIMIT" "$PROGRAM/openttd" -c "$R/openttd.cfg" -x -g "$w" -v null:until_exit -s null -m null -d misc=0 > log 2>&1; echo $? > ended); }
export -f one
for w in "$@"; do for s in $seeds; do printf '%s\0%s\0' "$(readlink -f "$w")" "$s"; done; done | xargs -0 -n 2 -P "${JOBS:-12}" bash -c 'one "$0" "$1"'
for w in "$@"; do for s in $seeds; do n=$(basename "$w" .sav)-$s; R=$P/runs/depots-$(basename "$PROGRAM")-$n; all=$((all + 1)); e=$(cat "$R/ended"); c=$(find "$R" -name 'crash*.log' | wc -l)
	end=$(grep -a "DEPOTS the end\|DEPOTS road" "$R/log" | sed 's/^dbg: .misc:0. DEPOTS //; s/^the end: //' | tr '\n' ' '); t=$(grep -ac "TRAINS after" "$R/log"); d=$(grep -ac "DEPOTS order" "$R/log"); [ "$t$d$c$e" = 0000 ] && [ -n "$end" ] && r=right || { r=WRONG; bad=$((bad + 1)); }
	[ $r = right ] && [ -z "$KINDS" ] && [ "$(echo "$end" | sed 's/.* orders, \([0-9]*\) of them compared.*/\1/')" -lt $((orders / 10)) ] && { r="WRONG, nearly everything was refused, so this measured nothing:"; bad=$((bad + 1)); }
	echo "== $r $n: broken trains $t, something else moved $d, crashes $c, ended with $e; ${end:-it did not come to the end: $(tail -n 1 "$R/log" | cut -c1-160)}"
	[ $r = right ] || grep -a "TRAINS \|DEPOTS order\|ssertion" "$R/log" | sed 's/^dbg: .misc:0. //' | cut -c1-420 | head -n "${LINES:-12}"; done; done
echo "== $bad of $all are WRONG"; [ $bad = 0 ]
