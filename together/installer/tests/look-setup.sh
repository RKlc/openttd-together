#!/usr/bin/env bash
# Photographs every page of the setup file under Wine, in the Windows of test-setup.sh: a new game, an earlier version, several games, another folder than that of the older game, the same version, a newer one, and the removal.
#   look-setup.sh <setup file> <folder for the pictures> [percent, such as 100 or 175] [case...]        Wine has no Segoe UI: with FONTS=<folder with Selawik> its letters are as wide as those of Windows
set -u; HERE=$(cd "$(dirname "$0")" && pwd); SETUP=$(readlink -f "$1"); mkdir -p "$2"; OUT=$(readlink -f "$2"); P=${3:-100}; shift 3 2> /dev/null || shift $#; CASES=${*:-new before several other refused goes on again newer remove}
T=${TRY:-/opt/px/setup-try}; export LC_ALL=C.UTF-8 WINEPREFIX=$T/windows WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:468; D=$T/d; G=$D/Games/OpenTTD-Together; W='D:\Games\OpenTTD-Together'; KEY='HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\OpenTTD-Together'
[ -d "$WINEPREFIX" ] || { echo "run test-setup.sh first: it makes the Windows"; exit 1; }
if [ -n "${FONTS:-}" ]; then cp "$FONTS"/*.ttf "$WINEPREFIX/drive_c/windows/Fonts/"; for a in "Segoe UI=Selawik" "Segoe UI Semibold=Selawik Semibold"; do wine reg add 'HKCU\Software\Wine\Fonts\Replacements' /v "${a%=*}" /d "${a#*=}" /f; done; wine reg add 'HKCU\Control Panel\Desktop' /v FontSmoothing /d 2 /f; wine reg add 'HKCU\Control Panel\Desktop' /v FontSmoothingType /t REG_DWORD /d 1 /f; fi > /dev/null 2>&1
wine reg add 'HKCU\Control Panel\Desktop' /v LogPixels /t REG_DWORD /d $((96 * P / 100)) /f > /dev/null 2>&1; wineserver -w; cp -u "$SETUP" "$D/setup.exe"
Xvfb $DISPLAY -screen 0 1400x1000x24 > /dev/null 2>&1 & X=$!; sleep 1
shot() { xdotool mousemove 1390 990; sleep .5; import -window root "$OUT/setup-$P-$1.png"; }
press() { # the main button, or another place: so far from the left or, with a minus, from the right edge of the window, and from its top or bottom, at 100 percent
	local w; w=$(xdotool search --onlyvisible --name "^OpenTTD Together" | tail -1); eval "$(xdotool getwindowgeometry --shell "$w" | grep -E '^(X|Y|WIDTH|HEIGHT)=')"; local a=${1:--158} b=${2:--28}
	xdotool mousemove $((a < 0 ? X + WIDTH + a * P / 100 : X + a * P / 100)) $((b < 0 ? Y + HEIGHT + b * P / 100 : Y + b * P / 100)); sleep .3; xdotool click 1; sleep "${WAIT:-1}"; }
open_() { (cd "$D" && setsid wine "$@" > /dev/null 2>&1 &); sleep "${LONG:-4}"; }
clean() { wineserver -k 2> /dev/null; rm -rf "$D/Games" "$D/Stuff"; find "$WINEPREFIX"/drive_c/users -name '*OpenTTD*.lnk' -delete; wine reg delete "$KEY" /f > /dev/null 2>&1; wineserver -w; }
older() { mkdir -p "$1/save" "$1/baseset"; cp "${OLD:-$T/old.exe}" "$1/openttd-together.exe"; for i in $(seq "${2:-37}"); do echo x > "$1/save/$i.sav"; done; printf '[economy]\ntown_layout = 4\n' > "$1/openttd.cfg"; }
whole() { # a whole game of a version, with files as large as its list says, and empty
	older "$G"; python3 - "$G" "$HERE/../../release/versions/$1.txt" <<'PY'
import os, sys
for x in (line.split(" ", 4) for line in open(sys.argv[2], encoding="utf-8").read().splitlines()):
    if x[0] == "file": path = os.path.join(sys.argv[1], x[4]); os.makedirs(os.path.dirname(path), exist_ok=True); open(path, "wb").truncate(int(x[1]))
PY
	cp "$HERE/../../release/versions/$1.txt" "$G/files.txt"; }
for c in $CASES; do clean; case $c in
new) open_ setup.exe; shot new-1; WAIT=.7 press; shot new-2; sleep 5; shot new-3 ;;
before) older "$G"; open_ setup.exe; shot before-1; WAIT=7 press; shot before-2 ;;
several) older "$G"; older "$D/Games/OpenTTD Together" 5; open_ setup.exe; shot several-1; press 431 166; shot several-2; press 200 194; shot several-3; press 100 344; shot several-4 ;;
other) whole 7.0; open_ setup.exe; shot other-1; WAIT=3 press 100 344; shot other-2; press 34 300; shot other-3; WAIT=${DONE:-12} press; shot other-4 ;;            # its settings go along, and it is removed
refused) whole 7.0; chmod a-w "$G"; open_ setup.exe; shot refused-1; w=$(xdotool search --onlyvisible --name "^OpenTTD Together" | tail -1); eval "$(xdotool getwindowgeometry --shell "$w" | grep -E '^(X|Y)=')"; press; shot refused-2; xdotool mousemove $((X + 290 * P / 100)) $((Y + 258 * P / 100)) click 1; sleep 1; WAIT=3 press 100 344; shot refused-3; chmod u+w "$G" ;;            # the update cannot be made there, and then another folder: nothing is ticked there that the player has not ticked
goes) whole 6.2; open_ setup.exe; shot goes-1; WAIT=3 press 100 344; WAIT=${DONE:-12} press; shot goes-2 ;;            # an update that fetches much and takes much away, and then another folder with the box as it is at first
on) whole 7.0; (cd "$D" && wine setup.exe /S "/D=D:\\Games\\new" > /dev/null 2>&1); wineserver -w; printf '%s\r\n' "$W" | iconv -t utf-16le > "$D/Games/new/other-game.txt"; open_ setup.exe; shot on-1; wineserver -k; sleep 1; printf '%s\r\nrefused\r\n' "$W" | iconv -t utf-16le > "$D/Games/new/other-game.txt"; open_ setup.exe; shot on-2; wineserver -k; sleep 1; printf '%s\r\n' "$W" | iconv -t utf-16le > "$D/Games/new/other-game.txt"; open_ setup.exe; WAIT=${DONE:-12} press; shot on-3 ;;            # the setup was stopped before the other game was gone, and then once more after it had said that the other game stays: that time nothing is ticked
again) (cd "$D" && wine setup.exe /S "/D=$W" > /dev/null 2>&1); wineserver -w; open_ setup.exe; shot again-1; WAIT=7 press; shot again-2 ;;
newer) (cd "$D" && wine setup.exe /S "/D=$W" > /dev/null 2>&1); wineserver -w; sed -i 's/^serial .*/serial 99990099/' "$G/files.txt"; open_ setup.exe; shot newer-1 ;;
remove) (cd "$D" && wine setup.exe /S "/D=$W" > /dev/null 2>&1); wineserver -w; mkdir -p "$G/save"; for i in $(seq 37); do echo x > "$G/save/$i.sav"; done; open_ "$W\\remove-the-game.exe"; shot remove-1; press 34 233; shot remove-2; press 34 233; WAIT=5 press; shot remove-3 ;;
esac; done; clean; kill $X
