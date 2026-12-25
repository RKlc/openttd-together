#!/usr/bin/env bash
# Runs the installer in PowerShell for Windows under Wine, for the parts that only Windows has: the check of the drive,
# Smart App Control's entry in the registry, the mark of files from the internet, the shortcut.
set -uo pipefail
P=/opt/px; export WINEPREFIX=$P/pair/windows-i WINEDEBUG=-all WINEDLLOVERRIDES="mshtml=" DISPLAY=:97 POWERSHELL_TELEMETRY_OPTOUT=1 POWERSHELL_UPDATECHECK=Off
pgrep -f "[X]vfb :97" > /dev/null || { (setsid Xvfb :97 -screen 0 1280x800x24 > /dev/null 2>&1 &); sleep 1; }
[ -d "$WINEPREFIX/drive_c" ] || { mkdir -p "$P/pair"; wineboot -i > /dev/null 2>&1; wineserver -w; }
C=$WINEPREFIX/drive_c; rm -rf "$C/pack" "$C/Games"; cp -r "$P/package/PX-Together" "$C/pack"
sed -i -E 's#https?://[^,"]*/([^/,"]+)#http://127.0.0.1:8099/\1#' "$C/pack/files/sources.csv"
python3 "$(dirname "$0")/mirror.py" /tmp/none & M=$!; trap 'kill $M 2>/dev/null' EXIT; sleep 1
clean() { sed 's/\x1b\][^\x07]*\x07//g; s/\x1b\[[0-9;?]*[a-zA-Z]//g; s/\r//g' | grep -v '^ *$'; }
run() { script -qec "timeout 300 wine $P/pwsh-win/pwsh.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File C:\\\\pack\\\\files\\\\install.ps1 -Folder C:\\\\Games\\\\OpenTTD-PX -Answer y $*" /dev/null < /dev/null | clean; }
state() { wine reg add 'HKLM\SYSTEM\CurrentControlSet\Control\CI\Policy' /v VerifiedAndReputablePolicyState /t REG_DWORD /d "$1" /f > /dev/null 2>&1; }
s=$(date +%s); state 0; run | tail -7; echo "$(( $(date +%s) - s )) s"
diff -rq "$C/Games/OpenTTD-PX" "$P/package/reference" | grep -v ': openttd.cfg$' ; echo "compared with the reference"
find "$C/users" -name "*.lnk" -newer "$C/pack" | sed "s#$C/##"
state 1; run | grep -i "smart app\|RIGHT\|Nothing"; state 2; run | grep -i "smart app\|Code"
