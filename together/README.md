# How this edition is made

The [program](../src) is the PX patch with our changes. Everything around it is here: the installer, the pictures, and the tests.

| | |
|---|---|
| [`lay-out.sh`](lay-out.sh) | copies the tools of this folder to the places in the work folder where they expect each other |
| [`build/`](build) | builds the program for Linux and for Windows, on Linux |
| [`installer/`](installer) | the setup file, the parts of the game, and the script that lays the finished game out of them |
| [`release/`](release) | what lies beside the setup file in a release, so that an installed game can fetch what it needs and what is new, and the tool that makes it |
| [`icons/`](icons) | icons of the ribbon, the menus, the tools and the windows; small marks, mouse pointers and the worlds for a new game; the sign; the letters |
| [`start-screen/`](start-screen) | the world behind the main menu: a script that builds a city, its railway, airports and harbour |
| [`airports/`](airports) | the graphics set for parts of airports and for turned airports |
| [`bridges/`](bridges) | the CZTR bridges with their two unfinished road bridges and two unfinished railway bridges finished |
| [`older-sets/`](older-sets) | small files in place of seven older releases of graphics sets: what the newer ones do not have |
| [`depots/`](depots) | the four buildings for train depots and the end of the large hall, made out of the pictures of OpenGFX2 and of the CZTR tracks |
| [`squares/`](squares) | the two thin squares with which the zoning marks the ground |
| [`ground/`](ground) | the ground of every land, the mouths of tunnels and the excavation: the scripts that draw them, and the one that packs them |
| [`rendered/`](rendered) | the headquarters of a company, the first ships, and the trees of the sub-arctic and the sub-tropical land: their models for Blender, and the script that makes graphics files of the pictures |
| [`faces/`](faces) | the faces of the managers: the paintings, what was traced on them, and the scripts that cut them into the parts of the game |
| [`tests/`](tests) | network games, new worlds, saved games, pictures of everything the sets draw |
| [`CHANGELOG.md`](CHANGELOG.md), [`LICENCES.md`](LICENCES.md) | what changed in which version, and the licences of the pictures and letters |

## The work folder

All tools work in `/opt/px`. Make that folder first, or a link of that name to a drive with 60 GB of room, and give it to yourself. Then:

```bash
bash together/lay-out.sh                       # the tools go to their places; again after every change to them
sudo bash /opt/px/setup/setup.sh               # the published PX patch, and the programs it stands on, to compare with
bash /opt/px/setup/get-content.sh              # the graphics sets, through the game itself
bash /opt/px/setup/build.sh                    # the program for Linux; it runs in /opt/px/dev
```

Used on Debian 13 with four cores and 16 GB of memory. The scripts install what they need with `apt`, and use `sudo` for that.

## The package for Windows

```bash
bash /opt/px/setup/build-windows.sh                      # the same source for Windows, with MinGW
cd /opt/px/src/together
python3 installer/fetch.py                               # 2.7 GB: the files that the game fetches by itself, compared with the list
python3 installer/make.py                                # the finished game in /opt/px/package/reference, and the lists of its files
python3 release/release.py files /opt/px/package/reference /opt/px/package/files.csv /opt/px/package/sources.csv /tmp/out --version 1.0 --date 2027-01-02 --news release/news.txt
python3 installer/setup/make-setup.py /opt/px/package/reference /tmp/out/files-win64.txt /opt/px/package/openttd.cfg /tmp/out/OpenTTD-Together-1.0.exe
```

`release/build.sh` does all of that by itself for a tag, in a new Debian, and GitHub runs it for every release. The same source gives the same files there as here, byte for byte, as long as Debian gives the same tools. What a game fetches, and how it is tried without the internet, is in [`release/`](release); the setup file and its tests are in [`installer/`](installer).

**To add a part to the game**, add a folder to [`installer/modules/`](installer/modules) with a `module.json`: its name, version, licence and files. Nothing else has to change. The head of [`make.py`](installer/make.py) describes the format.

**A new version** needs its number in [`src/together.h`](../src/together.h) and [`installer/version.json`](installer/version.json), an entry in the [changelog](CHANGELOG.md), three to five lines in [`release/news.txt`](release/news.txt), and a tag `together-<number>` on the commit the program is built from. Only the very same program may join a network game, so every new build is a new version for everybody.

**When it crashes somewhere,** a player sends the zip that `SEND-LOG.cmd` makes. `build-windows.sh` keeps every program it builds with the names and lines of its source in `/opt/px/win/symbols`: keep that file of each version that is handed out. With it one command names the line that was running, its callers, and the windows and buttons that were used last:

```bash
bash /opt/px/setup/read-crash.sh OpenTTD-Together-log-2026-12-25-1830.zip      # the program of the newest package; an older one is its second argument
```

A check that fails in a file that only draws windows does not end the game. It stands in the session log as `FAULT IN THE INTERFACE`, with file and line.

## The icons

```bash
cd /opt/px/ribbon
blender -b --python-exit-code 1 -P objects.py -- fine rail road         # draws icons of the ribbon anew; without names, all of them
blender -b --python-exit-code 1 -P menu_objects.py -- mfinal demolish   # and those of the menus and tools; the newer ones with more_objects.py
blender -b --python-exit-code 1 -P worlds.py -- worlds arctic           # the worlds of the window for a new game
bash pack-all.sh                                                        # every icon in twelve sizes, the marks, the pointers and the sign, into toolbar_icons.grf
```

Each icon is modelled in Blender by a few lines of Python and drawn for every size from 16 to 100 pixels, so that the game never stretches one. [`icons/drawings/`](icons/drawings) holds the rendered drawings, so that one can be changed without drawing all.

The pictures of the cargoes are drawn as lines and faces by `cargoes.py` and lie in a file of their own, `cargo_icons.grf`. A program that does not find it shows the cargo flow as the original game does, with straight lines and letters.

## The cargo flow

| In `src/` | |
|---|---|
| `cargo_flow.cpp` | what is shown: the arcs, the plates on them and where they have room, the list under the mouse. The main view and the window with the map each keep their own; it is worked out anew only when the links, the zoom, the settings or the handles change, not while the map moves |
| `cargo_flow_gui.cpp` | the window with the scale and the buttons, and the same for the window with the map |
| `route_line.cpp` | how a line is drawn, for this and for the way of a vehicle |
| `linkgraph/linkgraph_gui.cpp` | which links there are, and the straight lines of the original game. The setting *Look of cargo flow overlay* chooses between both |

What can be worked out without a screen is tested in `src/tests/cargo_flow.cpp`, the rest is played in `tests/play/cases/`: `47-cargo-flow.txt`, `52-cargo-flow-of-a-company-that-goes.txt` and `53-another-world-with-the-arcs-open.txt`.

## The headquarters, the ships and the trees

```bash
cd /opt/px/src/together/rendered; export THREADS=1
blender -b --python-exit-code 1 -P trees.py -- /tmp/trees blue-palm fir-snow-3      # all ten pictures of a tree, or one of them; without names all 340. SAMPLES=16 is enough for a look. headquarters.py and ships.py likewise
for i in 0 1 2 3 4; do PART=$i/5 blender -b --python-exit-code 1 -P trees.py -- /tmp/trees & done; wait      # all of them with five processors, half an hour
python3 pack.py trees /tmp/trees ../../media/baseset/trees.grf                      # a minute and a half
```

The first seven pictures of a tree are its stages from young to dead, the last three are further shapes of the grown one. The game draws them instead of the old pictures of the base graphics, never instead of those of a NewGRF: [`src/redrawn_pictures.cpp`](../src/redrawn_pictures.cpp).

## Traps

What has cost the most time so far.

**In the program**

- **Two classes of the same name in two files compile, and the program then calls the wrong one.** The compiler says nothing. A new class or struct gets a name that `grep` does not find in `src/`, or an unnamed namespace.
- Writing to the console with `fmt::print` ends the program on Windows, where a program with a window has no console.
- A command that fails inside another one may have changed what the outer one goes by, such as the list of objects that are cleared already. Each part of a command that tries several starts with a list of its own.
- What holds for the vehicles of the original game may not hold for those of a graphics set. "Both ends are equally long" is never true for a train whose vehicles are made of several parts.
- `gfx_type.h`, `table/sprites.h` and `window_gui.h` are included everywhere: a change in one of them compiles the whole program again. Before a whole compile, the changed files alone take less than a minute: `ninja <file>.cpp.o`, the names from `ninja -t targets all`.

**Texts**

- **A new text means new language files.** They carry a fingerprint of all texts, and the program refuses every other one. The package brings the files of its own program.
- In a translation it says `{STRING}` where the English has `{RAW_STRING}`. Otherwise the text is left out without a word, and the game shows it in English. `tests/lost-texts.sh` finds such texts.
- Windows cuts off whatever is higher than the font file says, Linux and Wine do not. Letters are checked on a real Windows.

**Tests**

- **A program with test hooks is never handed out.** `make.py` refuses one. While `hooks.sh` builds, the source holds the hook, so no other build may run.
- The unit tests run each in a process of its own, as `ctest` does. All in one process do not pass.
- Build first, then test: an old test program says "passed" for the new source.
- The server, the players and the graphics sets of a network test come from the same source. A server that is half an hour older loses step with its players, and that is no fault of the game.
- A test that measured nothing has to fail. Each script says how much it tried.
- Small maps find faults of building much sooner: on 64 x 64 everything lies close together.
- Rounds of the program are not time of play. While the paths of the cargo are worked out the game stands still. Count days.
- `show.py` and `saves.py` empty the run folder of the same name first.
- Do not run `lay-out.sh` while a test runs: bash reads a script as it goes.
- A key goes to the window under the pointer when no window manager runs. Keys typed before the world is drawn act as shortcuts: wait for the picture.
- What the console answers goes only into the log that `script <file>` opens. A world that is loaded closes the console.
- With original braking the window of signals hides block signals until *Toggle showing advanced signal types* is pressed. `dump_tile <x> <y>` shows on which sides a signal stands.
- Use case 05 can miss the first arrival of a train on a busy computer, and then fails without a fault of the game.
- Each Windows program in a test needs a Wine installation of its own. Two in one share the size of a window.
- The setup file finds every game on the computer, also one on a drive that Wine shows of Linux. Its tests take the drive `Z:` away.

**Pictures**

- Before a picture is called missing, look through every graphics set of the package, objects too: `grfcodec -d` lists all of a set with their names.

## The next release of the PX patch

The branch `px-patch` holds the releases as their author published them, each as one commit. To move to a newer one, add its files there as the next commit and merge the branch into `main`. Then run the unit tests, and the network tests in [`tests/`](tests): most faults of a new release show only when several players share a world.
