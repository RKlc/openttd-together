#!/usr/bin/env bash
# Copies the tools of this folder to the places in the work folder, /opt/px, where they expect each other. Run it again after every change to them.
# The source of the program is used where it is: /opt/px/src becomes a link to this repository, unless something is there already.
set -euo pipefail
H=$(cd "$(dirname "$(readlink -f "$0")")" && pwd); P=${1:-/opt/px}          # another folder only to try this script: the tools themselves work in /opt/px
[ -w "$P" ] || { echo "$P is missing, or you may not write to it: see $H/README.md" >&2; exit 1; }
mkdir -p $P/setup/hooks $P/setup/showcase $P/package $P/ribbon $P/parts $P/downloads $P/pinned/gz
[ -e $P/src ] || ln -s "$(dirname "$H")" $P/src

cp "$H"/build/* $P/setup/                                                  # how the program is built
cp "$H"/tests/*.* $P/setup/; cp "$H"/tests/hooks/* $P/setup/hooks/; cp -r "$H"/tests/showcase/. $P/setup/showcase/; mkdir -p $P/setup/play; cp -r "$H"/tests/play/. $P/setup/play/

cp "$H"/icons/*.* "$H"/icons/tests/* $P/ribbon/; cp -r "$H"/icons/logo "$H"/icons/font $P/ribbon/       # the icons, and their drawings
for d in ribbon:fine menus:mfinal from-sets:pick worlds:worlds sign:sign loading:loading; do mkdir -p $P/ribbon/${d#*:}; cp "$H"/icons/drawings/${d%:*}/* $P/ribbon/${d#*:}/; done

mkdir -p $P/start-screen; cp -r "$H"/start-screen/. $P/start-screen/
cp "$H"/airports/*.* $P/parts/; rm $P/parts/Airport_Parts.grf.xz; cp -r "$H"/airports/scenes $P/parts/; xz -dc "$H"/airports/Airport_Parts.grf.xz > $P/parts/Airport_Parts.grf
echo "the tools lie in $P"
