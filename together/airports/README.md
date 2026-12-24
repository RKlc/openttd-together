# The pictures of airports

*Temporal8 Real Airports* draws each airport in one direction only, and nothing for the parts that a player adds. This set, `Airport_Parts.grf`, fills that gap: concrete, taxi lines that follow the tracks, runways, stands, hangars, towers and terminals, in all four directions and in the company's colour. No picture of another set is in it.

| | |
|---|---|
| `surfaces.py` | paints everything flat |
| `buildings.py`, `render.sh` | the buildings, in Blender |
| `cut.py`, `pack.py`, `once.py`, `slim.py` | cut the pictures out, put them into a set, keep each only once, and make the file small in a zip |
| `build-set.sh` | all of that. Everything but the rendering takes some minutes |
| `Airport_Parts.grf.xz` | the finished set |
| `view.sh`, `ui.sh`, `scenes/` | look at it in the running game |
| `repack.py`, `setpics.py` | store any set's pictures so that a zip packs them well; look at the pictures of a set |
