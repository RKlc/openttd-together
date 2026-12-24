# Tests

What the unit tests cannot show. They run in the work folder; [`../README.md`](../README.md) says how to set it up. Each script says at its top what it does and how it is started.

| | |
|---|---|
| **Several players** | |
| `net.py`, `series.sh`, `two.sh` | one world played over the network by several programs, each player giving random orders of every kind: do they stay in step? |
| `recount.sh` | one world alone: after every order, the tracks and roads of every company are counted anew |
| `fresh.sh`, `fresh.py` | which start values were forgotten: all new memory is filled with one byte |
| `pair.sh`, `pair-game.sh`, `monkey.sh` | two Windows installations of the package under Wine: host, search, join, and build with mouse and keyboard |
| `coordinator.sh` | OpenTTD's service for invite codes on this computer, to try them without touching the real one |
| **Worlds and saved games** | |
| `worlds.sh`, `new-maps.sh` | what a new world contains, and what the game complains about |
| `saves.py` | saves every few days and loads every one of them again |
| `soak.sh`, `sim.py` | long runs with computer players, with the game checking its own books every month |
| **Pictures** | |
| `show.py`, `showcase/` | builds everything the graphics sets draw, side by side, and takes its pictures |
| `looks.py` | every airport with building tile by tile off and on, compared pixel by pixel |
| `screen.sh` | the game on a screen that nobody sees, driven by mouse, keyboard and console |
| **Test programs** | |
| `hooks.sh`, `hooks/` | builds a program with one of the test hooks in it, and takes the hook out of the source again. Such a program is never handed out. |
