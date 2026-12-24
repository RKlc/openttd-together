#!/usr/bin/env bash
# Every test of the installation, in three rows side by side. test-all.sh       about 15 minutes; needs 30 GB of room
# One line for each in /tmp/all-summary.out, the last one is "all done"; the whole text in /tmp/all-<name>.out
P=/opt/px; cd "$(dirname "$0")"; rm -f /tmp/all-*.out; tidy() { rm -rf $P/pair/test $P/pair/hand $P/pair/pack $P/pair/windows-i/drive_c/Games $P/pair/windows-i/drive_c/pack $P/pair/windows-d/drive_[de]/* $P/pair/windows-d/drive_c/Games $P/old/try-*; }
run() { local n=$1 s=$SECONDS r; shift; "$@" > /tmp/all-$n.out 2>&1; r=$?; echo "$n: exit $r, $((SECONDS - s)) s, $(grep -c '^ok\|ALL RIGHT  ' /tmp/all-$n.out) right, $(grep -c 'WRONG' /tmp/all-$n.out) wrong" >> /tmp/all-summary.out; }
tidy; (run folder bash test-folder.sh; run move bash test-folder.sh full) & (run install bash test.sh; run wine bash test-wine.sh; run start bash test-start.sh; run hand bash by-hand.sh) &
(HARD=1 JOBS=1 run remove-hard bash test-remove.sh 1.0.5-win32 13.4-win64 0.7.5-win32; JOBS=2 run remove bash test-remove.sh) & wait; tidy; echo "all done" >> /tmp/all-summary.out
