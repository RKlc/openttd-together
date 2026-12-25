#!/usr/bin/env bash
# Photographs the main menu and the sign above it on several screens and in several languages, and lays the pictures out on one sheet:  main-menu.sh <program folder> <out.png>      half a minute
P=/opt/px; cd $P/ribbon; o=$(mktemp -d); prog=$1; i=0
for c in 1920x1080:english 1920x1080:slovak 1920x1080:german 1920x1080:japanese 1920x1080:greek 2560x1440:english 3840x2160:english 1280x720:english 1024x768:slovak; do
  s=${c%%:*}; l=${c##*:}; i=$((i + 1)); (W=${s%x*} H=${s#*x} LNG=$l S=$((190 + i)) PROGRAM=$prog bash windows.sh $o/$i 40 main > /dev/null 2>&1; echo "$c" > $o/$i/what) & [ $((i % 4)) = 0 ] && wait; done; wait
python3 - "$o" "$2" <<'Q'
import os, sys
import numpy as np
from PIL import Image, ImageDraw
d, out = sys.argv[1:3]; tiles = []
for i in sorted(os.listdir(d), key=int):
    p = os.path.join(d, i, "main-screen.png"); what = open(os.path.join(d, i, "what")).read().strip()
    if not os.path.exists(p): print("no picture:", what); continue
    im = Image.open(p).convert("RGB"); a = np.array(im).astype(int); face = abs(a - (255, 199, 98)).max(2) < 6; ys = np.where(face.sum(1) > 60)[0]; xs = np.where(face.sum(0) > 60)[0]
    if len(ys) < 50: print("no menu:", what); im.save("%s-%s.png" % (out[:-4], i)); continue
    b = face[ys.min():ys.max() + 1, xs.min():xs.max() + 1]; print("%-22s menu %d x %d, %.0f %% of the height" % (what, xs.max() - xs.min(), ys.max() - ys.min(), 100 * (ys.max() - ys.min()) / im.height)); half = max(im.width // 6 + 30, (xs.max() - xs.min()) // 2 + 26); t = im.crop((im.width // 2 - half, 0, im.width // 2 + half, ys.max() + 22)); tiles.append((what, t if t.width < 760 else t.resize((t.width * 720 // t.width, t.height * 720 // t.width), Image.LANCZOS)))
W = 1900; x = y = h = 0; sh = Image.new("RGB", (W, 4000), (40, 42, 48)); dr = ImageDraw.Draw(sh)
for w, t in tiles:
    if x + t.width > W: x = 0; y += h + 26; h = 0
    dr.text((x + 4, y + 3), w, fill=(255, 220, 90)); sh.paste(t, (x, y + 18)); x += t.width + 14; h = max(h, t.height)
sh.crop((0, 0, W, y + h + 20)).save(out)
Q
rm -rf "$o"
