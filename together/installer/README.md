# The setup file, and what it lays down

A player gets one small file, `OpenTTD-Together-<version>.exe`. It brings the program and everything that is ours, but for the large pictures of the ground. Those, and what comes from others, the graphics sets, sounds and music, the game fetches by itself at its first start, the latter from the addresses of their authors ([`release/`](../release)).

| | |
|---|---|
| [`setup/`](setup) | the setup file: `together.nsi` for NSIS 3, and `make-setup.py`, which puts it together out of a finished game |
| [`modules/`](modules) | the parts of the game, one folder each, with a `module.json` |
| `make.py` | lays the finished game out of its parts, and writes the lists that a release is made of |
| `pinned.csv` | the very files from elsewhere that were tested: address, size and checksums |
| `elsewhere.csv` | what comes out of those files, so that a release can be made without them |
| `fetch.py` | gets them; `fetch.py --needed` only the one that `make.py` cannot do without |
| `openttd.cfg` | the settings of the first start, with the graphics sets for new worlds |
| `READ-ME.txt` | the text that lies in the game: what it is, whose work it is, and the licence of every part |
| `version.json` | the version and its date |
| [`tests/`](tests) | the setup file under Wine: a new game, over older ones, stopped in the middle, several games, removal; and its pages as pictures |

## What the setup file promises

- It needs no administrator, and it writes only into the folder that the player sees on its first page.
- It finds the game that is there: by Windows' list of programs, the shortcuts, the usual folders, and then a short search. It brings that one up to date where it lies.
- It never touches a file that is not the game's own. Saved games, settings and everything that a player has put there stay.
- A folder with other things in it is not used itself: the game gets a folder of its own inside.
- It may be stopped at any moment. Started again, it goes on, and nothing is fetched twice.
- An older file does not replace a newer game.
- `remove-the-game.exe` removes what `files.txt` names and nothing else, and keeps saved games and settings unless the player says otherwise.

For whoever installs on many computers: `OpenTTD-Together-<version>.exe /S /D=C:\Games\OpenTTD` asks nothing. It takes what is ticked at first, ends with 0, with 2 when it cannot write there, with 3 when a newer version is there, and with 4 while the game runs. When other things lie in that folder, the game gets one of its own in it. `remove-the-game.exe /S` removes the game and keeps the saved games and the settings; while the game runs it removes nothing. `/D=` comes last and takes no quotation marks, also when the path has spaces.

## When a graphics set has a newer release

A saved game opens with the very release that it was begun with, and the city behind the main menu is such a game. So what only the older release has stays as a small file ([`older-sets/`](../older-sets)), and the game reads the rest out of the newer one:

1. `pinned.csv`, `elsewhere.csv` and `modules/60-sets/module.json` get the newer file in place of the older one. `older-sets/` and `modules/65-older-sets` get a small file for the older one, and every small file of that set is made anew against the newer release.
2. `openttd.cfg` names the newer one, in `[newgrf]` and in `[preset-Beautiful]`.
3. [`src/new_world_sets.cpp`](../../src/new_world_sets.cpp) has the same list, with the older release beside each set that has changed, and its number goes up by one. With it a game that was installed before exchanges these sets in its list for new worlds, once. A list that the player has changed stays as it is.

`make.py` ends when the lists say different things, or when one names a set that the game does not fetch.

## The tests

```bash
python3 setup/make-setup.py <finished game> <files-win64.txt> <openttd.cfg> /tmp/setup.exe --fast        # --fast packs nothing: ten seconds instead of a minute
bash tests/test-setup.sh /tmp/setup.exe <finished game> <files-win64.txt>                                # 13 cases, two minutes
bash tests/look-setup.sh /tmp/setup.exe /tmp/pages 175                                                   # every page as a picture, at 175 %
```
