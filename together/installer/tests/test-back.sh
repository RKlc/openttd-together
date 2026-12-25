#!/usr/bin/env bash
# The way back: an older package over the finished game, for somebody who wants the version before again.
#   test-back.sh [folder of the older package, default /opt/px/package/old-4.1]        two minutes; not beside test.sh, which uses the same server
set -uo pipefail; P=/opt/px; OLD=${1:-$P/package/old-4.1}; T=$P/pair/back; N=$P/pair/pack-back; HOW=/tmp/mirror-how; bad=0; here=$(cd "$(dirname "$0")" && pwd)
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected $2, got $3"; sed 's/\x1b\[[0-9;?]*[a-zA-Z]//g; s/.*\r//' /tmp/back.txt | grep -v '^ *$\|^#' | tail -8; bad=1; fi; }
rm -rf "$T" "$N"; mkdir -p "$HOW"; cp -r $P/package/reference "$T"; cp -r "$OLD/files" "$N"; cp $P/package/PX-Together/files/openttd.cfg "$T/"; mkdir -p "$T/save"; echo town > "$T/save/ours.sav"; echo mine >> "$T/openttd.cfg"
sed -i -E 's#https?://[^,"]*/([^/,"]+)#http://127.0.0.1:8099/\1#' "$N/sources.csv"; python3 "$here/mirror.py" "$HOW" & M=$!; trap 'kill $M 2>/dev/null; rm -rf "$T" "$N"' EXIT; sleep 1
"$P/pwsh/pwsh" -NoLogo -NoProfile -File "$N/install.ps1" -Folder "$T" -NoShortcut -Answer N > /tmp/back.txt 2>&1; ok "the older package over this one" 0 $?; ok "  all its files are right" 1 "$(grep -c 'FILES ARE RIGHT' /tmp/back.txt)"
grep -o "Code of this installation: *[0-9A-F-]*" /tmp/back.txt; ok "  the saved game is there" town "$(cat "$T/save/ours.sav")"; ok "  so are the settings" 1 "$(grep -c '^mine' "$T/openttd.cfg")"
[ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
