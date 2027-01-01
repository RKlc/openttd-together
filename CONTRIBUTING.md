# Contributing

This is a hobby project, and help is welcome: a report of a fault, an idea, a picture, a change of the program.

## A fault

Open an [issue](../../issues) and say

- the version, at the top of the main menu, and the code that *Help & Manuals*, *Check All Files* shows, such as `1234-ABCD`;
- what you did, what happened, and what you expected;
- and send the zip that `SEND-LOG.cmd` in the game's folder makes. When a player was thrown out of a network game, the one of the host and that of the player.

Look first whether it also happens in the [PX patch](https://github.com/pulsexlb/OpenTTD-patches), if you can. **Please do not report faults of this edition to OpenTTD, to JGR's Patch Pack or to the PX patch.** Their authors cannot know what was changed here.

## A change

1. Open an issue before a larger change, so that nobody works in vain.
2. Work on a branch of its own that starts from `main`, and send a pull request to `main`. `main` always builds. GitHub builds the program for Linux and runs the unit tests of every pull request, and the change is tried in the game before it is merged.
3. Keep one matter to a commit, and write in its message why the change is needed. The title of the pull request becomes the line in the changelog, so write it for players.
4. The style of the code is OpenTTD's: [CODINGSTYLE.md](CODINGSTYLE.md).
5. Every computer of a network game must work out the same world. What belongs to one player only, such as the look of a window, is neither sent nor saved with the world.
6. A game saved with an earlier version must open.
7. Whoever is used to the old way of a thing gets a switch in the game options when it changes much.
8. New texts go into `src/lang/extra/english.txt`, and into `slovak.txt` if you can. Put a new text beside those of the same subject, never at the end of the file. The other languages and the [changelog](together/CHANGELOG.md) are written when a version is made. Leave them out, or two changes meet there for no reason.

### What to test

| The change touches | Run |
|---|---|
| anything | the unit tests, `ctest --timeout 120` in the build folder, with a new one for a repair |
| the rules of the game: orders, vehicles, track, roads, towns | several players with [`series.sh`](together/tests/series.sh) |
| booked track, signals, the way of trains | [`track.sh`](together/tests/track.sh) as well |
| copying, pasting, orders that build on many tiles | [`recount.sh`](together/tests/recount.sh) as well |
| a saved game | [`saves.py`](together/tests/saves.py), [`continue.sh`](together/tests/continue.sh) |
| windows | [`all-windows.sh`](together/icons/tests/all-windows.sh) and [`storm.sh`](together/tests/storm.sh); look at the pictures |
| texts | [`lost-texts.sh`](together/tests/lost-texts.sh), [`letters.sh`](together/tests/letters.sh) |
| how things are drawn | [`opengl.sh`](together/tests/opengl.sh) |
| the setup file, or the parts of the game | [`test-setup.sh`](together/installer/tests/test-setup.sh) |
| how the game fetches and changes its files | [`updates/test.sh`](together/tests/updates/test.sh), for Linux and for Windows |

[together/tests/](together/tests/README.md) says what each one does and how it is started. Whoever cannot run one of them says so in the pull request.

Changes made with the help of AI are fine here, as most of this edition was made that way. Say so in the pull request, and be sure that you understand what you send.

This does not hold elsewhere: **do not send anything made here with AI to OpenTTD or to JGR's Patch Pack.**

## A picture

New pictures must be your own, or under a licence that allows changing and passing them on. Name the source.
