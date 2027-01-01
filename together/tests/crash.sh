#!/usr/bin/env bash
# A crash on purpose in the Windows installation of the package, and all that follows: a fault in a window does not end the game; the window after a crash; the report; the zip of SEND-LOG.cmd, without what is private; the line of
# the source that read-crash.sh finds in it; and the world of that moment, loaded again.
#   crash.sh         runs after make.py, two minutes, in an installation of its own, so a match may go on beside it; pictures for the eyes: /opt/px/shots/pair-crash-{fault,window,report,again}.png
set -uo pipefail
P=/opt/px; w=c; D=$P/pair/$w; bad=0; cd "$(dirname "$0")"; pair() { bash pair.sh "$@"; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected $2, got $3"; bad=1; fi; }
begin() { (setsid bash pair.sh start $w -X -c "Z:\\opt\\px\\pair\\$w\\openttd.cfg" "$@" > /tmp/crash-$w.out 2>&1 < /dev/null &); }
con() { pair do $w move 640 420 key grave wait .5 type "$1" key Return wait "${2:-1}"; }
lives() { WINEPREFIX=$P/pair/windows-$w pgrep -f "pair.$w.openttd-together.exe" > /dev/null && echo yes || echo no; }
WINEPREFIX=$P/pair/windows-$w wineserver -k 2>/dev/null; rm -rf "$D" /tmp/crash-zip; rm -f $P/shots/pair-crash-*; mkdir -p "$D" /tmp/crash-zip; cp -al $P/package/reference/. "$D/"; rm -f "$D/openttd.cfg"; cp $P/package/openttd.cfg $P/package/files.txt "$D/"
begin; for i in $(seq 60); do pair do $w shot button-$w.png; read -r x y <<< "$(python3 first-button.py $P/shots/pair-button-$w.png 1)"; [ "$y" -gt 0 ] && break; sleep 1; done; pair do $w click $x $y wait 2.5 click 640 582 wait 30      # New Game, Generate
# a player with a name and a password, neither of which may leave the computer
con "name Geheimnis"; pair do $w key grave; con "setting network.server_password streng-geheim"; pair do $w key grave wait .5
con "crash_on_purpose window" 1.5; pair do $w shot crash-fault.png key grave wait 1
ok "a fault in a window does not end the game" yes "$(lives)"; ok "  and it is in the log" 1 "$(grep -c 'FAULT IN THE INTERFACE, the game goes on: line [0-9]* of console_cmds.cpp' "$D/session.log")"
con "crash_on_purpose now" 14; pair do $w shot crash-window.png
ok "a report is there" 1 "$(ls "$D"/crash-*.log 2>/dev/null | wc -l)"; ok "  and the world of that moment" 1 "$(ls "$D"/crash-*.sav 2>/dev/null | wc -l)"
ok "  the report has the last events" 1 "$(grep -c 'The last events of the interface' "$D"/crash-*.log)"; pair do $w key alt+s wait 2 shot crash-report.png; WINEPREFIX=$P/pair/windows-$w wineserver -k; sleep 1
"$P/pwsh/pwsh" -NoLogo -NoProfile -File "$D/send-log.ps1" -To /tmp/crash-zip -Quiet > /tmp/crash-send.txt 2>&1; ok "SEND-LOG packs it" 0 $?; zip=$(ls /tmp/crash-zip/*.zip)
ok "  what is private stays: files" "" "$(unzip -Z1 "$zip" | grep -i 'private\|secret\|dmp')"; rm -rf /tmp/crash-zip/x; unzip -q "$zip" -d /tmp/crash-zip/x; ok "  what is private stays: the password in any file" "" "$(grep -rla 'streng-geheim' /tmp/crash-zip/x)"
bash read-crash.sh "$zip" > /tmp/crash-read.txt 2>&1; ok "the line of the source is found" 1 "$(grep -c 'ConCrashOnPurpose' /tmp/crash-read.txt | sed 's/^[1-9][0-9]*$/1/')"; sed -n '/^Crash reason/,/^== what the player/p' /tmp/crash-read.txt | cut -c1-170 | head -24
sav=$(basename "$(ls "$D"/crash-*.sav)"); begin -g "Z:\\opt\\px\\pair\\$w\\$sav"; sleep 25; pair do $w shot crash-again.png; ok "the world of that moment opens again" yes "$(lives)"; ok "  and nothing complains" 0 "$(grep -c 'message to the player' "$D/session.log")"
pair stop $w; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"
