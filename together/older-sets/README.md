# Small files in place of older releases

A world needs the very release of a graphics set that it was begun with, and the city behind the main menu is such a world. But nearly all pictures of an older release are in the newer one too, byte for byte. So seven older releases, 981 MB, lie here as small files: what only they have, 52 MB, and 24 MB when packed.

| | |
|---|---|
| `*.grf.xz` | the small files, packed. They go to `newgrf/older-sets/` in the game: [`installer/modules/65-older-sets`](../installer/modules/65-older-sets) |
| `cut-out.py` | makes them, and compares them with the older releases |
| `releases.csv` | the older releases that they were cut out of: address, size and checksums |

For the game a small file is the older release. Its number, its name and its fingerprint are the same, and a saved game or another player cannot tell it from the whole one. The program takes the missing pictures out of the newer release: [`src/older_sets.cpp`](../../src/older_sets.cpp).

- Without exactly the newer release that a small file was made against, the older release counts as missing, as it would without any file.
- Where a player has the whole older release, that one is used.
- In OpenTTD itself, or in this edition before 7.1, a small file would be a set with most pictures missing. It lies in the folder of the game, so no other game finds it there.

## How such a file is built

It is a graphics set like any other (container version 2). The part without pictures is that of the older release, to the last byte. Then come

1. a table, as a picture with the number 0xFFFFFFFF: length, the mark `smaller-set 1`, a checksum of all that follows, and of the newer release its number, its fingerprint, its size and a checksum of the order of its pictures. Then the count of the pictures that are read from there, and of those that are twice in the small file, and for each of them two numbers: its own, and that of the picture that is the same;
2. the other pictures and sounds, as they were;
3. four zeros.

## When a set gets another release

With each newer release that replaces the one in `installer/pinned.csv`, the small files of that set have to be made again, for they fit only the one that they were made against. A release that is replaced becomes a small file itself.

```bash
python3 cut-out.py make <folder with the older and the newer releases>            # two minutes; the names stand in SETS at its beginning
```

It compares every picture and every sound of every set, and stops when one differs. `readme.txt` in the module names the releases and the authors.
