# Contributing

This is a hobby project, and help is welcome: a report of a fault, an idea, a picture, a change of the program.

## A fault

Open an [issue](../../issues) and say

- the code the installer shows at its end, such as `1234-ABCD`, and the version of the package;
- what you did, what happened, and what you expected;
- for a crash: the files that begin with `crash` in the game's folder; for a player thrown out of a network game: the files that begin with `desync`, from the host and from that player.

Look first whether it also happens in the [PX patch](https://github.com/pulsexlb/OpenTTD-patches), if you can. **Please do not report faults of this edition to OpenTTD, to JGR's Patch Pack or to the PX patch.** Their authors cannot know what was changed here.

## A change

1. Open an issue before a larger change, so that nobody works in vain.
2. Keep one matter to a commit, and write in its message why the change is needed.
3. The style of the code is OpenTTD's: [CODINGSTYLE.md](CODINGSTYLE.md).
4. Every computer of a network game must work out the same world. A change that touches the game's rules needs a test with several players: [together/tests/](together/tests).
5. Run the unit tests: `ctest --timeout 60` in the build folder.

Changes made with the help of AI are fine here, as most of this edition was made that way. Say so in the pull request, and be sure that you understand what you send.

This does not hold elsewhere: **do not send anything made here with AI to OpenTTD or to JGR's Patch Pack.**

## A picture

New pictures must be your own, or under a licence that allows changing and passing them on. Name the source.
