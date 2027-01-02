# A player with mouse and keyboard

`play.py` plays the game as a person does: it reads what is on the screen, moves the pointer, clicks, drags and types, alone or with up to four players on one computer, each with a screen, a folder and a program of their own (screens `:71` to `:74`, of 1920x1080 pixels unless `SIZE=2560x1369` says otherwise). A use case is a text file with a goal. The program needs the hook [`debug-play.py`](../hooks/debug-play.py), which only looks and never acts.

```bash
bash /opt/px/setup/hooks.sh /opt/px/54-play debug-windows.py debug-track.py debug-play.py    # the test program. debug-track.py brings the command `held`; without it "expect track free" says that it is missing
python3 play.py run cases/*.txt                       # the last line says NOTHING IS WRONG, or which cases failed; every fault with a picture of each player
python3 play.py run --keep cases/01-first-line.txt    # the game stays open afterwards, to look around and go on by hand
SLOW=4 python3 play.py run cases/*.txt                # with a program that watches over its memory and is much slower: everything may take four times as long
python3 play.py start --players 2 --save meadow.sav   # or a new world: --seed 7 --size 8 --years 1995; --same-company; --set section.key=value
python3 play.py windows 1 [all | "<window>"]          # what is open, what can be pressed, with every tooltip: the words for a case
python3 play.py do 1 press "Build railway", choose "Concrete ( - ) - MECH/SSSR"
python3 play.py look 1; python3 play.py state 1; python3 play.py news 1; python3 play.py speed 10; python3 play.py stop
python3 play.py con 1 land 1 1 126 126                # the map as letters, to find a place
```

**What a player does**

| | |
|---|---|
| `press "<words>" [2nd] [after "<label>"] [in "<window>"]` | a button, by what is written on it or by its tooltip; `2nd` when several say the same, in the order of reading. The small pictures in a row of a menu count as buttons too, by their tooltip. A button that is pressed already goes out. With `ctrl`, `shift`, `right`, `double` |
| `menu "<words>" [in "<window>"]` | the arrow at the right end of such a button, which opens its menu |
| `rest "<words>" [2nd] [in "<window>"]` | the pointer rests on a button until its tooltip is there, for a photograph |
| `choose "<entry>"`, `row "<text>" [in "<window>"]` | an entry of a dropdown, a line of a list; it rolls the list with the wheel |
| `switch "<setting>" [in "<window>"]` | the switch in front of a setting that is on or off |
| `size <width> <height> in "<window>"` | pulls the corner of the window until it is so large, or as far as the corner goes. `any` leaves it as it is |
| `click <x> <y>`, `drag <x1> <y1> <x2> <y2>`, `point <x> <y>` | tiles of the world; `point` presses nothing. `84.2` is a point near the upper edge of tile 84, a curve of track needs that. The view moves when a window is in the way |
| `slide <dx> <dy> in "<window>"`, `behind "<text>" <dx> in "<window>"` | the right button goes down in the middle of a window and the hand moves so many pixels before it is released; the pointer rests so many pixels behind the end of a line, such as on a picture there |
| `turn up\|down [n] [ctrl] [in "<window>"]`, `middle [ctrl] [in "<window>"]` | the wheel and the middle button where the pointer is, or in the middle of the window |
| `key <name>`, `type "<text>"`, `chat "<text>"`, `goto <x> <y>`, `zoom in\|out [n]`, `wait <s>`, `close "<window>"`, `away` | `away` puts the pointer on the world, so that a key goes there |
| `count wagons`, `pull <n> [ctrl] to\|behind <m>`, `pull <n> aside`, `pull <n> to sell` | in the open window of a depot: every wagon gets a number in the order of reading, and is dragged in front of another one, to the end of its row, to an empty row or away; `ctrl` takes all that stand behind it along |
| `pull top\|left\|right\|bottom\|digger <x> <y> [hold]`, `release` | a pole at a corner of the excavation, or its digger, is dragged so many squares along both axes of the map. With `hold` the button stays down until `release` |
| `look [name]`, `note "<window>"`, `con <command>`, `leave`, `join [company]` | a picture; remembers where a window is, for `expect unmoved`; a command of the console; ends the program of a player; brings it back |

**What a case expects:** `expect ...` with `[within <seconds>]`: `no error`, `error "<text>"`, `window "<title>"`, `no window`, `text "<text>"` and `no text "<text>"` (`in "MainWindow"` the names on the map), `wagons 1 4 2 3 / 5` (the rows in the depot by the numbers of `count`; a `!` behind a wagon that has lost a part or got one), `label "<text>"` (the small one at the pointer) and `no label`, `unmoved "<window>"` (since `note`), `uncovered "<window>"` (no other lies over it), `button "<words>" [2nd] disabled|enabled|pressed|released|missing [in "<window>"]`, `key "<Ctrl + X>" on "<button or entry of a menu>" [2nd] [in "<window>"]` and `no key on "<button>"` (what its tooltip names), `ticked "<entry>"` and `unticked "<entry>"` (in an open menu), `size <width> <height> in "<window>"` (each a number, two such as `248-300`, or `any`), `chat`, `news`, `stations <n>`, `below <x> <y> level <n> X Y upper lower left right|nothing` (the track there), `pit [dragged] [<left> <top> <right> <bottom>] [level <n>]` (what the view below the ground has opened, or will open when the handle is let go) and `no pit`, `station <n> squares <above> <below>` (of its railway platforms, above and below the ground), `vehicles <n>`, `company <n>`, `trees new|old` (the pictures with which this player sees those of the hot and the cold land), `grid` and `no grid` (the thin lines between the squares of the land), `joined depots <n>` (so many of the player's road vehicle depots have a road to the door), `face <company> [<code>]` (every player sees the same one, or this one) and `new face <company>` (and another one than before), `money grows` (somebody has paid), `track free`, `everybody in sync`, `nobody crashed`, and `train <n>` (or `bus`, `ship`, `plane`) with `at station <number or name>`, `at tile <x> <y>`, `in depot`, `moving`, `stopped`, `earns`, `orders <n>`, `parts <n>`.

**Writing a case.** The first line is its goal, the second `start ...`. `player 2:` before a line gives it to the second player. Between `together` and `one by one` all players work at the same time. `speed <n>` makes the clock faster for all. `include <file> <value>...` puts in the lines of another file, with `$1`, `$2` for the values. `cases/meadow.sav` is a small flat world with eight towns and five million to spend. Try a step with `do` and `windows` first, then write it down.
