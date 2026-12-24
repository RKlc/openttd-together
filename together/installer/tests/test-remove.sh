#!/usr/bin/env bash
# Tries remove-old.ps1 on real old OpenTTD installers under Wine.
#   bash test-remove.sh [version-arch]...        for example 1.0.5-win32; all of them without an argument
# For every installer: installs it, adds what years of playing add (saved games, a second copy unzipped by hand, a firewall
# rule), breaks it in one of six ways, puts look-alikes and the new game beside it, runs the tool, and compares.
set -uo pipefail
P=/opt/px; O=$P/old; here=$(cd "$(dirname "$0")" && pwd); T=$O/template; export WINEDEBUG=-all WINEDLLOVERRIDES="mshtml=" DISPLAY=:140 POWERSHELL_TELEMETRY_OPTOUT=1 POWERSHELL_UPDATECHECK=Off
[ -f "$T/ready" ] || { rm -rf "$T"; WINEPREFIX=$T wineboot -i > /dev/null 2>&1; WINEPREFIX=$T wineserver -w; touch "$T/ready"; }
# Wine shows the whole machine as drive Z:. The tool would find, and move, what lies there. So the test world has no Z:, only a
# drive P: with PowerShell on it, and the tool searches drive C: alone.
rm -f "$T/dosdevices/z:"; ln -sfn "$P/pwsh-win" "$T/dosdevices/p:"
# The installers are 32-bit programs, also those of the 64-bit game. Wine environments made before this package are not usable after it.
dpkg -s wine32:i386 > /dev/null 2>&1 || { sudo dpkg --add-architecture i386; sudo apt-get -o DPkg::Lock::Timeout=300 -qq update; sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends wine32:i386 > /dev/null; }
[ -d "$O/inst" ] || bash "$here/old-installers.sh" > /dev/null
clean() { sed 's/\x1b\][^\x07]*\x07//g; s/\x1b\[[0-9;?]*[a-zA-Z]//g; s/\r//g' | grep -v '^ *$'; }
regs() { wineserver -w; cat "$WINEPREFIX/system.reg" "$WINEPREFIX/user.reg" | grep -i '^\[' | grep -i 'openttd'; }      # every key with that name, read from Wine's own files
WAYS=(whole no-uninstaller no-program no-entry old-half no-folder)
# HARD=1: the cases a reviewer thought of: other people's things beside a game, a game hidden below such a folder, PortableApps, rests
# of an old uninstaller, and the new game in another place than usual, known only by its shortcut
hard_before() {
  mkdir -p "$C/Spiele/lang" "$C/Spiele/baseset" "$C/Spiele/Other game" "$C/Backup/photos"; cp "$Z/openttd.exe" "$C/Spiele/"; cp "$Z/lang/english.lng" "$C/Spiele/lang/"; echo x > "$C/Spiele/Other game/game.exe"; echo photo > "$C/Backup/photos/a.jpg"; echo "[misc]" > "$C/Backup/openttd.cfg"
  mkdir -p "$U/Downloads/lang" "$U/Downloads/save" "$U/Downloads/Tax 2025"; cp "$Z/openttd.exe" "$U/Downloads/"; cp "$Z/lang/english.lng" "$U/Downloads/lang/"; echo dl > "$U/Downloads/save/dl.sav"; echo tax > "$U/Downloads/Tax 2025/form.pdf"
  local Q="$C/PortableApps/OpenTTDPortable"; mkdir -p "$Q/App/OpenTTD/lang" "$Q/Data/OpenTTD/save"; echo launcher > "$Q/OpenTTDPortable.exe"; cp "$Z/openttd.exe" "$Q/App/OpenTTD/"; cp "$Z/lang/english.lng" "$Q/App/OpenTTD/lang/"; echo "[misc]" > "$Q/Data/OpenTTD/openttd.cfg"; echo stick > "$Q/Data/OpenTTD/save/stick.sav"
  mkdir -p "$C/Old/Documents/OpenTTD/save"; echo rest > "$C/Old/Documents/OpenTTD/save/rest.sav"
  mkdir -p "$C/It's [mine] & yours/OpenTTD 1.2 (old)/lang" "$C/It's [mine] & yours/OpenTTD 1.2 (old)/save"; cp "$Z/openttd.exe" "$C/It's [mine] & yours/OpenTTD 1.2 (old)/"; cp "$Z/lang/english.lng" "$C/It's [mine] & yours/OpenTTD 1.2 (old)/lang/"; echo sign > "$C/It's [mine] & yours/OpenTTD 1.2 (old)/save/sign.sav"
  mkdir -p "$C/Other place/PX/lang" "$C/Other place/PX/save"; cp "$Z/openttd.exe" "$C/Other place/PX/openttd-repaired.exe"; cp "$Z/lang/english.lng" "$C/Other place/PX/lang/"; echo also > "$C/Other place/PX/save/also.sav"
  mkdir -p "$C/Moved by hand/PX 2/lang" "$C/Moved by hand/PX 2/save"; cp "$Z/openttd.exe" "$C/Moved by hand/PX 2/openttd-together.exe"; cp "$Z/lang/english.lng" "$C/Moved by hand/PX 2/lang/"; echo by hand > "$C/Moved by hand/PX 2/save/hand.sav"      # no shortcut knows it
  cat > "$U/Downloads/px/link.ps1" <<'PS'
$s = New-Object -ComObject WScript.Shell
foreach ($x in @(@('OpenTTD PX.lnk', 'C:\Other place\PX\openttd-repaired.exe'), @('OpenTTD-Together.lnk', 'C:\Games\OpenTTD-PX\openttd-together.exe'), @('Other game.lnk', 'C:\Spiele\Other game\game.exe'), @('Form.lnk', "$env:USERPROFILE\Downloads\Tax 2025\form.pdf"))) { $l = $s.CreateShortcut((Join-Path ([Environment]::GetFolderPath('Desktop')) $x[0])); $l.TargetPath = $x[1]; $l.Save() }
PS
  script -qec "timeout 60 wine P:\\\\pwsh.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File C:\\\\users\\\\${U##*/}\\\\Downloads\\\\px\\\\link.ps1" /dev/null < /dev/null > /dev/null; ls "$U"/Desktop/*.lnk | wc -l | grep -q "[45]" || echo "$v: the shortcuts were not made: $(ls "$U/Desktop")"
}
hard_after() {
  local k; for k in "$C/Spiele/Other game/game.exe" "$C/Spiele/openttd.exe" "$C/Backup/photos/a.jpg" "$U/Downloads/Tax 2025/form.pdf" "$U/Downloads/save/dl.sav" "$C/Other place/PX/save/also.sav" "$U/Desktop/OpenTTD PX.lnk" "$U/Desktop/OpenTTD-Together.lnk" "$U/Desktop/Other game.lnk" "$U/Desktop/Form.lnk"; do [ -e "$k" ] || bad+=("TOUCHED: $k"); done
  for k in "$C/PortableApps/OpenTTDPortable" "$C/Old/Documents/OpenTTD" "$C/It's [mine] & yours/OpenTTD 1.2 (old)"; do [ -e "$k" ] && bad+=("still there: $k"); done
  for k in stick rest sign; do [ -n "$(find "$C"/OpenTTD-old-* -name $k.sav)" ] || bad+=("SAVED GAME LOST: $k"); done
  for k in 'C:.Spiele' 'C:.Backup' 'Downloads'; do grep -A60 "remove yourself" "$O/$v.out" | grep -q "$k" || bad+=("not named: $k"); done; grep -q 'The new game stays: C:.Moved by hand.PX 2' "$O/$v.out" && [ -f "$C/Moved by hand/PX 2/save/hand.sav" ] && [ -f "$C/Moved by hand/PX 2/openttd-together.exe" ] || bad+=("the new game that was moved by hand was not left alone"); grep -q 'The new game stays: C:.Other place.PX' "$O/$v.out" || bad+=("the other new game is not named")
}
one() {
  local v=$1 way=$2 W=$O/try-$1 X A expect; export WINEPREFIX=$W DISPLAY=:$3; Xvfb :$3 -screen 0 1024x768x24 > /dev/null 2>&1 & X=$!; trap "kill $X 2>/dev/null" RETURN; sleep 1; rm -rf "$W"; cp -a "$T" "$W"; local C=$W/drive_c U; U=$(ls -d "$C"/users/*/ | grep -v Public | head -1); U=${U%/}
  (while sleep 2; do xdotool key Return 2>/dev/null; done) & A=$!                 # the 32-bit ones ask whether you mean it; Yes is the first button
  [ -e "$W/dosdevices/z:" ] && { echo "$v: there is a drive Z:, not tested"; return 1; }
  cp "$O/inst/openttd-$v.exe" "$C/setup.exe"; timeout 100 wine 'C:\setup.exe' /S > /dev/null 2>&1; kill $A 2>/dev/null; wineserver -w; rm -f "$C/setup.exe"
  local F; F=$(find "$C" -iname "openttd.exe" -not -path "*/Games/*" | head -1); [ -n "$F" ] && [ "${F##*/}" != openttd.exe ] && mv "$F" "${F%/*}/openttd.exe"; F=${F%/*}; [ -n "$F" ] || { echo "$v: DID NOT INSTALL"; return 1; }
  local had; had="$(find "$C" -name '*.lnk' | grep -ci openttd) links, $(regs | wc -l) keys in the registry"
  # years of playing
  local D="$U/Documents/OpenTTD"; mkdir -p "$D/save/autosave" "$D/content_download/newgrf" "$D/scenario/heightmap"; echo "my town 2009" > "$D/save/town.sav"; echo auto > "$D/save/autosave/autosave1.sav"; echo hill > "$D/scenario/heightmap/h.png"; echo "[misc]" > "$D/openttd.cfg"
  mkdir -p "$F/save"; echo "older still" > "$F/save/first.sav"
  local Z="$U/Downloads/openttd-jgrpp-0.34.2-windows-win64"; mkdir -p "$Z/lang" "$Z/baseset"; cp "$F/openttd.exe" "$Z/"; cp "$F/lang/english.lng" "$Z/lang/"; echo "[misc]" > "$Z/openttd.cfg"
  mkdir -p "$C/users/Public/Documents/OpenTTD/newgrf"; echo grf > "$C/users/Public/Documents/OpenTTD/newgrf/a.grf"
  # the new game, and what only looks like OpenTTD
  local N="$C/Games/OpenTTD-PX"; mkdir -p "$N/lang" "$N/save" "$N/baseset"; cp "$F/openttd.exe" "$N/openttd-together.exe"; cp "$F/lang/english.lng" "$N/lang/"; echo "[misc]" > "$N/openttd.cfg"; echo new > "$N/save/new.sav"
  mkdir -p "$C/Games/OpenRCT2" "$C/Program Files (x86)/TTDPatch/save" "$U/AppData/Roaming/Atari/Transport Tycoon Deluxe" "$U/Desktop/OpenTTD pictures" "$U/Downloads/px/files"; echo x > "$C/Games/OpenRCT2/openrct2.exe"; echo x > "$C/Program Files (x86)/TTDPatch/ttdpatch.exe"; echo sv > "$C/Program Files (x86)/TTDPatch/save/trt00.sv1"; echo x > "$U/AppData/Roaming/Atari/Transport Tycoon Deluxe/installpath.ini"; echo x > "$U/Desktop/OpenTTD pictures/brother.png"
  cp "$here/remove-old.ps1" "$U/Downloads/px/files/"; cp "$here/install.ps1" "$U/Downloads/px/files/"; echo x > "$U/Downloads/px/files/sources.csv"; cp "$F/openttd.exe" "$U/Downloads/px/files/openttd-together.exe"
  local R='HKLM\System\CurrentControlSet\Services\SharedAccess\Parameters\FirewallPolicy\FirewallRules' w; w="C:${F#$C}"; w=${w//\//\\}
  wine reg add "$R" /v '{old-1}' /d "v2.31|Action=Block|Active=TRUE|Dir=In|Protocol=6|App=$w\\openttd.exe|Name=OpenTTD|" /f > /dev/null 2>&1; wine reg add "$R" /v '{new-1}' /d 'v2.31|Action=Allow|Active=TRUE|Dir=In|Protocol=6|App=C:\Games\OpenTTD-PX\openttd-together.exe|Name=OpenTTD|' /f > /dev/null 2>&1
  wine reg add 'HKLM\Software\Wow6432Node\Fish Technology Group\Transport Tycoon Deluxe' /v HDPath /d 'C:\TTD' /f > /dev/null 2>&1
  case $way in no-uninstaller) rm -f "$F"/[Uu]ninstall.exe;; no-program) rm -f "$F/openttd.exe";; no-entry) wine reg delete 'HKLM\Software\Wow6432Node\Microsoft\Windows\CurrentVersion\Uninstall\OpenTTD' /f > /dev/null 2>&1;; old-half) rm -f "$F/openttd.exe" "$F"/[Uu]ninstall.exe; rm -rf "$F/baseset" "$F/data" "$F/ai" "$F/game"; mkdir "$F/data";; no-folder) cp "$F/lang/english.lng" "$O/$v.lng"; rm -rf "$F";; esac
  [ "$way" = no-folder ] && expect="my town 2009," || expect="my town 2009,older still,"
  [ -n "${HARD:-}" ] && hard_before
  # Wine has no firewall commands; a stand-in deletes the rule where Windows keeps it
  cat > "$U/Downloads/px/run.ps1" <<'PS'
function global:Remove-NetFirewallRule { param([string]$Name) Remove-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Services\SharedAccess\Parameters\FirewallPolicy\FirewallRules' -Name $Name }
& (Join-Path $PSScriptRoot 'files\remove-old.ps1') @args
exit $LASTEXITCODE
PS
  local list out r before after; before=$(cd "$N" && find . -type f -exec md5sum {} + | sort)
  run() { script -qec "timeout 170 wine P:\\\\pwsh.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File C:\\\\users\\\\${U##*/}\\\\Downloads\\\\px\\\\run.ps1 -Search C:\\\\ $*; echo code \$?" /dev/null < /dev/null | clean; }
  run -ListOnly > "$O/$v.list"; { [ "$way" = no-folder ] || [ -e "$F/lang/english.lng" ]; } && [ -e "$D/save/town.sav" ] || echo "$v $way: LISTING CHANGED SOMETHING"
  run "-Stay 0 -Answer REMOVE" > "$O/$v.out"; run -ListOnly > "$O/$v.again"; wineserver -w
  local bad=()
  [ -e "$F" ] && bad+=("program folder still there"); [ -e "$D" ] && bad+=("data folder still there"); [ -e "$Z" ] && bad+=("unzipped copy still there"); [ -e "$C/users/Public/Documents/OpenTTD" ] && bad+=("public folder still there")
  find "$C/users" "$C/ProgramData" -iname '*.lnk' 2>/dev/null | grep -v 'OpenTTD PX.lnk\|OpenTTD-Together.lnk' | grep -qi openttd && bad+=("shortcut left: $(find "$C/users" "$C/ProgramData" -iname '*.lnk' | grep -v 'OpenTTD PX.lnk\|OpenTTD-Together.lnk' | grep -i openttd | head -2 | tr '\n' ' ')")
  find "$C/users" "$C/ProgramData" -type d -path '*Start Menu*' -iname 'openttd*' | grep -q . && bad+=("start menu folder left")
  regs | grep -q . && bad+=("registry: $(regs | head -3 | tr '\n' ' ')")
  wine reg query "$R" /v '{old-1}' > /dev/null 2>&1 && bad+=("old firewall rule left"); wine reg query "$R" /v '{new-1}' > /dev/null 2>&1 || bad+=("NEW FIREWALL RULE GONE")
  after=$(cd "$N" 2>/dev/null && find . -type f -exec md5sum {} + | sort); [ "$before" = "$after" ] || bad+=("THE NEW GAME WAS CHANGED")
  for k in "$C/Games/OpenRCT2/openrct2.exe" "$C/Program Files (x86)/TTDPatch/save/trt00.sv1" "$U/AppData/Roaming/Atari/Transport Tycoon Deluxe/installpath.ini" "$U/Desktop/OpenTTD pictures/brother.png" "$U/Downloads/px/files/openttd-together.exe"; do [ -e "$k" ] || bad+=("TOUCHED: $k"); done
  wine reg query 'HKLM\Software\Wow6432Node\Fish Technology Group\Transport Tycoon Deluxe' > /dev/null 2>&1 || bad+=("TTD's entry gone")
  [ -n "${HARD:-}" ] || [ "$(cat "$C"/OpenTTD-old-*/*/save/*.sav 2>/dev/null | sort | tr '\n' ',')" = "$expect" ] || bad+=("SAVED GAMES NOT KEPT: $(find "$C"/OpenTTD-old-* -name '*.sav' 2>/dev/null | tr '\n' ' ')")
  [ -n "${HARD:-}" ] && { hard_after; }
  grep -q "${SAYS:-$([ -n "${HARD:-}" ] && echo "DONE. What you chose is gone" || echo "THE OLD GAMES ARE GONE")}" "$O/$v.out" || bad+=("the tool does not say gone: $(tail -3 "$O/$v.out" | tr '\n' ' ')"); [ -n "${HARD:-}" ] || grep -q "Nothing. No older" "$O/$v.again" || bad+=("a second run finds something: $(sed -n '/found/,$p' "$O/$v.again" | sed -n 2,4p | tr '\n' ' ')")
  if [ ${#bad[@]} -eq 0 ]; then echo "$v $way: ALL RIGHT   (it had $had, in ${F#$C/})"; rm -rf "$W"; else echo "$v $way: WRONG"; printf '     %s\n' "${bad[@]}"; touch "$O/wrong"; fi
}
if [ $# -gt 0 ]; then LIST=("$@"); else mapfile -t LIST < <(ls $O/inst | sed 's/^openttd-//; s/\.exe$//' | sort -V); fi
rm -f "$O/wrong"; i=0; for v in "${LIST[@]}"; do one "$v" "${WAY:-${WAYS[$((i % 6))]}}" $((141 + i)) & i=$((i + 1)); [ $((i % ${JOBS:-3})) -eq 0 ] && wait; done; wait; [ ! -e "$O/wrong" ]
