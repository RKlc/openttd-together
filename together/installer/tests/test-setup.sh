#!/usr/bin/env bash
# Tries the setup file under Wine, in a Windows of its own with two drives, C: and D:. Nobody has to press anything: it runs silent, and each case says "right" or WRONG. The last line says it for all.
#   test-setup.sh <setup file> <finished game> <files-win64.txt> [case...]        <finished game> is reference/ of make.py. About six minutes; 1.5 GB of room below /opt/px/setup-try, or below TRY=
# What a player sees is another matter: look-setup.sh.
set -u; HERE=$(cd "$(dirname "$0")" && pwd); SETUP=$(readlink -f "$1") GAME=$(readlink -f "$2") LIST=$(readlink -f "$3"); shift 3; CASES=${*:-new letters beside drive root again before pattern moved several newer running pending gone stopped stopped-first remove kept along own away-6.1 away-6.2 away-7.0 away-running away-stopped away-full away-clash away-used away-lies away-link away-inside away-root}
T=${TRY:-/opt/px/setup-try}; mkdir -p "$T/d"; export LC_ALL=C.UTF-8 WINEPREFIX=$T/windows WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml="; D=$T/d; G=$D/Games/OpenTTD-Together; W='D:\Games\OpenTTD-Together'; all=0; wrong=0
KEY='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenTTD-Together'; EXE=openttd-together.exe; VERSION=$(sed -n 's/^version //p' "$LIST"); SERIAL=$(sed -n 's/^serial //p' "$LIST"); ALWAYS=$(sed -n '/newgrf-static/,$p' "$GAME/../openttd.cfg" | tr -d '\r' | sed -n '2s/ = .*//p')      # the set that is in every game
[ -d "$WINEPREFIX" ] || { wineboot -i > /dev/null 2>&1; wineserver -w; rm -f "$WINEPREFIX/dosdevices/d:"; ln -s "$D" "$WINEPREFIX/dosdevices/d:"; rm -f "$WINEPREFIX/dosdevices/z:"; wine reg add 'HKLM\Software\Wine\Drives' /v d: /d hd /f > /dev/null 2>&1; wineserver -w; }
USER_=$(ls -d "$WINEPREFIX"/drive_c/users/*/ | grep -v Public | head -1); DESK=${USER_}Desktop; MENU="${USER_}AppData/Roaming/Microsoft/Windows/Start Menu/Programs"; cp -u "$SETUP" "$D/setup.exe"

clean() { wineserver -k 2> /dev/null; rm -rf "$D/Games" "$D/Stuff" "$D/OpenTTD-Together" "$D/Hry"*; find "$USER_" -name '*OpenTTD*.lnk' -delete; wine reg delete "$KEY" /f > /dev/null 2>&1; wine reg delete 'HKCU\Software\Classes\Local Settings\Software\Microsoft\Windows\Shell\MuiCache' /f > /dev/null 2>&1; wineserver -w; }
setup() { (cd "$D" && timeout -s KILL 100 wine setup.exe /S "$@" > /dev/null 2>&1; echo $? > "$T/code"); wineserver -w; }                    # its last parameter may be /D=<folder>
code() { [ "$(cat "$T/code")" = "$1" ] || echo "it ends with $(cat "$T/code") and not with $1"; }
LATER=$(sed -n 's/^LATER = re.compile(r"\([^"]*\)").*/\1/p' "$HERE/../setup/make-setup.py"); [ -n "$LATER" ] || { echo "make-setup.py does not say what the game fetches later"; exit 1; }
ours() { awk '$1 == "part" { n++; ours[n] = index($5, "/openttd-together/") > 0 } ($1 == "file" || $1 == "run") && ours[$4] { sub(/^[^ ]+ [^ ]+ [^ ]+ [^ ]+ /, ""); print }' "$LIST" | grep -v -P "^$LATER"; }                    # what the setup file brings
whole() { ours | while IFS= read -r f; do cmp -s "$GAME/$f" "$1/$f" || echo "another $f"; done | head -5; cmp -s "$LIST" "$1/files.txt" || echo "another files.txt"; }                    # everything that the setup brings is there
only() { (cd "$1" && find . -type f | sed 's|^\./||' | grep -v -x -E 'files\.txt|openttd\.cfg|together\.txt|remove-the-game\.exe|update/check|save/.*|mine/.*|mine\.txt|content_download/.*|baseset/OpenGFX2_HighDef.*' | sort) > "$T/there"; ours | sort | comm -13 - "$T/there" | sed 's/^/too much: /' | head -5; }
value() { python3 - "$WINEPREFIX/user.reg" "$1" <<'PY'
import re, sys                                  # read from the file, because "reg query" prints no letters that are not English
here = False
for line in open(sys.argv[1], encoding="utf-8", errors="replace"):
    if line.startswith("["): here = "Uninstall\\\\OpenTTD-Together]" in line
    elif here and line.startswith('"%s"="' % sys.argv[2]): print(re.sub(r"\\(x[0-9a-f]{1,4}|.)", lambda m: chr(int(m[1][1:], 16)) if len(m[1]) > 1 else m[1], line.rstrip("\n")[len(sys.argv[2]) + 4:-1]))
PY
}
listed() { [ "$(value InstallLocation)" = "$1" ] || echo "Windows says that it lies in $(value InstallLocation)"; [ "$(value DisplayVersion)" = "$VERSION" ] || echo "Windows says that it is version $(value DisplayVersion)"; }
link() { python3 - "$1" "$2" <<'PY'
import struct, sys
b = open(sys.argv[1], "rb").read(); flags = struct.unpack_from("<I", b, 20)[0]; at = 76
if flags & 1: at += 2 + struct.unpack_from("<H", b, at)[0]
if flags & 2: at += struct.unpack_from("<I", b, at)[0]
said = []
for bit in (4, 8, 16, 32, 64):
    if flags & bit: n = struct.unpack_from("<H", b, at)[0]; said.append(b[at + 2:at + 2 + 2 * n].decode("utf-16-le").rstrip("\0")); at += 2 + 2 * n
    else: said.append("")
want = '-X -c "%s\\openttd.cfg"' % sys.argv[2]
if said[3] != want: print("the shortcut starts it with", said[3])
if said[2] != sys.argv[2]: print("the shortcut starts it in", said[2])
if not all(p.encode("utf-16-le") in b for p in sys.argv[2].split("\\")[1:] + ["openttd-together.exe"]): print("the shortcut leads elsewhere")
PY
}
older() { # a game of an earlier version in a folder: ours without a list, with old languages, settings and two saved games
	mkdir -p "$1/save/autosave" "$1/lang/5.8" "$1/lang/6"; ours | grep -v '^lang/' | while IFS= read -r f; do mkdir -p "$1/$(dirname "$f")"; head -c 1000 "$GAME/$f" > "$1/$f"; done; cp "$GAME/$EXE" "$1/"; echo x | tee "$1/lang/5.8/english.lng" "$1/lang/6/english.lng" "$1/lang/mine.txt" "$1/lang/german.lng" "$1/openttd-repaired.exe" "$1/save/one.sav" "$1/save/autosave/two.sav" > /dev/null
	mkdir -p "$1/content_download/newgrf"; echo set > "$1/content_download/newgrf/set.tar"; echo gfx > "$1/baseset/OpenGFX2_HighDef-20261202-main-ge51dbe9556.tar"
	printf 'OpenTTD Together 6\r\nanswered\r\n' > "$1/together.txt"; printf '[misc]\nplayer = \xc5\xa0tefan \x81\x8d\n\n[economy]\ninflation = false\ntown_layout = %s\nallow_town_roads = true\n\n[other]\ntown_layout = 4\n\n[newgrf-static]\n%s = \n\n[bans]\n1.2.3.4\n' "${2:-4}" "$ALWAYS" > "$1/openttd.cfg"; cp "$1/openttd.cfg" "$T/before.cfg"; }
# A whole game of a version in D:\Games\OpenTTD-Together, with all that a player can have put there. Its files are as large as its list says, and empty. In: the version. 6.1 had no list of its own.
other() {
	local l=$HERE/../../release/versions/$1.txt; [ -e "$l" ] || l=$HERE/../setup/before-6.2.txt
	mkdir -p "$G"; python3 - "$G" "$l" <<'PY'
import os, sys
for x in (line.split(" ", 4) for line in open(sys.argv[2], encoding="utf-8").read().splitlines()):
    if x[0] in ("file", "run"): path = os.path.join(sys.argv[1], x[4]); os.makedirs(os.path.dirname(path), exist_ok=True); open(path, "wb").truncate(int(x[1]))
PY
	[ "$1" = 6.1 ] && rm -f "$G/openttd-repaired.exe" || cp "$l" "$G/files.txt"; dd if="${OLD:-$T/old.exe}" of="$G/$EXE" bs=1M conv=notrunc,nocreat status=none; truncate -s "$(awk -v e=$EXE '$5 == e { n = $2 } END { print n }' "$l")" "$G/$EXE"
	echo x | tee "$G/running.lock" "$G/remove-the-game.exe" "$G/together.txt" > /dev/null; mkdir -p "$G/save/autosave" "$G/recording" "$G/screenshot" "$G/scenario/heightmap" "$G/blueprint" "$G/orderlist" "$G/content_download/newgrf" "$G/scripts" "$G/my things/deep er" "$G/update/parts"
	(cd "$G" && for f in save/one.sav save/autosave/two.sav "save/Šťastný vláčik (č. 1).sav" save/no-end recording/steps.log screenshot/a.png scenario/land.scn blueprint/station.txt orderlist/mine.txt content_download/newgrf/my-set.tar baseset/mine.grf scripts/autoexec.scr "my things/deep er/žaba.txt" notes.txt session.log hs.dat; do echo "mine: $f" > "$f"; done; head -c 3000000 /dev/urandom > save/large.sav; chmod a-w save/one.sav; touch -d 2026-05-06T07:08:09 save/large.sav
	for f in private secrets favs hotkeys windows; do echo "[$f]" > $f.cfg; done; printf '[misc]\r\nplayer = \xc5\xa0tefan\r\nsmall_font = "D:\\Games\\OpenTTD-Together\\baseset\\a \xc5\xa1.ttf"\r\nlarge_font = d:/games/openttd-together/baseset/b.ttf\r\nelse = D:\\Games\\OpenTTD-Together-old\\x\r\n\r\n[economy]\r\ntown_layout = 4\r\n\r\n[newgrf-static]\r\n%s = \r\n' "$ALWAYS" > openttd.cfg); players > "$T/players"; }
players() { (cd "${1:-$G}" && find . -type f ! -path './update/*' ! -name "${2:-openttd.cfg}" -size -2930k -print0 | sort -z | xargs -0 md5sum | grep -v -F -f <(names) | cut -c1-32,35- | grep -v -x '[0-9a-f]*\./\(running.lock\|remove-the-game.exe\|files.txt\)'); }        # the files there that no list names
names() { sed -n 's/^\(file\|run\) [^ ]* [^ ]* [^ ]* /.\//p' "$HERE/../setup/before-6.2.txt" "$HERE"/../../release/versions/*.txt | grep -v '^./game$' | sort -u; }
has() { # in the folder lies everything of the player that the other game had: their files, the settings if there is a second word
	while IFS= read -r l; do f=${l:32}; case $f in ./together.txt) continue ;; ./*.cfg) [ -n "${2:-}" ] || continue ;; esac; [ "$([ -e "$1/$f" ] && md5sum < "$1/$f" | cut -c1-32)" = "${l:0:32}" ] || echo "not taken along: $f"; done < "$T/players"; [ -e "$1/taking-along.tmp" ] && echo 'half a file is left'; [ -e "$1/other-game.txt" ] && echo 'the note is left'; }
same() { players | diff "$T/players" - | sed 's/^/of the player, in the other game: /'; }                    # the other game still has every file of the player
left() { (cd "$G" && find . -type f | sed 's|^\./||' | grep -x -F -f <(names | sed 's|^\./||') | head -5 | sed 's/^/it is still there: /'; for f in files.txt running.lock remove-the-game.exe lang docs; do [ -e "$f" ] && echo "it is still there: $f"; done); }
refused() { [ "$(iconv -f utf-16le -t utf-8 "$1/other-game.txt" 2> /dev/null | tr -d '\r' | sed -n 2p)" = refused ] || echo 'nothing says that the other game was to stay'; }                    # the next setup file offers to go on, but not by itself
taken() { # the graphics that this version and the other game have in common lie in the new folder, and nothing else of what the game fetches by itself. In: the folder, the list of the other game, and "sizes" if it had none, for then only the sizes count
	ours > "$T/ours"; python3 - "$LIST" "$2" "$1" "$T/ours" "${3:-}" <<'PY' || echo 'what was taken over could not be looked at'
import os, sys
def read(path): return {x[4]: (int(x[1]), x[2][:0 if sys.argv[5] else 64]) for x in (line.split(" ", 4) for line in open(path, encoding="utf-8").read().splitlines()) if x[0] in ("file", "run")}
new, old, brought = read(sys.argv[1]), read(sys.argv[2]), set(open(sys.argv[4], encoding="utf-8").read().splitlines()); later = {path: what for path, what in new.items() if path not in brought}
size = lambda path: os.path.getsize(path) if os.path.isfile(path) else -1
both, there = {path for path, what in later.items() if old.get(path) == what}, {path for path, what in later.items() if size(os.path.join(sys.argv[3], path)) == what[0]}
if len(both) < 5: print("the two versions have hardly any graphics in common")
for path in sorted(both - there)[:5]: print("not taken over:", path)
for path in sorted(there - both)[:5]: print("it is there, and the game should fetch it:", path)
PY
	[ -e "$1/update/check" ] || echo 'the game will not compare what was taken over'; }
L70=$HERE/../../release/versions/7.0.txt L62=$HERE/../../release/versions/6.2.txt L61=$HERE/../setup/before-6.2.txt
settled() { # the settings of the other game are those of this one, with paths that lead here. In: the folder, and the same as Windows writes it
	python3 - "$G/openttd.cfg" "$1/openttd.cfg" "$2" <<'PY'
import re, sys
old, new = open(sys.argv[1], "rb").read().decode(), open(sys.argv[2], "rb").read().decode(); to = sys.argv[3]
for a, b in (("D:\\Games\\OpenTTD-Together\\", to + "\\"), ("d:/games/openttd-together/", to.replace("\\", "/") + "/")): assert old.count(a) == 1; old = old.replace(a, b)
if old != new: print("the settings are others:", [x for x in zip(old.splitlines(), new.splitlines()) if x[0] != x[1]][:3], len(old), len(new))
PY
}
bytes() { cmp -l "$T/before.cfg" "$1/openttd.cfg" | wc -l; }
verdict() { all=$((all + 1)); if [ -z "$2" ]; then echo "$1: right, $((SECONDS - s)) s"; else wrong=$((wrong + 1)); echo "$1: WRONG"; sed 's/^/    /' <<< "$2"; fi; }

for c in $CASES; do s=$SECONDS; clean; case $c in
new) # nothing is here: the files, the settings for the first start, the shortcuts, and what Windows knows about it
	setup "/D=$W"; verdict "$c" "$(code 0; whole "$G"; only "$G"; listed "$W"; cmp "$GAME/../openttd.cfg" "$G/openttd.cfg"; link "$DESK/OpenTTD Together.lnk" "$W"; link "$MENU/OpenTTD Together.lnk" "$W"; [ -e "$G/update" ] && echo 'it wants to compare all files, which the game does by itself here'; head -1 "$G/together.txt" | grep -q "^OpenTTD Together $VERSION" || echo 'it does not remember for which version it has asked')" ;;
letters) # a folder with spaces and with letters that are not English
	F='D:\Hry a vláčiky\Ťažké vlaky'; setup /D=$F; verdict "$c" "$(code 0; whole "$D/Hry a vláčiky/Ťažké vlaky"; listed "$F"; link "$DESK/OpenTTD Together.lnk" "$F")" ;;
beside) # other things lie in the folder: the game gets one of its own in it, nothing of it lies between them, and the next time it is found there
	mkdir -p "$D/Stuff/things"; echo x > "$D/Stuff/things/x"; setup '/D=D:\Stuff'; verdict "$c" "$(code 0; whole "$D/Stuff/OpenTTD-Together"; listed 'D:\Stuff\OpenTTD-Together'; ls "$D/Stuff" | grep -v -x 'things\|OpenTTD-Together' | sed 's/^/beside it: /'; sed -i "s/^serial .*/serial $((SERIAL + 100))/" "$D/Stuff/OpenTTD-Together/files.txt"; setup '/D=D:\Stuff'; code 3)" ;;
drive) # a whole drive is no folder for a game, because removing it would take other things along: it gets one of its own there
	ls "$D" > "$T/drive"; setup '/D=D:\'; verdict "$c" "$(code 0; whole "$D/OpenTTD-Together"; listed 'D:\OpenTTD-Together'; ls "$D" | grep -v -x OpenTTD-Together | diff "$T/drive" -)" ;;
root) # an earlier package let somebody put the game right on a drive: it is updated there. When it is removed, what lies beside it stays
	older "$D"; mkdir -p "$D/update"; echo x | tee "$D/mine.txt" "$D/update/mine.txt" > /dev/null; setup '/D=D:\'; a=$(code 0; whole "$D"; listed 'D:\'; [ "$(bytes "$D")" = 1 ] || echo "$(bytes "$D") bytes of the settings are others"; [ -e "$D/update/check" ] || echo 'the game is not told to compare its files'; [ -e "$G" ] && echo 'a second game was laid down')
	(cd "$D" && wine ./remove-the-game.exe /S > /dev/null 2>&1); wineserver -w; for _ in $(seq 40); do [ -e "$D/remove-the-game.exe" ] || break; sleep .25; done; sleep 1; verdict "$c" "$a$(cd "$D" && find . -type f | sort | tr '\n' ' ' | grep -v -x './content_download/newgrf/set.tar ./lang/mine.txt ./mine.txt ./openttd.cfg ./save/autosave/two.sav ./save/one.sav ./setup.exe ./together.txt ./update/mine.txt ')"
	find "$D" -mindepth 1 -maxdepth 1 ! -name setup.exe -exec rm -rf {} + ;;
again) # the same version once more: what is broken is put right, what belongs to the player stays, and the game compares everything at its next start
	setup "/D=$W"; mkdir -p "$G/save" "$G/mine"; echo world > "$G/save/a.sav"; echo mine | tee "$G/mine/x" "$G/mine.txt" > /dev/null; printf '[misc]\nmine = 1\n[newgrf-static]\n%s = \n' "$ALWAYS" > "$G/openttd.cfg"; cp "$G/openttd.cfg" "$T/before.cfg"; echo broken > "$G/baseset/ships.grf"; rm "$G/COPYING.md"
	setup; verdict "$c" "$(code 0; whole "$G"; only "$G"; [ -e "$G/update/check" ] || echo 'the game is not told to compare its files'; [ "$(cat "$G/save/a.sav" "$G/mine/x" "$G/mine.txt" | tr '\n' ' ')" = 'world mine mine ' ] || echo 'a file of the player is another one'; [ "$(bytes "$G")" = 0 ] || echo 'the settings are others')" ;;
before) # over a version without a list of files: old languages go, the pattern of the towns is the new one, and not one other byte of the settings has changed
	older "$G"; setup; verdict "$c" "$(code 0; whole "$G"; only "$G" | grep -v 'lang/mine.txt'; listed "$W"; [ -e "$G/openttd-repaired.exe" ] && echo 'the program under its old name is still there'; [ -e "$G/lang/mine.txt" ] || echo 'a file of the player is gone'; [ "$(bytes "$G")" = 1 ] || echo "$(bytes "$G") bytes of the settings are others"; sed -n '/economy/,/other/p' "$G/openttd.cfg" | grep -x -q 'town_layout = 3' || echo 'the towns keep their old pattern'; [ -e "$G/save/autosave/two.sav" ] && [ -e "$G/content_download/newgrf/set.tar" ] || echo 'a saved game or a set is gone')" ;;
pattern) # whoever has chosen a pattern for the towns, or was asked before, keeps it
	older "$G" 2; setup; a=$(code 0; bytes "$G"); rm -rf "$D/Games"; older "$G" 4; printf "OpenTTD Together 6.2\r\n" > "$G/together.txt"; setup; verdict "$c" "$([ "$a" = 0 ] || echo "$a bytes of the settings are others although a pattern was chosen"; [ "$(bytes "$G")" = 0 ] || echo 'the settings are others although it was asked before')" ;;
moved) # somebody has moved the game by hand, and no shortcut leads to it: it is found all the same. The shortcut of an old version that leads to it goes
	older "$D/Stuff/trains/my game"; setup; verdict "$c" "$(code 0; whole "$D/Stuff/trains/my game"; listed 'D:\Stuff\trains\my game'; [ -e "$G" ] && echo 'a second game was laid down')" ;;
several) # two games are here: without anybody to ask, the one that Windows knows is taken, and the other one stays as it is
	older "$G"; setup "/D=D:\\Stuff\\second"; before=$(cd "$G" && find . -type f -exec md5sum {} + | sort | md5sum); setup; verdict "$c" "$(code 0; whole "$D/Stuff/second"; [ "$before" = "$(cd "$G" && find . -type f -exec md5sum {} + | sort | md5sum)" ] || echo 'the other game was changed')" ;;
newer) # an older setup file over a newer game changes nothing
	setup "/D=$W"; sed -i "s/^serial .*/serial $((SERIAL + 100))/" "$G/files.txt"; echo new > "$G/baseset/ships.grf"; setup; verdict "$c" "$(code 3; grep -q "^serial $((SERIAL + 100))" "$G/files.txt" || echo 'the list was changed'; [ "$(cat "$G/baseset/ships.grf")" = new ] || echo 'a file was changed')" ;;
running) # the game runs: nothing is changed
	older "$G"; cp "$WINEPREFIX/drive_c/windows/notepad.exe" "$G/$EXE"; Xvfb :469 -screen 0 800x600x24 > /dev/null 2>&1 & x=$!; sleep 1; (cd "$G" && DISPLAY=:469 setsid wine ./$EXE > /dev/null 2>&1 &); sleep 4
	(cd "$D" && timeout -s KILL 100 wine setup.exe /S "/D=$W" > /dev/null 2>&1; echo $? > "$T/code"); wineserver -k; kill $x; verdict "$c" "$(code 4; [ -e "$G/files.txt" ] && echo 'files were laid down'; [ -e "$G/lang/6/english.lng" ] || echo 'something is gone')" ;;
pending) # the game had wanted to change its files at the next start: that is over now
	setup "/D=$W"; mkdir -p "$G/update/new/baseset"; echo ships | tee "$G/update/new/baseset/ships.grf" "$G/update/ready" > /dev/null; setup; verdict "$c" "$(code 0; whole "$G"; [ "$(find "$G/update" -type f | wc -l)" = 1 ] || { echo 'left in update/:'; find "$G/update" -type f; })" ;;
gone) # what only the version before had goes, with its folder; a path that leads out of the game is not followed, and what the player put there stays
	setup "/D=$W"; mkdir -p "$G/docs/old" "$D/Stuff"; echo x | tee "$G/docs/old/a b.txt" "$G/docs/mine.txt" "$D/Stuff/keep.txt" > /dev/null; sed -i "s/^serial .*/serial $((SERIAL - 100))/; s|^end\$|file 1 $(printf '%064d' 0) 1 docs/old/a b.txt\nfile 1 $(printf '%064d' 0) 1 ../../Stuff/keep.txt\nfile 1 $(printf '%064d' 0) 1 D:/Stuff/keep.txt\nend|" "$G/files.txt"
	setup; verdict "$c" "$(code 0; whole "$G"; [ -e "$G/docs/old" ] && echo 'the old file or its folder is still there'; [ -e "$G/docs/mine.txt" ] && [ -e "$D/Stuff/keep.txt" ] || echo 'a file of the player is gone')" ;;
stopped) # it is ended in the middle, twice; then it goes on, and all is right
	older "$G"; rm -rf "$G/ai"; for n in 5 90; do (cd "$D" && setsid wine setup.exe /S > /dev/null 2>&1 &); for _ in $(seq 400); do [ "$(ours | while IFS= read -r f; do cmp -s "$GAME/$f" "$G/$f" && echo x; done | head -$n | wc -l)" -ge $n ] && break; done; wineserver -k; sleep .5; done; [ -e "$G/files.txt" ] && echo "    (it was finished before the stop)"; setup; verdict "$c" "$(code 0; whole "$G"; [ -e "$G/save/one.sav" ] || echo 'a saved game is gone'; [ "$(bytes "$G")" = 1 ] || echo "$(bytes "$G") bytes of the settings are others")" ;;
stopped-first) # the very first installation is ended in the middle, early and late: the next start knows the folder again and makes it whole, and no second game lies inside it
	a=; for n in 3 40 150; do clean; (cd "$D" && setsid wine setup.exe /S '/D=D:\Stuff\first' > /dev/null 2>&1 &); H=$D/Stuff/first; e=$((SECONDS + 90)); until [ "$(find "$H" -type f 2> /dev/null | wc -l)" -ge $n ] || [ $SECONDS -ge $e ]; do sleep .01; done; wineserver -k; sleep .5
		m=$(find "$H" -type f | wc -l); [ -e "$H/files.txt" ] && a="$a it was finished before the stop ($n)"; setup '/D=D:\Stuff\first'; b=$(code 0; whole "$H"; [ -e "$H/OpenTTD-Together" ] && echo 'a second game lies in the folder'; listed 'D:\Stuff\first'); echo "    ended with $m files there"; [ -z "$b" ] || a="$a after $n files: $b"; done; verdict "$c" "$a" ;;
remove) # it goes again, and leaves what belongs to the player, and another OpenTTD
	older "$G"; setup; echo mine > "$G/mine.txt"; mkdir -p "$D/Stuff"; echo x > "$D/Stuff/openttd.exe"; (cd "$G" && wine ./remove-the-game.exe /S > /dev/null 2>&1); wineserver -w; for _ in $(seq 40); do [ -e "$G/remove-the-game.exe" ] || break; sleep .25; done; sleep 1
	verdict "$c" "$(cd "$G" && find . -type f | sort | tr '\n' ' ' | grep -v -x './content_download/newgrf/set.tar ./lang/mine.txt ./mine.txt ./openttd.cfg ./save/autosave/two.sav ./save/one.sav ./together.txt '; [ -n "$(value InstallLocation)" ] && echo 'Windows still lists it'; find "$USER_" -name '*OpenTTD*.lnk'; [ -e "$D/Stuff/openttd.exe" ] || echo 'something outside of its folder is gone')" ;;
kept) # while the game runs, nothing of it is removed
	setup "/D=$W"; cp "$WINEPREFIX/drive_c/windows/notepad.exe" "$G/$EXE"; Xvfb :469 -screen 0 800x600x24 > /dev/null 2>&1 & x=$!; sleep 1; (cd "$G" && DISPLAY=:469 setsid wine ./$EXE > /dev/null 2>&1 &); sleep 4
	before=$(find "$G" -type f | sort | md5sum); (cd "$G" && timeout -s KILL 100 wine ./remove-the-game.exe /S > /dev/null 2>&1); sleep 5; after=$(find "$G" -type f | sort | md5sum); wineserver -k; kill $x; verdict "$c" "$([ "$before" = "$after" ] || echo 'something is gone although the game runs')" ;;
along) # another folder: the settings go along, and what they may name. The worlds stay where they are, and nothing changes there. With /NEWSETTINGS the game begins with the standard ones
	F='D:\Hry a vláčiky\Ťažké vlaky' H="$D/Hry a vláčiky/Ťažké vlaky"; other 7.0; before=$(cd "$G" && find . -type f | sort | md5sum); setup /D=$F; a=$(code 0; whole "$H"; settled "$H" "$F"; same; taken "$H" "$L70"; for f in private.cfg secrets.cfg favs.cfg hotkeys.cfg windows.cfg hs.dat blueprint/station.txt orderlist/mine.txt content_download/newgrf/my-set.tar baseset/mine.grf scripts/autoexec.scr; do cmp "$G/$f" "$H/$f"; done; ls "$H/save" "$H/recording" "$H/notes.txt" 2> /dev/null; [ "$before" = "$(cd "$G" && find . -type f | sort | md5sum)" ] || echo 'the other game was changed')
	rm -rf "$D/Hry"*; setup /NEWSETTINGS /D=$F; verdict "$c" "$a$(code 0; taken "$H" "$L70"; cmp "$GAME/../openttd.cfg" "$H/openttd.cfg"; [ -e "$H/hotkeys.cfg" ] && echo 'settings were taken all the same'; same)" ;;
own) # the folder has settings already, for example of a game that was removed: they stay
	other 7.0; H=$D/Stuff/second; mkdir -p "$H"; echo '[misc]' > "$H/hotkeys.cfg"; printf '[newgrf-static]\n%s = \n' "$ALWAYS" > "$H/openttd.cfg"; cp "$H/openttd.cfg" "$T/before.cfg"; setup '/D=D:\Stuff\second'; verdict "$c" "$(code 0; taken "$H" "$L70"; [ "$(bytes "$H")" = 0 ] || echo 'its settings are others'; [ "$(cat "$H/hotkeys.cfg")" = '[misc]' ] || echo 'its keys are others'; [ -e "$H/private.cfg" ] && echo 'half of the other settings came'; same)" ;;
away-[67]*) # the other game goes, and every file of the player is in the new one. What is theirs stays in the old folder too. Its icon goes, and Windows lists only the new one
	F='D:\Hry a vláčiky\Ťažké vlaky' H="$D/Hry a vláčiky/Ťažké vlaky"; if [ "${c#away-}" = 7.0 ]; then setup "/D=$W"; rm -rf "$G"; fi; other "${c#away-}"; echo part | tee "$G/update/parts/$(printf '%064d' 7)" "$G/taking-along.tmp" > /dev/null; setup /REMOVEOTHER /D=$F; case $c in *7.0) had=$L70 by= ;; *6.2) had=$L62 by= ;; *) had=$L61 by=sizes ;; esac; verdict "$c" "$(code 0; whole "$H"; has "$H" settings; settled "$H" "$F"; same; left; taken "$H" "$had" $by; [ -e "$G/update" ] && echo 'update/ is still there'; [ -e "$G/taking-along.tmp" ] && echo 'what an earlier stop had left is still there'; find "$H" -name 'same-folder*'; listed "$F"; link "$DESK/OpenTTD Together.lnk" "$F"; link "$MENU/OpenTTD Together.lnk" "$F"; cmp "$G/save/large.sav" "$H/save/large.sav"; [ "$(stat -c %Y "$H/save/large.sav")" = "$(stat -c %Y "$G/save/large.sav")" ] || echo 'a world has another date')" ;;
away-running) # the other game runs: nothing is done at all
	other 7.0; cp "$WINEPREFIX/drive_c/windows/notepad.exe" "$G/$EXE"; Xvfb :469 -screen 0 800x600x24 > /dev/null 2>&1 & x=$!; sleep 1; (cd "$G" && DISPLAY=:469 setsid wine ./$EXE > /dev/null 2>&1 &); sleep 4; before=$(find "$G" -type f | sort | md5sum)
	(cd "$D" && timeout -s KILL 100 wine setup.exe /S /REMOVEOTHER '/OTHER=D:\Games\OpenTTD-Together' '/D=D:\Stuff\second' > /dev/null 2>&1; echo $? > "$T/code"); wineserver -k; kill $x; verdict "$c" "$(code 4; [ "$before" = "$(find "$G" -type f | sort | md5sum)" ] || echo 'something is gone'; [ -e "$D/Stuff/second" ] && echo 'files were laid down')" ;;
away-stopped) # it is ended in the middle, at many moments: never is a file of the player missing, and a second start finishes it
	a=; for n in ${MOMENTS:-1 2 3 4 5 6 7 8 9 10}; do clean; other $([ $((n % 2)) = 0 ] && echo 6.1 || echo 7.0); H=$D/Stuff/second; all_=$(find "$G" -type f | wc -l)
		(cd "$D" && setsid wine setup.exe /S /REMOVEOTHER '/D=D:\Stuff\second' > /dev/null 2>&1 &)
		case $n in 1|2) w='[ -e "$H/hotkeys.cfg" ]' ;; 3|4) w='[ -e "$H/recording/steps.log" ] || [ -e "$H/notes.txt" ]' ;; 5|6) w='[ $(find "$G" -type f | wc -l) -lt $all_ ]' ;; 7|8) w='[ $(find "$G" -type f | wc -l) -lt $((all_ - 60)) ]' ;; *) w='[ $(find "$G" -type f | wc -l) -lt $((all_ - 200)) ]' ;; esac
		e=$((SECONDS + 90)); until eval "$w" || [ $SECONDS -ge $e ]; do sleep .01; done; [ $SECONDS -ge $e ] && a="$a moment $n never came"; wineserver -k; sleep .5; m=$(find "$G" -type f | wc -l); b=$(same; setup /REMOVEOTHER '/D=D:\Stuff\second'; code 0; whole "$H"; has "$H"; same; left; if [ $((n % 2)) = 0 ]; then taken "$H" "$L61" sizes; else taken "$H" "$L70"; fi); echo "    moment $n: $((all_ - m)) of $all_ files had gone"; [ -z "$b" ] || a="$a moment $n: $b"; done; verdict "$c" "$a" ;;
away-full) # the disk is full while the worlds are copied: here no file may become larger than 400 MB. The other game stays as it is, and the new one is whole
	other 7.0; truncate -s 420000000 "$G/save/larger.sav"; before=$(find "$G" -type f | sort | md5sum); (trap '' XFSZ; ulimit -f 400000; setup /REMOVEOTHER '/D=D:\Stuff\second'); a=$(code 5; whole "$D/Stuff/second"; same; refused "$D/Stuff/second"; [ "$before" = "$(find "$G" -type f | sort | md5sum)" ] || echo 'something is gone'; [ -e "$D/Stuff/second/taking-along.tmp" ] && echo 'half a file is left'; [ -e "$D/Stuff/second/save/larger.sav" ] && echo 'half a world is there'; [ -e "$D/Stuff/second/other-game.txt" ] || echo 'nothing says that it can go on')
	setup /REMOVEOTHER '/D=D:\Stuff\second'; verdict "$c" "$a$(code 0; has "$D/Stuff/second"; cmp "$G/save/larger.sav" "$D/Stuff/second/save/larger.sav"; left)" ;;
away-clash) # the folder has worlds under the same names: they stay, and the others get a number, also when it is done twice
	other 7.0; H=$D/Stuff/second; mkdir -p "$H/save/autosave"; echo '[misc]' > "$H/openttd.cfg"; echo here | tee "$H/save/one.sav" "$H/save/autosave/two.sav" "$H/save/no-end" > /dev/null; cp "$G/save/one.sav" "$H/save/one (2).sav"; setup /REMOVEOTHER '/D=D:\Stuff\second'
	verdict "$c" "$(code 0; [ "$(cat "$H/save/one.sav" "$H/save/autosave/two.sav" "$H/save/no-end" | tr '\n' ' ')" = 'here here here ' ] || echo 'a world that was here is another one'; cmp "$G/save/one.sav" "$H/save/one (2).sav"; cmp "$G/save/autosave/two.sav" "$H/save/autosave/two (2).sav"; cmp "$G/save/no-end" "$H/save/no-end (2)"; [ "$(find "$H/save" -type f | wc -l)" = 8 ] || find "$H/save"; grep -q misc "$H/openttd.cfg" || echo 'its settings are others'; same; left)" ;;
away-used) # some files cannot be deleted: the setup says so, and the next start finishes it
	other 7.0; chmod a-w "$G/baseset"; setup /REMOVEOTHER '/D=D:\Stuff\second'; a=$(code 5; same; [ -e "$G/files.txt" ] || echo 'its list is gone'; [ -e "$D/Stuff/second/other-game.txt" ] || echo 'nothing says that it can go on'); chmod u+w "$G/baseset"; setup /REMOVEOTHER '/D=D:\Stuff\second'; verdict "$c" "$a$(code 0; has "$D/Stuff/second"; same; left)" ;;
away-lies) # the list of the other game names what belongs to the player, or lies outside, or has another size: nothing of that goes
	other 7.0; mkdir -p "$D/Stuff"; echo keep > "$D/Stuff/keep.txt"; echo changed > "$G/README.md"; z=$(printf '%064d' 0); sed -i "s|^end\$|file $(stat -c %s "$G/save/one.sav") $z 1 save/one.sav\nfile 5 $z 1 ../../Stuff/keep.txt\nfile 5 $z 1 D:/Stuff/keep.txt\nfile $(stat -c %s "$G/openttd.cfg") $z 1 openttd.cfg\nfile $(stat -c %s "$G/save/one.sav") $z 1 save/*.sav\nend|" "$G/files.txt"; setup /REMOVEOTHER '/D=D:\Stuff\second'
	verdict "$c" "$(code 0; has "$D/Stuff/second"; same; [ -e "$D/Stuff/keep.txt" ] && [ -e "$G/openttd.cfg" ] || echo 'a file of the player is gone'; [ "$(cat "$G/README.md")" = changed ] || echo 'a file with another size is gone'; left | grep -v README)" ;;
away-link) # a folder of it leads elsewhere: the setup does not follow it, and so it removes nothing
	other 7.0; mkdir -p "$D/Stuff/worlds"; echo far > "$D/Stuff/worlds/far.sav"; before=$(find "$G" | sort | md5sum); ln -s "$D/Stuff/worlds" "$G/save/elsewhere"; setup /REMOVEOTHER '/D=D:\Stuff\second'        # Wine shows it as a junction
	verdict "$c" "$(code 5; whole "$D/Stuff/second"; same; refused "$D/Stuff/second"; taken "$D/Stuff/second" "$L70"; [ -e "$D/Stuff/worlds/far.sav" ] || echo 'a world elsewhere is gone'; [ -e "$D/Stuff/second/save/elsewhere" ] && echo 'it was followed'; rm "$G/save/elsewhere"; [ "$before" = "$(find "$G" | sort | md5sum)" ] || echo 'something is gone')" ;;
away-inside) # the new game goes into a folder inside the other one: it is not copied into itself
	other 7.0; F='D:\Games\OpenTTD-Together\new one'; setup /REMOVEOTHER /D=$F; H="$G/new one"; verdict "$c" "$(code 0; whole "$H"; has "$H" settings; taken "$H" "$L70"; [ -e "$H/new one" ] && echo 'it was copied into itself'; cmp "$G/save/large.sav" "$H/save/large.sav"; left)" ;;
away-root) # the other game lies right on a drive: only what the game knows is taken along, and everything else there stays and is not copied, also where its name looks like one of the game. The settings go on naming other places of the drive
	other 7.0; (shopt -s dotglob; mv "$G"/* "$D/"); rmdir "$G"; mkdir -p "$D/Stuff/photos" "$D/data" "$D/docs/letters" "$D/Recordings" "$D/Sessions"; echo photo | tee "$D/Stuff/photos/p" "$D/page.sys" "$D/data/table" "$D/docs/letters/l" "$D/Recordings/song" "$D/Sessions/s" > /dev/null; sed -i 's|^\[misc\].*|&\r\nmono_font = D:\\Fonts\\Large.ttf\r|' "$D/openttd.cfg"
	setup /REMOVEOTHER '/OTHER=D:\' '/D=D:\Games\OpenTTD-Together'; foreign=$(ls -d "$G/data" "$G/docs/letters" "$G/Recordings" "$G/Sessions" 2> /dev/null; for f in data/table docs/letters/l Recordings/song Sessions/s; do [ -e "$D/$f" ] || echo "$f is gone"; done; grep -q 'D:\\Fonts' "$G/openttd.cfg" || echo 'the letters are looked for elsewhere'); rm -rf "$D/data" "$D/docs/letters" "$D/Recordings" "$D/Sessions"
	verdict "$c" "$foreign$(code 0; whole "$G"; taken "$G" "$L70"; cmp "$D/save/one.sav" "$G/save/one.sav"; cmp "$D/scripts/autoexec.scr" "$G/scripts/autoexec.scr"; ls -d "$G/Stuff" "$G/page.sys" "$G/notes.txt" "$G/setup.exe" 2> /dev/null; [ -e "$D/Stuff/photos/p" ] && [ -e "$D/page.sys" ] && [ -e "$D/notes.txt" ] && [ -e "$D/setup.exe" ] && [ -e "$D/baseset/mine.grf" ] || echo 'a file that is not of the game is gone'; [ -e "$D/$EXE" ] || [ -e "$D/baseset/ships.grf" ] || [ -e "$D/files.txt" ] && echo 'the other game is still there')"; chmod -R u+w "$D"; find "$D" -mindepth 1 -maxdepth 1 ! -name setup.exe -exec rm -rf {} + ;;
*) echo "no such case: $c"; wrong=$((wrong + 1)) ;;
esac; done
clean; [ $wrong = 0 ] && echo "all $all cases are right" || { echo "$wrong of $all cases are WRONG"; exit 1; }
