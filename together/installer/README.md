# The installer

One package puts the same game on every computer. [`READ-ME.txt`](READ-ME.txt) is what lies in it for the player.

| | |
|---|---|
| `INSTALL.cmd`, `install.ps1` | installs, updates, repairs and moves the game. Written for Windows PowerShell 5.1, which every Windows 10 and 11 has |
| `REMOVE-OLD.cmd`, `remove-old.ps1` | finds every older OpenTTD, also a broken one, and removes it; saved games are moved, never deleted |
| `openttd.cfg` | the settings of the first start |
| `modules/` | the parts of the game, one folder each, with a `module.json` |
| `pinned.csv` | the very files from the internet that were tested: address, size and SHA-256 |
| `fetch.py`, `make.py` | get those files, and put the package together |
| `version.json` | the version of the next package and its date |
| `tests/` | from nothing, over older versions, stopped in the middle, with damaged and exchanged files, moved between drives; removal of 26 real old versions |

**What the installer promises:** it never touches a file that is not its own, needs no administrator, may be stopped at any moment, and ends with a code that is reckoned from every file it laid down.
