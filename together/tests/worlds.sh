#!/usr/bin/env bash
# What a new world contains: worlds.sh <program folder with debug-industries.py> <settings file> <name=setting:value,...>... -- <seed>...      about 15 seconds a world
# For every variant of the settings and every seed: which industries are missing though the game wanted one, how many there are, and the towns.
P=/opt/px; prog=$1; cfg=$2; shift 2; V=(); while [ "$1" != -- ]; do V+=("$1"); shift; done; shift; o=$(mktemp -d); n=0
one() {
  local name=${1%%=*} set=${1#*=} seed=$2 port=$3 r=$P/runs/w-$1-$2; r=${r//[=:,]/_}; rm -rf "$r"; mkdir -p "$r/newgrf" "$r/save"; ln -s $P/dev/content_download "$r/content_download"; ln -s $P/dev/newgrf/* "$r/newgrf/" 2>/dev/null
  grep -v '@STATIC@' "$cfg" > "$r/openttd.cfg"; local kv s k v; IFS=, read -ra kv <<< "$set"; for s in "${kv[@]}"; do [ "$s" = - ] && continue; k=${s%%:*}; v=${s#*:}; sed -i "/^${k#*.} *=/d; s/^\[${k%%.*}\].*/&\n${k#*.} = $v/" "$r/openttd.cfg"; done
  PX_WORLD=$r/world.txt $prog/openttd -c "$r/openttd.cfg" -x -D 127.0.0.1:$port -g -G $seed > "$r/log" 2>&1 < <(sleep 200) & local g=$! i; for i in $(seq 240); do sleep .5; [ -s "$r/world.txt" ] && grep -q "^towns|[1-9]" "$r/world.txt" && break; kill -0 $g 2>/dev/null || break; done; kill -9 $g 2>/dev/null; wait $g 2>/dev/null
  cp "$r/world.txt" "$o/$name~$seed" 2>/dev/null || echo "NO WORLD: $name $seed: $(tail -1 "$r/log" | cut -c1-140)"; rm -rf "$r"
}
for v in "${V[@]}"; do for s in "$@"; do n=$((n + 1)); one "$v" "$s" $((4200 + n)) & [ $((n % ${JOBS:-4})) = 0 ] && wait; done; done; wait
python3 - "$o" <<'Q'
import os, sys, collections
d = sys.argv[1]; R = collections.OrderedDict()
for f in sorted(os.listdir(d)):
    v, s = f.split("~"); L = [l.rstrip("\n").split("|") for l in open(os.path.join(d, f))]; R.setdefault(v, []).append((s, [l[1].strip() for l in L if l[0] == "MISSING"], {l[1].strip(): int(l[2]) for l in L if l[0] == "ok"}, [l for l in L if l[0] == "towns"][0]))
for v, W in R.items():
    print("%-14s %d worlds: missing %s; industries %s" % (v, len(W), " ".join(str(len(m)) for _, m, _, _ in W), " ".join(str(sum(o.values())) for _, _, o, _ in W))); c = collections.Counter(x for _, m, _, _ in W for x in m)
    if c: print("     missing:", ", ".join("%s %d" % t for t in c.most_common()))
    print("     towns:", "; ".join("%s, %s" % (t[1], t[2]) for _, _, _, t in W))
Q
rm -rf "$o"
