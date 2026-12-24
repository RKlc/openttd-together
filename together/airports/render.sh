#!/bin/bash
# Renders every building. Two at a time with two threads each: the scene of the next one is built while the other renders.
#   bash render.sh [part of a name]...      goes on where it stopped; remove raw/<name>.done to render one again
command -v blender > /dev/null || { sudo dpkg --configure -a; sudo apt-get -o DPkg::Lock::Timeout=300 -qq update; sudo DEBIAN_FRONTEND=noninteractive apt-get -o DPkg::Lock::Timeout=300 -qq -y install --no-install-recommends blender python3-numpy python3-pil > /dev/null; }
cd /opt/px/parts && mkdir -p raw && rm -f render-*.log
for p in 0 1; do PART=$p/2 THREADS=2 SAMPLES=${SAMPLES:-128} blender -b --python-exit-code 1 -P buildings.py -- raw "$@" > render-$p.log 2>&1 & done; wait
grep -h "Error\|Traceback" render-*.log; echo "$(cat render-*.log | grep -c ^DONE) buildings"
