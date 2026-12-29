# Tests

What the unit tests cannot show. They run in the work folder; [`../README.md`](../README.md) says how to set it up. Each script says at its top what it does and how it is started.

Without a graphics card SDL shows the window of the game through a renderer that works on the processor (Mesa's llvmpipe). That one takes several cores, and version 25.0.7 has a fault of its own that ends the game once in a while: it gives memory back that one of its threads still writes into. So all scripts but `opengl.sh` switch it off with `SDL_FRAMEBUFFER_ACCELERATION=0`; whoever starts the game by hand on such a computer should do the same.

| | |
|---|---|
| **Several players** | |
| `playback.sh`, `playback.md` | a recording that a player has sent: the same game played again without a screen, or in the window up to the moment in question; and how the recording itself is tried |
| `net.py`, `series.sh`, `two.sh` | one world played over the network by several programs, each player giving random orders of every kind: do they stay in step? |
| `track.sh` | a robot presses the buttons of trains at random on long lines without signals. Does track stay booked for nobody, does a train lack a part of its way, does one stand still for good? |
| `depots.sh` | a player who does nothing but work in the depots of a saved world, on the surface and below the ground, mostly with trains: buys, drags, sells, turns, copies, refits, replaces. After every order every train and road vehicle of the world is looked at, and the clicked wagons must have gone where they were dropped, and nothing else may have moved. With `TRAINS=2` it also compares what the game keeps ready with a fresh count. The same player works over the network when `PX_DEPOTS` is set for `net.py` |
| `recount.sh` | one world alone: after every order, the tracks and roads of every company are counted anew |
| `fresh.sh`, `fresh.py` | which start values were forgotten: all new memory is filled with one byte |
| `pair.sh`, `pair-game.sh`, `monkey.sh` | two Windows installations of the package under Wine: host, search, join, chat, build with mouse and keyboard for as long as wanted, leave, continue together, and play on |
| `depot-robot.sh` | in both games of `pair-game.sh`, which `STAY=1` leaves open: a player who does nothing but place and turn train depots, whole and alone, with double clicks and over whatever stands there |
| `coordinator.sh` | OpenTTD's service for invite codes on this computer, to try them without touching the real one |
| [`play/`](play/README.md) | up to four players with a real mouse and keyboard and with a goal: they draw a line, buy a train, give it orders, build together, talk, leave and come back. Each use case is a text file, easy to write; the last line has to say "NOTHING IS WRONG" |
| **Worlds and saved games** | |
| `worlds.sh`, `new-maps.sh` | what a new world contains, and what the game complains about |
| `saves.py` | saves every few days and loads every one of them again |
| `continue.sh`, `first-button.py` | leaves a game and comes back to it with the first button of the main menu: alone, as the host, in Slovak, in Arabic, on a small screen, after two games, with a saved game of somebody else, after the scenario editor |
| `soak.sh`, `sim.py` | long runs with computer players, with the game checking its own books every month |
| **Pictures** | |
| `show.py`, `showcase/` | builds everything the graphics sets draw, side by side, and takes its pictures; section 11 lets road works loose on tram track (`show.py 11 works --no-shots --game /opt/px/dev`, it has to say "cleared"); in section 12 only depots back to back join the lines, so every train has to pass through them (`show.py 12 doubles --no-shots --game /opt/px/dev --set vehicle.drive_through_train_depot=true`; "through the depots" in its log has to count all its trains, and none without the setting) |
| `looks.py` | every airport with building tile by tile off and on, compared pixel by pixel |
| `screen.sh` | the game on a screen that nobody sees, driven by mouse, keyboard and console |
| `studio.sh` | the same kept open between the photographs: one game, any saved game, size and language, windows opened by name |
| `storm.sh` | a storm of windows: they open, move, change their size and close many times a second, look, size and language change, and a mouse clicks everywhere. Does the program live through it? With `FROM=menu` or `FROM=editor` the wild mouse alone, in the main menu or in the scenario editor, without a way to the internet |
| `places.sh` | the windows open where the player left them, and orders and details beside the window of their vehicle: with a real mouse, every window of the game at a corner of the screen, every kind of vehicle everywhere |
| `stops.sh` | the markers on the map at the stops of a vehicle: does anything of them stay behind when another vehicle is chosen, the map scrolls or is seen from nearer, or they are switched off? In both looks, compared with the screen drawn anew |
| `speed.sh` | is the light look as fast as the old one? |
| `letters.sh`, `letters.cpp` | can any text end the game on Windows, where the system shapes our letters? Every text of every language and thousands of random ones, under Wine |
| `opengl.sh` | the game drawing with OpenGL, as on every computer with a graphics card: pointer and windows compared with the plain way pixel by pixel, then a storm of windows |
| `lost-texts.sh` | which translations does the game leave out, because they do not fit their English original? It has to say "none" |
| **When something goes wrong** | |
| `faults.sh` | every check of the interface that failed in any run and did not end the game. After a round of tests it has to say "none" |
| `crash.sh` | a crash on purpose in the Windows installation, and all that follows: the window, the report, the zip, the line of the source, the saved world |
| `read-crash.sh` | reads a crash report, or the zip of `SEND-LOG.cmd`: which line of the source was running, who called it, and what the player did last |
| **Test programs** | |
| `hooks.sh`, `hooks/` | builds a program with one of the test hooks in it, and takes the hook out of the source again. Such a program is never handed out. `debug-signs.py` gives the towns the five ratings in turn, so that every colour of the numbers behind their names can be seen (`moods`), makes the names see-through (`signs 1`), and measures how long they take (`namestime 50`). `debug-windows.py` opens any window from the console; [`all-windows.sh`](../icons/tests/all-windows.sh) photographs all of them with it, and lists every text that is hard to read and every text that is cut, because it has too little room. `debug-places.py` opens them all at one place, for `places.sh`. `debug-opengl.py` lets the game draw with a simulated graphics card, for `opengl.sh`. `debug-stops.py`, after `debug-windows.py`, shows markers of every kind and the ways of two vehicles, for `stops.sh`. `debug-orders.py`, after `debug-windows.py`, gives a vehicle one order of every kind and measures the window with its orders: `orders-check all` looks at every button in every language, at every width and size, and the last line of the log has to say "0 faults". It also takes commands for the console from a file, which is safer than typing on a busy machine. `debug-bridges.py` builds every kind of bridge in both directions with `bridges-show road`, sends traffic over the suspension bridges, and says in the log how many near sides and pillars come from another graphics set than their far side: it has to be 0. `debug-track.py` is the robot for `track.sh`, and tells `play/` whether track is booked for nobody (`held`); `debug-play.py` lets `play/` see what a player sees. `debug-pictures.py` buys every vehicle of all graphics sets with every load that it can carry, and lists those that have no picture with one: `pictures-check`, and the last number of its last line has to be 0. `debug-watch.py` watches how the trains and road vehicles of a saved game follow their orders: every trip from one order to the next is a line in a table, with the steps that the vehicle stood, waited for its timetable or found no way. Its commands give a vehicle other orders while the game runs, so that two ways of doing it can be compared. |
