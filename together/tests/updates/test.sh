#!/usr/bin/env bash
# The updater from end to end, without a window, in the small internet of internet.py. Each case begins with a game of its own and says "right" or WRONG by itself; the last line says it for all.
#   test.sh <what make-try.py laid out> [case...]        the program in it needs the hook debug-updates.py. About three minutes; 1.5 GB of room. The Windows program runs under Wine, in a Windows of its own
# The folder has to be there: everything below empties folders in it.
set -u; H=$(cd "$(dirname "$0")" && pwd); T=$(cd "$1" && pwd) || exit 1; shift; N=$T/internet; export PX_UPDATES_KEY=$(cat "$T/key.txt"); all=0; wrong=0
CASES=${*:-first update cut lies kill silent back blocked dies spoiled edited two twice both port locked forged full}
EXE=openttd-together; PROGRAM=./$EXE; LIST=files-linux64; END=; export PX_UPDATES_OUT=$T/said
if [ -e "$T/1.0/$EXE.exe" ]; then
	EXE=$EXE.exe; PROGRAM="wine ./$EXE"; LIST=files-win64; END="; wineserver -w"; export WINEPREFIX=$T/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="        # its server ends when all is on the disk, and when the program that was started anew has ended too
	"$H/with-internet.sh" "$N" true        # makes the certificates of the internet when there are none
	cmp -s "$N/tls/ca.crt" "$T/trusted.crt" || { rm -rf "$WINEPREFIX"; python3 - "$N/tls/ca.crt" > "$T/trust.reg" <<'PY'
import base64, hashlib, struct, sys
der = base64.b64decode("".join(l for l in open(sys.argv[1]) if "-----" not in l)); blob = struct.pack("<III", 32, 1, len(der)) + der
print("REGEDIT4\n\n[HKEY_LOCAL_MACHINE\\Software\\Microsoft\\SystemCertificates\\Root\\Certificates\\%s]\n\"Blob\"=hex:%s\n" % (hashlib.sha1(der).hexdigest().upper(), ",".join("%02x" % b for b in blob)))
PY
	"$H/with-internet.sh" "$N" bash -c "wineboot -i; wine regedit /S '$T/trust.reg'; wineserver -w" > /dev/null 2>&1; cp "$N/tls/ca.crt" "$T/trusted.crt"; }
fi

net() { "$H/with-internet.sh" "$N" "$@"; }                                                # on a computer that sees only the small internet
game() { echo "cd '$T/run' && $PROGRAM -c '$T/run/openttd.cfg' -v null:until_exit -s null -m null -d misc=0,net=0$END"; }
run() { PX_UPDATES=$1 timeout -s KILL $2 "$H/with-internet.sh" "$N" bash -c "$3" 2>&1 | grep -a . > "$T/out"; cat "$T/said" "$T"/run/session*.log >> "$T/out" 2> /dev/null; rm -f "$T/said"; }        # a command, once; what the program says is in out
start() { run "$1" ${2:-100} "$(game)"; }
got() { stat -c %s "$T"/run/update/parts/*.part 2> /dev/null | awk '{ n += $1 } END { print n + 0 }'; }
killed() { # the program is killed in the middle of a fetch: as soon as ten million bytes more are here than before
	local had; had=$(got); PX_UPDATES=quit timeout -s KILL 60 "$H/with-internet.sh" "$N" bash -c "$(game)" > /dev/null 2>&1 & for _ in $(seq 900); do sleep .05; [ "$(got)" -gt $((had + 10000000)) ] && break; done; { kill -9 -$!; wait; } 2> /dev/null; }
fresh() { rm -rf "$T/run" "$T/said"; cp -a "$T/$1" "$T/run"; rm -f "$N/faults" "$N/log"; echo "together-$2" > "$N/github/latest"; }      # a game as in this folder, and which version is the latest
is() { # the game holds the files of a version and nothing else but what belongs to the player
	local d; d=$(cd "$T/$1" && find . -type f -print0 | while IFS= read -r -d '' f; do cmp -s "$f" "$T/run/$f" || echo "another $f"; done
		cd "$T/run" && find . -type f | grep -v -x -E './(openttd|private|secrets|windows|hotkeys|favs)\.cfg|./hs\.dat|./session.*\.log|./running\.lock|./update/failed|./update/fetching\.lock|./mine\.txt|./save/.*' | while IFS= read -r f; do [ -e "$T/$1/$f" ] || echo "too much: $f"; done)
	[ -z "$d" ] || { echo "$d" | head -5; return 1; }; }
says() { local x; for x in "$@"; do grep -a -q -F -- "$x" "$T/out" || { echo "it does not say: $x"; return 1; }; done; }
asked() { local x; for x in "$@"; do grep -q -E -- "$x" "$N/log" || { echo "it does not ask for: $x"; return 1; }; done; }
verdict() { all=$((all + 1)); if [ -z "$2" ]; then echo "$1: right, $((SECONDS - s)) s"; else wrong=$((wrong + 1)); echo "$1: WRONG: $2"; tail -25 "$T/out" | sed 's/^/    /'; fi; }

for c in $CASES; do s=$SECONDS; case $c in
first) # the graphics are missing: they are fetched, and the game is whole
	fresh setup 1.0; start look.quit; verdict "$c" "$(says 'All files are here.' '1.0: up to date'; is 1.0)" ;;
update) # a new version: only what is new is fetched, the old files go, and the program starts again by itself
	fresh 1.0 1.1; mkdir -p "$T/run/save"; echo mine > "$T/run/mine.txt"; echo world > "$T/run/save/world.sav"; start look.update.restart.check.quit
	sent=$(awk '$1 == "SENT" && $3 !~ /^(newest|files-.*)\.txt$/ { n += $2 } END { printf "%d", n }' "$N/log"); gone=$(cd "$T/1.0" && find . -type f -printf '%s %p\n' | while read -r n f; do [ -e "$T/1.1/$f" ] || echo "$n"; done | awk '{ n += $1 } END { printf "%d", n }')        # what the offer has said, against what the servers sent and what is not there any more
	verdict "$c" "$(says "offer 1.1, $sent bytes to fetch, $gone bytes go"; [ "$sent" -gt 0 ] && [ "$gone" -gt 0 ] || echo "nothing is measured: $sent, $gone"; says '1.0: offer 1.1' '1.0: fetching fetching, 4 parts' 'ends and starts again' '1.1: all right'; is 1.1; [ -d "$T/run/update/new" ] && echo 'something is left in update/'; grep -q mine "$T/run/mine.txt" && grep -q world "$T/run/save/world.sav" || echo 'a file of the player is gone')" ;;
cut) # connections break, and servers have a bad day
	fresh setup 1.0; printf '%s\n' '2 cut 90000000 release-assets.*OpenGFX2' '1 500 github.com/OpenTTD' '1 cut 1000000 Infrastructure' '1 away content.openttd.org' '1 away binaries' '1 500 OpenSFX' > "$N/faults"; start quit
	verdict "$c" "$(asked 'OpenGFX2.*bytes=9[0-9]+-' 'OpenGFX2.*bytes=1[0-9]{8}-'; says 'All files are here.'; is 1.0)" ;;
lies) # what comes is not what it should be, and a server begins at the front although it was asked for the rest
	fresh setup 1.0; printf '%s\n' '1 wrong OpenGFX2' '1 wrong Effects' '1 cut 5000000 release-assets.*OpenGFX2' '1 whole release-assets.*OpenGFX2' '1 cut 3000000 Trucks' '1 whole Trucks' > "$N/faults"; start quit
	verdict "$c" "$(says 'All files are here.'; is 1.0)" ;;
kill) # the program is killed while it fetches, three times, and goes on where it was
	fresh setup 1.0; echo '9 slow 40000000 OpenGFX2' > "$N/faults"; for _ in 1 2 3; do killed; done; rm "$N/faults"; start quit
	verdict "$c" "$(asked 'OpenGFX2.*bytes=[0-9]+-'; says 'All files are here.'; is 1.0)" ;;
silent) # a connection goes silent: after half a minute it is given up, and the rest is fetched
	fresh setup 1.0; echo '1 stall 4000000 Trucks' > "$N/faults"; start quit; verdict "$c" "$(asked 'Trucks.*bytes=4000000-'; says 'All files are here.'; is 1.0)" ;;
back) # the new version ends before it runs: the next start has the old one again, and it is offered only when somebody asks
	fresh 1.0 1.1; export PX_UPDATES_FAULT=1.1; start look.update.restart.quit; says 'version 1.1 ends by itself' > "$T/first"; start check.look.quit; unset PX_UPDATES_FAULT
	verdict "$c" "$(cat "$T/first"; says '1.0: all right' '1.0: offer 1.1'; is 1.0; grep -q '^11010099 1.1' "$T/run/update/failed" || echo 'it does not remember which version did not start')" ;;
blocked) # something keeps the new program from starting: the old one goes on, with all its own files
	fresh 1.0 1.1; start look.update.quit; export PX_UPDATES_BLOCKED=1; start check.look.quit; unset PX_UPDATES_BLOCKED
	verdict "$c" "$(says '1.0: all right' '1.0: offer 1.1' 'version 1.1 did not start, so version 1.0 is back'; is 1.0; grep -q '^11010099 1.1' "$T/run/update/failed" || echo 'it does not remember which version did not start')" ;;
dies) # the new program starts and is ended before it gets anywhere, as by one that looks for viruses: the old one sees it and goes on. Where a program takes the place of the one that starts it, there is nobody to see it
	[ $EXE = openttd-together.exe ] || { echo "$c: only with the Windows program"; continue; }
	fresh 1.0 1.1; start look.update.quit; export PX_UPDATES_DIES=1; start check.look.quit; unset PX_UPDATES_DIES
	verdict "$c" "$(says '1.0: all right' '1.0: offer 1.1' 'version 1.1 did not start, so version 1.0 is back'; is 1.0; grep -q '^11010099 1.1' "$T/run/update/failed" || echo 'it does not remember which version did not start')" ;;
edited) # the player has changed a text: nobody is bothered with it at the start, also without the internet, and the check puts it right
	fresh 1.0 1.0; echo mine >> "$T/run/docs/changes.txt"; echo '99 away .' > "$N/faults"; start quit; grep -a 'files are not there' "$T/out" > "$T/first"; rm "$N/faults"; start check.restart.check.quit
	verdict "$c" "$(cat "$T/first"; says '1.0: fetching fetching, 1 parts' '1.0: all right'; is 1.0)" ;;
spoiled) # one file changed, one is cut off, one is gone, and one of the player's own lies there: the check repairs the first three
	fresh 1.0 1.0; echo mine > "$T/run/mine.txt"; printf X | dd of="$T/run/baseset/ships.grf" bs=1 seek=5000000 conv=notrunc 2> /dev/null; truncate -s 100000 "$T/run/content_download/newgrf/4d490401-CZTR_Effects-1.0.0.tar"; rm "$T/run/docs/changes.txt"
	sed -i 's/^file [0-9]* \(.*Effects\)/&/' "$T/run/files.txt"; start check.restart.check.quit; verdict "$c" "$(says '1.0: all right'; is 1.0; grep -q mine "$T/run/mine.txt" || echo 'a file of the player is gone')" ;;
two) # another copy runs: nothing is changed, and later it is
	fresh 1.0 1.1; touch "$T/run/hold"; run look.update.restart.free.sleep.sleep.sleep.sleep.sleep.restart.quit 100 "(cd '$T/run'; PX_UPDATES_OUT= PX_UPDATES=hold.quit $PROGRAM -c '$T/run/other.cfg' -x -v null:until_exit -s null -m null > /dev/null 2>&1) & until [ -e '$T/run/running.lock' ]; do sleep .2; done; $(game)"; rm -f "$T/run/other.cfg"
	verdict "$c" "$(says '1.0: in use' 'does not start again' 'ends and starts again'; is 1.1)" ;;
twice) # a new version waits, and the player starts the game two times at once: both are the new one in the end, whoever comes first
	fresh 1.0 1.1; start look.update.quit; rm -rf "$T/ready"; cp -a "$T/run" "$T/ready"; : > "$T/all"
	for wait in 0 .05 .2 late; do rm -rf "$T/run"; cp -a "$T/ready" "$T/run"; rm -f "$T/other"; late=; [ $wait = late ] && { late="PX_UPDATES_LATE=1"; wait=0; export PX_UPDATES_SLOW=1; }          # late: the files are changed while the second one starts, and the first one takes its time to start the new program
		run sleep.sleep.sleep.quit 100 "(cd '$T/run'; sleep $wait; $late PX_UPDATES_OUT=$T/other PX_UPDATES=sleep.sleep.sleep.quit $PROGRAM -c '$T/run/other.cfg' -x -v null:until_exit -s null -m null > /dev/null 2>&1) & $(game); wait"
		unset PX_UPDATES_SLOW; rm -f "$T/run/other.cfg"; { echo "== $wait $late"; grep -a UPDATES "$T/out"; cat "$T/other"; } >> "$T/all"; is 1.1 >> "$T/all" || echo "WRONG files" >> "$T/all"; done; rm -rf "$T/ready"; cp "$T/all" "$T/out"
	verdict "$c" "$([ "$(grep -c 'UPDATES the program is ' "$T/all")" -ge 8 ] || echo 'not every copy came to the main menu'; grep 'update/old\|WRONG\|deleted' "$T/all" | head -3)" ;;
both) # two copies want to fetch the same version at the same moment: only one of them does
	fresh 1.0 1.1; echo '9 slow 4000000 .' > "$N/faults"; rm -f "$T/other"
	run look.update.sleep.restart.check.quit 100 "(cd '$T/run'; until [ -e update/fetching.lock ]; do sleep .1; done; PX_UPDATES_OUT=$T/other PX_UPDATES=look.update.quit $PROGRAM -c '$T/run/other.cfg' -x -v null:until_exit -s null -m null > /dev/null 2>&1) & $(game)"; rm -f "$T/run/other.cfg"
	verdict "$c" "$(says 'ends and starts again' '1.1: all right'; grep -q '1.0: in use' "$T/other" || echo 'the other copy fetched as well'; is 1.1)" ;;
port) # the way to the content server is blocked, and everything else is there: what comes from it is left out after a while, and the game can be played
	fresh setup 1.0; echo '99 away content.openttd.org' > "$N/faults"; start quit; verdict "$c" "$(says 'These files did not come:' 'the program goes to: the main menu'; grep -c '^CONTENT' "$N/log" | grep -q -x 3 || echo 'it did not ask three times')" ;;
locked) # the folder of the game cannot be written
	fresh 1.0 1.1; rm -rf "$T/cfg"; mkdir "$T/cfg"; run look.update.quit 100 "mount --bind '$T/run' '$T/run' && mount -o remount,bind,ro '$T/run' && cd '$T/run' && $PROGRAM -c '$T/cfg/openttd.cfg' -v null:until_exit -s null -m null -d misc=0,net=0$END"
	rm -rf "$T/cfg"; verdict "$c" "$(says '1.0: offer 1.1' '1.0: not writable'; is 1.0; grep -q $LIST "$N/log" && ! grep -q "$EXE.xz" "$N/log" || echo 'it fetches all the same')" ;;
forged) # the text about the newest version was signed by somebody else, or changed on the way
	fresh 1.0 1.1; n=$N/github/together-1.1/newest.txt; cp "$n" "$T/newest.keep"; sed -i 's/^version 1.1/version 1.2/' "$n"; start look.update.quit; cp "$T/newest.keep" "$n"; verdict "$c" "$(says '1.0: no answer'; is 1.0)" ;;
full) # there is no room on the disk: it says how much is missing, before it fetches
	fresh setup 1.0; run quit 100 "mount -t tmpfs -o size=600M x /mnt && cp -a '$T/run' /mnt/ && cd /mnt/run && $PROGRAM -c /mnt/run/openttd.cfg -v null:until_exit -s null -m null -d misc=0,net=0$END; cat /mnt/run/session.log"
	verdict "$c" "$(says 'The disk is full:'; [ -e "$N/log" ] && grep -q OpenGFX2 "$N/log" && echo 'it fetches all the same')" ;;
*) echo "no such case: $c"; wrong=$((wrong + 1)) ;;
esac; done
rm -rf "$T/run"; [ $wrong = 0 ] && echo "all $all cases are right" || { echo "$wrong of $all cases are WRONG"; exit 1; }
