#!/usr/bin/env python3
"""Keeps every picture of a graphics set only once: pictures that are the same share one entry. python3 once.py <in> <out>"""
import collections, struct, sys
d = open(sys.argv[1], 'rb').read(); assert d[:10] == b'\0\0GRF\x82\r\n\x1a\n'
start = 14 + struct.unpack_from('<I', d, 10)[0]; p = 15; head = bytearray(); refs = []
while True:
    n = struct.unpack_from('<I', d, p)[0]
    if n == 0: head += d[p:p + 4]; p += 4; break
    if d[p + 4] == 0xFD: refs.append(len(head) + 5)
    head += d[p:p + 5 + n]; p += 5 + n
tail = d[p:start]; assert p <= start
pics = collections.OrderedDict(); q = start
while True:
    i = struct.unpack_from('<I', d, q)[0]
    if i == 0: break
    n = struct.unpack_from('<I', d, q + 4)[0]; pics.setdefault(i, []).append(d[q + 4:q + 8 + n]); q += 8 + n
first, same = {}, {}
for i, parts in pics.items(): same[i] = first.setdefault(b''.join(parts), i)
for r in refs: struct.pack_into('<I', head, r, same[struct.unpack_from('<I', head, r)[0]])
body = b''.join(struct.pack('<I', i) + x for i, parts in pics.items() if same[i] == i for x in parts) + b'\0\0\0\0'
out = d[:10] + struct.pack('<I', 1 + len(head) + len(tail)) + d[14:15] + bytes(head) + tail + body; open(sys.argv[2], 'wb').write(out)
print('%d pictures, %d different, %.1f MB to %.1f MB' % (len(pics), len(set(same.values())), len(d) / 1e6, len(out) / 1e6))
