#!/usr/bin/env bash
# Reads a crash log of the Windows program: which line of the source was running, who called it, and which windows and buttons the player used last.
#   read-crash.sh <crash-....log, or the zip that SEND-LOG.cmd made> [openttd-together.exe]        build-windows.sh keeps every program with its names in /opt/px/win/symbols. That of a release lies beside its setup file on GitHub, as for-crash-reports-<number>.exe.zst: put it there as <number>.exe.zst
# Without the second argument it takes the program that lies in the newest package.
set -uo pipefail; P=/opt/px; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; log=$1
case $log in *.zip) python3 -I -c 'import sys, zipfile; z = zipfile.ZipFile(sys.argv[1]); [open(sys.argv[2] + "/" + n.replace("\\", "/").split("/")[-1], "wb").write(z.read(n)) for n in z.namelist() if n.lower().endswith((".log", ".txt"))]' "$log" "$T"
	for f in "$T"/session*.log; do [ -e "$f" ] && { echo "== $(basename "$f")"; tail -n 25 "$f"; }; done; log=$(ls -t "$T"/crash*.log 2>/dev/null | head -1); [ -n "$log" ] || { echo "no crash log in it"; exit 1; } ;; esac
exe=${2:-$P/package/reference/openttd-together.exe}; s=$P/win/symbols/$(sha256sum "$exe" | cut -c1-16).exe.zst; [ -e "$s" ] || { echo "the names of this program are not kept: $s"; exit 1; }; zstd -q -d "$s" -o "$T/named.exe"
base=$(x86_64-w64-mingw32-objdump -p "$T/named.exe" | awk '/^ImageBase/ {print $2}')
grep -m1 -A3 "^Crash reason" "$log"; grep -m1 "^ Version:" "$log"; echo "== where it was"
grep -E "^\[[0-9]+\]" "$log" | while read -r n module address offset _; do n="$n $module"
	case $offset in +0x*) printf '%s %s ' "$n" "$offset"; [[ "${module,,}" == openttd* ]] && x86_64-w64-mingw32-addr2line -e "$T/named.exe" -C -i -f -p "$(printf '0x%X' $((0x$base + ${offset#+} - ( 10#${n:1:2} > 0 ? 1 : 0 ))))" | sed 's#/opt/px/src/##g' || echo ;; *) echo "$n $address" ;; esac
done
echo "== what the player did last"; python3 - "$log" "$P/src/src/window_type.h" <<'Q'
import re, sys
log = open(sys.argv[1], encoding="utf-8", errors="replace").read(); names = {}; n = 0; inside = False
for line in open(sys.argv[2], encoding="utf-8"):                    # the names of the kinds of windows, in the order of the program
    if "enum class WindowClass" in line: inside = True; continue
    if inside and line.startswith("}"): break
    m = re.match(r"\t(\w+)(?:\s*=\s*(0x[0-9A-Fa-f]+|\d+))?\s*,", line) if inside else None
    if m: n = int(m[2], 0) if m[2] else n; names[n] = m[1]; n += 1
for line in log[log.index("The last events of the interface"):].split("\n")[1:] if "The last events of the interface" in log else ["this log has no events"]:
    if not line.strip(): break
    m = re.match(r"(.* ago  .{13}  )(\d+), (.*)", line); print(m[1] + names.get(int(m[2]), m[2]) + ", " + m[3] if m else line)
Q
