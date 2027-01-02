# The setup file, and what it lays down

A player gets one small file, `OpenTTD-Together-<version>.exe`. It brings the program and everything that is ours, but for the large pictures of the ground. Those, and what comes from others, the graphics sets, sounds and music, the game fetches by itself at its first start, the latter from the addresses of their authors ([`release/`](../release)).

| | |
|---|---|
| [`setup/`](setup) | the setup file: `together.nsi` for NSIS 3, `other-game.nsh` for an older game in another folder, and `make-setup.py`, which puts it together out of a finished game. `before-6.2.txt` names the files of the versions that had no list of their own |
| [`modules/`](modules) | the parts of the game, one folder each, with a `module.json` |
| `make.py` | lays the finished game out of its parts, and writes the lists that a release is made of |
| `pinned.csv` | the very files from elsewhere that were tested: address, size and checksums |
| `elsewhere.csv` | what comes out of those files, so that a release can be made without them |
| `fetch.py` | gets them; `fetch.py --needed` only the one that `make.py` cannot do without |
| `openttd.cfg` | the settings of the first start, with the graphics sets for new worlds |
| `READ-ME.txt` | the text that lies in the game: what it is, whose work it is, and the licence of every part |
| `version.json` | the version and its date |
| [`tests/`](tests) | the setup file under Wine: a new game, over older ones, stopped in the middle, several games, an older game in another folder, removal; and its pages as pictures |

## What the setup file promises

- It needs no administrator, and it writes only into the folder that the player sees on its first page.
- It finds the game that is there: by Windows' list of programs, the shortcuts, the usual folders, and then a short search. It brings that one up to date where it lies, and says before how much the game then fetches and how much goes from the disk.
- It never touches a file that is not the game's own. Saved games, settings and everything that a player has put there stay.
- A folder with other things in it is not used itself: the game gets a folder of its own inside.
- It may be stopped at any moment. Started again, it goes on, and nothing is fetched twice.
- An older file does not replace a newer game.
- `remove-the-game.exe` removes what `files.txt` names and nothing else, and keeps saved games and settings unless the player says otherwise.

## An older game in another folder

The graphics that the other game has already are not fetched again. The setup copies them into the new folder, or moves them if the other game is removed, and the page says how much is left to fetch. The checksums in the list of the other game decide which file is right, and the sizes where it has no list. At its next start the game compares all its files.

Whoever chooses another folder for the new game finds two boxes more on that page.

**Take the settings of my other game along** is ticked at first. It is there when the other game has settings and the new folder has none.

- It takes `openttd.cfg`, `private.cfg` with the name of the player and the last servers, `secrets.cfg` with passwords and the key by which a server knows the player again, `favs.cfg`, `hotkeys.cfg` and `windows.cfg`.
- It also takes what the settings may name and no list of ours has: graphics sets, scripts, blueprints, lists of orders, and the table of high scores.
- A path in `openttd.cfg` that leads into the other folder leads to the same place in the new one.
- Saved games, recordings, pictures of the screen and logs stay where they are. The last page says so.

**Remove the other game afterwards** is not ticked at first, and says how much goes.

1. Everything that no list of ours names is copied into the new game and compared there, byte for byte. A file that is there already stays, and the one that comes gets a number: `autosave1 (2).sav`.
2. Only then the files go that `files.txt` in the other folder, or a list of an earlier version, names with exactly that size. They go one by one, the program first, and the graphics that the new game needs go into its folder. Its icon goes too, and Windows lists only the new game.
3. Whatever belongs to the player also stays in the other folder. The setup never deletes it.

If anything cannot be copied or read, if the program runs, or if a folder leads to another place on the disk, nothing is removed, and the last page says why. Until the other game is gone, `other-game.txt` in the new folder says where it lies: so the setup can go on when it was stopped in the middle. Right on a drive, and with more than a gigabyte of things that have nothing to do with the game, those things are not copied.

## Without questions

For whoever installs on many computers: `OpenTTD-Together-<version>.exe /S /D=C:\Games\OpenTTD` asks nothing. It takes what is ticked at first, ends with 0, with 2 when it cannot write there, with 3 when a newer version is there, and with 4 while the game runs. When other things lie in that folder, the game gets one of its own in it.

| | |
|---|---|
| `/NEWSETTINGS` | begins with the standard settings, also when an older game lies in another folder. Without it the settings of that one go along, because that box is ticked at first |
| `/REMOVEOTHER` | removes the older game in the other folder as above. It ends with 5 when that one is still there, and the new game is whole all the same. The same line once more goes on with it |
| `"/OTHER=D:\Old game"` | says where the older game lies. Otherwise it is the first one that Windows, a shortcut or the usual folders lead to |

`remove-the-game.exe /S` removes the game and keeps the saved games and the settings; while the game runs it removes nothing. `/D=` comes last and takes no quotation marks, also when the path has spaces.

## When a graphics set has a newer release

A saved game opens with the very release that it was begun with, and the city behind the main menu is such a game. So what only the older release has stays as a small file ([`older-sets/`](../older-sets)), and the game reads the rest out of the newer one:

1. `pinned.csv`, `elsewhere.csv` and `modules/60-sets/module.json` get the newer file in place of the older one. `older-sets/` and `modules/65-older-sets` get a small file for the older one, and every small file of that set is made anew against the newer release.
2. `openttd.cfg` names the newer one, in `[newgrf]` and in `[preset-Beautiful]`.
3. [`src/new_world_sets.cpp`](../../src/new_world_sets.cpp) has the same list, with the older release beside each set that has changed, and its number goes up by one. With it a game that was installed before exchanges these sets in its list for new worlds, once. A list that the player has changed stays as it is.

`make.py` ends when the lists say different things, or when one names a set that the game does not fetch.

## The tests

```bash
python3 setup/make-setup.py <finished game> <files-win64.txt> <openttd.cfg> /tmp/setup.exe --fast        # --fast packs nothing: ten seconds instead of a minute
bash tests/test-setup.sh /tmp/setup.exe <finished game> <files-win64.txt>                                # 32 cases, six minutes; three in several folders side by side (TRY=)
bash tests/look-setup.sh /tmp/setup.exe /tmp/pages 175                                                   # every page as a picture, at 175 %
```
