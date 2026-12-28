#!/usr/bin/env python3
"""Builds one section of the showcase and takes its pictures.

    show.py <section> <name> [--year Y] [--list <file with NewGRF lines>] [--set section.key=value ...] [--only <text>] [--reuse]

1. A small flat world with the game script Showcase, at full speed without a screen, saved after a year.
2. The same game on a screen nobody sees: one picture for each SPOT the script logged.
Pictures go to /opt/px/shots/<name>/, the log to /opt/px/runs/show-<name>/log. --list replaces the set list, so that
one set can be left out or moved. --reuse takes the pictures again from the saved game.
"""
import argparse, os, re, shutil, subprocess, sys, time
SETUP, GAME, RUNS, SHOTS = "/opt/px/setup/openttd.cfg", "/opt/px/game", "/opt/px/runs", "/opt/px/shots"
a = argparse.ArgumentParser(); a.add_argument("section", type=int); a.add_argument("name"); a.add_argument("--year", type=int, default=2005)
a.add_argument("--limit", type=int, default=0, help="at most so many aircraft"); a.add_argument("--seed", type=int, default=7); a.add_argument("--kind", type=int, default=0, help="aircraft: 0 all, 1 planes, 2 helicopters"); a.add_argument("--list"); a.add_argument("--set", action="append", default=[]); a.add_argument("--only", default=""); a.add_argument("--reuse", action="store_true")
a.add_argument("--game", default=GAME, help="another program's folder, to compare"); a.add_argument("--plain", action="store_true", help="the program is OpenTTD itself")
a.add_argument("--screen", type=int, default=20); a.add_argument("--size", default="1920x1080"); a.add_argument("--no-shots", action="store_true"); a.add_argument("--keep-running", type=int, default=0, metavar="YEARS", help="then run on and save every eighth day (saves.py)"); a = a.parse_args()
run = "%s/show-%s" % (RUNS, a.name); out = "%s/%s" % (SHOTS, a.name); sav = run + ("/save/autosave/exit.sav" if a.plain else "/save/show.sav")
def sections(path):
    d, cur = {}, None
    for line in open(path):
        m = re.match(r"\[(.+)\]\s*$", line)
        if m: cur = m.group(1); d[cur] = []
        elif cur and line.strip() and not line.startswith(";"): d[cur].append(line.rstrip("\n"))
    return d
if not a.reuse:
    shutil.rmtree(run, ignore_errors=True); os.makedirs(run + "/scripts"); os.makedirs(run + "/game"); os.makedirs(run + "/ai")
    d = sections(SETUP); d["newgrf"] = [l.rstrip("\n") for l in open(a.list) if l.strip()] if a.list else list(d["preset-Beautiful"])
    d["game_scripts"] = ["Showcase = section=%d,limit=%d,kind=%d" % (a.section, a.limit, a.kind)]
    d["ai_players"] = ["Idle = "]   # without a screen there is no player's company, so an idle one is lent to the script
    def put(k, v):
        sec, key = k.split(".", 1); d.setdefault(sec, []); d[sec] = [l for l in d[sec] if l.split("=")[0].strip() != key] + ["%s = %s" % (key, v)]
    if a.plain: a.set.append("gui.autosave_on_exit=true")   # it has no yearly script: it runs a set number of steps and saves at the end
    for kv in ["game_creation.starting_year=%d" % a.year, "game_creation.map_x=8", "game_creation.map_y=8", "difficulty.terrain_type=0", "game_creation.variety=0",
               "game_creation.amount_of_rivers=0", "difficulty.quantity_sea_lakes=0", "difficulty.number_towns=4", "game_creation.custom_town_number=1", "difficulty.town_council_tolerance=3",
               "station.never_expire_airports=true", "difficulty.industry_density=0", "game_creation.tree_placer=0",
               "gui.autosave_interval=0", "difficulty.vehicle_breakdowns=0", "difficulty.rain=false", "construction.road_stop_on_town_road=true", "difficulty.max_no_competitors=1", "difficulty.competitors_interval=0"] + a.set:
        if a.section == 10 and kv not in a.set and kv.split("=")[0] not in ("game_creation.starting_year", "gui.autosave_interval", "difficulty.max_no_competitors", "difficulty.competitors_interval"): continue   # the tour is on a map as a player makes it
        put(*kv.split("=", 1))
    d["news_display"] = ["%s = off" % n for n in ("arrival_player arrival_other accident accident_other company_info open close economy production_player "
        "production_other production_nobody advice new_vehicles acceptance subsidies general").split()]   # nothing pops up in a picture
    open(run + "/openttd.cfg", "w").write("".join("[%s]\n%s\n\n" % (s, "\n".join(v)) for s, v in d.items()))
    end = a.year + 1 + a.keep_running
    open(run + "/scripts/on_newyear.scr", "w").write("if_year %d %d save show\nif_year %d 99999 exit\n" % (a.year + 1, a.year + 1, end))
    if a.keep_running: open(run + "/scripts/on_newday.scr", "w").write("".join("if_year %d %d if_month %d %d if_day %d %d save s-%d-%02d-%02d\n" % (y, y, m, m, d, d, y, m, d)
        for y in range(a.year + 1, end) for m in range(1, 13) for d in (3, 11, 19, 27)))
    os.symlink(GAME + "/content_download", run + "/content_download"); os.symlink("/opt/px/setup/showcase/game", run + "/game/showcase"); os.symlink("/opt/px/setup/showcase/idle-ai", run + "/ai/idle")
    t = time.time()
    with open(run + "/log", "w") as log:
        p = subprocess.run([a.game + "/openttd", "-c", run + "/openttd.cfg", "-x", "-g", "-G", str(a.seed), "-v", "null:ticks=30000" if a.plain else "null:until_exit", "-s", "null", "-m", "null", "-d", "script=4"],
                           cwd=run, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=600)
    print("built in %d s, exit %s, saved: %s" % (time.time() - t, p.returncode, os.path.exists(sav)))
text = open(run + "/log", errors="replace").read()
say = [re.sub(r"[^\x20-\x7e]", "", l).strip() for l in re.findall(r"\[I\] (.*)", text)]
spots = [s.split()[1:] for s in say if s.startswith("SPOT ")]
print("items %d, failed %d, spots %d, done %s" % (sum(s.startswith("ITEM") for s in say), sum(s.startswith("FAIL") for s in say), len(spots), "DONE" in say))
for l in re.findall(r"\[S\] (.*)", text)[:12]: print("script:", l[:200])
for s in say:
    if s.startswith("FAIL"): print(s[:200])
if a.no_shots or not os.path.exists(sav): sys.exit(0 if os.path.exists(sav) else 1)
os.makedirs(out, exist_ok=True); env = dict(os.environ, DISPLAY=":%d" % a.screen, SDL_AUDIODRIVER="dummy", SDL_FRAMEBUFFER_ACCELERATION="0")
x = subprocess.Popen(["Xvfb", ":%d" % a.screen, "-screen", "0", a.size + "x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(1)
g = subprocess.Popen([a.game + "/openttd", "-c", run + "/openttd.cfg", "-x", "-g", sav, "-v", "sdl", "-r", a.size, "-s", "null", "-m", "null"], cwd=run, env=env,
                     stdout=open(run + "/screen.log", "w"), stderr=subprocess.STDOUT)
def do(*c): subprocess.run(["xdotool"] + list(c), env=env, check=True)
def con(*cmds):
    do("key", "grave"); time.sleep(0.25)
    for c in cmds: do("type", "--delay", "6", "--", c); do("key", "Return"); time.sleep(0.12)
    do("key", "grave"); time.sleep(0.25)
try:
    time.sleep(11); do("key", "Delete"); time.sleep(0.3)   # closes the window a loaded company opens
    for name, sx, sy, zoom in spots:
        if a.only and a.only not in name: continue
        if a.size == "1920x1080": do("mousemove", "660", "410", "click", "1", "sleep", "0.15", "click", "1")   # the x of a manufacturer's offer, which Delete does not close
        con("zoomto " + zoom, "scrollto instant %s %s" % (sx, sy)); do("mousemove", "1915", "1000"); time.sleep(0.5)
        subprocess.run(["import", "-window", "root", "%s/%s.png" % (out, name)], env=env, check=True)
        if g.poll() is not None: print("the game ended while taking pictures"); break
    print("pictures: %d in %s" % (len(os.listdir(out)), out))
finally:
    g.kill(); x.kill()
