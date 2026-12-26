#!/usr/bin/env bash
# Where the game goes: the installer's question, and moving a game that is there, in PowerShell for Windows under Wine with three drives.
# A small package of our own three files makes each case a matter of seconds; "full" at the end moves the whole game.   test-folder.sh [full]
# Runs after make.py. C:, D: and E: are folders of its own Windows environment.
set -uo pipefail
P=/opt/px; W=$P/pair/windows-d; export WINEPREFIX=$W WINEDEBUG=-all WINEDLLOVERRIDES="mshtml=" DISPLAY=:96 POWERSHELL_TELEMETRY_OPTOUT=1 POWERSHELL_UPDATECHECK=Off; bad=0; s0=$SECONDS
pgrep -f "[X]vfb :96" > /dev/null || { (setsid Xvfb :96 -screen 0 1280x800x24 > /dev/null 2>&1 &); sleep 1; }
[ -d "$W/drive_c" ] || { cp -r $P/win/prefix "$W"; }; D=$W/drive_d; E=$W/drive_e; C=$W/drive_c; rm -rf "$D" "$E" "$C/Games" "$C/pack"; mkdir -p "$D" "$E"; ln -sfn ../drive_d "$W/dosdevices/d:"; ln -sfn ../drive_e "$W/dosdevices/e:"; 
for d in d e; do wine reg add 'HKLM\Software\Wine\Drives' /v "$d:" /t REG_SZ /d hd /f > /dev/null 2>&1; done; wineserver -w
# Z: would be the whole machine, and the installer would find every other game that lies here. So there is no Z:, and PowerShell lies on C:
rm -f "$W/dosdevices/z:"; [ -d "$C/pwsh" ] || cp -al $P/pwsh-win "$C/pwsh"; cd "$C"
cp -r "$P/package/PX-Together" "$C/pack"; K=$C/pack/files; if [ "${1:-}" != full ]; then for f in sources files; do python3 - "$K/$f.csv" <<'Q'
import csv, sys
r = list(csv.DictReader(open(sys.argv[1], newline=""))); keep = [x for x in r if x.get("source", x.get("id")) in ("bridges", "icons", "program")]
w = csv.DictWriter(open(sys.argv[1], "w", newline=""), r[0].keys(), lineterminator="\r\n"); w.writeheader(); w.writerows(keep)
Q
done; fi
U=$(ls -d "$C"/users/*/ | grep -v Public | head -1); L="${U%/}/Desktop/OpenTTD Together.lnk"; rm -f "${L%/*}"/OpenTTD*.lnk
clean() { sed 's/\x1b\][^\x07]*\x07//g; s/\x1b\[[0-9;?]*[a-zA-Z]//g; s/\r/\n/g' | grep -v '^ *$'; }
inst() { script -qec "timeout ${T:-110} wine 'C:\pwsh\pwsh.exe' -NoLogo -NoProfile -ExecutionPolicy Bypass -Command \"& 'C:\\pack\\files\\install.ps1' $1; exit \\\$LASTEXITCODE\"" /dev/null < /dev/null | clean > /tmp/folder.txt; return ${PIPESTATUS[0]}; }
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected '$2', got '$3'"; tail -6 /tmp/folder.txt; bad=1; fi; }
has() { grep -c -- "$1" /tmp/folder.txt | sed 's/^[1-9][0-9]*$/yes/; s/^0$/no/'; }
link() { python3 - "$L" <<'Q'
import struct, sys                                     # what a shortcut holds: Microsoft's description MS-SHLLINK
b = open(sys.argv[1], "rb").read(); f, = struct.unpack_from("<I", b, 20); at = 76; path = ""
if f & 1: at += 2 + struct.unpack_from("<H", b, at)[0]
if f & 2: n, = struct.unpack_from("<I", b, at); o, = struct.unpack_from("<I", b, at + 16); path = b[at + o:b.index(0, at + o)].decode("cp1252"); at += n
args = ""
for bit in (4, 8, 16, 32, 64):
    if f & bit: n, = struct.unpack_from("<H", b, at); t = b[at + 2:at + 2 + 2 * n].decode("utf-16-le"); at += 2 + 2 * n; args = t if bit == 32 else args
print(path, args)
Q
}
right() { ok "$1" 0 $2; ok "  all files are right" yes "$(has 'FILES ARE RIGHT')"; }
played() { mkdir -p "$1/save/autosave" "$1/screenshot"; echo "town $2" > "$1/save/ours.sav"; echo auto > "$1/save/autosave/a [1].sav"; echo pic > "$1/screenshot/p.png"; printf '\n[gui]\nzoom = 2\n' >> "$1/openttd.cfg"; echo name > "$1/private.cfg"; }
sum() { # together.txt is the installer's own note that it has asked
  [ -d "$1" ] && (cd "$1" && find . -type f ! -name openttd.cfg.before ! -name together.txt -exec md5sum {} + | sort -k2 | md5sum); }
if [ "${1:-}" = full ]; then
  mkdir -p "$C/Games"; cp -al $P/package/reference "$C/Games/OpenTTD-PX"; cp "$K/openttd.cfg" "$C/Games/OpenTTD-PX/"; played "$C/Games/OpenTTD-PX" full; b=$(sum "$C/Games/OpenTTD-PX"); there() { find "$D/Spiele" -type f 2> /dev/null | wc -l; }
  for t in 30 110 190; do s=$SECONDS; (T=200 inst "-Answer 'D:\\Spiele\\Bahn','y'") & w=$!; while [ "$(there)" -lt $t ] && kill -0 $w 2> /dev/null; do sleep .1; done; wineserver -k; wait 2> /dev/null; ok "stopped after $((SECONDS - s)) s, $(there) files over there: the old place is complete" "$b" "$(sum "$C/Games/OpenTTD-PX")"; done      # by the number of files, not by the clock: a fast computer has moved everything in half a minute
  s=$SECONDS; T=400 inst "-Answer 'D:\\Spiele\\Bahn','y'"; right "then it goes on by itself, from C: to D:" $?; ok "  it says that a move was stopped" yes "$(has 'was stopped in the middle')"; echo "      $((SECONDS - s)) s"; ok "  every file came along" "$b" "$(sum "$D/Spiele/Bahn")"; ok "  nothing is left on C:" no "$([ -e "$C/Games/OpenTTD-PX" ] && echo yes || echo no)"; ok "  nothing was fetched" yes "$(has 'Nothing to fetch')"; grep "Code of" /tmp/folder.txt; rm -rf "$D"/* "$E"/* "$C/Games"; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad; fi
# a computer without the game
inst "-Answer '1','y'"; right "the first choice" $?; ok "  is D:, not the drive of Windows" yes "$([ -f "$D/Games/OpenTTD-Together/openttd-together.exe" ] && echo yes)"; ok "  C: got nothing" no "$([ -e "$C/Games" ] && echo yes || echo no)"; ok "  the shortcut leads there" 'D:\Games\OpenTTD-Together\openttd-together.exe -X -c "D:\Games\OpenTTD-Together\openttd.cfg"' "$(link)"
ok "  it says: a new installation" yes "$(has 'NEW INSTALLATION')"; grep -A9 "NEW INSTALLATION" /tmp/folder.txt | sed 's/^/      /'
# it stays, it moves, on the same drive and to another one
played "$D/Games/OpenTTD-Together" one; a=$(sum "$D/Games/OpenTTD-Together"); inst "-Answer '1'"; right "a game that is there stays" $?; ok "  as it was" "$a" "$(sum "$D/Games/OpenTTD-Together")"; ok "  it says: an update" yes "$(has 'This is an UPDATE')"; grep -A9 "This is an UPDATE" /tmp/folder.txt | sed 's/^/      /'
# an earlier package, moved by hand to a place nobody told the installer, the shortcut leading nowhere: found, updated, nothing else touched
rm "$D/Games/OpenTTD-Together/baseset/toolbar_icons.grf"; rm "$D/Games/OpenTTD-Together/openttd-together.exe"; cp $P/package/old-2/files/openttd-repaired.exe "$D/Games/OpenTTD-Together/"; mkdir -p "$E/Stuff/Trains"; mv "$D/Games/OpenTTD-Together" "$E/Stuff/Trains/my game"; mv "$L" "${L%/*}/OpenTTD PX.lnk"; inst "-Answer '1'"; right "package 2, moved by hand, without a shortcut that leads there" $?; ok "  the old shortcut is gone" no "$([ -e "${L%/*}/OpenTTD PX.lnk" ] && echo yes || echo no)"
ok "  it was found and named" yes "$(has 'version 2, saved games: 2')"; ok "  only the program and the icons were added" yes "$(has 'Only the other 2 are added')"; ok "  nothing was fetched from the internet" yes "$(has 'Nothing to fetch from the internet')"; ok "  the rest is as it was" "$a" "$(sum "$E/Stuff/Trains/my game")"; ok "  no second game was made" 1 "$(find "$C" "$D" "$E" -name openttd-together.exe -not -path '*/pack/*' | wc -l)"; ok "  the shortcut leads there now" 'E:\Stuff\Trains\my game\openttd-together.exe -X -c "E:\Stuff\Trains\my game\openttd.cfg"' "$(link)"
# the settings of an older package: asked after the place, and changed where the game goes to
F=$(mktemp -d); cp -r "$E/Stuff/Trains/my game" "$F/keep"; printf '[difficulty]\r\nrain = true\r\n[music]\r\nplaying = true\r\nmusic_vol = 50\r\n[economy]\r\ntown_layout = 0\r\n' > "$E/Stuff/Trains/my game/openttd.cfg"; rm -f "$E/Stuff/Trains/my game/together.txt"
inst "-Answer 'D:\\Spiele\\Bahn','y',''"; right "it moves and takes over the new settings" $?; ok "  music, rain, road layouts" "rain = false playing = false music_vol = 50 town_layout = 4" "$(tr -d '\r' < "$D/Spiele/Bahn/openttd.cfg" | grep '^rain\|^playing\|^music\|^town' | tr '\n' ' ' | sed 's/ $//')"; ok "  the place is asked first" yes "$(has 'Three things are set differently')"; rm -rf "$D/Spiele" "$E/Stuff/Trains"; mkdir -p "$E/Stuff/Trains"; cp -r "$F/keep" "$E/Stuff/Trains/my game"; rm -rf "$F"
# a folder with the name of an earlier version: it may get the new name, or keep its own; the program gets its new name either way
for n in 1 2; do rm -rf "$C/Games"; mkdir -p "$C/Games"; cp -r "$E/Stuff/Trains/my game" "$C/Games/OpenTTD-PX"; rm "$C/Games/OpenTTD-PX/openttd-together.exe"; cp $P/package/old-2/files/openttd-repaired.exe "$C/Games/OpenTTD-PX/"; mv "$E/Stuff" "$E/../away"
  mv "$L" "${L%/*}/OpenTTD-Together.lnk"; inst "-Answer '$n'"; right "a folder called OpenTTD-PX, answer $n" $?; ok "  the shortcut of version 5, with a dash, is gone" no "$([ -e "${L%/*}/OpenTTD-Together.lnk" ] && echo yes || echo no)"; [ $n = 1 ] && { to=OpenTTD-Together; gone=OpenTTD-PX; } || { to=OpenTTD-PX; gone=OpenTTD-Together; }; mv "$E/../away" "$E/Stuff"
  ok "  the game is in $to, with everything in it" "$a" "$(sum "$C/Games/$to")"; ok "  there is no $gone" no "$([ -e "$C/Games/$gone" ] && echo yes || echo no)"; ok "  the program has its new name only" "openttd-together.exe" "$(cd "$C/Games/$to" && ls *.exe | tr '\n' ' ' | sed 's/ $//')"; ok "  the shortcut follows" "C:\\Games\\$to\\openttd-together.exe -X -c \"C:\\Games\\$to\\openttd.cfg\"" "$(link)"; done; rm -rf "$C/Games"
# two of them: it asks which one
mkdir -p "$D/Games"; cp -r "$E/Stuff/Trains/my game" "$D/Games/OpenTTD-Together"; echo other > "$D/Games/OpenTTD-Together/save/ours.sav"; rm "$D/Games/OpenTTD-Together/baseset/toolbar_icons.grf"; inst "-Answer '1','1'"; right "two earlier installations, the first is meant: the one in the usual place" $?; ok "  it asked" yes "$(has 'There are 2 earlier installations')"; ok "  it is updated" yes "$([ -f "$D/Games/OpenTTD-Together/baseset/toolbar_icons.grf" ] && echo yes)"; ok "  the other is untouched" "$a" "$(sum "$E/Stuff/Trains/my game")"
b=$(sum "$D/Games/OpenTTD-Together"); rm "$E/Stuff/Trains/my game/baseset/toolbar_icons.grf"; rm -f "$L"; inst "-Answer '2','1'"; right "  now the second is meant" $?; ok "  it is updated" "$a" "$(sum "$E/Stuff/Trains/my game")"; ok "  the first is untouched" "$b" "$(sum "$D/Games/OpenTTD-Together")"
rm -rf "$D/Games/OpenTTD-Together"; mv "$E/Stuff/Trains/my game" "$D/Games/OpenTTD-Together"
inst "-Answer 'D:\\My Games [new]\\Bahn','y'"; right "it moves on the same drive, to a name with a space and brackets" $?; ok "  with everything in it" "$a" "$(sum "$D/My Games [new]/Bahn")"; ok "  the old folder is gone" no "$([ -e "$D/Games/OpenTTD-Together" ] && echo yes || echo no)"; ok "  the shortcut follows" 'D:\My Games [new]\Bahn\openttd-together.exe -X -c "D:\My Games [new]\Bahn\openttd.cfg"' "$(link)"
mkdir -p "$E/Games/Other"; echo x > "$E/Games/Other/other.txt"; inst "-Answer 'E:\\Games','n','E:\\Games','y'"; right "to a folder with other games in it, after saying no once" $?; ok "  it gets a folder of its own" "$a" "$(sum "$E/Games/OpenTTD-Together")"; ok "  the other game is untouched" x "$(cat "$E/Games/Other/other.txt")"; ok "  the old folder is gone" no "$([ -e "$D/My Games [new]/Bahn" ] && echo yes || echo no)"; ok "  nothing was fetched" yes "$(has 'Nothing to fetch')"
# stopped in the middle of the move, several times, at any moment
for i in 1 2 3; do (inst "-Answer 'D:\\Games\\OpenTTD-Together','y'") & sleep $((4 + i)); wineserver -k; wait 2> /dev/null; ok "stopped in the move: one of the two places is complete" yes "$([ "$(sum "$E/Games/OpenTTD-Together")" = "$a" ] || [ "$(cat "$D/Games/OpenTTD-Together/save/ours.sav" 2>/dev/null)" = "town one" ] && echo yes)"; done
inst "-Answer 'D:\\Games\\OpenTTD-Together','y'"; r=$?; right "then finished" $r; ok "  with everything in it" "$a" "$(sum "$D/Games/OpenTTD-Together")"; ok "  the old folder is gone" no "$([ -e "$E/Games/OpenTTD-Together" ] && echo yes || echo no)"
# stopped by hand at two exact moments. Half copied, and then somebody played on in the old place: the newer saved game is the one that counts
cp -r "$D/Games/OpenTTD-Together" "$E/half"; printf 'A game is being moved here.\r\nD:\\Games\\OpenTTD-Together\r\n' > "$E/half/moving-here.txt"; echo newer > "$D/Games/OpenTTD-Together/save/ours.sav"; rm "$E/half/openttd-together.exe"
inst "-Answer 'y'"; right "played on after the stop: the move goes on" $?; ok "  with the newer saved game" newer "$(cat "$E/half/save/ours.sav")"; ok "  the old folder is gone" no "$([ -e "$D/Games/OpenTTD-Together" ] && echo yes || echo no)"; ok "  no note is left" no "$([ -e "$E/half/moving-here.txt" ] && echo yes || echo no)"; echo "town one" > "$E/half/save/ours.sav"
# all copied, the old place half emptied
mkdir -p "$D/Games/OpenTTD-Together/save"; cp "$E/half/save/ours.sav" "$D/Games/OpenTTD-Together/save/"; printf 'A game is being moved here.\r\nD:\\Games\\OpenTTD-Together\r\n' > "$E/half/moving-here.txt"; inst "-Answer 'y'"; right "stopped while the old place was being emptied: it goes on" $?; ok "  the old folder is gone" no "$([ -e "$D/Games/OpenTTD-Together" ] && echo yes || echo no)"; ok "  everything is in the new one" "$a" "$(sum "$E/half")"
# the note stays, the old place is gone: an ordinary game
printf 'A game is being moved here.\r\nD:\\Games\\OpenTTD-Together\r\n' > "$E/half/moving-here.txt"; inst "-Answer 'D:\\Games\\OpenTTD-Together','y'"; right "a note whose old place is gone means nothing" $?; ok "  it moved, with everything in it" "$a" "$(sum "$D/Games/OpenTTD-Together")"
# another saved game of the same name lies in the new place
mkdir -p "$E/two/save"; echo "another town" > "$E/two/save/ours.sav"; echo x > "$E/two/moving-here.txt"; inst "-Answer 'E:\\two','y'"; right "to a place with another saved game of the same name" $?; ok "  that one is still there" "another town" "$(cat "$E/two/save/ours.sav")"; ok "  and ours too, in the old place" "town one" "$(cat "$D/Games/OpenTTD-Together/save/ours.sav")"; ok "  and it says so" yes "$(has 'stay in the old place')"
# answers that make no sense, or a bad place
rm -rf "$D/Games"; inst "-Answer 'abc','Q:\\x','99','C:\\Program Files\\Bahn','C:\\Windows\\x','C:\\pack','E:\\two\\in','E:\\','n','1'"; right "nine bad answers, then it stays" $?; for t in 'no full path' 'no drive Q:' 'no number 99' 'administrator may write into C:.Program Files' 'administrator may write into C:.windows' 'installer itself' 'must not lie in each other' 'to  E:.Games.OpenTTD.Together'; do ok "  $t" yes "$(grep -ci -- "$t" /tmp/folder.txt | sed 's/^[1-9][0-9]*$/yes/')"; done
rm -f "$L"; inst "-Answer 'E:\\two','y'"; right "without the shortcut, the folder typed again" $?; ok "  the shortcut is back" 'E:\two\openttd-together.exe -X -c "E:\two\openttd.cfg"' "$(link)"
# the question at the end: an icon on the desktop, or none
cp "$L" "${L%/*}/OpenTTD-Together.lnk"; cp "$L" "${L%/*}/OpenTTD PX.lnk"; inst "-Answer '1','n'"; right "no icon is wanted" $?; ok "  it was asked at the end" yes "$(has 'An icon .OpenTTD Together. on the desktop')"; ok "  there is none, nor one of an earlier version" 0 "$(ls "${L%/*}" | grep -c 'OpenTTD.*lnk')"; ok "  it names the start file" yes "$(has 'START.cmd in the folder of the game')"
inst "-Answer '1',''"; right "Enter means yes" $?; ok "  the icon is there" 'E:\two\openttd-together.exe -X -c "E:\two\openttd.cfg"' "$(link)"
echo "$((SECONDS - s0)) s"; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
