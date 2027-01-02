#!/usr/bin/env python3
"""Names the values in which a host and a player who joined it were different (hooks/debug-digest.py).
    digest-diff.py <digest-server-n.bin> <digest-client.bin> [<cachecheck.cpp of that program, with the hook in it>]"""
import struct, sys
def read(p):
    b = open(p, "rb").read(); return [struct.unpack_from("<IIQ", b, i) for i in range(0, len(b), 16)]
a, b = read(sys.argv[1]), read(sys.argv[2]); src = open(sys.argv[3], encoding="utf-8").read().split("\n") if len(sys.argv) > 3 else []
text = lambda n: src[n - 1].strip() if 0 < n <= len(src) else ""
print("%d values of the host, %d of the player" % (len(a), len(b))); groups = {}
for g in {x[1] for x in a + b}:
    x, y = [v for v in a if v[1] == g], [v for v in b if v[1] == g]; shown = 0
    if x == y: continue
    i = next((i for i, (v, w) in enumerate(zip(x, y)) if v != w), min(len(x), len(y)))
    print("group %08x: %d and %d values, the first difference is number %d" % (g, len(x), len(y), i))
    for i, (v, w) in enumerate(zip(x, y)):
        if v == w: continue
        if v[0] != w[0]: print("  from here on they are about different things: line %d %s / line %d %s" % (v[0], text(v[0]), w[0], text(w[0]))); break
        head = next((x[j] for j in range(i, -1, -1) if ".index.base()" in text(x[j][0]) or "->index.base()" in text(x[j][0])), None) if src else None
        print("  line %d %s: host %d (0x%X), player %d (0x%X)%s" % (v[0], text(v[0]), v[2], v[2], w[2], w[2], "   of number %d, %s" % (head[2], text(head[0])) if head else "")); shown += 1
        if shown > 25: print("  ..."); break
