#!/usr/bin/env python3
"""CZTR Bridges with its two unfinished road bridges and its two unfinished railway bridges finished. Usage: cztr_bridges_roads.py <CZTR_Bridges.grf> <out.grf>
Then airports/repack.py <out.grf> CZTR_Bridges_roads.grf, xz -9e, and the checksum it prints into installer/openttd.cfg, build/openttd.cfg and, with
start-screen/new-checksum.py, into the world behind the main menu.

CZTR Bridges 0.9.1 has railway pictures as placeholders for the road version of bridge 2 (concrete arch) and bridge 3
(short concrete). This writes a copy in which both use the set's own finished concrete road bridge, bridge 9.
The railway version of bridges 11 and 12 (Koridor 1 and 2) are placeholders too: some pictures of the stone viaduct,
bridge 1, in the wrong places. The deck stood in front of the trains and hid them, and the ends on level land were a
railing without a track. In the copy both use all pictures of bridge 1, each in its place.
No picture is changed or added: only the tables that say which picture goes where. The copy gets an id and a name of
its own.
The set is by the CZTR Team, licence CC BY-SA 3.0; this copy is under the same licence.
"""
import hashlib, struct, sys
SRC_MD5 = "79215134bdded113f80df3455881ed14"           # of the data section, as the game computes it: version 0.9.1
NEW_ID, NAME = b"OT\x03\x01", "CZTR Bridges 0.9.1 + road bridges"
DESC = ("CZTR Bridges by the CZTR Team, with the road version of the concrete arch and of the short concrete bridge drawn "
        "by the set's own second concrete bridge, and the railway version of Koridor 1 and 2 by its stone viaduct. "
        "Changed for OpenTTD Together, 2026-12-27. Licence CC BY-SA 3.0.")
SIG = b"\x00\x00GRF\x82\r\n\x1a\n"
raw = open(sys.argv[1], "rb").read()
assert raw[:10] == SIG, "not a version 2 GRF"
off = struct.unpack("<I", raw[10:14])[0]; data, rest = raw[14:14 + off], raw[14 + off:]
assert hashlib.md5(raw[:14 + off]).hexdigest() == SRC_MD5, "another version of the set: look at its tables first"
comp, S, i = data[:1], [], 1
while True:
    n = struct.unpack("<I", data[i:i + 4])[0]
    if n == 0: tail = data[i:]; break
    S.append((data[i + 4], data[i + 5:i + 5 + n])); i += 5 + n
pseudo = lambda b: (0xff, b)
# 1. what each bridge has now: its tables, and which reserved picture (param number) goes into which place
tables, last6 = {}, None
for t, b in S:
    if t != 0xff: continue
    if b[0] == 0x06:
        last6, k = {}, 1
        while b[k] != 0xff:
            p, size, o = b[k:k + 3]; k += 3
            if o == 0xff: o = struct.unpack("<H", b[k:k + 2])[0]; k += 2
            last6[o] = p
    elif b[0] == 0x00 and b[1] == 6 and b[5] == 0x0d:
        assert b[2] == b[3] == b[7] == 1 and len(b) == 136
        tables[b[4], b[6]] = (b[8:], {(o - 8) // 4: p for o, p in (last6 or {}).items()}); last6 = None
    elif b[0] == 0x0a: last6 = None
RAIL, ROAD = range(0, 8), range(8, 16)
SAVE = {2: (0x70, 0x48, 24), 3: (0x71, 0x60, 14)}      # bridge: where its first picture number is kept, params for all, how many
STONE, KORIDOR = (1, 0x72, 34), {11: 0x73, 12: 0x74}      # the same for the stone viaduct, whose first 34 pictures are the railway's, and for the two that take them
KEEP = {**{b: k for b, (k, _, _) in SAVE.items()}, STONE[0]: STONE[1], **KORIDOR}
OWN, OWN_COUNT = 0x00, 44                               # params for the pictures of the bridge itself: nothing after bridge 12 needs what they held
out, reserve, done, koridor = [], None, False, False
for t, b in S:
    if t == 0xff and b[:6] == b"\x0d\x00\x00\x00\xfe\xff":                  # "reserve pictures": the next bridge begins
        if reserve == 9 and not done:
            # 2. params 0.. still hold bridge 9's pictures here: write both bridges' tables anew
            for br, (keep, first, count) in SAVE.items():
                out += [pseudo(bytes([0x0d, first + k, 1, keep, 0xff]) + struct.pack("<I", k)) for k in range(count)]
                for tab in range(7):
                    own, ownp = tables[br, tab]; new, newp = tables[9, tab]
                    entry = bytearray(own); patch = b""
                    entry[32:64] = new[32:64]                                 # the road half, bridge 9's
                    for j in RAIL:
                        if j in ownp: patch += bytes([first + ownp[j], 2, 8 + 4 * j])
                    for j in ROAD:
                        if j in newp: patch += bytes([newp[j], 2, 8 + 4 * j])
                    out += [pseudo(b"\x06" + patch + b"\xff"), pseudo(bytes([0, 6, 1, 1, br, 0x0d, tab, 1]) + bytes(entry))]
            done = True
        reserve = None
    if t == 0xff and b[0] == 0x00 and b[1] == 6 and b[5] != 0x0d: reserve_id = b[4]
    out.append((t, b))
    if t == 0xff and b[:6] == b"\x0d\x00\x00\x00\xfe\xff":
        reserve = reserve_id
        if reserve in KEEP: out.append(pseudo(bytes([0x0d, KEEP[reserve], 0, 0, 0])))    # remember its first picture number
    if t == 0xff and b[0] == 0x00 and b[1] == 6 and b[4] == 12 and b[5] == 0x0d and b[6] == 6:
        # 3. the last table of the last bridge: write the tables of both Koridors anew, the railway half from the stone viaduct
        first = 0x48
        out += [pseudo(bytes([0x0d, first + k, 1, STONE[1], 0xff]) + struct.pack("<I", k)) for k in range(STONE[2])]
        for br, keep in KORIDOR.items():
            out += [pseudo(bytes([0x0d, OWN + k, 1, keep, 0xff]) + struct.pack("<I", k)) for k in range(OWN_COUNT)]
            for tab in range(7):
                own, ownp = tables[br, tab]; new, newp = tables[STONE[0], tab]
                entry = bytearray(own); entry[0:32] = new[0:32]; patch = b""
                for j in RAIL:
                    if j in newp: assert newp[j] < STONE[2]; patch += bytes([first + newp[j], 2, 8 + 4 * j])
                for j in ownp:
                    if j not in RAIL: assert ownp[j] < OWN_COUNT; patch += bytes([OWN + ownp[j], 2, 8 + 4 * j])
                out += [pseudo(b"\x06" + patch + b"\xff"), pseudo(bytes([0, 6, 1, 1, br, 0x0d, tab, 1]) + bytes(entry))]
        koridor = True
assert done and koridor
# 4. an id and a name of its own
def text(s): return b"\xc3\x9e" + s.encode() + b"\0"
def info(b):
    """Rewrites NAME and DESC in the information block, keeps everything else."""
    def walk(k):
        r = b""
        while b[k] != 0:
            kind, cid = b[k:k + 1], b[k + 1:k + 5]; k += 5
            if kind == b"C": sub, k = walk(k); r += kind + cid + sub
            elif kind == b"T":
                e = b.index(b"\0", k + 1); s = b[k:e + 1]; k = e + 1
                if cid == b"NAME": s = b[e - len(s) + 1:e - len(s) + 2] + text(NAME)
                if cid == b"DESC": s = s[:1] + text(DESC)
                r += kind + cid + s
            else: size = struct.unpack("<H", b[k:k + 2])[0]; r += kind + cid + b[k:k + 2 + size]; k += 2 + size
        return r + b"\0", k + 1
    return b[:1] + walk(1)[0]
for k, (t, b) in enumerate(out):
    if t == 0xff and b[:1] == b"\x08": out[k] = pseudo(b[:2] + NEW_ID + text(NAME) + text(DESC))
    if t == 0xff and b[:1] == b"\x14": out[k] = pseudo(info(b))
assert out[0][0] == 0xff and len(out[0][1]) == 4
out[0] = pseudo(struct.pack("<I", len(out) - 1))
new = comp + b"".join(struct.pack("<I", len(b)) + bytes([t]) + b for t, b in out) + tail
grf = SIG + struct.pack("<I", len(new)) + new + rest
open(sys.argv[2], "wb").write(grf)
print("%s|%s|%s" % (NEW_ID.hex().upper(), hashlib.md5(grf[:14 + len(new)]).hexdigest(), sys.argv[2].split("/")[-1]))
