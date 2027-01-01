# The icons, the sign and the letters

| | |
|---|---|
| `objects.py`, `order.py` | the drawings of the ribbon, in Blender, and the order of its buttons |
| `menu_objects.py`, `menu_order.py` | those of the menus, the building tools, the main menu, and the windows of vehicles, depots and groups |
| `more_objects.py` | the drawings since version 5.1: what can be done for a town, the tools for tramways, the loading dock, what stands on the mouse pointer. Where a name is in both files, this one counts |
| `worlds.py` | the four worlds of the window for a new game, in Blender |
| `compose.py`, `menu_compose.py` | make icons in twelve sizes out of the drawings: shrunk in linear light, made crisp, with a dark rim; smoke goes over them |
| `marks.py` | the small marks of lists and window frames, drawn for each size by itself |
| `pointers.py` | the mouse pointer, the sign that holds the tool in hand, and the hourglass, for nine sizes of the interface |
| `plates.py` | the vehicles behind the names of stations, and the sign for a part below the ground. Only their shapes: the program gives them the colour of the company |
| `toolbar_icons.py` | packs all of them, and the sign, into the file the program reads |
| `loading_screen.py`, `side_train.py` | the pictures of the loading screen in a small file of their own, which the program reads before everything else: the sign, the train that runs on the bar, and its smoke; and that train, in Blender |
| `cargoes.py` | the pictures of the cargoes for the cargo flow, drawn as lines and faces for each size, into a file of their own, `cargo_icons.grf`; and `src/table/cargo_pictures.h`, the program's list of them with the colour of the button of each |
| `header.py` | writes the program's own lists of the icons, marks and pointers, `src/table/toolbar_icons.h` |
| `pack-all.sh` | all of that in one go, in two minutes |
| `logo/`, `font/` | the sign over the main menu, and its letters; the font of the main menu, made from Overpass |
| `drawings/` | the rendered drawings, 448 pixels wide |
| `black.py` | finds surfaces that lie in the same place, which the renderer draws black |
| `sheets.py` | lays the pictures of a graphics set on numbered sheets, to choose from |
| `tests/` | the running game on 22 sizes of screen, every button compared with its icon; the window changing its size; languages from right to left; without the files; every window of the game |

A new icon: a function in `more_objects.py`, its name in `menu_order.py`, a drawing with `SAMPLES=160` for `drawings/`, then `header.py`, the number of icons in `src/table/sprites.h`, and `pack-all.sh`. Fewer samples are for trying only: such a drawing is coarse and never goes into `drawings/`.
