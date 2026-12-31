#!/usr/bin/env bash
# Tests the installer of /opt/px/package/PX-Together against the reference that make.py laid out.
# The packages come from a server of its own (mirror.py), because one run fetches 2.2 GB. Needs PowerShell in /opt/px/pwsh.
set -uo pipefail
P=/opt/px; T=$P/pair/test; REF=$P/package/reference; HOW=/tmp/mirror-how; N=$P/pair/pack; bad=0
rm -rf "$T" "$HOW" "$N"; mkdir -p "$HOW" "$P/pair"; cp -r $P/package/PX-Together/files "$N"
sed -i -E 's#https?://[^,"]*/([^/,"]+)#http://127.0.0.1:8099/\1#' "$N/sources.csv"
python3 "$(dirname "$0")/mirror.py" "$HOW" & M=$!; trap 'kill $M 2>/dev/null' EXIT; sleep 1
here=$(cd "$(dirname "$0")" && pwd); run() { "$P/pwsh/pwsh" -NoLogo -NoProfile -File "$N/install.ps1" -Folder "$T" -NoShortcut "$@" > /tmp/inst.txt 2>&1; }
same() { diff -rq "$T" "$REF" | grep -v ': openttd.cfg$\|Only in .*_download\|: together.txt$' ; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected $2, got $3"; sed 's/\x1b\[[0-9;?]*[a-zA-Z]//g; s/.*\r//' /tmp/inst.txt | grep -v '^ *$\|^#' | tail -8; bad=1; fi; }
oldlang() { rm -rf "$T"/lang/*/ "$T/START.cmd"; unzip -q -o -j $P/downloads/openttd-pxp-2612.1-p4-windows-win64.zip '*/lang/*.lng' -d "$T/lang"; }      # the languages of every version before 5: those of the published program
before6() { rm -f "$T"/baseset/{headquarters.grf,ships.grf,trees.grf,cargo_icons.grf,zoning_squares.grf,painted_faces.dat,OpenTTD-ClearMono.ttf}; }      # the files that came with version 6
s=$(date +%s)
room() { # not enough room on the drive
  sudo mkdir -p /mnt/small; sudo mount -t tmpfs -o size=300M tmpfs /mnt/small; sudo chmod 777 /mnt/small
  "$P/pwsh/pwsh" -NoLogo -NoProfile -File "$N/install.ps1" -Folder /mnt/small/x -NoShortcut > /tmp/inst.txt 2>&1; ok "too little room: it stops before fetching" 1 $?; ok "  and says so" 1 "$(grep -c 'Not enough room' /tmp/inst.txt)"; sudo umount /mnt/small
}
[ "${1:-}" = room ] && { room; exit $bad; }
# stopped again and again in the middle, then left to finish
for i in 1 2 3 4 5 6; do "$P/pwsh/pwsh" -NoLogo -NoProfile -File "$N/install.ps1" -Folder "$T" -NoShortcut > /dev/null 2>&1 & p=$!; sleep $((1 + RANDOM % 4)); kill -9 $p; pkill -9 -f "output $T/_download"; wait $p 2>/dev/null; done
half=$(find "$T" -type f | wc -l); run; ok "stopped six times ($half files by then), then finished" 0 $?; ok "  the result is the reference" "" "$(same)"
mkdir -p "$T/_download"; head -c 100000 /dev/zero > "$T/_download/stopped.tar"; run; ok "a second run" 0 $?; ok "  what an interrupted run has left is gone" no "$([ -e "$T/_download" ] && echo yes || echo no)"; ok "  fetches nothing" 1 "$(grep -c 'Nothing to fetch' /tmp/inst.txt)"
echo "mine" >> "$T/openttd.cfg"; before=$(md5sum < "$T/openttd.cfg")
# files damaged, missing, cut off
printf 'X' | dd of="$T/content_download/newgrf/4d490104-CZTR_Rails-2.2.4.tar" bs=1 seek=5000000 conv=notrunc 2>/dev/null; rm "$T"/lang/*/english.lng; truncate -s 1000 "$T/openttd-together.exe"; rm "$T"/content_download/baseset/*/careless*; touch "$T/newgrf/CZTR_Bridges_roads.grf.new"
run -CheckOnly; ok "a check finds four wrong files" 1 $?; ok "  and names them" 4 "$(grep -c 'missing or different' /tmp/inst.txt)"
run; ok "a run repairs them" 0 $?; ok "  the result is the reference" "" "$(same | grep -v 'grf.new')"; ok "  the settings stay" "$before" "$(md5sum < "$T/openttd.cfg")"; rm -f "$T/newgrf/CZTR_Bridges_roads.grf.new"
# over package 1, played with: the game's own way of writing the settings, saved games, a set of the player's own
old=$P/package/old-1; cp "$T/openttd.cfg" /tmp/keep.cfg; cp "$old/files/openttd-repaired.exe" "$T/"; rm "$T/openttd-together.exe" "$T/newgrf/Airport_Parts.grf" "$T"/baseset/{toolbar_icons.grf,loading_screen.dat} "$T"/baseset/OpenTTD-{Menu,Clear}* "$T"/{SEND-LOG.cmd,send-log.ps1}; mkdir -p "$T/save"; oldlang; before6; echo town > "$T/save/ours.sav"
{ sed 's/\r$//' "$old/files/openttd.cfg"; printf '\n[newgrf-static]\n\n[company]\nengine_renew = true\n'; } > "$T/openttd.cfg"; cp "$T/openttd.cfg" /tmp/first.cfg
rm -f "$T/together.txt"; run -Answer N; ok "over package 1" 0 $?; ok "  it asks about the settings" 1 "$(grep -c "Enter to take the new value" /tmp/inst.txt)"; ok "  nothing comes from the internet" 1 "$(grep -c 'Nothing to fetch from the internet' /tmp/inst.txt)"; ok "  the result is the reference" "" "$(same | grep -v ': save$\|openttd.cfg.before')"
ok "  the settings got one line and lost none" "> $(tr -d '\r' < "$N/openttd.cfg" | tail -1)" "$(diff /tmp/first.cfg <(tr -d '\r' < "$T/openttd.cfg") | grep '^[<>]')"; ok "  the saved game is there" town "$(cat "$T/save/ours.sav")"; m=$(md5sum < "$T/openttd.cfg"); run; ok "  it does not ask again" 0 "$(grep -c "Enter to take the new value" /tmp/inst.txt)"; ok "  a second time the settings stay" "$m" "$(md5sum < "$T/openttd.cfg")"
sed -i -E 's/4F324101\|[0-9a-f]{32}/4F324101|00000000000000000000000000000000/' "$T/openttd.cfg"; run; ok "  a line of another version of our set is replaced" "$m" "$(md5sum < "$T/openttd.cfg")"
sed '/newgrf-static/,$d' /tmp/first.cfg > "$T/openttd.cfg"; run; ok "  settings without that section get it" 1 "$(grep -c '^4F324101|.*|Airport_Parts.grf = ' "$T/openttd.cfg")"; rm -rf "$T/save" "$T/openttd.cfg.before"; cp /tmp/keep.cfg "$T/openttd.cfg"
# over package 2, played with: only files of ours are new; the settings are asked about
old=$P/package/old-2; cp "$old/files/openttd-repaired.exe" "$T/"; cp "$P/package/old-bridges.grf" "$T/newgrf/CZTR_Bridges_roads.grf"; rm "$T/openttd-together.exe" "$T"/baseset/{toolbar_icons.grf,loading_screen.dat} "$T"/baseset/OpenTTD-{Menu,Clear}* "$T"/{SEND-LOG.cmd,send-log.ps1}; mkdir -p "$T/save"; oldlang; before6; echo town > "$T/save/ours.sav"
{ sed 's/\r$//' "$old/files/openttd.cfg"; printf '\n[gui]\nbigger_main_toolbar = true\n\n[company]\nengine_renew = true\n'; } > "$T/openttd.cfg"; cp "$T/openttd.cfg" /tmp/second.cfg; rm -f "$T/together.txt"
three() { diff <(tr -d '\r' < "$1") <(tr -d '\r' < "$T/openttd.cfg") | grep '^[<>]' | grep -v '^> *$' | tr '\n' ' '; }
run -Answer ''; ok "over package 2" 0 $?; ok "  nothing comes from the internet" 1 "$(grep -c 'Nothing to fetch from the internet' /tmp/inst.txt)"; ok "  only our own files are laid down: bridges, the pictures of version 6, icons, the loading screen, letters, the tool for logs, languages, the start file, program" 20 "$(grep -c '\[[0-9]*/20\]' /tmp/inst.txt)"; ok "  the program with the old name is gone" no "$([ -e "$T/openttd-repaired.exe" ] && echo yes || echo no)"
ok "  the result is the reference" "" "$(same | grep -v ': save$')"; ok "  music, rain, road layouts and depots are changed, nothing else" "< rain = true > rain = false > town_layout = 4 > drive_through_train_depot = true > [music] > playing = false " "$(three /tmp/second.cfg)"; ok "  the saved game is there" town "$(cat "$T/save/ours.sav")"
[ -f "$here/written.cfg" ] && { cp "$here/written.cfg" "$T/openttd.cfg"; rm -f "$T/together.txt"; run -Answer ''; ok "in a settings file the game has written" "< rain = true > rain = false < town_layout = 0 > town_layout = 4 < drive_through_train_depot = false > drive_through_train_depot = true < playing = true > playing = false " "$(three "$here/written.cfg")"
  sed -i 's/^rain = false/rain = true/' "$T/openttd.cfg"; rm -f "$T/together.txt"; m=$(md5sum < "$T/openttd.cfg"); run -Answer n; ok "  with N not a letter changes" "$m" "$(md5sum < "$T/openttd.cfg")"; ok "  and only the rain was asked about" "1 0" "$(grep -c 'The rain is off' /tmp/inst.txt) $(grep -c 'The music is off' /tmp/inst.txt)"; }
# who has answered in an earlier version is asked only about what came since
[ -f "$here/written.cfg" ] && { cp "$here/written.cfg" "$T/openttd.cfg"; printf 'OpenTTD Together 5.2\r\nThe question about music, rain and road layouts has been answered.\r\n' > "$T/together.txt"; run -Answer ''; ok "after version 5.2 only the depots are asked about" "1 0" "$(grep -c 'two depots that stand back to back' /tmp/inst.txt) $(grep -c 'The rain is off' /tmp/inst.txt)"
  ok "  and changed" "< drive_through_train_depot = false > drive_through_train_depot = true " "$(three "$here/written.cfg")"; run; ok "  and not asked again" 0 "$(grep -c "Enter to take the new value" /tmp/inst.txt)"; }
rm -rf "$T/save"; cp /tmp/keep.cfg "$T/openttd.cfg"
# over package 4.1, played with: icons, the letters of the windows, and the program are new; nothing is asked
old=$P/package/old-4.1/files; cp "$(find "$old" -name openttd-together.exe)" "$T/"; cp "$(find "$old" -name toolbar_icons.grf)" "$T/baseset/"; rm "$T"/baseset/OpenTTD-Clear* "$T/baseset/loading_screen.dat" "$T"/{SEND-LOG.cmd,send-log.ps1}; mkdir -p "$T/save"; oldlang; before6; echo town > "$T/save/ours.sav"; m=$(md5sum < "$T/openttd.cfg")
run; ok "over package 4.1" 0 $?; ok "  nothing comes from the internet" 1 "$(grep -c 'Nothing to fetch from the internet' /tmp/inst.txt)"; ok "  only what is new is laid down: the pictures of version 6, icons, the loading screen, letters, the tool for logs, languages, the start file, program" 17 "$(grep -c '\[[0-9]*/17\]' /tmp/inst.txt)"; ok "  the result is the reference" "" "$(same | grep -v ': save$')"
ok "  not a letter of the settings changes" "$m" "$(md5sum < "$T/openttd.cfg")"; ok "  the saved game is there" town "$(cat "$T/save/ours.sav")"; rm -rf "$T/save"
# over the packages 5, 5.1 and 5.2, stopped at many moments: each time the program that is there has its languages beside it, so the game starts. Its icons and letters come with it in the same step.
new=$(sha256sum < "$REF/openttd-together.exe")
played() { rm -rf "$T"/lang "$T"/START.cmd "$T/baseset/loading_screen.dat"; before6; mkdir -p "$T/lang$sub"; unzip -q -o -j "$old/modules/languages/languages.zip" -d "$T/lang$sub"; cp "$old/modules/program/openttd-together.exe" "$T/"; cp "$old"/modules/ribbon/OpenTTD-*.ttf "$old/modules/ribbon/toolbar_icons.grf" "$T/baseset/"
  cp "$old"/modules/send-log/{SEND-LOG.cmd,send-log.ps1} "$T/"; [ ! -d "$old/modules/start" ] || cp "$old/modules/start/START.cmd" "$T/"; }
stops() { "$P/pwsh/pwsh" -NoLogo -NoProfile -File "$N/install.ps1" -Folder "$T" -NoShortcut > /dev/null 2>&1 & local p=$!; sleep "$1"; kill -9 $p 2> /dev/null; wait $p 2> /dev/null; t=$((t + 1)); if [ ! -f "$T/openttd-together.exe" ]; then w=$((w + 1)); echo "      after $1 s there is no program"; return; fi
  if [ "$(sha256sum < "$T/openttd-together.exe")" = "$new" ]; then u=$((u + 1)); diff -rq "$T/lang/$(ls "$REF/lang")" "$REF/lang/$(ls "$REF/lang")" > /dev/null || { w=$((w + 1)); echo "      after $1 s the new program lacks languages"; }; else [ "$(ls "$T/lang$sub"/*.lng | wc -l)" = 66 ] || { w=$((w + 1)); echo "      after $1 s the old program lacks languages"; }; cmp -s "$T/baseset/toolbar_icons.grf" "$old/modules/ribbon/toolbar_icons.grf" || { w=$((w + 1)); echo "      after $1 s the old program has the new icons"; }; fi; }
for v in 5 5.1 5.2; do old=$P/package/old-$v/files; sub=; [ $v = 5 ] || sub=/$v; u=0; w=0; t=0
  for d in .5 .6 .7 .8 .9 1 1.1 1.2 1.3 1.4 1.5 1.6 1.7 1.8 1.9 2 2.2 2.4 2.7 3 4 6; do played; stops $d; done; for d in .7 1 1.3 1.6; do stops $d; done
  ok "over package $v, stopped $t times ($u times the new program was there already): the game would have started each time" 0 $w; played; run; ok "  then finished" 0 $?; ok "  the result is the reference, without the languages of before" "" "$(same)"; ok "  nothing comes from the internet" 1 "$(grep -c 'Nothing to fetch from the internet' /tmp/inst.txt)"
done
# the source gives something else than the tested file
f=4d490401-CZTR_Effects-1.0.0.tar; rm "$T/content_download/newgrf/$f"; touch "$HOW/bad-$f.gz"
run; ok "another content at the source: it stops" 1 $?; ok "  and says so" 1 "$(grep -c 'Reason: the file has another content than the tested one' /tmp/inst.txt)"; ok "  and installs nothing of it" no "$([ -e "$T/content_download/newgrf/$f" ] && echo yes || echo no)"
rm "$HOW/bad-$f.gz"; run; ok "  right again: it finishes" 0 $?
# a connection that breaks, and a server that cannot go on in the middle
rm "$T/content_download/newgrf/$f"; touch "$HOW/cut-$f.gz"; run; ok "a broken connection" 0 $?
rm "$T/content_download/newgrf/$f"; touch "$HOW/cut-$f.gz" "$HOW/norange"; run; ok "a broken connection, and a server without ranges" 0 $?; rm "$HOW/norange"
ok "  the result is the reference" "" "$(same)"; ok "  nothing is left over" no "$([ -e "$T/_download" ] && echo yes || echo no)"
room
echo "$(( $(date +%s) - s )) s"; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
