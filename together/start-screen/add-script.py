#!/usr/bin/env python3
"""A world that names no game script gets one, so that the script works on it as soon as the world is loaded.   add-script.py <world> <new file> <name of the script>       Nothing else in the world changes."""
import lzma, sys
old, new, name = sys.argv[1], sys.argv[2], sys.argv[3].encode()
data = open(old, "rb").read(); assert data[:4] == b"OTTX" and len(name) < 60
world = lzma.decompress(data[8:]); none = b"\x08\x00\x00\xff\xff\xff\xff\x00\x00"          # one entry of seven bytes: no name, no settings, version -1, no data; and the end of the list
start = world.index(b"GSDT\x03"); at = world.index(none, start); assert at - start < 60, "the world names a script already"
world = world[:at] + bytes([8 + len(name), len(name)]) + name + none[2:] + world[at + len(none):]
open(new, "wb").write(data[:8] + lzma.compress(world, check=lzma.CHECK_CRC32, preset=1))
