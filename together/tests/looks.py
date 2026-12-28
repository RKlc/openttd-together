#!/usr/bin/env python3
"""Do the airports of the play setup look the same with "airports built tile by tile" on as with it off?

    looks.py <name> [--game <folder>] [--seed N] [--only <text>] [--reuse] [--tracks]

1. show.py builds a world with every airport of the setup, the setting off.
2. That game is loaded and paused. Every airport is photographed, the setting is switched on, which turns each airport
   into separate tiles, and every airport is photographed again. Nothing else moves in between.
3. The pictures are compared pixel by pixel, around each airport; planes elsewhere on the screen do not count.
The converted game is saved as looks-on.sav. Pictures go to /opt/px/shots/<name>/, off-*, on-* and, where they differ,
diff-*. --tracks opens the airport toolbar for a third series, which shows the taxi tracks.
"""
import argparse, os, re, shutil, subprocess, sys, time
from concurrent.futures import ThreadPoolExecutor
a = argparse.ArgumentParser(); a.add_argument("name"); a.add_argument("--game", default="/opt/px/dev"); a.add_argument("--seed", default="7"); a.add_argument("--only", default=""); a.add_argument("--reuse", action="store_true")
a.add_argument("--tracks", action="store_true"); a.add_argument("--screen", type=int, default=30); a.add_argument("--set", action="append", default=[]); a = a.parse_args()
run, out = "/opt/px/runs/show-" + a.name, "/opt/px/shots/" + a.name
if not a.reuse:
    p = subprocess.run([sys.executable, "/opt/px/setup/show.py", "4", a.name, "--no-shots", "--seed", a.seed, "--game", a.game, "--set", "station.allow_modify_airports=false"] + [x for s in a.set for x in ("--set", s)], capture_output=True, text=True)
    print(p.stdout.strip())
    if p.returncode: sys.exit(p.stderr)
say = [re.sub(r"[^\x20-\x7e]", "", l).strip() for l in re.findall(r"\[I\] (.*)", open(run + "/log", errors="replace").read())]
spots = [s.split()[1:] for s in say if s.startswith("SPOT airport-") and a.only in s]
shutil.rmtree(out, ignore_errors=True); os.makedirs(out)
env = dict(os.environ, DISPLAY=":%d" % a.screen, SDL_AUDIODRIVER="dummy", SDL_FRAMEBUFFER_ACCELERATION="0")
x = subprocess.Popen(["Xvfb", ":%d" % a.screen, "-screen", "0", "1920x1080x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
g = subprocess.Popen([a.game + "/openttd", "-c", run + "/openttd.cfg", "-x", "-g", run + "/save/show.sav", "-v", "sdl", "-r", "1920x1080", "-s", "null", "-m", "null", "-d", "misc=2"],
                     cwd=run, env=env, stdout=open(run + "/looks.log", "w"), stderr=subprocess.STDOUT)
def do(*c): subprocess.run(["xdotool"] + list(c), env=env, check=True)
def con(*cmds):
    do("key", "grave"); time.sleep(0.25)
    for c in cmds: do("type", "--delay", "6", "--", c); do("key", "Return"); time.sleep(0.12)
    do("key", "grave"); time.sleep(0.25)
def series(kind):
    for name, sx, sy, zoom in spots:
        con("zoomto " + zoom, "scrollto instant 200 200", "scrollto instant %s %s" % (sx, sy)); do("mousemove", "1915", "1000"); time.sleep(0.3)
        subprocess.run(["import", "-window", "root", "%s/%s-%s.png" % (out, kind, name[8:])], env=env, check=True)
        if g.poll() is not None: sys.exit("the game ended while taking pictures, see looks.log")
try:
    time.sleep(9); con("pause"); do("key", "Delete"); time.sleep(0.3)
    do("mousemove", "660", "410", "click", "1", "sleep", "0.15", "click", "1")   # a manufacturer's offer, which Delete does not close
    series("off"); con("setting station.allow_modify_airports true"); series("on"); con("save looks-on")
    if a.tracks: do("key", "shift+F10"); time.sleep(0.6); series("tracks")
finally: g.kill(); x.kill()
for l in open(run + "/looks.log", errors="replace"):
    if re.search(r"custom airport|not convertible|assert|rror", l): print(re.sub(r"[^\x20-\x7e]", "", l).strip()[:200])
def differ(spot):
    n = spot[0][8:]; off, on, diff = ["%s/%s-%s.png" % (out, k, n) for k in ("off", "on", "diff")]; cut = ["-gravity", "center", "-crop", "1100x700+0+0", "+repage"]
    r = subprocess.run(["compare", "-metric", "AE", "(", off, *cut, ")", "(", on, *cut, ")", diff], capture_output=True, text=True).stderr.split()[0]
    if float(r) == 0: os.remove(diff)
    return n, float(r)
with ThreadPoolExecutor(2) as ex: found = [(n, r) for n, r in ex.map(differ, spots) if r]
for n, r in found: print("airport %s: %d pixels differ" % (n, r))
print("%s: %d airports, %d look different" % (a.name, len(spots), len(found)))
