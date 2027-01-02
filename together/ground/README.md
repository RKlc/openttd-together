# The ground, the mouths of tunnels and the excavation

The program paints the land itself (`src/new_ground.cpp`), with large pictures that lie over 16 by 16 squares and go on without a seam. What lies here makes those pictures, and all others that belong to the land. Nothing has to be done for a build of the game: the finished files lie in `media/baseset`.

All of it is drawn at the nearest zoom, where a square is 256 points wide and a level 32 high. The light comes from the right, as on the houses of the towns.

| Script | What it makes |
|---|---|
| `ground.py` | the nine grounds: grass, rough land, earth, rock, sand, dry grass, snow, and rock in sand and in snow |
| `chance.py` | four fields of chance. They decide where the border between two grounds runs |
| `site.py` | the fence, the bank of earth at its foot and the floor of an excavation |
| `earth.py` | the earth in its walls |
| `large.py` | packs a large picture for the program, without loss. One that shows everything twice, as most that repeat with every 16 squares do, is kept by half. `src/large_picture.cpp` reads it |
| `mouth.py` | in Blender: the mouths of tunnels, for railways and for roads |
| `hill.py` | the shape of the hill around a mouth. The program paints it with the ground of the squares around it |
| `water_rocks.py` | the rocks in the sea and on the shore |
| `handle.py` | in Blender: the poles and the digger that the player drags |
| `pictures.py` | packs the last four into `tunnel_mouths.grf` and `tunnel_mouths.dat` |

Each script says at its top how it is called and what it writes.

The view from far away needs no pictures of its own: `src/far_view.cpp` takes its colours from these pictures, and from those of houses, tracks and everything else, while the game runs. New ones change it by themselves.

## Making all of them

With numpy, SciPy and Pillow, and Blender 4.3 for the two that need it. `B` is the folder `media/baseset`, `W` an empty one.

```bash
python3 ground.py $W; python3 chance.py $W; python3 site.py $W fence bank floor; python3 earth.py $W/excavation_earth.dat; python3 water_rocks.py $W/rocks; python3 hill.py $W/hills.dat

for g in grass rough earth rock; do python3 large.py $W/ground_$g.dat 4096 2048 $B/ground_$g.dat bits=4 calm=90,80,70; done
for g in sand steppe snow sandrock snowrock; do python3 large.py $W/ground_$g.dat 4096 2048 $B/ground_$g.dat bits=4 calm=85,68,55; done
python3 large.py $W/ground_chance.dat 4096 2048 $B/ground_chance.dat
python3 large.py $W/excavation_floor.dat 4096 2048 $B/excavation_floor.dat
python3 large.py $W/excavation_earth.dat 2048 768 $B/excavation_earth.dat rgb
python3 large.py $W/excavation_fence.dat 2048 128 $B/excavation_fence.dat all
python3 large.py $W/excavation_bank.dat 2048 64 $B/excavation_bank.dat all

for d in 0 1 2 3; do
	blender -b -P mouth.py -- $W/below/rail $d; KIND=road blender -b -P mouth.py -- $W/below/road $d
	HILL=1 blender -b -P mouth.py -- $W/surface/rail $d; HILL=1 KIND=road blender -b -P mouth.py -- $W/surface/road $d
done
blender -b -P handle.py -- $W/handles
python3 pictures.py $W $B/tunnel_mouths.grf $B/tunnel_mouths.dat
```

## What the program makes of it

- The number of the old picture says which ground a square has. Where two grounds meet, the fields of chance and the height in the fourth channel of the pictures decide for every point which of them lies on top.
- On a slope the large picture is not turned or stretched: each point of the screen gets the point of the ground that lies there. `src/ground_shape.h` knows the shapes of a square.
- The largest size of a picture takes three quarters of its memory and is read only when somebody looks that closely.
- What a NewGRF puts on its own ground stands on the new one. The grass that pictures of tracks and canals bring along is replaced by the ground of the square.
