#!/usr/bin/env bash
# Can any text end the game on Windows? Our letters are shaped there by the system. A sign, a chat line or the name of a town can hold anything, and a table in our font files once ended the game under Wine at "haha ^^".
#   letters.sh [folder with the .ttf files, default that of the Windows build] [seeds, default 3]        every text of every language, and 20,000 random ones for each seed, with each font of the game in eight sizes; two minutes
P=/opt/px; B=${1:-$P/build-win/baseset}; N=${2:-3}; H=$(cd "$(dirname "$0")" && pwd); T=$(mktemp -d); trap 'rm -rf $T' EXIT; bad=0
export WINEPREFIX=$P/win/prefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=" DISPLAY=:97; pgrep -f "Xvfb :97" > /dev/null || { (setsid Xvfb :97 -screen 0 1280x800x24 > /dev/null 2>&1 &); sleep 1; }
# Windows cuts off what is above the ascent of a font or below its descent, and nothing here shows it: version 5 lost the feet of all capitals with accents that way. So both have to hold the highest and the lowest letter.
python3 - $B/OpenTTD-{Clear,ClearSmall,ClearLarge,ClearMono,Menu}.ttf <<'Q' || bad=1
import struct, sys
bad = []
for p in sys.argv[1:]:
    d = open(p, "rb").read(); t = {d[12 + 16 * i:16 + 16 * i].decode(): struct.unpack(">I", d[20 + 16 * i:24 + 16 * i])[0] for i in range(struct.unpack(">H", d[4:6])[0])}
    low, high = struct.unpack(">h2xh", d[t["head"] + 38:t["head"] + 44]); up, down = struct.unpack(">HH", d[t["OS/2"] + 74:t["OS/2"] + 78]); right = up >= high and down >= -low
    print("%s  %s: letters from %d to %d, Windows cuts below %d and above %d" % ("right" if right else "WRONG", p.split("/")[-1], low, high, -down, up)); bad.append(not right)
sys.exit(any(bad))
Q
x86_64-w64-mingw32-g++ -O1 -static -o $T/letters.exe $H/letters.cpp -lusp10 -lgdi32 || exit 1
sed -n 's/^STR_[^:]*:\(.*\)/\1/p' $P/src/src/lang/*.txt $P/src/src/lang/extra/*.txt 2>/dev/null | sort -u > $T/all.txt; split -n l/4 $T/all.txt $T/texts-; echo "$(wc -l < $T/all.txt) texts of all languages"
one() { local n=$1 name=$2 s f; { for f in $T/texts-*; do timeout 300 wine $T/letters.exe 1 0 "Z:$B/OpenTTD-$n.ttf=$name" -- "Z:$f"; done; for s in $(seq $N); do timeout 300 wine $T/letters.exe $s 2500 "Z:$B/OpenTTD-$n.ttf=$name"; done; } 2> /dev/null | tr -d '\r' > $T/out-$n; }
for n in Clear ClearSmall ClearLarge ClearMono Menu; do one $n OpenTTD-$n & done; wait; for n in Sans Small Serif Mono; do one $n "OpenTTD $n" & done; wait
for n in Clear ClearSmall ClearLarge ClearMono Menu Sans Small Serif Mono; do c=$(grep -c "fine, [1-9]" $T/out-$n); t=$(grep -o "fine, [0-9]*" $T/out-$n | awk '{s += $2} END {print s + 0}'); [ $c = $((N + 4)) ] && ! grep -q "is not there\|not loaded" $T/out-$n && echo "right  OpenTTD-$n: $t texts" || { echo "WRONG  OpenTTD-$n:"; grep -v fine $T/out-$n | cut -c1-300; bad=1; }; done
[ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
