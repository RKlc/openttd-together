# Playing back a recording

A player switches on *Record the game for finding faults* (`gui.record_game`; advanced options, *Interface*, *Save & Autosave*). The folder `recording` beside the settings then holds `start.sav`, the game as the recording began, and `steps.log`, one line for each command of every player. The recording before it is in `recording-1`. After 64 MB of steps, and when graphics sets are changed, a new recording begins. The zip of `SEND-LOG.cmd` brings both.

## How

Take the same version of the program and the player's graphics sets, start it, and type into the console:

- `playback <folder>` plays to the end, as fast as it goes. The folder is a whole path, or a name beside the settings.
- `playback <folder> 1987 6` stands still when June 1987 begins, for looking around. `playback <folder> 21:35` does so at this time of the player's clock.
- `playback on` goes on, `playback on 1990` until 1990, `playback slow` at the usual speed. `playback end` makes a usual game of it, which can be saved and changed.

Without a screen: `playback.sh <folder>` does it, with `playback <folder>` as the only line of `scripts/autoexec.scr` in the folder of the settings, then `openttd -c <folder>/openttd.cfg -x -v null:until_exit -s null -m null -d misc=0`. The program ends by itself. `-d misc=1` names every check.

## What it says

- `THE SAME WORLD at all ... checks`: the playback did exactly what the players saw. A check comes after every 2048 steps, about a minute: random numbers, money, vehicles, stations, towns and a part of the map.
- `the FIRST DIFFERENCE is at step ...`: what differs, and when. The cause lies between this check and the one before it.
- `The recording breaks off here`: the program did not end as it should. The playback goes on for two more minutes of the game, so that a crash can happen again. If it does, the crash report of the test program tells the line.

## The lines of steps.log

`cmd <step> <point> <day in the game> <player's clock> <company> <number> <tile> <data> <name>`, and `cheat`, `check` and `end` likewise. The company is counted from 0; 255 is nobody. The point is `b` before the step, `s` a computer player, `w` a window at its end.

## What is not in it

- Computer players and game scripts in a game alone: only their orders are recorded, and the playback says so. In a network game their orders come to every player and are recorded like all others.
- A guest who switches it on in the middle of a game begins without the rebuilt caches that the host arranges for all. The playback says so. A guest who has it on when joining has no such gap.
- The windows: what was open and where the mouse was is in `session.log`.

## Trying the recording itself

`hooks.sh <folder> debug-network.py debug-recorder.py` builds a program that plays alone: `PX_ALONE=1 PX_PLAY_ALL=8` gives random orders between the steps, with undo, pauses, changed settings, a cheat and another year. `PX_RECORD_AT=<n>` switches the recording on and off while it goes on, in a network game too, and `PX_RECORD_MAX=<bytes>` makes it begin anew sooner. Every recording has to play back as the same world. A line `COST` at its end says how much time it took.
