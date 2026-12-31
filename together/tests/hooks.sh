#!/usr/bin/env bash
# A program with test hooks, never to be handed out:  hooks.sh <folder> <hook>...        for example  hooks.sh /opt/px/net debug-network.py
#   WIN=1 hooks.sh /opt/px/win/looks debug-windows.py        the Windows program. Build the one for players again afterwards.
# Puts the hooks into the source, builds as far as it gets, so that every error is known at once, copies the program into the folder and takes the hooks out again. Start no other build of that source meanwhile: it would take the hooks in.
H=$(cd "$(dirname "$0")" && pwd)/hooks; P=/opt/px; D=$1; shift; export CCACHE_DIR=$P/ccache CCACHE_MAXSIZE=${CCACHE_MAXSIZE:-4G}
n=0; for h in "$@"; do n=$((n + 1)); python3 "$H/$h" $P/src || { while ((--n > 0)); do python3 "$H/${!n}" $P/src undo; done; echo "$h does not fit this source: nothing is built, and the others are taken out again"; exit 1; }; done
B=$P/build; [ "${WIN:-0}" = 0 ] || B=$P/build-win; L=/tmp/hooks-$(basename "$D").log; nice -n 6 ninja -k 0 -C $B openttd > "$L" 2>&1; r=$?; grep -a "error:" "$L" | head -20
[ $r = 0 ] && { mkdir -p "$D"; [ -e "$D/baseset" ] || cp -al $P/dev/. "$D/"; if [ $B = $P/build ]; then cp --remove-destination $B/openttd "$D/openttd"; else rm -f "$D/openttd"; x86_64-w64-mingw32-strip -o "$D/openttd.exe" $B/openttd.exe; fi; cp -u --remove-destination $B/lang/*.lng "$D/lang/"; cp -u --remove-destination $B/baseset/* "$D/baseset/"; }
for ((i=$#; i>0; i--)); do python3 "$H/${!i}" $P/src undo; done
grep -rlq 'PX_PLAY\|PX_RECOUNT\|PX_PARTS\|PX_EDITS\|PX_AIRDUMP\|PX_CONTRAST\|PX_SOFTGL\|PX_UPDATES' $P/src/src && { echo "a hook is still in the source"; exit 1; }; exit $r
