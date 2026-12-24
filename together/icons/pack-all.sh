#!/usr/bin/env bash
# In /opt/px/ribbon: all 154 icons, the ribbon's and those of the menus and tools, and the sign, from the drawings to toolbar_icons.grf, in a minute.
# The drawings of the ribbon are in fine, those of the menus and tools in mfinal, what is cut out of a graphics set in pick, the sign in sign.
set -e; cd /opt/px/ribbon; S="20 25 30 35 40 46 53 60 70 80 100"; rm -rf all; mkdir all
python3 compose.py fine pick all $S > /dev/null & a=$!; JOBS=3 python3 menu_compose.py fine mfinal all $S > /dev/null & b=$!; wait $a; wait $b
python3 toolbar_icons.py all toolbar_icons.grf all sign/together-{320,424,640,848,1280}.png; sha256sum toolbar_icons.grf
