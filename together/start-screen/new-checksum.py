#!/usr/bin/env python3
"""A graphics set of the package was changed: put its new checksum into the world behind the main menu, which is only shown if every set is exactly
the one it names.   new-checksum.py <opntitle_together.dat> <old checksum> <new checksum>       Nothing else in the world changes."""
import lzma, sys
path, old, new = sys.argv[1], bytes.fromhex(sys.argv[2]), bytes.fromhex(sys.argv[3])
data = open(path, "rb").read(); assert data[:4] == b"OTTX" and len(old) == len(new) == 16
world = lzma.decompress(data[8:]); n = world.count(old)
if n == 0 and new in world: sys.exit("it is there already")
assert n > 0, "this checksum is not in the world"
changed = world.replace(old, new)               # in the list of sets, and in the log of the world where the set was added
packed = data[:8] + lzma.compress(changed, check=lzma.CHECK_CRC32, preset=9 | lzma.PRESET_EXTREME)
assert lzma.decompress(packed[8:]) == changed and len(changed) == len(world)
open(path, "wb").write(packed); print("%d places, %d bytes" % (n, len(packed)))
