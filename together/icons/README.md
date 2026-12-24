# The icons, the sign and the letters

| | |
|---|---|
| `objects.py`, `order.py` | the drawings of the ribbon, in Blender, and the order of its buttons |
| `menu_objects.py`, `menu_order.py` | those of the menus, the building tools and the main menu |
| `compose.py`, `menu_compose.py` | make icons in eleven sizes out of the drawings: shrunk in linear light, made crisp, with a dark rim |
| `toolbar_icons.py` | packs them, and the sign, into the file the program reads |
| `header.py` | writes the program's own list of the icons, `src/table/toolbar_icons.h` |
| `pack-all.sh` | all of that in one go, in half a minute |
| `logo/`, `font/` | the sign over the main menu, and its letters; the font of the main menu, made from Overpass |
| `drawings/` | the rendered drawings, 448 pixels wide |
| `black.py` | finds surfaces that lie in the same place, which the renderer draws black |
| `tests/` | the running game on 22 sizes of screen, every button compared with its icon; the window changing its size; languages from right to left; without the file |

A new icon: a function in `menu_objects.py`, its name in `menu_order.py`, then `pack-all.sh` and `header.py`.
