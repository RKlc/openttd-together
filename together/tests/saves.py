#!/usr/bin/env python3
"""Can every saved game be loaded again? Builds a section of the showcase, saves it every few days, loads each save.

    saves.py <section> <name> [--years N] [--set section.key=value ...] [--game <folder>]
    saves.py --files <save>... --cfg <openttd.cfg>      only load the given saves

Ends with "loaded X of Y" and every message of a failed load, counted.
"""
import argparse, collections, glob, os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
a = argparse.ArgumentParser(); a.add_argument("section", nargs="?"); a.add_argument("name", nargs="?"); a.add_argument("--years", type=int, default=1)
a.add_argument("--set", action="append", default=[]); a.add_argument("--game", default="/opt/px/game"); a.add_argument("--files", nargs="*"); a.add_argument("--cfg"); a.add_argument("--jobs", type=int, default=2); a.add_argument("--limit", type=int, default=0); a.add_argument("--kind", type=int, default=0); a = a.parse_args()
def load(sav, cfg):
    try: p = subprocess.run([a.game + "/openttd", "-c", cfg, "-x", "-g", sav, "-v", "null:ticks=150", "-s", "null", "-m", "null", "-d", "sl=0"], capture_output=True, text=True, errors="replace", timeout=90, cwd=os.path.dirname(cfg))
    except subprocess.TimeoutExpired: return sav, "no end after 90 s"
    t = p.stdout + p.stderr; m = re.search(r"Game load failed\.*(.*)", t)
    return sav, (m.group(1).strip() if m else "exit %d" % p.returncode if p.returncode else "")
if a.files: files, cfg = a.files, a.cfg
else:
    run = "/opt/px/runs/show-" + a.name; cfg = run + "/openttd.cfg"
    subprocess.run([sys.executable, "/opt/px/setup/show.py", a.section, a.name, "--no-shots", "--keep-running", str(a.years), "--game", a.game, "--limit", str(a.limit), "--kind", str(a.kind)] + [x for s in a.set for x in ("--set", s)], stdout=subprocess.DEVNULL)
    files = sorted(glob.glob(run + "/save/s-*.sav"))
bad = collections.Counter(); first = {}
with ThreadPoolExecutor(a.jobs) as ex:
    for sav, why in ex.map(lambda f: load(f, cfg), files):
        if why: bad[why] += 1; first.setdefault(why, os.path.basename(sav))
print("%s: loaded %d of %d%s" % (a.name or "files", len(files) - sum(bad.values()), len(files), "".join("\n   %d x %s (first: %s)" % (n, w, first[w]) for w, n in bad.most_common())))
