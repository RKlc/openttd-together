# The start screen

The world behind the main menu is a saved game of its own, [`media/baseset/opntitle_together.dat`](../../media/baseset). It is drawn by the graphics sets that the installer brings. The program loads it as soon as it knows which sets there are; if one is missing, it takes the start screen of OpenTTD instead.

| | |
|---|---|
| `scene/` | a game script that builds everything on an empty map: city, streets, trams, two railway rings, two airports, harbour, trucks, farms, and the signs that move the view |
| `scene/pieces.scr` | the two railway stations, piece by piece |
| `make-scene.sh` | runs it and leaves the finished world: `make-scene.sh <out folder> <seed>`, three minutes |
| `add-script.py` | gives a finished world the name of a game script, so that the script works on it when it is loaded |
| `new-checksum.py` | after a change of a set: the world names each set by its checksum, and without the right one the program takes the start screen of OpenTTD |

The city begins small. High houses only come where many people live already, so the script lets it grow for two years and builds its middle anew, a quarter of the blocks at a time.

A second run of the script would give another city, because the houses grow at random. So a city that stands already is only changed in places: `WORLD=../../media/baseset/opntitle_together.dat make-scene.sh <out folder> 42` lets `Mend()` in `scene/main.nut` sell the trains, build the two stations anew and send new trains on their way. It leaves every house where it is, and takes a minute. The city in `media/baseset` was made with the seed 42 and changed twice since then.

The two stations are made of the pieces of a graphics set. No script can name such pieces, so [`scene/pieces.scr`](scene/pieces.scr) lays them with the test commands of [`debug-scene.py`](../tests/hooks/debug-scene.py), and the script waits for them and joins the tracks. So `PROGRAM` has to be a program with that hook: `bash tests/hooks.sh /opt/px/scene debug-windows.py debug-scene.py`. The world that comes out of it is a usual saved game, and every program can load it.

Whatever could not be built is written as a line with `FAIL`. Each line of trams goes round a row of blocks, always the same way, so no tram has to turn in a street.

With `SCAN=1`, `make-scene.sh` only says where the ground of a seed has a village or water in the way. `SHOTS="64:64 79:60"` photographs places as the start screen shows them.
