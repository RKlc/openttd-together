# The ground, the mouths of tunnels and the excavation

The program paints the land itself (`src/new_ground.cpp`), with large pictures that lie over 16 by 16 squares, those of the fields over 8 by 8, and go on without a seam. What lies here makes those pictures, and all others that belong to the land. Nothing has to be done for a build of the game: the finished files lie in `media/baseset`.

All of it is drawn at the nearest zoom, where a square is 256 points wide and a level 32 high, and in the size of what stands on it: a square is ten metres wide, so a metre is 16 points, a parked car 67 long and a blade of grass two or three. By and large the ground is calm, and what gives it life is small. So it does not draw the eye away from what people have built. The light comes from the right, as on the houses of the towns.

| Script | What it makes |
|---|---|
| `ground.py` | the nine grounds: grass, rough land, earth, a mown meadow, sand, dry grass, snow, and stones in sand and in snow |
| `fields.py` | the crops of the farms: grain, and crops in wide rows, both at five moments of the year |
| `hay.py` | in Blender: haycocks, bales of straw and a large stack around a pole |
| `things.py` | packs them into `ground_things.dat`, which `src/ground_things.cpp` reads |
| `chance.py` | four fields of chance. They decide where the border between two grounds runs |
| `site.py` | the fence, the bank of earth at its foot and the floor of an excavation |
| `earth.py` | the earth in its walls |
| `large.py` | packs a large picture for the program, without loss. One that shows everything twice, as most that repeat with every 16 squares do, is kept by half. `src/large_picture.cpp` reads it |
| `mouth.py` | in Blender: the mouths of tunnels, for railways and for roads, as they stand in an excavation and on the surface. There those side by side share one wall |
| `hill.py` | the shape of the bank around a mouth, alone and beside others. The program paints it with the ground of the squares around it |
| `water_rocks.py` | the rocks in the sea and on the shore |
| `handle.py` | in Blender: the poles and the digger that the player drags |
| `pictures.py` | packs the last four into `tunnel_mouths.grf` and `tunnel_mouths.dat` |

Each script says at its top how it is called and what it writes.

The view from far away needs no pictures of its own: `src/far_view.cpp` takes its colours from these pictures, and from those of houses, tracks and everything else, while the game runs. New ones change it by themselves.

## Making all of them

With numpy, SciPy and Pillow, and Blender 4.3 for the three that need it. `B` is the folder `media/baseset`, `W` an empty one.

```bash
python3 ground.py $W; python3 fields.py $W; python3 chance.py $W; python3 site.py $W fence bank floor; python3 earth.py $W/excavation_earth.dat; python3 water_rocks.py $W/rocks; python3 hill.py $W/hills.dat

for g in grass rough earth meadow sand steppe snow sandrock snowrock; do python3 large.py $W/ground_$g.dat 4096 2048 $B/ground_$g.dat bits=4 calm=96,92,88; done
for f in {grain,rows}_{ploughed,young,green,ripe,harvested}; do python3 large.py $W/field_$f.dat 2048 1024 $B/field_$f.dat bits=4 calm=96,92,88; done
python3 large.py $W/ground_chance.dat 4096 2048 $B/ground_chance.dat
python3 large.py $W/excavation_floor.dat 4096 2048 $B/excavation_floor.dat
python3 large.py $W/excavation_earth.dat 2048 768 $B/excavation_earth.dat rgb
python3 large.py $W/excavation_fence.dat 2048 128 $B/excavation_fence.dat all
python3 large.py $W/excavation_bank.dat 2048 64 $B/excavation_bank.dat all

for d in 0 1 2 3; do
	for k in rail road; do
		KIND=$k blender -b -P mouth.py -- $W/below/$k $d
		for r in 0 1 2 3; do HILL=1 KIND=$k ROW=$r blender -b -P mouth.py -- $W/surface/$k-$r $d; done
	done
done
blender -b -P handle.py -- $W/handles
SAMPLES=64 blender -b -P hay.py -- $W/hay; python3 things.py $W/hay $B/ground_things.dat
python3 pictures.py $W $B/tunnel_mouths.grf $B/tunnel_mouths.dat
```

## What the program makes of it

- The number of the old picture says which ground a square has. Where two grounds meet, the fields of chance and the height in the fourth channel of the pictures decide for every point which of them lies on top.
- On a slope the large picture is not turned or stretched: each point of the screen gets the point of the ground that lies there. `src/ground_shape.h` knows the shapes of a square.
- The light on the hills is worked out from the heights around each square (`src/land_light.cpp`). Hills are round, but the upper edge of a slope is a little brighter and its foot a little darker, so that one sees where a level ends.
- Where land meets a town, a road or a factory, grass grows out of the sand, and a soft shadow lies on the ground.
- The first corner of a field decides what grows on all of it and where its rows run to. A strip of grass lies around it. Where one square of it is farther than the next one, the border between them is ragged (`src/crop_field.cpp`).
- Where the original game has rocks in the grass, hay stands now: haycocks, and here and there a large stack. In sand and snow there are still stones.
- Thin lines show the squares while the player holds a tool for the land, or always (`src/ground_grid.cpp`). They are no part of a picture.
- The largest size of a picture takes three quarters of its memory and is read only when somebody looks that closely.
- What a NewGRF puts on its own ground stands on the new one. The grass that pictures of tracks and canals bring along is replaced by the ground of the square.
