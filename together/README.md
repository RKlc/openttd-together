# How this edition is made

The [program](../src) is the PX patch with our changes. Everything around it is here: the installer, the pictures, and the tests.

| | |
|---|---|
| [`lay-out.sh`](lay-out.sh) | copies the tools of this folder to the places in the work folder where they expect each other |
| [`build/`](build) | builds the program for Linux and for Windows, on Linux |
| [`installer/`](installer) | the package: installer, removal of older games, its modules, and the script that puts the zip together |
| [`icons/`](icons) | icons of the ribbon, the menus, the tools and the windows; small marks, mouse pointers and the worlds for a new game; the sign; the letters |
| [`start-screen/`](start-screen) | the world behind the main menu: a script that builds a city, its railway, airports and harbour |
| [`airports/`](airports) | the graphics set for parts of airports and for turned airports |
| [`bridges/`](bridges) | the CZTR bridges with their two unfinished road bridges and two unfinished railway bridges finished |
| [`depots/`](depots) | the four buildings for train depots and the end of the large hall, made out of the pictures of OpenGFX2 and of the CZTR tracks |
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
bash /opt/px/setup/build-windows.sh            # the same source for Windows, with MinGW
python3 /opt/px/package/in/fetch.py            # 2.2 GB: the files that the installer will fetch, compared with the list
python3 /opt/px/package/in/make.py 5.2 /opt/px/package/in
```

`make.py` lays the finished installation out by itself in `/opt/px/package/reference`, writes the list of all files with their SHA-256, and packs the zip. The installer has to come to the same files on its own way. That is what its tests compare:

```bash
bash /opt/px/package/in/test-all.sh            # 15 minutes: from nothing, over older versions, stopped in the middle, damaged files, moved games
```

They need Wine, PowerShell 7 in `/opt/px/pwsh` (for Linux) and `/opt/px/pwsh-win` (for Windows), and the files of the older versions.

**To add a part to the game**, add a folder to [`installer/modules/`](installer/modules) with a `module.json`: its name, version, licence and files. Nothing else has to change. The head of [`make.py`](installer/make.py) describes the format.

**A new version** needs its number in [`src/together.h`](../src/together.h) and [`installer/version.json`](installer/version.json), an entry in the [changelog](CHANGELOG.md), and a tag `together-<number>` on the commit the program is built from. Only the very same program may join a network game, so every new build is a new version for everybody.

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

## The next release of the PX patch

The branch `px-patch` holds the releases as their author published them, each as one commit. To move to a newer one, add its files there as the next commit and merge the branch into `main`. Then run the unit tests, and the network tests in [`tests/`](tests): most faults of a new release show only when several players share a world.
