#!/usr/bin/env python3
"""Stores the pictures of a graphics set as they are instead of in the set's own weak packing, so that a zip can pack them well. No pixel
and no byte of the rest changes, and the game sees the same set: its fingerprint leaves the pictures out.   repack.py <in.grf> <out.grf>"""
import hashlib, struct, sys, zlib
def unpack(d, p, need):
    out = bytearray()
    while len(out) < need:
        c = d[p]; p += 1
        if c < 128: n = c or 128; out += d[p:p + n]; p += n
        else:
            n = -((c - 256) >> 3); o = (((c - 256) & 7) << 8) | d[p]; p += 1; at = len(out) - o
            if o >= n: out += out[at:at + n]
            else:
                for i in range(n): out.append(out[at + i])
    assert p == len(d) and len(out) == need, (p, len(d), len(out), need); return bytes(out)
literal = lambda raw: b"".join(bytes([len(raw[i:i + 128]) & 127]) + raw[i:i + 128] for i in range(0, len(raw), 128))
def pictures(d):
    p = 14 + struct.unpack_from("<I", d, 10)[0]
    while True:
        i, = struct.unpack_from("<I", d, p)
        if i == 0: yield None, d[p:]; return
        n, = struct.unpack_from("<I", d, p + 4); yield i, d[p + 8:p + 8 + n]; p += 8 + n
def raw(s):                                          # head and pixels; bit 3 of the type: pieces without their empty parts, with the size before them
    t = s[0]; h, w = struct.unpack_from("<HH", s, 2); bpp = 3 * (t & 1) + (t >> 1 & 1) + (t >> 2 & 1)
    return (s[:14], unpack(s, 14, struct.unpack_from("<I", s, 10)[0])) if t & 8 else (s[:10], unpack(s, 10, w * h * bpp))
if __name__ == "__main__":
    d = open(sys.argv[1], "rb").read(); assert d[:10] == b"\0\0GRF\x82\r\n\x1a\n"; end = 14 + struct.unpack_from("<I", d, 10)[0]; out = [d[:end]]; n = 0
    for i, s in pictures(d):
        if i is None: out.append(s)
        elif s[0] == 0xFF: out.append(struct.pack("<II", i, len(s)) + s)
        else: head, px = raw(s); s = head + literal(px); out.append(struct.pack("<II", i, len(s)) + s); n += 1
    o = b"".join(out); open(sys.argv[2], "wb").write(o); same = all(a[0] == b[0] and (a[0] is None or a[1][0] == 0xFF or raw(a[1]) == raw(b[1])) for a, b in zip(pictures(d), pictures(o)))
    print(n, "pictures, every pixel the same:", same, "; fingerprint", hashlib.md5(d[:end]).hexdigest(), hashlib.md5(o[:end]).hexdigest() == hashlib.md5(d[:end]).hexdigest(), "; %.1f MB, in a zip %.2f MB before and %.2f MB now" % (len(o) / 1e6, len(zlib.compress(d, 9)) / 1e6, len(zlib.compress(o, 9)) / 1e6))
