#!/usr/bin/env bash
# The updater from end to end, without a window, in the small internet of internet.py. Each case begins with a game of its own and says "right" or WRONG by itself; the last line says it for all.
#   test.sh <what make-try.py laid out> [case...]        the program in it needs the hook debug-updates.py. About three minutes; 1.5 GB of room. The Windows program runs under Wine, in a Windows of its own
set -u; H=$(cd "$(dirname "$0")" && pwd); T=$(cd "$1" && pwd); shift; N=$T/internet; export PX_UPDATES_KEY=$(cat "$T/key.txt"); all=0; wrong=0
CASES=${*:-first update cut lies kill silent back spoiled two locked forged full}
EXE=openttd-together; PROGRAM=./$EXE; LIST=files-linux64; END=; export PX_UPDATES_OUT=$T/said
if [ -e "$T/6.2/$EXE.exe" ]; then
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
fresh() { rm -rf "$T/run" "$T/said"; cp -a "$T/$1" "$T/run"; rm -f "$N/faults" "$N/log"; echo "together-$2" > "$N/github/latest"; }      # a game as in this folder, and which version is the latest
is() { # the game holds the files of a version and nothing else but what belongs to the player
	local d; d=$(cd "$T/$1" && find . -type f -print0 | while IFS= read -r -d '' f; do cmp -s "$f" "$T/run/$f" || echo "another $f"; done
		cd "$T/run" && find . -type f | grep -v -x -E './(openttd|private|secrets|windows|hotkeys|favs)\.cfg|./hs\.dat|./session.*\.log|./running\.lock|./update/failed|./mine\.txt|./save/.*' | while IFS= read -r f; do [ -e "$T/$1/$f" ] || echo "too much: $f"; done)
	[ -z "$d" ] || { echo "$d" | head -5; return 1; }; }
says() { local x; for x in "$@"; do grep -a -q -F -- "$x" "$T/out" || { echo "it does not say: $x"; return 1; }; done; }
asked() { local x; for x in "$@"; do grep -q -E -- "$x" "$N/log" || { echo "it does not ask for: $x"; return 1; }; done; }
verdict() { all=$((all + 1)); if [ -z "$2" ]; then echo "$1: right, $((SECONDS - s)) s"; else wrong=$((wrong + 1)); echo "$1: WRONG: $2"; tail -25 "$T/out" | sed 's/^/    /'; fi; }

for c in $CASES; do s=$SECONDS; case $c in
first) # the graphics are missing: they are fetched, and the game is whole
	fresh setup 6.2; start look.quit; verdict "$c" "$(says 'All files are here.' '6.2: up to date'; is 6.2)" ;;
update) # a new version: only what is new is fetched, the old files go, and the program starts again by itself
	fresh 6.2 6.3; mkdir -p "$T/run/save"; echo mine > "$T/run/mine.txt"; echo world > "$T/run/save/world.sav"; start look.update.restart.check.quit
	verdict "$c" "$(says '6.2: offer 6.3' '6.2: fetching fetching, 4 parts' 'ends and starts again' '6.3: all right'; is 6.3; [ -d "$T/run/update/new" ] && echo 'something is left in update/'; grep -q mine "$T/run/mine.txt" && grep -q world "$T/run/save/world.sav" || echo 'a file of the player is gone')" ;;
cut) # connections break, and servers have a bad day
	fresh setup 6.2; printf '%s\n' '2 cut 90000000 release-assets.*OpenGFX2' '1 500 github.com/OpenTTD' '1 cut 1000000 Infrastructure' '1 away content.openttd.org' '1 away binaries' '1 500 OpenSFX' > "$N/faults"; start quit
	verdict "$c" "$(asked 'OpenGFX2.*bytes=9[0-9]+-' 'OpenGFX2.*bytes=1[0-9]{8}-'; says 'All files are here.'; is 6.2)" ;;
lies) # what comes is not what it should be, and a server begins at the front although it was asked for the rest
	fresh setup 6.2; printf '%s\n' '1 wrong OpenGFX2' '1 wrong Effects' '1 cut 5000000 release-assets.*OpenGFX2' '1 whole release-assets.*OpenGFX2' '1 cut 3000000 Trucks' '1 whole Trucks' > "$N/faults"; start quit
	verdict "$c" "$(says 'All files are here.'; is 6.2)" ;;
kill) # the program is killed while it fetches, three times, and goes on where it was
	fresh setup 6.2; echo '9 slow 150000000 OpenGFX2' > "$N/faults"; for _ in 1 2 3; do start quit 1.2 > /dev/null; done; rm "$N/faults"; start quit
	verdict "$c" "$(asked 'OpenGFX2.*bytes=[0-9]+-'; says 'All files are here.'; is 6.2)" ;;
silent) # a connection goes silent: after half a minute it is given up, and the rest is fetched
	fresh setup 6.2; echo '1 stall 4000000 Trucks' > "$N/faults"; start quit; verdict "$c" "$(asked 'Trucks.*bytes=4000000-'; says 'All files are here.'; is 6.2)" ;;
back) # the new version ends before it runs: the next start has the old one again, and it is offered only when somebody asks
	fresh 6.2 6.3; export PX_UPDATES_FAULT=6.3; start look.update.restart.quit; says 'version 6.3 ends by itself' > "$T/first"; start check.look.quit; unset PX_UPDATES_FAULT
	verdict "$c" "$(cat "$T/first"; says '6.2: all right' '6.2: offer 6.3'; is 6.2; grep -q '^6030099 6.3' "$T/run/update/failed" || echo 'it does not remember which version did not start')" ;;
spoiled) # one file changed, one is cut off, one is gone, and one of the player's own lies there: the check repairs the first three
	fresh 6.2 6.2; echo mine > "$T/run/mine.txt"; printf X | dd of="$T/run/baseset/ships.grf" bs=1 seek=5000000 conv=notrunc 2> /dev/null; truncate -s 100000 "$T/run/content_download/newgrf/4d490401-CZTR_Effects-1.0.0.tar"; rm "$T/run/docs/changes.txt"
	sed -i 's/^file [0-9]* \(.*Effects\)/&/' "$T/run/files.txt"; start check.restart.check.quit; verdict "$c" "$(says '6.2: all right'; is 6.2; grep -q mine "$T/run/mine.txt" || echo 'a file of the player is gone')" ;;
two) # another copy runs: nothing is changed, and later it is
	fresh 6.2 6.3; touch "$T/run/hold"; run look.update.restart.free.sleep.sleep.sleep.sleep.sleep.restart.quit 100 "(cd '$T/run'; PX_UPDATES_OUT= PX_UPDATES=hold.quit $PROGRAM -c '$T/run/other.cfg' -x -v null:until_exit -s null -m null > /dev/null 2>&1) & until [ -e '$T/run/running.lock' ]; do sleep .2; done; $(game)"; rm -f "$T/run/other.cfg"
	verdict "$c" "$(says '6.2: in use' 'does not start again' 'ends and starts again'; is 6.3)" ;;
locked) # the folder of the game cannot be written
	fresh 6.2 6.3; rm -rf "$T/cfg"; mkdir "$T/cfg"; run look.update.quit 100 "mount --bind '$T/run' '$T/run' && mount -o remount,bind,ro '$T/run' && cd '$T/run' && $PROGRAM -c '$T/cfg/openttd.cfg' -v null:until_exit -s null -m null -d misc=0,net=0$END"
	rm -rf "$T/cfg"; verdict "$c" "$(says '6.2: offer 6.3' '6.2: not writable'; is 6.2; grep -q $LIST "$N/log" && ! grep -q "$EXE.xz" "$N/log" || echo 'it fetches all the same')" ;;
forged) # the text about the newest version was signed by somebody else, or changed on the way
	fresh 6.2 6.3; n=$N/github/together-6.3/newest.txt; cp "$n" "$T/newest.keep"; sed -i 's/^version 6.3/version 6.4/' "$n"; start look.update.quit; cp "$T/newest.keep" "$n"; verdict "$c" "$(says '6.2: no answer'; is 6.2)" ;;
full) # there is no room on the disk: it says how much is missing, before it fetches
	fresh setup 6.2; run quit 100 "mount -t tmpfs -o size=600M x /mnt && cp -a '$T/run' /mnt/ && cd /mnt/run && $PROGRAM -c /mnt/run/openttd.cfg -v null:until_exit -s null -m null -d misc=0,net=0$END; cat /mnt/run/session.log"
	verdict "$c" "$(says 'The disk is full:'; [ -e "$N/log" ] && grep -q OpenGFX2 "$N/log" && echo 'it fetches all the same')" ;;
*) echo "no such case: $c"; wrong=$((wrong + 1)) ;;
esac; done
rm -rf "$T/run"; [ $wrong = 0 ] && echo "all $all cases are right" || { echo "$wrong of $all cases are WRONG"; exit 1; }
