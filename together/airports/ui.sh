#!/usr/bin/env bash
# One game on a screen of its own, driven by mouse and keyboard, to look at the windows.
# ui.sh start <scene> | do <click X Y | drag X Y X2 Y2 | con "..." | key K | wait S | shot NAME X Y W H>... | stop      one game on screen :62
P=/opt/px; run=$P/runs/parts-ui; prog=${PROGRAM:-$P/dbg}; export DISPLAY=:62 SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0
c=$1; shift
case $c in
start) rm -rf $run; mkdir -p $run/newgrf $run/scripts $run/ai $run/game; ln -s $P/setup/showcase/idle-ai $run/ai/idle; ln -s $P/setup/showcase/game $run/game/showcase; ln -s $prog/content_download $run/content_download; ln -s $P/dev/newgrf/CZTR* $run/newgrf/; cp $P/parts/Airport_Parts.grf $run/newgrf/; echo unpause > $run/scripts/game_start.scr
 sed '/^\[newgrf-static\]/,/^\[/{/^\[newgrf-static\]/d;/^\[/!d}' $P/runs/show-looks-0/openttd.cfg > $run/openttd.cfg; [ "${SET:-1}" = 1 ] && printf '\n[newgrf-static]\nAirport_Parts.grf = \n' >> $run/openttd.cfg
 export PX_PARTS=$P/parts/scenes/$1.txt; (setsid Xvfb :62 -screen 0 1920x1080x24 -nolisten tcp > /dev/null 2>&1 &); sleep 1; (cd $run; setsid $prog/openttd -c $run/openttd.cfg -x -g ${SAVE:-$P/runs/show-looks-0/save/looks-on.sav} -v sdl -r 1920x1080 -s null -m null -d misc=0 > $run/log 2>&1 &)
 for i in $(seq ${WAIT:-120}); do grep -q "PARTS done" $run/log && break; sleep .5; done; sleep 2; xdotool key Delete ;;
do) while [ $# -gt 0 ]; do case $1 in
  click) xdotool mousemove $2 $3; sleep .15; xdotool mousedown 1; sleep .08; xdotool mouseup 1; sleep .4; shift 3 ;;
  drag) xdotool mousemove $2 $3; sleep .15; xdotool mousedown 1; sleep .15; xdotool mousemove $4 $5; sleep .2; xdotool mouseup 1; sleep .4; shift 5 ;;
  con) xdotool key grave; sleep .25; xdotool type --delay 6 -- "$2"; xdotool key Return; sleep .15; xdotool key grave; sleep .3; shift 2 ;;
  key) xdotool key $2; sleep .3; shift 2 ;; wait) sleep $2; shift 2 ;;
  shot) import -window root -crop ${5}x${6}+${3}+${4} +repage -quality 90 $P/shots/parts/$2.jpg; shift 6 ;; *) echo "unknown: $1"; exit 2 ;; esac; done ;;
stop) pkill -9 -f "[p]arts-ui/openttd.cfg"; sleep 1.5; pkill -f "[X]vfb :62" ;;
esac
