#!/usr/bin/env bash
# A program with test hooks, never to be handed out:  hooks.sh <folder> <hook>...        for example  hooks.sh /opt/px/net debug-network.py
# Puts the hooks into the source, builds, copies the program into the folder and takes the hooks out again. Start no other build of that source meanwhile: it would take the hooks in.
H=$(cd "$(dirname "$0")" && pwd)/hooks; P=/opt/px; D=$1; shift; export CCACHE_DIR=$P/ccache CCACHE_MAXSIZE=4G
for h in "$@"; do python3 "$H/$h" $P/src || exit 1; done
ninja -C $P/build openttd > /tmp/hooks.log 2>&1; r=$?; grep "error:" /tmp/hooks.log | head -20
[ $r = 0 ] && { mkdir -p "$D"; [ -e "$D/baseset" ] || cp -al $P/dev/. "$D/"; cp --remove-destination $P/build/openttd "$D/openttd"; }
for ((i=$#; i>0; i--)); do python3 "$H/${!i}" $P/src undo; done
grep -rlq 'PX_PLAY\|PX_RECOUNT\|PX_PARTS\|PX_EDITS\|PX_AIRDUMP\|PX_CONTRAST\|PX_SOFTGL' $P/src/src && { echo "a hook is still in the source"; exit 1; }; exit $r
