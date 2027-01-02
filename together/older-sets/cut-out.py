#!/usr/bin/env python3
"""Makes a small file in place of an older release of a graphics set, when nearly all its pictures are in a newer release too, and compares it with the older one.

    cut-out.py make <folder with the releases> [<folder for the small files>]      all that SETS names; each is compared as well
    cut-out.py compare <older release> <newer release> <small file>

A release is a .tar of OpenTTD's server, a .tar.gz, or a .grf. The small files are packed with xz, as the other large pictures of ours are. The README beside this says how such a file is built."""
import hashlib, io, lzma, os, struct, sys, tarfile

HERE = os.path.dirname(os.path.abspath(__file__))
MARK = b"smaller-set 1\n\0\0"                            # what the program looks for: src/older_sets.cpp
TABLE = 0xFFFFFFFF                                       # the number under which the table stands in front of the pictures. No set has so many
SETS = [                                                 # the older release, the newer one, and the name of the small file
    ("4d490106-CZTR_Station_set-2.2.2", "4d490106-CZTR_Station_set-2.3.0", "CZTR_Station_set-2.2.2.grf"),
    ("4d490208-CZTR_Engines_Electric-1.2.1", "4d490208-CZTR_Engines_Electric-1.3.0", "CZTR_Engines_Electric-1.2.1.grf"),
    ("4d490210-CZTR_Engines_EMU-1.2.0", "4d490210-CZTR_Engines_EMU-1.3.0", "CZTR_Engines_EMU-1.2.0.grf"),
    ("4d490211-CZTR_Engines_DMU-1.2.0", "4d490211-CZTR_Engines_DMU-1.3.0", "CZTR_Engines_DMU-1.2.0.grf"),
    ("4d490212-CZTR_Wagons_Passengers-1.3.0", "4d490212-CZTR_Wagons_Passengers-1.4.1", "CZTR_Wagons_Passengers-1.3.0.grf"),
    ("4d490213-CZTR_Wagons_Cargo-1.1.0", "4d490213-CZTR_Wagons_Cargo-1.2.0", "CZTR_Wagons_Cargo-1.1.0.grf"),
    ("4d490217-CZTR_NTU-1.1.0", "4d490217-CZTR_NTU-1.2.0", "CZTR_NTU-1.1.0.grf"),
]


class Set:
    """A graphics set: the part without pictures, and where each picture lies. All sizes of a picture stand behind each other under its number."""
    def __init__(self, path):
        data = lzma.open(path).read() if path.endswith(".xz") else open(path, "rb").read()
        if ".tar" in path:
            with tarfile.open(fileobj=io.BytesIO(data)) as tar:
                inside = [m for m in tar.getmembers() if m.name.lower().endswith(".grf")]
                assert len(inside) == 1, "%s has %d graphics sets" % (path, len(inside))
                data = tar.extractfile(inside[0]).read()
        assert data[:10] == b"\0\0GRF\x82\r\n\x1a\n", path + " is not a graphics set with a part of its own for the pictures"
        self.data, self.begin = data, 14 + struct.unpack_from("<I", data, 10)[0]
        self.pictures, last, p = {}, None, self.begin         # number: [(place, length), ...]
        while (number := struct.unpack_from("<I", data, p)[0]) != 0:
            length = 8 + struct.unpack_from("<I", data, p + 4)[0]
            if number != last:
                assert number not in self.pictures, "picture %d stands at two places" % number
                self.pictures[number] = []
            self.pictures[number].append((p, length))
            last, p = number, p + length
        assert p + 4 == len(data), "%s has something behind its pictures" % path

    def number(self):
        """Its number, out of the first action 8."""
        p = 15
        while (length := struct.unpack_from("<I", self.data, p)[0]) != 0:
            if self.data[p + 4] == 0xFF and self.data[p + 5] == 8: return self.data[p + 7:p + 11]
            p += 5 + length
        raise SystemExit("a set without a number")

    def fingerprint(self):
        """By which the game and a saved world know it: without the pictures."""
        return hashlib.md5(self.data[:self.begin]).digest()

    def order(self):
        """Another one, of the order in which the pictures lie."""
        return hashlib.md5(b"".join(struct.pack("<IQ", n, parts[0][0]) for n, parts in self.pictures.items())).digest()

    def content(self, number):
        """A picture in all its sizes, without its number."""
        return b"".join(self.data[p + 4:p + n] for p, n in self.pictures[number])

    def whole(self, number):
        p, n = self.pictures[number][0][0], sum(n for _, n in self.pictures[number])
        return self.data[p:p + n]

    def is_sound(self, number): return self.data[self.pictures[number][0][0] + 8] == 0xFF


def cut_out(older, newer):
    """The small file: the part without pictures as it is, the table, and the pictures that the newer release does not have. Sounds lie among the pictures and are treated alike."""
    assert older.number() == newer.number(), "these are two releases of different sets"
    there = {newer.content(n): n for n in reversed(newer.pictures)}
    elsewhere, twice, own, here = [], [], [], {}
    for n in older.pictures:
        content = older.content(n)
        if content in there: elsewhere.append((n, there[content]))
        elif content in here: twice.append((n, here[content]))
        else:
            own.append(older.whole(n))
            here[content] = n
    table = newer.number() + newer.fingerprint() + struct.pack("<Q", len(newer.data)) + newer.order() + struct.pack("<II", len(elsewhere), len(twice)) + b"".join(struct.pack("<II", *x) for x in elsewhere + twice)
    table = MARK + hashlib.md5(table).digest() + table
    return older.data[:older.begin] + struct.pack("<II", TABLE, len(table)) + table + b"".join(own) + b"\0\0\0\0"


def compare(older, newer, small):
    """Put the small file and the newer release together as the game does, and compare every picture and every sound with the older release."""
    assert small.data[:small.begin] == older.data[:older.begin], "the part without pictures is another one"
    (p, n), = small.pictures[TABLE]
    table = small.data[p + 8:p + n]
    assert table[:16] == MARK and table[16:32] == hashlib.md5(table[32:]).digest(), "the table is damaged"
    assert table[32:76] == newer.number() + newer.fingerprint() + struct.pack("<Q", len(newer.data)) + newer.order(), "the table is for another release"
    elsewhere, twice = struct.unpack_from("<II", table, 76)
    assert len(table) == 84 + 8 * (elsewhere + twice)
    pairs = list(struct.iter_unpack("<II", table[84:]))
    found = {n: small.content(n) for n in small.pictures if n != TABLE}
    for i, (number, other) in enumerate(pairs):
        assert number not in found, "picture %d is there twice" % number
        found[number] = (newer if i < elsewhere else small).content(other)
    assert found.keys() == older.pictures.keys(), "other pictures than in the older release"
    for number in older.pictures: assert found[number] == older.content(number), "picture %d is another one" % number
    return len(found), sum(older.is_sound(n) for n in older.pictures), elsewhere, twice, sum(len(c) for c in found.values())


def release(folder, name):
    for end in (".tar", ".tar.gz", ".grf"):
        if os.path.exists(path := os.path.join(folder, name + end)): return Set(path)
    raise SystemExit("not there: " + name)


def main():
    if sys.argv[1:2] == ["compare"] and len(sys.argv) == 5:
        print("the same: %d pictures, %d of them sounds; %d are read from the newer release, %d are there twice; %d bytes compared" % compare(*map(Set, sys.argv[2:])))
    elif sys.argv[1:2] == ["make"] and len(sys.argv) in (3, 4):
        out = sys.argv[3] if len(sys.argv) == 4 else HERE
        before = after = packed = 0
        for old, new, name in SETS:
            older, newer = release(sys.argv[2], old), release(sys.argv[2], new)
            path = os.path.join(out, name + ".xz")
            data = lzma.compress(cut_out(older, newer), format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64, filters=[dict(id=lzma.FILTER_LZMA2, preset=9 | lzma.PRESET_EXTREME, dict_size=128 << 20)])
            open(path, "wb").write(data)
            small = Set(path)
            pictures, sounds, elsewhere, twice, _ = compare(older, newer, small)
            print("%-34s %11d bytes before, %9d now, %9d packed; %5d pictures and %d sounds, %5d of them from the newer release, %4d twice" % (name, len(older.data), len(small.data), len(data), pictures - sounds, sounds, elsewhere, twice), flush=True)
            before, after, packed = before + len(older.data), after + len(small.data), packed + len(data)
        print("%-34s %11d bytes before, %9d now, %9d packed" % ("all", before, after, packed))
    else: sys.exit(__doc__)


main()
