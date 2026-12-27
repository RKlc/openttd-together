# The start screen

The world behind the main menu is a saved game of its own, [`media/baseset/opntitle_together.dat`](../../media/baseset). It is drawn by the graphics sets that the installer brings. The program loads it as soon as it knows which sets there are; if one is missing, it takes the start screen of OpenTTD instead.

| | |
|---|---|
| `scene/` | a game script that builds everything on an empty map: city, streets, trams, two railway rings, two airports, harbour, trucks, farms, and the signs that move the view |
| `make-scene.sh` | runs it and leaves the finished world: `make-scene.sh <out folder> <seed>`, two minutes |
| `new-checksum.py` | after a change of a set: the world names each set by its checksum, and without the right one the program takes the start screen of OpenTTD |

The city begins small. High houses only come where many people live already, so the script lets it grow for two years and builds its middle anew, a quarter of the blocks at a time.

With `SCAN=1`, `make-scene.sh` only says where the ground of a seed has a village or water in the way. `SHOTS="64:64 79:60"` photographs places as the start screen shows them.
