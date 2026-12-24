#!/usr/bin/env bash
# Two Windows installations of the package play one game, the way the guide says: host, Search LAN, join, a company of one's own;
# then a robot builds on both at once (monkey.sh). Runs after make.py.
#   pair-game.sh <seconds> [seed]     pictures: /opt/px/shots/pair-{menu,list,joined,end}-*.jpg; the world: /opt/px/pair/a/save/pair.sav
# The end is for eyes: the host's console lists both players if they are still together. The places of the buttons are those of the
# window of 960 x 600 that the package's settings give on a screen of 1280 x 800.
set -uo pipefail
P=/opt/px; T=$1; R=${2:-1}; cd "$(dirname "$0")"; pair() { bash pair.sh "$@"; }
for w in a b; do
  WINEPREFIX=$P/pair/windows-$w wineserver -k 2>/dev/null; rm -rf "$P/pair/$w"; mkdir -p "$P/pair/$w"; cp -al $P/package/reference/. "$P/pair/$w/"
  rm -f "$P/pair/$w/openttd.cfg"; cp $P/package/PX-Together/files/openttd.cfg "$P/pair/$w/"
  (setsid bash pair.sh start $w -X -c "Z:\\opt\\px\\pair\\$w\\openttd.cfg" > /tmp/pair-$w.out 2>&1 < /dev/null &)      # as the shortcut does
done
sleep 45; for w in a b; do pair do $w shot menu-$w click 640 416 wait 2.5; done                                              # Multiplayer
pair do a click 1025 143 type Host wait 0.3 click 995 684 wait 1.5 click 630 368 type Brothers wait 0.3 click 555 449 wait 2.5 click 640 545 wait 35     # Start server, New Game, Generate
pair do b click 1025 143 type Second wait 0.5 click 520 684 wait 3 click 340 178 wait 1.5 shot list-b click 946 663 wait 25 click 359 230 wait 3 shot joined-b   # Search LAN, Join game, a company
pair do a key grave wait 0.4 type "setting difficulty.infinite_money true" key Return wait 0.6 key grave wait 0.4
(bash monkey.sh a "$T" "$R" > /dev/null 2>&1 &); bash monkey.sh b "$T" $((R + 1)) > /dev/null 2>&1; sleep 4
pair do a key Escape key Delete wait 0.5 key grave wait 0.5 type clients key Return wait 0.3 type "save pair" key Return wait 3 shot end-a
pair do b key Escape key Delete wait 0.5 shot end-b
for w in a b; do echo "$w: $(tail -1 $P/pair/$w.monkey) of building"; done; ls $P/pair/a/desync* $P/pair/b/desync* 2>/dev/null || echo "no file of a sync error on either side"
for w in a b; do pair stop $w; done
