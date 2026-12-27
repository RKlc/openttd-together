#!/usr/bin/env bash
# Walks the way by hand of the page , step by step, into /opt/px/pair/hand.
# tar is bsdtar, the one Windows 10 and 11 have. The two loops run in the command line of Wine, to see that they catch every file.
set -euo pipefail
P=/opt/px; H=$P/pair/hand; S=$P/pair/sets; Z=openttd-pxp-2612.1-p4-windows-win64
command -v bsdtar >/dev/null || sudo DEBIAN_FRONTEND=noninteractive apt-get -qq -y install --no-install-recommends libarchive-tools >/dev/null
rm -rf "$H" "$S" /tmp/hand; mkdir -p "$H" "$S" /tmp/hand
unzip -q "$P/downloads/$Z.zip" -d /tmp/hand; mv /tmp/hand/$Z/* "$H/"; rm "$H/openttd.exe"                       # 1
cp "$P/package/PX-Together/files/openttd.cfg" "$H/"; python3 - "$P/package/table.json" "$P/package/PX-Together/files/modules" "$H" <<'OWN'      # 2
import json, os, shutil, sys, zipfile
for m in json.load(open(sys.argv[1]))["modules"]:
    for f in m["own"]:
        d = os.path.join(sys.argv[3], f["to"]); os.makedirs(d, exist_ok=True); own = os.path.join(sys.argv[2], m["folder"], f["file"])
        if own.endswith(".zip"):      # the languages; those of the published program, in the folder above, fit no other program and may go
            [os.remove(os.path.join(d, "..", n)) for n in os.listdir(os.path.join(d, "..")) if n.endswith(".lng")]
        if own.endswith(".zip"): z = zipfile.ZipFile(own); [open(os.path.join(d, os.path.basename(n)), "wb").write(z.read(n)) for n in z.namelist()]
        else: shutil.copy(own, d)
OWN
cp "$P/downloads/OpenGFX2_HighDef-20261202-main-ge51dbe9556.tar" "$H/baseset/"                                     # 3
cp -al "$P"/pinned/gz/*.tar.gz "$S/"
list() { (cd "$S"; WINEPREFIX=$P/win/prefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:97 wine cmd /c "for %f in ($1) do @echo %f" 2>/dev/null | tr -d '\r'); }
n=0; for f in $(list "4d49*.gz 5244*.gz 5445*.gz"); do bsdtar -xf "$S/$f" -C "$H/newgrf"; n=$((n + 1)); done     # 4
m=0; for f in $(list "4f53*.gz 4f4d*.gz"); do bsdtar -xf "$S/$f" -C "$H/baseset"; m=$((m + 1)); done
echo "$n sets and $m base sets of $(ls "$S" | wc -l) files"; find "$H/newgrf" -name "*.grf" | wc -l; rm -rf "$S"
python3 "$(dirname "$0")/same-content.py" "$H" "$P/package/reference"
