#!/usr/bin/env bash
# One world alone: random orders, and after each the infrastructure of every company counted anew.
#   recount.sh <world of show-net-*> <seconds> <every n ticks> [lines]     needs /opt/px/rec: hookbuild.sh /opt/px/rec debug-network.py debug-recount.py
P=/opt/px; w=$1; src=$P/runs/show-net-$w; run=$P/runs/rec-$w; rm -rf $run; mkdir -p $run; ln -s $P/dev/content_download $run/content_download; for s in ai game; do [ -d $src/$s ] && cp -r $src/$s $run/$s; done; cp $src/openttd.cfg $run/
cd $run; PX_RECOUNT=1 PX_PLAY_ALL=$3 timeout $2 $P/rec/openttd -c $run/openttd.cfg -x -g $src/save/show.sav -v null:until_exit -s null -m null -d misc=0 > log 2>&1
n=$(grep -o "COUNTED [0-9]*" log | tail -1 | cut -d" " -f2); echo "== $w: $(grep -c RECOUNT log) differences; $([ -n "$n" ] && echo "counted anew $n times" || echo "WRONG: nothing was counted")"; grep -A5 "RECOUNT" log | cut -c1-230 | head -${4:-24}
