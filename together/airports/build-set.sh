#!/usr/bin/env bash
# The whole graphics set Airport_Parts.grf, from its sources:  build-set.sh [flat] [render] [pack]     without a word: all three
#   flat     paints the surfaces (surfaces.py)               render   renders the buildings in Blender (render.sh); that takes hours
#   pack     cuts and packs the pictures (cut.py, pack.py), encodes the set with grfcodec, keeps every picture once (once.py), makes it small in a zip (slim.py)
# Needs Blender, grfcodec, and numpy and Pillow for Python.
set -euo pipefail
cd "${PARTS:-/opt/px/parts}"; mkdir -p raw cut flat; ALL=0; WORDS="$*"; [ $# -gt 0 ] || ALL=1
want() { [ "$ALL" = 1 ] || [[ " $WORDS " == *" $1 "* ]]; }
if want flat; then python3 surfaces.py flat; fi
if want render; then bash render.sh; fi
if want pack; then
  python3 cut.py raw cut; rm -rf work; mkdir work; python3 pack.py flat cut work
  (cd work && grfcodec -e -f -q -g2 -p1 Airport_Parts.grf 2>&1 | tail -3)
  python3 once.py work/Airport_Parts.grf once.grf; python3 slim.py once.grf Airport_Parts.grf; rm once.grf; ls -la Airport_Parts.grf
fi
