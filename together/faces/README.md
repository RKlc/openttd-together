# The faces of the managers

A manager is one of fourteen people, or is put together out of their parts in the window *Face of the Manager*. The game draws the faces from two files that are made here: [`painted_faces.dat`](../../media/baseset/painted_faces.dat), 305 pictures, and [`painted_faces.h`](../../src/table/painted_faces.h), which says what each of them is and where it belongs.

| | |
|---|---|
| [`people/`](people) | the fourteen people, each painted twice, 560 x 720: `<name>.png` finished, and `<name>-bare.png` without hair, beard, glasses, hat and suit. *lady* is Granny, *baron* the railway baron |
| [`heads/`](heads) | four more bare heads, for whoever wants to begin with one |
| [`traced/`](traced) | what was drawn by eye on the enlarged paintings: ears, noses, eyebrows, the brims of hats, the frames of glasses, collars, and slips of the painter |
| `cut.py`, `painting.py`, `landmarks.py` | cut the paintings into parts |
| `join.py` | names, order, colours, and what the small pictures of the window show |
| `game_files.py` | packs the pictures without any loss, and writes the table |
| `icons.py` | the small drawings on the buttons of the window, `src/table/face_icons.h` |

## Where the paintings come from

The people are invented. They were painted with a picture generator on a computer of our own: FLUX.2 [klein] 4B by Black Forest Labs with the text model Qwen3-4B, both under the Apache License 2.0, run by stable-diffusion.cpp, under the MIT licence. It was given the words for a type, such as an old investor or a captain, never a name, and no photograph of anybody. The bare picture was then painted from the finished one, with the request to change nothing but what is taken off.

The paintings, and everything made of them here, are under the GNU General Public License, version 2, like the game.

## Make the files again

```bash
python3 -m venv env && env/bin/pip install numpy pillow opencv-contrib-python-headless mediapipe pymatting scipy
curl -O https://storage.googleapis.com/mediapipe-models/face_landmarker/face_landmarker/float16/latest/face_landmarker.task
curl -O https://storage.googleapis.com/mediapipe-models/image_segmenter/selfie_multiclass_256x256/float32/latest/selfie_multiclass_256x256.tflite
env/bin/python cut.py kit                      # a minute and a half on eight cores; the names of some people after it cut only these again
env/bin/python game_files.py kit ../..         # half a minute
python3 icons.py ../..
```

They come out the same to the last bit.

## Another person

1. Two paintings in the size and the posture of the others: finished, and bare in a black shirt, with the head in exactly the same place.
2. A line in `traced/people.json` with what the person wears, the ear and the edge of the nose in `traced/points.json`, both eyebrows in `traced/brows.json`, and, if there are any, the underside of the hat in `brims.json` and the frame in `glasses.json`. The points are counted from the upper left corner of the painting.
3. The name in `join.py`, and a text `STR_PAINTED_FACE_<NAME>`.

**New parts go to the end of each list, never between.** Saved games and the settings of the players hold the numbers of the parts.

Then look at each new part alone on a plain green ground, and on several heads. What was cut badly is seen there and nowhere else.

## How a face is put together

[`painted_face_drawing.cpp`](../../src/painted_face_drawing.cpp) does it while the game runs. Every head has 34 points: the corners of the eyes, the root and the tip of the nose, the ear, the temples, the ends of the collar, and so on. A part knows where these points were on the head on which it was painted. It is moved and bent until its points lie on those of the head that wears it now:

- An eyebrow follows the line of the brow below it with six points.
- Glasses sit on the root of the nose, hang on the ear, and move with the size of the nose.
- A hat becomes as wide as the head at the height of its brim, and the hair below it is pressed flat.
- A coat holds on to both sides of the neck.

Skin around eyes, nose and mouth is not taken over with its colour. Only what is lighter and darker comes along, so a nose fits a head of any colour.

`tests/hooks/debug-faces.py` writes faces from a list as pictures, with the time that each one took.

## What was learned

- Masks from a network, and rules that go by colour, leave crumbs. An outline that somebody has drawn by eye on an enlarged picture does not.
- What lies below hair, glasses and eyebrows cannot be guessed. So everybody was painted bare as well.
- The colour of a point that is covered only half is never kept. It takes the colour of the nearest one that is covered fully; otherwise a line of the old background goes around everything.
- White hair in front of a light background, and everything behind a beard, has to be traced.
