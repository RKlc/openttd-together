#!/usr/bin/env bash
# The cases a player rarely meets: the files of the icons, of the loading screen and of the faces missing or cut short, 256 colours, a language written from right to left, no screen at all,
# a dedicated server. edge.sh   (under a minute). Pictures for the eyes: shots/edge-*.png
set -u; P=/opt/px; cd $P/ribbon; E=$P/edge; rm -rf "$E"; mkdir -p "$E" shots; prog=${PROGRAM:-$P/dev}; bad=0
ok() { if [ "$2" = "$3" ]; then echo "ok    $1"; else echo "WRONG $1: expected $2, got $3"; bad=1; fi; }
copy() { cp -al "$prog/." "$E/$1/"; }                                                      # hard links: nothing of the program folder is written to
for k in missing short; do mkdir "$E/$k"; copy $k; rm "$E/$k"/baseset/{toolbar_icons.grf,loading_screen.dat,painted_faces.dat}; done; for f in toolbar_icons.grf loading_screen.dat painted_faces.dat; do head -c 3000000 "$prog/baseset/$f" > "$E/short/baseset/$f"; done
sav=$P/runs/show-hero/save/show.sav; mkdir -p "$E/rtl/save"; sed -e 's/^language *=.*/language = hebrew.lng/' "$P/runs/show-hero/openttd.cfg" > "$E/rtl/openttd.cfg"; grep -q '^language' "$E/rtl/openttd.cfg" || sed -i 's/^\[misc\]/&\nlanguage = hebrew.lng/' "$E/rtl/openttd.cfg"; cp "$sav" "$E/rtl/save/"
(for i in $(seq 60); do DISPLAY=:61 xdotool mousemove $((900 + i)) 669; sleep .2; done) > /dev/null 2>&1 &      # the pointer goes along the bar of the loading screen, without the pictures of the train
S=61 PROGRAM=$E/missing bash screen.sh shots/edge-missing.png 1920 1080 22 218 > /tmp/edge-1.txt 2>&1 & a=$!; S=62 PROGRAM=$E/short bash screen.sh shots/edge-short.png 1920 1080 22 218 > /tmp/edge-2.txt 2>&1 & b=$!; S=63 SAVE=$E/rtl/save/show.sav bash screen.sh shots/edge-rtl.png 1920 1080 22 218 > /tmp/edge-3.txt 2>&1 & c=$!
wait $a; ok "without the three files the game runs" 0 $?; wait $b; ok "with half of each file the game runs" 0 $?; wait $c; ok "in Hebrew the game runs" 0 $?
run=$P/runs/edge; rm -rf "$run"; mkdir -p "$run"; cp "$P/runs/show-hero/openttd.cfg" "$run/"; ln -s $P/dev/content_download "$run/"; ln -s $P/dev/newgrf "$run/newgrf"
(cd "$run"; SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0 timeout 40 $prog/openttd -c "$run/openttd.cfg" -x -g "$sav" -v null:ticks=300 -s null -m null > /tmp/edge-4.txt 2>&1); ok "without a screen it runs 300 steps and ends" 0 $?
(cd "$run"; timeout 25 $prog/openttd -c "$run/openttd.cfg" -x -D 127.0.0.1:3999 -g "$sav" > /tmp/edge-5.txt 2>&1); r=$?; ok "a dedicated server runs until it is stopped" 124 $r; ok "  without a fault" 0 "$(grep -ic 'assert\|crash\|fault' /tmp/edge-5.txt)"
(export DISPLAY=:64 SDL_AUDIODRIVER=dummy SDL_FRAMEBUFFER_ACCELERATION=0; Xvfb :64 -screen 0 1920x1080x24 -nolisten tcp > /dev/null 2>&1 & X=$!; sleep .7; cd "$run"; $prog/openttd -c "$run/openttd.cfg" -x -g "$sav" -v sdl -b 8bpp-optimized -r 1920x1080 -s null -m null > /tmp/edge-6.txt 2>&1 & G=$!; sleep 14; import -window root $P/ribbon/shots/edge-8bpp.png; kill -0 $G 2>/dev/null && echo "ok    in 256 colours the game runs" || echo "WRONG in 256 colours the game ended"; kill -9 $G 2>/dev/null; wait $G 2>/dev/null; kill $X) 2>/dev/null
python3 - <<'Q'
import numpy as np
from PIL import Image
out = Image.new("RGB", (1500, 4 * 60), (60, 60, 60))
for i, n in enumerate(("missing", "short", "8bpp", "rtl")):
    im = Image.open("shots/edge-%s.png" % n).convert("RGB"); out.paste(im.crop((210, 0, 1710, 56)), (0, i * 60))
out.save("shots/edge.png"); print("shots/edge.png: icon file missing, cut short, 256 colours, Hebrew")
Q
rm -rf "$E" "$run"; [ $bad = 0 ] && echo "ALL RIGHT" || echo "SOMETHING IS WRONG"; exit $bad
