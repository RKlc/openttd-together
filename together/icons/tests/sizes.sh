#!/usr/bin/env bash
# The running game on screens of many sizes, and every button of its ribbon compared with the icon that belongs there.
#   sizes.sh [three at a time] [WxH or WxH-big ...]       big is the option Bigger main toolbar; pictures in shots/size-*.png
# Twenty-two screens in about a minute and a half. Every line has to say "33 buttons right".
cd /opt/px/ribbon; n=${1:-3}; shift; all=${*:-640x480 800x600 1024x768 1280x720 1366x768 1600x900 1680x1050 1920x1009 1920x1080 1920x1200 1920x1280 2560x1080 2560x1369 2560x1440 3440x1440 3840x2160 5120x1440 1280x720-big 1920x1080-big 2560x1440-big 3440x1440-big 3840x2160-big}
one() { t=${1%-big}; [ "$1" = "$t" ] && big=false || big=true; S=$2 BIG=$big ZOOM=1 bash screen.sh shots/size-$1.png ${t%x*} ${t#*x} 22 218 > /tmp/size-$1.txt 2>&1 || { echo "$1: no picture"; tail -3 /tmp/size-$1.txt; return; }; python3 check.py icons shots/size-$1.png $([ $big = true ] && echo bigger); }
export -f one; i=0; for s in $all; do i=$((i + 1)); echo "$s $((110 + i))"; done | xargs -P "$n" -L 1 bash -c 'one $0 $1' | sort -n -k1,1 -k3,3
