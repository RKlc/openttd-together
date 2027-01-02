# A release that the game fetches by itself

An installed game looks after its files. At its first start it fetches what the setup file did not bring, later it finds new versions, fetches only what is new in them, and puts files right that are damaged or gone. For that, each release on GitHub has two texts and a few packed files beside the setup file. `release.py` makes them.

The code of the game for it: [`src/game_files.h`](../../src/game_files.h) reads the texts, `game_files_fetch.h` fetches, `game_files_unpack.h` unpacks and compares, `game_files_change.h` puts the files in their places, and `game_updates.h` joins it all.

## The two texts

Both are plain text, one thing on each line. A game skips a line that it does not know, so a later version can say more.

**`newest.txt`** says which version there is. The game asks for it at `releases/latest/download/newest.txt`, so the release that GitHub calls the latest is the one that everybody gets.

```
signature 1a2b3c4d <128 signs>
together-newest 1
serial 11010099
version 1.1
date 2027-01-14
program together-1.1
new <one point of what is new>
needs <serial>                                    only when an older program cannot unpack this version
files win64 <bytes> <checksum> <address of files-win64.txt>
```

**`files-win64.txt`** lists the whole version. It lies in the installed game as `files.txt`.

```
together-files 1
serial 11010099
version 1.1
date 2027-01-14
program together-1.1
look <address of newest.txt>
page <address for a person>
new <one point of what is new>
part <bytes> <checksum> <kind of packing> <address> <name>
file <bytes> <checksum> <number of its part> <path>
run <bytes> <checksum> <number of its part> <path of a program>
gone <path that has to go>
end
```

- **Checksums** are BLAKE2b with 256 bits. `newest.txt` is signed with Ed25519, and it names the size and the checksum of the list, which names those of every file. So one signature holds for all.
- **The serial** puts versions in order: 11010099 is 1.1, 11010199 is 1.1.1, and 11010003 is the third trial of 1.1. A trial comes before the version that it is for, and no two releases share a number. They begin above ten million, because games of the trials before 1.0, the first public version, have smaller ones.
- **A part** is one thing to fetch: a file as it is, or packed with `xz` or `gz`, or several files as `tar.xz` or `tar.gz`. Every release holds all parts of ours, also those that have not changed, so none needs another one. An update stays small all the same: a game compares its files and fetches only the parts of those that it lacks.
- **A graphics set of OpenTTD's own server** has the address `store <type> <id> <checksum>`, and the game asks that server for it in the usual way. We do not pass such sets on.
- **`look`** lies in the installed list and not in the program.

## Making a release

`release.py` stands on the finished game that [`installer/make.py`](../installer/make.py) lays out, and its two tables.

```bash
cd /opt/px/package; T=/opt/px/src/together/release/release.py
python3 $T files reference files.csv sources.csv out --version 1.1 --date 2027-01-14 --news news.txt --before 1.0/files-win64.txt      # the first line of news.txt is "Version 1.1", then come three to five points
python3 $T newest out
python3 $T sign out key.pem                    # only the one who has the key
python3 $T check out --game reference          # unpacks and compares everything that is ours
```

`--before` is the list of the version before. A path that was a file in any version whose list lies beside it may not be a folder now, nor the other way round: the game cannot change that, so `release.py` refuses it.

All of `out` belongs to the release `together-1.1` on GitHub, beside the setup file. The names of the files matter, because the lists name them. `for-crash-reports-<number>.exe.zst` is the program with the names of its functions: no game fetches it, and [`read-crash.sh`](../tests/read-crash.sh) needs it.

## How a version is handed out

[`build.sh`](build.sh) does all of the above for a tag, in a new Debian, and GitHub does the rest ([`release.yml`](../../.github/workflows/release.yml)):

1. The tag `together-1.1` is pushed. GitHub builds every file out of the source of that tag and lays them out as a *pre-release*. No game offers it yet.
2. That release is tried, with the very files that lie there. If something is wrong with it, the repair goes under the same tag, and GitHub lays the new files out in place of the old ones. That ends with step 4: what was offered once is never changed.
3. `release.py newest` writes `newest.txt` out of its list, the one who has the key signs it, and it goes into the source as `signed/1.1.txt`. The list goes there as well, as `versions/1.1.txt`.
4. The tag `offer-1.1` is pushed on that commit. GitHub looks whether a key that the games know has signed the text (`release.py verify`), whether the version is newer than the one that is offered now, and whether the text names the very list that lies there. Then it lays the text beside the files and makes the release the latest one. From then on every game offers it.

**To try the update itself,** take an installed 1.1, and write `version 1.1-trial-1` and `serial 11010001` into its `files.txt`: a trial comes before its version, so that game is offered 1.1 like an older one. Exchange a few of its files, and put their new sizes and checksums into the list, so that there is something to fetch.

The same source gives the same files, byte for byte, on GitHub and on any other computer, as long as Debian gives the same tools. `build.sh` says the versions of the tools, and at its end the checksum of each file.

**The key** is an Ed25519 key. Its public half stands in [`src/together.h`](../../src/together.h), `RELEASE_KEYS`, which has room for a second one: a new key is put there one version before it is used. The private half lies neither here nor on GitHub.

## The tests

The unit tests are called *Game files*. They cut the power at every step of a change, twice in a row, and look whether the game is whole afterwards.

[`tests/updates/`](../tests/updates) tries the real program, for Linux and for Windows, in a small internet of its own: GitHub and OpenTTD's servers with their real names, two versions of a small game, and every fault that we could think of. Nothing outside is reached, and no rights of the administrator are needed.

```bash
cd /opt/px/src/together/tests; bash hooks.sh /opt/px/try-updates debug-updates.py                # the program with the hook; WIN=1 before it makes the one for Windows
python3 updates/make-try.py /opt/px/package/reference /opt/px/try-updates/openttd /opt/px/try-updates/lang /opt/px/try
bash updates/test.sh /opt/px/try               # three minutes: first start, update, broken lines, lies, killed, a version that does not start, a full disk ...
```

The key of these tests is made anew each time, and only the program with the hook knows it.
