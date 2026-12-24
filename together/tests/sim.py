#!/usr/bin/env python3
"""A test world: the play setup with computer players, run at full speed without a screen.

    sim.py <name> <seed> <first year> <last year> <AI>[,<AI>...] [section.key=value ...]

With MONTHLY=<n> in the environment it also saves every n months and lets the game check its own bookkeeping (soak.sh).

Makes /opt/px/runs/<name> with its own settings, saves the game at the start of every fifth year and at the end, and
writes the log. The play setup's preset becomes the active list, line by line. Ends with one line that says how it went.
"""
import os, re, subprocess, sys, time
SETUP, GAME, RUNS = "/opt/px/setup/openttd.cfg", os.environ.get("GAME", "/opt/px/game"), "/opt/px/runs"   # GAME=/opt/px/dev: our own build
name, seed, y0, y1, ais = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), [a for a in sys.argv[5].split(",") if a]
run = "%s/%s" % (RUNS, name); os.makedirs(run + "/scripts", exist_ok=True)
sections, order, cur = {}, [], None
for line in open(SETUP):
    m = re.match(r"\[(.+)\]\s*$", line)
    if m: cur = m.group(1); sections[cur] = []; order.append(cur)
    elif cur and line.strip() and not line.startswith(";"): sections[cur].append(line.rstrip("\n"))
def put(sec, key, val):
    if sec not in sections: sections[sec] = []; order.append(sec)
    sections[sec] = [l for l in sections[sec] if l.split("=")[0].strip() != key] + ["%s = %s" % (key, val)]
sections["newgrf"] = list(sections["preset-Beautiful"]); order.append("newgrf")
sections["ai_players"] = ["none = "] + ["%s = " % a for a in ais]; order.append("ai_players")
for kv in ["game_creation.starting_year=%d" % y0, "difficulty.max_no_competitors=%d" % len(ais), "difficulty.competitors_interval=0",
           "difficulty.terrain_type=2", "game_creation.variety=2", "game_creation.amount_of_rivers=3", "difficulty.quantity_sea_lakes=1",
           "gui.autosave_interval=0", "difficulty.vehicle_breakdowns=0", "game_creation.generation_seed=%s" % seed] + sys.argv[6:]:
    k, v = kv.split("=", 1); sec, key = k.split(".", 1); put(sec, key, v)
open(run + "/openttd.cfg", "w").write("\n".join("[%s]\n%s\n" % (s, "\n".join(sections[s])) for s in order))
with open(run + "/scripts/on_newyear.scr", "w") as f:
    for y in range(y0 + 1, y1 + 1):
        if y % 5 == 0 or y == y1: f.write("if_year %d %d save %s-%d\n" % (y, y, name, y))
    f.write("getdate\n"); f.write("if_year %d 99999 exit\n" % y1)
if os.environ.get("MONTHLY"):
    with open(run + "/scripts/on_newmonth.scr", "w") as f:
        for y in range(y0, y1):
            for m in range(1, 13, int(os.environ["MONTHLY"])): f.write("if_year %d %d if_month %d %d save m-%d-%02d\n" % (y, y, m, m, y, m))
        f.write("check_caches\n")
if not os.path.exists(run + "/content_download"): os.symlink(GAME + "/content_download", run + "/content_download")
t = time.time()
with open(run + "/log", "w") as log:
    p = subprocess.run([GAME + "/openttd", "-c", run + "/openttd.cfg", "-x", "-g", "-G", seed, "-v", "null:until_exit", "-s", "null", "-m", "null"],
                       cwd=run, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
print("%s: exit %s after %d s; %s" % (name, p.returncode, time.time() - t, sorted(os.listdir(run + "/save")) if os.path.isdir(run + "/save") else "no save"))
