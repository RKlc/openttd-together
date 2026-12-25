#!/usr/bin/env bash
# Starts the game that test-wine.sh installed, through its shortcut, with an old OpenTTD's rests in Documents, and looks at what it
# uses and writes. Then the same with its settings deleted.
set -uo pipefail
P=/opt/px; export WINEPREFIX=$P/pair/windows-i WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:98; C=$WINEPREFIX/drive_c; G=$C/Games/OpenTTD-PX; U=$(ls -d "$C"/users/*/ | grep -v Public | head -1); D="${U%/}/Documents/OpenTTD"
pgrep -f "[X]vfb :98" > /dev/null || { (setsid Xvfb :98 -screen 0 1280x800x24 > /dev/null 2>&1 &); sleep 1; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected $2, got $3"; bad=1; fi; }; bad=0
play() { wine start /unix "$(find "${U%/}/Desktop" -name 'OpenTTD Together.lnk')" > /dev/null 2>&1; sleep "${1:-25}"; import -window root -quality 88 "$P/shots/start-$2.jpg"; wine taskkill /im openttd-together.exe > /dev/null 2>&1; for i in $(seq 60); do pgrep -f "[o]penttd-together.exe" > /dev/null || break; sleep .5; done; sleep 1; wineserver -k; sleep 1; }      # the game writes its settings when it ends, so wait for that
rm -rf "$D"; mkdir -p "$D/newgrf" "$D/baseset"; cp "$P/dev/newgrf/CZTR_Bridges_roads.grf" "$D/newgrf/old.grf"; printf '[misc]\nlanguage = german.lng\n' > "$D/openttd.cfg"; find "$D" -type f -exec md5sum {} + | sort > /tmp/docs.before
play 30 title; ok "the settings lie beside the program" 1 "$(grep -c '^last_newgrf_count' "$G/openttd.cfg")"; ok "nothing in Documents was changed" "" "$(find "$D" -type f -exec md5sum {} + | sort | diff - /tmp/docs.before)"
ok "the set is listed as always on, with its fingerprint" "$(tr -d '\r' < "$P/package/PX-Together/files/openttd.cfg" | tail -1 | sed 's/ *$//')" "$(tr -d '\r' < "$G/openttd.cfg" | sed -n '/^\[newgrf-static\]/,/^\[/p' | grep 4F324101 | sed 's/ *$//')"
cp "$G/openttd.cfg" /tmp/written.cfg; mv "$G/openttd.cfg" /tmp/away.cfg; play 25 nocfg; ok "without its settings it makes new ones there" yes "$([ -f "$G/openttd.cfg" ] && echo yes || echo no)"; ok "  and nothing in Documents was changed" "" "$(find "$D" -type f -exec md5sum {} + | sort | diff - /tmp/docs.before)"; mv /tmp/away.cfg "$G/openttd.cfg"
# the start file, for those without an icon: from another folder, as somebody would call it from a command line
play2() { (cd "$C"; wine cmd /c 'C:\Games\OpenTTD-PX\START.cmd' > /dev/null 2>&1); sleep 25; import -window root -quality 88 "$P/shots/start-cmd.jpg"; ok "START.cmd starts the game" yes "$(pgrep -f "[o]penttd-together.exe -X -c" > /dev/null && echo yes)"; wine taskkill /im openttd-together.exe > /dev/null 2>&1; for i in $(seq 60); do pgrep -f "[o]penttd-together.exe" > /dev/null || break; sleep .5; done; sleep 1; wineserver -k; sleep 1; }
play2; ok "  nothing in Documents was changed" "" "$(find "$D" -type f -exec md5sum {} + | sort | diff - /tmp/docs.before)"
# the installer over a game that was played: its own settings file stays exactly as the game wrote it
m=$(md5sum < "$G/openttd.cfg"); WINEDLLOVERRIDES="mshtml=" script -qec "timeout 200 wine $P/pwsh-win/pwsh.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File C:\\\\pack\\\\files\\\\install.ps1 -Folder C:\\\\Games\\\\OpenTTD-PX -Answer y" /dev/null < /dev/null > /tmp/again.txt; ok "the installer leaves the settings the game wrote alone" "$m" "$(md5sum < "$G/openttd.cfg")"; ok "  and says that all is right" 1 "$(grep -c "ALL $(tail -n +2 "$P/package/PX-Together/files/files.csv" | grep -c .) FILES ARE RIGHT" /tmp/again.txt)"
[ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"
