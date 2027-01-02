#!/usr/bin/env python3
"""Plays the game as a person does, with the mouse and the keyboard, alone or with up to four players on one computer. README.md beside this file has all the words.

    play.py start [--players N] [--save FILE | --seed N --size 8 --years 1995] [--same-company] [--name NAME] [--set section.key=value]...        play.py stop
    play.py do <player> <action> [, <action>]...        play.py look <player> [name]     windows <player> [all | <window>]     state <player>     news <player>     con <player> <command>     speed <n>
    play.py run [--keep] <case file>...

Needs the program with the hook debug-play.py (PROGRAM=/opt/px/54-play). The hook only looks; everything that happens in the game comes from the mouse and the keyboard of the X server.
"""
import glob, json, os, re, shlex, shutil, signal, subprocess, sys, threading, time
P = "/opt/px"; PROG = os.environ.get("PROGRAM", P + "/54-play"); HERE = os.path.dirname(os.path.abspath(__file__)); BASE = os.environ.get("PLAY", P + "/runs/play"); SHOTS = os.environ.get("SHOTS", P + "/shots/play")
FIRST = int(os.environ.get("SCREEN", 71)); PORT = int(os.environ.get("PORT", 3870)); W, H = (int(n) for n in os.environ.get("SIZE", "1920x1080").split("x"))
SLOW = float(os.environ.get("SLOW", 1))      # for a program with a watcher inside: a case waits so many times longer for what it expects, and the hand holds Ctrl so much longer while it turns the wheel
CFG = {"misc.gui_scale": "100", "gui.pause_after_loading": "0", "misc.language": "english.lng", "gui.autosave_interval": "0", "gui.hover_delay_ms": "0", "gui.show_track_reservation": "true", "gui.errmsg_duration": "3", "gui.fast_forward_speed_limit": "1000",
    "vehicle.never_expire_vehicles": "true", "difficulty.vehicle_breakdowns": "0", "difficulty.max_no_competitors": "0", "difficulty.disasters": "false", "economy.inflation": "false",
    "network.max_join_time": "32000", "network.max_download_time": "32000", "network.max_init_time": "32000", "network.max_lag_time": "32000", "network.pause_on_join": "true", "network.server_port": str(PORT), "network.server_game_type": "local", "network.max_companies": "8", "network.max_clients": "8"}
CFG.update({"news_display." + k: "off" for k in ("arrival_player", "arrival_other", "accident", "accident_other", "company_info", "open", "close", "economy", "production_player", "production_other", "production_nobody", "advice", "new_vehicles", "acceptance", "subsidies", "general")})
KIND = {k: i for i, k in enumerate("EMPTY PANEL INSET IMGBTN IMGBTN2 ARROW TEXT TEXT2 BOOL IMGTEXT LABEL PLAIN MATRIX FRAME CAPTION DEBUG SHADE DEFSIZE STICKY RESIZE CLOSE DROP EDIT".split())}      # the order of WidgetType in widget_type.h

class Fault(Exception): pass

def clean(s): return re.sub(r"[\ue000-\uf8ff\u200e\u200f\u202a-\u202e]", "", s).replace("\n", " ").strip()
def same(a, b): return a.lower().replace("&", "") == b.lower()
def inside(r, x, y): return r[0] <= x <= r[2] and r[1] <= y <= r[3]
def area(r): return (r[2] - r[0] + 1) * (r[3] - r[1] + 1)

LAST = {}      # by player and vehicle: the station that a case has asked for last. A train can have been at the next one already, while the case was busy with another train
HELD = set()     # the players whose left button is down
NOTED = {}      # where the windows were at "note", by player and name
FACES = {}      # of the managers, by company, as a case has seen them last
HANDLES = ["top", "left", "right", "bottom", "digger"]      # of the excavation, in the order of the hook
WAGONS = {}     # the numbers that "count" gave to the wagons in the depots, by player: vehicle -> (number, its parts)
class Player:
    def __init__(self, n):
        self.n = n; self.dir = "%s/%d" % (BASE, n); self.env = dict(os.environ, DISPLAY=":%d" % (FIRST + n - 1)); self.pace = 1.0

    # ---- the program -------------------------------------------------------------------------------------------------------------------------------------------
    def pid(self, what="pid"):
        try: p = int(open("%s/%s" % (self.dir, what)).read()); os.kill(p, 0); return p
        except (OSError, ValueError): return 0
    def prepare(self, a, sets):
        shutil.rmtree(self.dir, ignore_errors=True); os.makedirs(self.dir + "/save"); os.makedirs(self.dir + "/newgrf"); os.makedirs(self.dir + "/scripts")
        os.symlink(P + "/dev/content_download", self.dir + "/content_download")
        for f in glob.glob(P + "/dev/newgrf/*"): os.symlink(f, self.dir + "/newgrf/" + os.path.basename(f))
        want = {}; secs, cur = {}, None
        for k, v in {**CFG, **sets}.items(): want.setdefault(k.split(".", 1)[0], {})[k.split(".", 1)[1]] = v
        for l in open(P + "/runs/show-hero/openttd.cfg").read().splitlines():
            m = re.match(r"\[(.+)\]\s*$", l)
            if m: cur = secs.setdefault(m.group(1), [])
            elif cur is not None and l.strip() and l.split("=")[0].strip() not in want.get([k for k in secs if secs[k] is cur][0], {}): cur.append(l)
        secs["newgrf-static"] = ["Airport_Parts.grf = "]; out = []      # as in the package: without it a turned airport has the coarse pictures of the original game
        for k, kv in want.items(): secs.setdefault(k, []).extend("%s = %s" % i for i in kv.items())      # a section must not come twice, the game would only read the last
        for k, lines in secs.items(): out += ["[%s]" % k, *lines]
        open(self.dir + "/openttd.cfg", "w").write("\n".join(out) + "\n")
        open(self.dir + "/private.cfg", "w").write("[private]\nini_version = 8\n\n[network]\nclient_name = %s\nserver_name = Play\n" % NAMES[self.n - 1])
        if a.get("save"): shutil.copy(a["save"], self.dir + "/save/world.sav")
    def launch(self, *args):
        if not self.pid("xpid"):
            try: other = int(open("/tmp/.X%s-lock" % self.env["DISPLAY"][1:]).read()); os.kill(other, 0)
            except (OSError, ValueError): other = 0
            if other: raise Fault("screen %s belongs to another run: choose another SCREEN" % self.env["DISPLAY"])      # whichever run ends first would take the screen away from the other, and that looks like a crash
            x = subprocess.Popen(["Xvfb", self.env["DISPLAY"], "-screen", "0", "%dx%dx24" % (W, H), "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True); open(self.dir + "/xpid", "w").write(str(x.pid)); t = time.time()
            while subprocess.run(["xdotool", "getmouselocation"], env=self.env, capture_output=True).returncode and time.time() - t < 10: time.sleep(.1)
        for f in ("play.in", "play.out"):
            if os.path.exists(self.dir + "/" + f): os.remove(self.dir + "/" + f)
        g = subprocess.Popen([PROG + "/openttd", "-c", self.dir + "/openttd.cfg", "-x", *args, "-r", "%dx%d" % (W, H), "-v", "sdl", "-s", "null", "-m", "null", "-d", "net=1,misc=0,grf=0"], cwd=self.dir, env=dict(self.env, SDL_AUDIODRIVER="dummy", SDL_FRAMEBUFFER_ACCELERATION="0"),
            stdin=subprocess.DEVNULL, stdout=open(self.dir + "/log", "a"), stderr=subprocess.STDOUT, start_new_session=True); open(self.dir + "/pid", "w").write(str(g.pid)); self.child = g
    def end(self, screen=True):
        p = self.pid()
        if p:
            os.kill(p, signal.SIGTERM); t = time.time()
            while self.alive() and time.time() - t < 4: time.sleep(.1)
            if self.alive(): os.kill(p, signal.SIGKILL)
        x = self.pid("xpid") if screen else 0
        if x:      # until it is gone, or the next screen of this number cannot be opened
            os.kill(x, signal.SIGTERM); t = time.time()
            while os.path.exists("/tmp/.X11-unix/X" + self.env["DISPLAY"][1:]) and time.time() - t < 5: time.sleep(.05)
        for f in ["pid"] + (["xpid"] if screen else []):
            if os.path.exists(self.dir + "/" + f): os.remove(self.dir + "/" + f)
    def alive(self):
        p = self.pid()
        if not p: return False
        try: return open("/proc/%d/stat" % p).read().rsplit(")", 1)[1].split()[0] != "Z"
        except OSError: return False
    def ask(self, *commands, wait=60):
        """Asks the hook. The answer to several commands comes as a list of lines."""
        me = "%d-%d" % (os.getpid(), time.monotonic_ns()); f = self.dir + "/play.in"
        open(f + "x", "w").write(me + "\n" + "\n".join(commands) + "\n"); os.rename(f + "x", f); end = time.time() + wait
        while time.time() < end:
            try: got = open(self.dir + "/play.out", encoding="utf-8", errors="replace").read()
            except OSError: got = ""
            if got.startswith(me + "\n"): return got.split("\n")[1:-1]
            if not self.alive(): raise Fault("the program of player %d is not running%s" % (self.n, self.wrong() and ": " + self.wrong()))
            time.sleep(.01)
        raise Fault("the program of player %d does not answer" % self.n)
    def json(self, command): return json.loads("".join(self.ask(command)))
    def wrong(self):
        """What a run must never have: a crash, a sync error."""
        found = [os.path.basename(f) for f in glob.glob(self.dir + "/crash*.log") + glob.glob(self.dir + "/desync*")]
        try: log = open(self.dir + "/log", errors="replace").read()
        except OSError: log = ""
        found += [l[:200] for l in log.splitlines() if re.search(r"Assertion failed|Crash encountered|Sync error|desync error", l)]
        return "; ".join(dict.fromkeys(found))

    # ---- what there is to see ----------------------------------------------------------------------------------------------------------------------------------
    def ui(self):
        u = self.json("ui")
        for w in u["windows"]:
            w["title"] = ""; w["rest"] = []
            for b in w["widgets"]: b["text"] = ""; b["tip"], _, b["keys"] = clean(b["tip"]).partition("‖"); b["window"] = w; b["lines"] = []
            seen = {}
            for t in w["texts"]:      # a window is drawn in pieces, so a text can come more than once
                s = clean(t[4])
                if not s: continue
                k = (s, t[1] // 6)
                for o in seen.get(k, []):
                    if t[0] <= o[2] + 8 and t[2] >= o[0] - 8: o[0:4] = [min(o[0], t[0]), min(o[1], t[1]), max(o[2], t[2]), max(o[3], t[3])]; break
                else: seen.setdefault(k, []).append([*t[:4], s])
            w["texts"] = sorted((t for l in seen.values() for t in l), key=lambda t: (t[1] // 4, t[0]))
            for t in w["texts"]:
                x, y = (t[0] + t[2]) / 2, (t[1] + t[3]) / 2; at = [b for b in w["widgets"] if inside(b["r"], x, y)]
                if at: min(at, key=lambda b: area(b["r"]))["lines"].append(t)
                else: w["rest"].append(t)
            for b in w["widgets"]:
                b["text"] = " ".join(t[4] for t in b["lines"])
                if b["type"] == KIND["CAPTION"] and not w["title"]: w["title"] = b["text"]
        self.last = u; return u
    def windows(self, u, name=None):
        ws = [w for w in u["windows"] if w["class"] not in ("ToolTips",)]
        if name is None: return ws
        for test in (lambda w: same(w["title"], name) or same(w["class"], name), lambda w: name.lower() in w["title"].lower() or name.lower() in w["class"].lower(), lambda w: any(name.lower() in t[4].lower() for t in w["texts"]) and w["class"] != "MainWindow"):
            got = [w for w in ws if test(w)]
            if got: return got
        return []
    def find(self, words, name=None, u=None, after=None, nth=1):
        """The button with these words: on it, or in what it says when the pointer rests on it. The better match wins, then the window further in front, then one that can be pressed."""
        u = u or self.ui(); ws = self.windows(u, name); q = words.lower(); found = []
        if name is not None and not ws: raise Fault("no window \"%s\"; open are: %s" % (name, ", ".join('"%s"' % (w["title"] or w["class"]) for w in self.windows(u))))
        for z, w in enumerate(ws):
            below = 0
            if after:      # several buttons say the same: those that come after a label
                l = [t for t in w["texts"] if t[4].lower().startswith(after.lower())]
                if not l: continue
                below = l[0][3]
            for b in w["widgets"]:
                if after and b["r"][1] < below - 3 or b["type"] in (KIND["CAPTION"],) or b["i"] < 0 and b["type"] in (KIND["PANEL"], KIND["LABEL"], KIND["PLAIN"]): continue
                text, tip = b["text"].lower(), b["tip"].lower()
                s = 0 if text == q else 1 if tip == q or re.split(r"[.:(]", tip)[0].strip() == q else 2 if text.startswith(q) else 3 if tip.startswith(q) else 4 if q in text else 5 if q in tip else 9
                if s < 9: found.append(((s, z if nth > 1 or after else (b["off"], z)[0], z, b["r"][1] // 8 if after else 0), len(found), b))
        found.sort(key=lambda f: f[:2]); return found[nth - 1][2] if len(found) >= nth else None
    def text(self, words, name=None, classes=None, u=None):
        """A line in a list. Exact first, then the beginning, then anywhere."""
        u = u or self.ui(); q = words.lower(); ws = self.windows(u, name) if name else [w for w in self.windows(u) if w["class"] not in ("MainWindow", "MainToolbar", "Statusbar")]
        if classes: ws = [w for w in ws if w["class"] in classes]
        for test in (lambda t: t == q, lambda t: t.startswith(q), lambda t: q in t):
            for w in ws:
                for t in w["texts"]:
                    if test(t[4].lower()): return w, t
        return None
    def tell(self, u=None, all=False, name=None):
        """What is open and what can be pressed, for people. The bar at the top only with "all", or when nothing else is open."""
        u = u or self.ui(); out = []
        always = ("MainWindow", "Statusbar", "MainToolbar"); others = any(w["class"] not in always for w in self.windows(u))
        for w in self.windows(u, name):
            if w["class"] in always[:2 + others] and not all and not name and u["mode"] != 0: continue
            out.append("== %s%s at %s" % ('"%s" ' % w["title"] if w["title"] else "", w["class"], ",".join(map(str, w["r"]))))
            for b in w["widgets"]:
                if KIND["CAPTION"] <= b["type"] <= KIND["CLOSE"] or not (b["text"] or b["tip"]): continue
                rows = b["lines"] if len(b["lines"]) > 1 else []
                out.append("  [%s]%s%s%s%s" % (b["text"][:70] if not rows else "", " " + b["tip"][:110] if b["tip"] else "", " <%s>" % b["keys"] if b["keys"] else "", " (grey)" if b["off"] else "", " (pressed)" if b["on"] else ""))
                out += ["      | " + r[4][:150] for r in rows]
            out += ["      . " + t[4][:150] for t in w["rest"]]
        return "\n".join(out)
    def news(self):
        """What the game has said since the last time; kept in a file, so that an action and an expectation in two calls know of the same."""
        got = self.json("news"); f = open(self.dir + "/said", "a", encoding="utf-8")
        for kind, s in got: f.write("%s\t%s\n" % (kind, clean(s)))
        f.close(); return [(k, clean(s)) for k, s in got]
    def said(self):      # since the mark, which every question about errors sets anew
        self.news(); all = open(self.dir + "/said", encoding="utf-8").read().splitlines()
        try: n = int(open(self.dir + "/mark").read())
        except OSError: n = 0
        open(self.dir + "/mark", "w").write(str(len(all))); return [l.split("\t", 1) for l in all[n:]]
    def look(self, name="look"):
        os.makedirs(SHOTS, exist_ok=True); f = "%s/%s-%d.png" % (SHOTS, name, self.n); subprocess.run(["import", "-window", "root", f], env=self.env, check=True); return f

    # ---- hands ---------------------------------------------------------------------------------------------------------------------------------------------------
    def x(self, *a): subprocess.run(["xdotool", *map(str, a)], env=self.env, check=True, stdout=subprocess.DEVNULL)
    def move(self, x, y, steps=6):
        """On a way, not by a jump: some things in the game happen while the pointer passes over them."""
        m = subprocess.run(["xdotool", "getmouselocation"], env=self.env, capture_output=True, text=True).stdout; ox, oy = (int(re.search(k + r":(\d+)", m).group(1)) for k in "xy"); a = []
        for i in range(1, steps + 1): a += ["mousemove", round(ox + (x - ox) * i / steps), round(oy + (y - oy) * i / steps), "sleep", ".015"]
        self.x(*a)
    def hit(self, x, y, button=1, mods=(), double=False):
        self.move(round(x), round(y)); a = ["sleep", ".07"]
        for m in mods: a += ["keydown", m, "sleep", ".05"]
        for _ in range(2 if double else 1): a += ["mousedown", button, "sleep", ".06", "mouseup", button, "sleep", ".06"]
        for m in mods: a += ["sleep", ".05", "keyup", m]
        self.x(*a); time.sleep(.22 * self.pace)
    def at(self, points):
        """Where points of tiles are on the screen, each as (x, y) with 20 or 20.5 the middle and 20.1 near the upper edge. If one lies outside or behind a window, the view moves, as a person would move it."""
        def places():
            got = []
            for l in self.ask(*["tileat %d %d %d %d" % (int(x), int(y), round((x % 1 or .5) * 16) % 16, round((y % 1 or .5) * 16) % 16) for x, y in points]):
                j = json.loads(l)
                if "error" in j: raise Fault("there is no tile " + str(points))
                got.append(j)
            return got
        def fine(ps): return all(p["in"] and not p["over"] and p["view"][0] + 25 < p["x"] < p["view"][2] - 25 and p["view"][1] + 25 < p["y"] < p["view"][3] - 25 for p in ps)
        ps = places()
        if not fine(ps):
            mid = "scrollto instant %d %d" % (sum(int(p[0]) for p in points) / len(points), sum(int(p[1]) for p in points) / len(points))
            self.ask(mid); time.sleep(.15); ps = places(); cx, cy = W // 2, (ps[0]["view"][1] + ps[0]["view"][3]) // 2
            shifts = sorted(((dx, dy) for dx in range(-800, 801, 100) for dy in range(-400, 401, 100)), key=lambda s: s[0] ** 2 + s[1] ** 2)
            if not fine(ps):
                u = self.json("ui"); rects = [w["r"] for w in u["windows"] if w["class"] not in ("MainWindow", "ToolTips")]
                for dx, dy in shifts:
                    new = [(p["x"] + dx, p["y"] + dy) for p in ps]
                    if any(not (25 < x < W - 25 and ps[0]["view"][1] + 25 < y < ps[0]["view"][3] - 25) or any(r[0] - 12 <= x <= r[2] + 12 and r[1] - 12 <= y <= r[3] + 12 for r in rects) for x, y in new): continue
                    t = json.loads(self.ask("tileunder %d %d" % (cx - dx, cy - dy))[0])
                    if t[0] < 0: continue
                    self.ask("scrollto instant %d %d" % tuple(t)); time.sleep(.15); ps = places()
                    if fine(ps): break
                    self.ask(mid); time.sleep(.1); ps = places()
                else: raise Fault("%s cannot be brought into view together, zoom out or close a window" % " and ".join("%g %g" % p for p in points))
        for p, q in zip(ps, points):
            if p["hits"] != [int(q[0]), int(q[1])]: print("    note: at the place of tile %g %g the game finds %s" % (*q, p["hits"]))
        return [(p["x"], p["y"]) for p in ps]
    def wheel(self, r, down=True, n=3):
        self.move((r[0] + r[2]) // 2, (r[1] + r[3]) // 2, 3); self.x(*["click", 5 if down else 4, "sleep", ".03"] * n); time.sleep(.12)
    def line(self, words, name, classes=None):
        """Finds a line, also one further down in its list: then the list is rolled with the wheel."""
        got = self.text(words, name, classes)
        if got: return got
        u = self.ui(); ws = [w for w in (self.windows(u, name) if name else self.windows(u)) if (w["class"] in classes if classes else w["class"] not in ("MainWindow", "MainToolbar", "Statusbar"))]
        for w in ws[:4]:
            lists = [b["r"] for b in w["widgets"] if len(b["lines"]) > 2 and b["type"] in (KIND["MATRIX"], KIND["PANEL"], KIND["INSET"], KIND["EMPTY"])]
            for r in sorted(lists, key=area, reverse=True)[:2]:
                self.wheel(r, False, 60); before = None
                for _ in range(80):
                    got = self.text(words, name, classes)
                    if got: return got
                    now = [t[4] for t in self.windows(self.last, name)[0]["texts"]] if name else [t[4] for w in self.last["windows"] for t in w["texts"] if w["class"] not in ("MainWindow", "Statusbar")]
                    if now == before: break
                    before = now; self.wheel(r)
        raise Fault("no line \"%s\"%s; there is: %s" % (words, ' in "%s"' % name if name else "", " | ".join(t[4] for w in ws for t in w["texts"])[:1500] or "nothing"))

    # ---- the words ---------------------------------------------------------------------------------------------------------------------------------------------
    def act(self, words):
        w = list(words); verb = w.pop(0); menu = verb == "menu"; rest = verb == "rest"; verb = "press" if menu or rest else verb; mods = [m for m in ("ctrl", "shift", "alt") if m in w[1:] or (w and w[0] == m)] if verb in ("click", "drag", "press", "row") else []
        right = verb in ("click", "press", "row") and "right" in w[1:]; double = verb in ("click", "press", "row") and "double" in w[1:]
        if verb in ("click", "drag", "press", "row"): w = [q for i, q in enumerate(w) if i == 0 or q not in ("ctrl", "shift", "alt", "right", "double")]
        name = after = None; nth = 1
        if verb == "press" and re.fullmatch(r"[1-9](st|nd|rd|th)", w[-1]) and len(w) > 1 or verb == "press" and "in" in w and re.fullmatch(r"[1-9](st|nd|rd|th)", w[w.index("in") - 1]):
            i = next(i for i, q in enumerate(w) if i and re.fullmatch(r"[1-9](st|nd|rd|th)", q)); nth = int(w.pop(i)[0])
        if verb in ("press", "row", "choose", "field", "size", "switch") and "in" in w[1:]: i = w.index("in", 1); name = " ".join(w[i + 1:]); w = w[:i]
        if verb == "press" and "after" in w[1:]: i = w.index("after", 1); after = " ".join(w[i + 1:]); w = w[:i]
        button = 3 if right else 1
        if verb == "press":
            q = " ".join(w); b = None
            for i in range(8):      # a window may take a moment to open
                try: b = self.find(q, name, None, after, nth)
                except Fault:
                    if i == 7: raise
                if b and (rest or not b["off"]): break
                time.sleep(.15)
            if b is None: raise Fault("nothing to press says \"%s\"; there is:\n%s" % (q, "\n".join(self.tell(self.last, name=w["title"] or w["class"]) for w in self.windows(self.last, name) if w["class"] not in ("MainWindow", "MainToolbar", "Statusbar"))[:4000] or "no window open"))
            if b["off"] and not rest: raise Fault("\"%s\" is grey" % q)
            r = b["r"]; x, y = (r[0] + r[2]) // 2, (r[1] + r[3]) // 2
            if b["type"] == KIND["DROP"] and not b["text"]: x = r[0] + 12
            if menu: x = r[2] - 5      # the arrow at the right end
            if rest: self.move(x, y); time.sleep(1.2); return
            self.hit(x, y, button, mods, double)
        elif verb == "click":
            if len(w) == 1: raise Fault("click needs a tile, as in: click 20 30")
            (x, y), = self.at([(float(w[0]), float(w[1]))]); self.hit(x, y, button, mods, double)
        elif verb == "drag":
            n = list(map(float, w[:4])); a, b = self.at([(n[0], n[1]), (n[2], n[3])]); self.move(*a); q = ["sleep", ".08"]
            for m in mods: q += ["keydown", m]
            q += ["mousedown", 1, "sleep", ".09"]; k = max(6, min(24, int(((a[0] - b[0]) ** 2 + (a[1] - b[1]) ** 2) ** .5 / 40)))
            for i in range(1, k + 1): q += ["mousemove", round(a[0] + (b[0] - a[0]) * i / k), round(a[1] + (b[1] - a[1]) * i / k), "sleep", ".02"]
            q += ["sleep", ".12", "mouseup", 1]
            for m in mods: q += ["sleep", ".05", "keyup", m]
            self.x(*q); time.sleep(.3 * self.pace)
        elif verb == "count":      # every wagon in the open windows of depots gets a number, in the order of reading; new ones the next free number
            rows = self.json("wagons"); names = WAGONS.setdefault(self.n, {}); 
            for row in rows:
                for t in row["wagons"]: names.setdefault(t["id"], (len(names) + 1, sorted(t["parts"])))
            print("    wagons: " + " / ".join("train %d: " % row["train"] * (row["train"] > 0) + ", ".join("%d %s%s" % (names[t["id"]][0], t["name"], " of %d parts" % len(t["parts"]) if len(t["parts"]) > 1 else "") for t in row["wagons"]) for row in rows if row["wagons"]))
        elif verb == "pull" and w[0] in HANDLES:      # a pole at a corner of the excavation, or its digger, so many squares along x and y:  pull bottom 4 4;  with hold the button stays down, "release" lets go
            j = self.json("pit"); keep = "hold" in w
            if not j["handles"]: raise Fault("there is no excavation with handles")
            x, y = j["handles"][HANDLES.index(w[0])]; y -= 16; half = 128 >> j["zoom"]; dx, dy = float(w[1]), float(w[2]); to = x + (dy - dx) * half, y + (dx + dy) * half / 2; k = max(8, min(24, int(((x - to[0]) ** 2 + (y - to[1]) ** 2) ** .5 / 30)))
            self.move(x, y); self.x("mousedown", 1, "sleep", ".12", *[q for i in range(1, k + 1) for q in ("mousemove", round(x + (to[0] - x) * i / k), round(y + (to[1] - y) * i / k), "sleep", ".03")], "sleep", ".15", *([] if keep else ["mouseup", 1])); HELD.update([self.n] if keep else []); time.sleep(.3 * self.pace)
        elif verb == "release": self.x("mouseup", 1); HELD.discard(self.n); time.sleep(.3 * self.pace)
        elif verb == "pull":      # a wagon in the window of a depot:  pull 3 to 2 | pull 3 behind 5 | pull 3 aside | pull 3 to sell;  ctrl takes all that stand behind it along
            ctrl = "ctrl" in w; w = [q for q in w if q != "ctrl"]; rows = self.json("wagons"); names = WAGONS.get(self.n, {})
            def place(k):
                for row in rows:
                    for t in row["wagons"]:
                        if names.get(t["id"], (0,))[0] == int(k): return (t["l"] + t["r"]) // 2, row["y"], row
                raise Fault("no wagon %s to be seen; there are: %s" % (k, self.wagons(rows)))
            x, y, row = place(w[0])
            if w[1] == "to" and w[2] == "sell": b = self.find("Drag train vehicle", "Train Depot")["r"]; to = (b[0] + b[2]) // 2, (b[1] + b[3]) // 2
            elif w[1] == "to": to = place(w[2])[:2]
            elif w[1] == "behind": q = place(w[2])[2]; to = min(q["wagons"][-1]["r"] + 40, q["right"] - 60), q["y"]
            elif w[1] == "aside":
                empty = [q for q in rows if not q["wagons"]]
                if not empty: raise Fault("no empty row in the window")
                to = x, empty[0]["y"]
            else: raise Fault("pull <wagon> to|behind <wagon>, aside, to sell")
            self.move(x, y); k = max(8, min(24, int(((x - to[0]) ** 2 + (y - to[1]) ** 2) ** .5 / 30)))
            self.x(*(["keydown", "ctrl"] if ctrl else []), "mousedown", 1, "sleep", ".09", *[q for i in range(1, k + 1) for q in ("mousemove", round(x + (to[0] - x) * i / k), round(y + (to[1] - y) * i / k), "sleep", ".02")], "sleep", ".12", "mouseup", 1, *(["sleep", ".05", "keyup", "ctrl"] if ctrl else [])); time.sleep(.3 * self.pace)
        elif verb == "key":      # a key goes to the window under the pointer, there is no window manager
            self.x("key", *([] if self.n in HELD else ["--clearmodifiers"]), *w); time.sleep(.15 * self.pace)      # to clear them would let go of the button as well
        elif verb == "type": self.x("type", "--delay", "45", "--", " ".join(w)); time.sleep(.15)
        elif verb in ("choose", "row"):
            ww, t = self.line(" ".join(w), name, ("DropdownMenu",) if verb == "choose" else None); self.hit((t[0] + t[2]) // 2, (t[1] + t[3]) // 2, button, mods, double)
        elif verb == "switch":      # what is on or off in the window of the settings: the small switch in front of the line
            ww, t = self.line(" ".join(w), name); self.hit(t[0] - 14, (t[1] + t[3]) // 2, button, mods)
        elif verb == "goto":
            self.ask("scrollto instant %d %d" % (float(w[0]), float(w[1]))); time.sleep(.25)
        elif verb == "zoom":
            self.move(*self.free(), 3); n = int(w[1]) if len(w) > 1 else 1
            for _ in range(n): self.x("click", 4 if w[0] == "in" else 5); time.sleep(.15)
        elif verb == "size":      # pulls the corner of a window until it is so large, or as far as the corner goes
            box = self.box(name); b = [b["r"] for b in box["widgets"] if b["type"] == KIND["RESIZE"]]; r = box["r"]
            if not b: raise Fault("\"%s\" has no corner to pull" % name)
            x, y = (b[0][0] + b[0][2]) // 2, (b[0][1] + b[0][3]) // 2; to = [x + (int(w[0]) - (r[2] - r[0] + 1) if w[0] != "any" else 0), y + (int(w[1]) - (r[3] - r[1] + 1) if w[1] != "any" else 0)]
            self.move(x, y); self.x("mousedown", 1, "sleep", ".08", *[q for i in range(1, 13) for q in ("mousemove", round(x + (to[0] - x) * i / 12), round(y + (to[1] - y) * i / 12), "sleep", ".03")], "sleep", ".1", "mouseup", 1); time.sleep(.3 * self.pace)
        elif verb == "wait": time.sleep(float(w[0]))
        elif verb == "close":
            ws = self.windows(self.ui(), " ".join(w))
            if not ws: raise Fault("no window \"%s\" to close" % " ".join(w))
            b = [b for b in ws[0]["widgets"] if b["type"] == KIND["CLOSE"]]
            if not b: raise Fault("\"%s\" has no button to close it" % " ".join(w))
            r = b[0]["r"]; self.hit((r[0] + r[2]) // 2, (r[1] + r[3]) // 2)
        elif verb == "away":      # the pointer to a place without a window, so that a key reaches the game
            self.move(*self.free(), 3)
        elif verb == "note": NOTED[self.n, " ".join(w).lower()] = self.box(" ".join(w))["r"]      # where a window is, for "expect unmoved"
        elif verb == "point":      # the pointer onto a tile, and nothing is pressed
            (x, y), = self.at([(float(w[0]), float(w[1]))]); self.move(x, y); time.sleep(.2)
        elif verb == "slide":      # the right button goes down in the middle of a window, and the hand moves so far before it is released; 0 0 is a click
            r = self.box(" ".join(w[w.index("in") + 1:]))["r"]; x, y = (r[0] + r[2]) // 2, (r[1] + r[3]) // 2; self.move(x, y); self.x("mousedown", 3, "sleep", ".09", *[q for i in range(1, 9) for q in ("mousemove", x + int(w[0]) * i // 8, y + int(w[1]) * i // 8, "sleep", ".02")], "sleep", ".1", "mouseup", 3); time.sleep(.3 * self.pace)
        elif verb == "behind":      # the pointer so many pixels behind the end of a line of a list, such as on a picture there
            i = w.index("in"); got = self.text(w[0], " ".join(w[i + 1:]))
            if not got: raise Fault("nowhere can be read \"%s\"" % w[0])
            t = got[1]; self.move(t[2] + int(w[1]), (t[1] + t[3]) // 2); time.sleep(.2)
        elif verb in ("turn", "middle"):      # the wheel or the middle button where the pointer is, or in the middle of a window
            ctrl = "ctrl" in w; w = [q for q in w if q != "ctrl"]
            if "in" in w: i = w.index("in"); r = self.box(" ".join(w[i + 1:]))["r"]; w = w[:i]; self.move((r[0] + r[2]) // 2, (r[1] + r[3]) // 2, 3)
            n = int(w[1]) if verb == "turn" and len(w) > 1 else 1; key = 2 if verb == "middle" else 4 if w[0] == "up" else 5
            self.x(*(["keydown", "ctrl", "sleep", .08 * SLOW] if ctrl else []), *["click", key, "sleep", .12 * SLOW if ctrl else .12] * n, *(["keyup", "ctrl"] if ctrl else [])); time.sleep(.2 * self.pace)
        elif verb == "chat": self.act(["away"]); self.x("key", "Return"); time.sleep(.4); self.act(["type", *w]); self.x("key", "Return"); time.sleep(.3)
        elif verb == "look": print("    " + self.look(w[0] if w else "look"))
        elif verb == "leave": self.end(False)
        elif verb == "join": join(self, w[0] if w else "255")      # the number of a company as the game shows it
        elif verb == "con": print("    " + "\n    ".join(self.ask(" ".join(w))[:12]))
        else: raise Fault("I don't know the word \"%s\"" % verb)
        if verb != "leave": self.news()
    def wagons(self, rows=None):      # as "expect wagons" says it:  1 2 3 / 4      with a ! behind every wagon that has lost a part, or got one
        names = WAGONS.get(self.n, {}); rows = rows or self.json("wagons")
        return " / ".join(" ".join("%s%s" % (names[t["id"]][0], "" if names[t["id"]][1] == sorted(t["parts"]) else "!") if t["id"] in names else "?" for t in row["wagons"]) for row in rows if row["wagons"])
    def box(self, name):
        ws = self.windows(self.ui(), name)
        if not ws: raise Fault("no window \"%s\"; open are: %s" % (name, ", ".join('"%s"' % (x["title"] or x["class"]) for x in self.windows(self.last))))
        return ws[0]
    def free(self):
        u = self.json("ui"); rects = [w["r"] for w in u["windows"] if w["class"] != "MainWindow"]
        for x, y in ((960, 560), (400, 800), (1500, 800), (1500, 400), (400, 400), (100, 900), (1800, 900), (960, 900), (960, 250)):
            if not any(inside(r, x, y) for r in rects): return x, y
        return 5, 700

    # ---- expectations --------------------------------------------------------------------------------------------------------------------------------------------
    def vehicle(self, kind, n, s=None):
        s = s or self.json("state"); got = [v for v in s["vehicles"] if v["kind"] == {"bus": "road", "truck": "road", "plane": "aircraft"}.get(kind, kind) and v["number"] == n]
        if not got: raise Fault("there is no %s %d; there are: %s" % (kind, n, ", ".join("%s %d" % (v["kind"], v["number"]) for v in s["vehicles"]) or "none"))
        return got[0]
    def expect(self, words, line):
        w = list(words); within = 0
        if "within" in w: i = w.index("within"); within = float(w[i + 1]) * SLOW; w = w[:i]
        name = None
        if "in" in w and (w[0] in ("button", "size", "text", "key") or w[:2] in (["no", "text"], ["no", "key"])): i = w.index("in"); name = " ".join(w[i + 1:]); w = w[:i]
        end = time.time() + within; first = None
        def every(test, no):
            while True:
                if test(): return
                self.fine()
                if time.time() >= end: raise Fault(no() if callable(no) else no)
                time.sleep(.3)
        if w[:2] == ["no", "error"]:
            bad = [s for k, s in self.said() if k == "error"]
            if bad: raise Fault("the game said: " + "; ".join(bad))
        elif w[0] == "error":
            got = []; every(lambda: got.extend(s for k, s in self.said() if k == "error") or any(" ".join(w[1:]).lower() in s.lower() for s in got), lambda: "expected the error \"%s\", the game said: %s" % (" ".join(w[1:]), "; ".join(got) or "nothing"))
        elif w[0] in ("chat", "news"):
            q = " ".join(w[1:]).lower(); every(lambda: self.news() is None or any(l.startswith(w[0] + "\t") and q in l.lower() for l in open(self.dir + "/said", encoding="utf-8")), "nobody said \"%s\"" % q)
        elif w[0] == "window": every(lambda: self.windows(self.ui(), " ".join(w[1:])), lambda: "no window \"%s\"; open are: %s" % (" ".join(w[1:]), ", ".join('"%s"' % (x["title"] or x["class"]) for x in self.windows(self.last))))
        elif w[:2] == ["no", "window"]: every(lambda: not self.windows(self.ui(), " ".join(w[2:])), "the window \"%s\" is open" % " ".join(w[2:]))
        elif w[0] == "size":      # of a window: a number, two of them such as 248-300, or any
            got = [0, 0]
            def test():
                r = self.box(name)["r"]; got[:] = r[2] - r[0] + 1, r[3] - r[1] + 1
                return all(q == "any" or int(q.split("-")[0]) <= n <= int(q.split("-")[-1]) for q, n in zip(w[1:], got))
            every(test, lambda: "\"%s\" is %d x %d, not %s" % (name, *got, " x ".join(w[1:])))
        elif w[:2] == ["no", "pit"]: every(lambda: not self.json("pit")["handles"] or not self.json("pit")["below"], "the view below the ground has opened something")
        elif w[0] == "unmoved":      # since "note"
            name = " ".join(w[1:]); every(lambda: self.box(name)["r"] == NOTED[self.n, name.lower()], lambda: "\"%s\" was at %s and is at %s" % (name, NOTED[self.n, name.lower()], self.box(name)["r"]))
        elif w[0] == "uncovered":      # no window lies over it
            name = " ".join(w[1:]); over = [""]
            def test():
                r = self.box(name)["r"]; ws = self.last["windows"]; front = ws[:next(i for i, x in enumerate(ws) if x["r"] == r)]
                over[0] = ", ".join('"%s"' % (x["title"] or x["class"]) for x in front if x["class"] != "ToolTips" and x["r"][0] <= r[2] and r[0] <= x["r"][2] and x["r"][1] <= r[3] and r[1] <= x["r"][3]); return not over[0]
            every(test, lambda: "over \"%s\" lies %s" % (name, over[0]))
        elif w[0] == "label":      # the small one at the pointer, which goes again after a moment
            q = " ".join(w[1:]).lower(); got = [""]
            def test():
                got[0] = got[0] or " ".join(t[4] for x in self.json("ui")["windows"] if x["class"] == "ToolTips" for t in x["texts"]); return q in got[0].lower()
            every(test, lambda: "the label at the pointer says \"%s\", not \"%s\"" % (got[0], " ".join(w[1:])))
        elif w[:2] == ["no", "label"]: every(lambda: not any(x["class"] == "ToolTips" and x["texts"] for x in self.json("ui")["windows"]), "there is a label at the pointer")
        elif w[0] == "wagons":      # what stands in the open windows of depots, by the numbers of "count": 1 2 3 / 4
            q = " ".join(w[1:]); got = [""]; every(lambda: got.__setitem__(0, self.wagons()) or got[0] == q, lambda: "in the depot stand: %s, and not: %s" % (got[0], q))
        elif w[0] == "text": every(lambda: self.text(" ".join(w[1:]), name), "nowhere can be read \"%s\"" % " ".join(w[1:]))
        elif w[:2] == ["no", "text"]: every(lambda: not self.text(" ".join(w[2:]), name), "\"%s\" can be read" % " ".join(w[2:]))
        elif w[0] in ("ticked", "unticked"):      # a line of a menu
            q = " ".join(w[1:]); got = [None]
            def test():
                got[0] = self.text(q, None, ("DropdownMenu",))
                return got[0] is not None and any(t[4] == "✓" and t[1] <= (got[0][1][1] + got[0][1][3]) // 2 <= t[3] for t in got[0][0]["texts"]) == (w[0] == "ticked")
            every(test, lambda: "\"%s\" is %s" % (q, "not in a menu" if got[0] is None else "not " + w[0]))
        elif w[0] == "key" or w[:2] == ["no", "key"]:      # the key that the tooltip of a button names, or an entry of an open menu
            no = w[0] == "no"; i = w.index("on"); want = " ".join(w[1:i]) if not no else ""; w = w[i:]; nth = int(w.pop()[0]) if re.fullmatch(r"[1-9](st|nd|rd|th)", w[-1]) else 1; q = " ".join(w[1:]); got = [None]
            def test():
                got[0] = self.find(q, name, None, None, nth); return got[0] is not None and (not got[0]["keys"] if no else want in got[0]["keys"].split(", "))
            every(test, lambda: "the button \"%s\" %s" % (q, "is not there" if got[0] is None else "names the key " + got[0]["keys"] if got[0]["keys"] else "names no key"))
        elif w[0] == "button":
            how = w.pop() if w[-1] in ("disabled", "enabled", "pressed", "released", "missing") else "there"; nth = int(w.pop()[0]) if re.fullmatch(r"[1-9](st|nd|rd|th)", w[-1]) else 1; q = " ".join(w[1:]); got = [None]
            def test():
                got[0] = self.find(q, name, None, None, nth); b = got[0]
                return b is None if how == "missing" else b is not None and {"disabled": b["off"], "enabled": not b["off"], "pressed": b["on"], "released": not b["on"], "there": 1}[how]
            every(test, lambda: "the button \"%s\" is %s, not %s" % (q, "not there" if got[0] is None else "grey" if got[0]["off"] else "enabled" + (" and pressed" if got[0]["on"] else ""), how))
        elif w[0] in ("train", "bus", "truck", "road", "ship", "plane", "aircraft"):
            n = int(w[1]); what = w[2:]; v = [None]; start = self.vehicle(w[0], n); me = (self.n, start["id"])
            def test():
                s = self.json("state"); v[0] = q = self.vehicle(w[0], n, s)
                if q["crashed"]: raise Fault("%s has crashed" % q["name"])
                if what[:2] == ["at", "station"]:
                    st = " ".join(what[2:]); st = s["stations"][int(st) - 1]["name"] if st.isdigit() else st
                    if st.lower() not in q["at"].lower() and (st.lower() not in q["last"].lower() or q["last"] == LAST.get(me)): return False
                    LAST[me] = q["last"]; return True
                if what[:2] == ["at", "tile"]: return max(abs(q["tile"][0] - int(what[2])), abs(q["tile"][1] - int(what[3]))) <= 1
                if what == ["in", "depot"]: return q["depot"] and q["stopped"]      # all of it, not only the engine
                if what == ["moving"]: return q["speed"] > 0
                if what == ["moved"]: return q["tile"] != start["tile"] and q["speed"] > 0
                if what == ["stopped"]: return q["stopped"] and q["speed"] == 0
                if what == ["earns"]: return q["profit"] > max(0, start["profit"])
                if what[0] == "orders": return len(q["orders"]) == int(what[1])
                if what[0] == "parts": return q["parts"] == int(what[1])
                raise Fault("I don't know: expect " + line)
            every(test, lambda: "%s %s? it is: %s" % (v[0]["name"], " ".join(what), json.dumps(v[0], ensure_ascii=False)))
        elif w[0] == "money":      # grows: somebody has paid, whatever was spent meanwhile
            start = self.json("state")["income"]; every(lambda: self.json("state")["income"] > start, "nobody has paid, the income stays at %d" % start)
        elif w[0] == "below" and w[3] == "level":      # the track on a tile below the ground: its pieces, or "nothing"
            got = [None]
            def test(): got[0] = (self.json("below %s %s" % (w[1], w[2])).get(w[4]) or {"pieces": "nothing"})["pieces"]; return got[0] == " ".join(w[5:])
            every(test, lambda: "on tile %s %s at level %s lies %s, not %s" % (w[1], w[2], w[4], got[0], " ".join(w[5:])))
        elif w[0] == "pit":      # what the view below the ground has opened:  pit 8 8 31 31 [level 0],  pit dragged 8 8 35 35,  pit level 0;  and "no pit" when one sees the surface, or nothing is opened
            got = [None]; lv = int(w[w.index("level") + 1]) if "level" in w else None; where = [int(q) for q in (w[:w.index("level")] if "level" in w else w)[1:] if q != "dragged"]
            def test(): j = got[0] = self.json("pit"); return j["below"] == 1 and len(j["handles"]) == 5 and (not where or j["area"] == where) and lv in (None, j["level"]) and ("dragged" in w) == (j["dragged"] == 1)
            every(test, lambda: "the view below the ground has opened %s" % json.dumps(got[0]))
        elif w[0] == "station" and w[2] == "squares":      # of railway platform: above the ground, below it
            st = lambda: self.json("state")["stations"][int(w[1]) - 1]; every(lambda: [st()["above"], st()["below"]] == [int(w[3]), int(w[4])], lambda: "%s has %d squares of platform above the ground and %d below it, not %s and %s" % (st()["name"], st()["above"], st()["below"], w[3], w[4]))
        elif w[0] in ("vehicles", "stations"): every(lambda: len(self.json("state")[w[0]]) == int(w[1]), lambda: "not %s %s but %d" % (w[1], w[0], len(self.json("state")[w[0]])))
        elif w in (["grid"], ["no", "grid"]): every(lambda: self.json("state")["grid"] == (w == ["grid"]), "the grid is %s" % ("not there" if w == ["grid"] else "there"))
        elif w[0] == "trees": every(lambda: self.json("state")["trees"] == w[1], lambda: "the trees of the hot or the cold land have the %s pictures" % self.json("state")["trees"])
        elif w[:2] == ["joined", "depots"]: every(lambda: self.json("state")["joined"] == int(w[2]), lambda: "a road leads to %d of the player's road vehicle depots, not to %s" % (self.json("state")["joined"], w[2]))
        elif w[0] == "company": every(lambda: self.json("state")["company"] == int(w[1]) - 1, lambda: "not company %s but %d" % (w[1], self.json("state")["company"] + 1))
        elif w[0] == "face" or w[:2] == ["new", "face"]:      # of the manager of a company: the same for all players; and another one than a case has seen last
            code = w.pop() if "," in w[-1] else None; c = str(int(w[-1]) - 1); f = [None]
            def test(): f[0] = {p.json("state")["faces"].get(c) for p in players()}; return len(f[0]) == 1 and None not in f[0] and "" not in f[0] and (w[0] == "face" or f[0] != {FACES.get(c)}) and code in (None, *f[0])
            every(test, lambda: "company %s has the face %s, before it was %s" % (w[-1], " and ".join(map(str, f[0])), FACES.get(c))); FACES[c] = f[0].pop()
        elif w[:2] == ["track", "free"]:
            if "not found" in " ".join(self.ask("held")): raise Fault("the program does not know the command held, it was built without debug-track.py")
            def left():
                before = os.path.getsize(self.dir + "/log"); self.ask("held"); f = open(self.dir + "/log", errors="replace"); f.seek(before); return f.read()
            got = [""]; every(lambda: got.__setitem__(0, left()) or "held by nobody 0 " in got[0], lambda: "track stays booked:\n" + got[0][:1500])
        elif w[:2] == ["nobody", "crashed"] or w[:2] == ["everybody", "in"]:
            everybody()
        else: raise Fault("I don't know: expect " + line)
    def fine(self):
        if not self.alive() or self.wrong(): raise Fault("player %d: %s" % (self.n, self.wrong() or "the program has ended"))

NAMES = ["Anna", "Ben", "Cora", "Dan"]
def players(): return [Player(n) for n in range(1, 5) if Player(n).pid()]
def everybody():
    for f in sorted(glob.glob(BASE + "/[1-4]")):
        p = Player(int(f[-1])); w = p.wrong()
        if w: raise Fault("player %d: %s" % (p.n, w))
        if os.path.exists(f + "/pid") and not p.alive(): raise Fault("player %d: the program has ended" % p.n)
    for p in players():
        if p.json("state")["network"] == 0 and len(players()) > 1: raise Fault("player %d is no longer in the game of the others" % p.n)
def ready(p, wait=240):      # until a world is there and can be drawn
    end = time.time() + wait
    while time.time() < end:
        s = p.json("state")
        if s["mode"] == 1 and s["map"][0] > 1: time.sleep(.5); return s
        time.sleep(.3)
    raise Fault("player %d has no world after %d seconds: %s" % (p.n, wait, p.look("no-world")))
def join(p, company):
    p.launch("-n", "127.0.0.1:%d#%s" % (PORT, company)); ready(p); end = time.time() + 20
    while company != "255" and p.json("state")["company"] < 0 and time.time() < end: time.sleep(.3)
def start(a):
    stop(); n = int(a.get("players", 1)); sets = dict(kv.split("=", 1) for kv in a.get("set", []))
    for k, s in (("seed", "game_creation.generation_seed"), ("years", "game_creation.starting_year"), ("size", None)):
        if a.get(k): sets.update({s: a[k]} if s else {"game_creation.map_x": a[k], "game_creation.map_y": a[k]})
    if a.get("save") and not os.path.exists(a["save"]): a["save"] = os.path.join(HERE, "cases", a["save"])
    ps = [Player(i + 1) for i in range(n)]
    for p in ps: p.prepare(a, sets)
    p = ps[0]; new = ["-g"] + ([p.dir + "/save/world.sav"] if a.get("save") else []) + (["-G", a["seed"]] if a.get("seed") else [])
    if n == 1: p.launch(*new); ready(p)
    else:      # through the menus, there is no other way to a server with a player at it
        p.launch(); end = time.time() + 60
        while not p.find("Multiplayer") and time.time() < end: time.sleep(.3)
        p.act(["press", "Multiplayer"]); p.act(["press", "Start server"])
        if a.get("save"): p.act(["press", "Load game"]); p.act(["row", "world"]); p.act(["press", "Load"])
        else: p.act(["press", "New Game"]); p.act(["press", "Generate"])
        s = ready(p); end = time.time() + 60
        while s["company"] < 0 and time.time() < end: time.sleep(.3); s = p.json("state")      # a new world is there before the first company in it
        if s["company"] < 0: raise Fault("player 1 has no company")
        for q in ps[1:]: join(q, "1" if a.get("same-company") else "254")
    json.dump({"players": n, **a}, open(BASE + "/game.json", "w")); return ps
def stop():
    for f in sorted(glob.glob(BASE + "/[1-4]"), reverse=True): Player(int(f[-1])).end()
def speed(n):
    for p in players(): p.ask("pace %s" % n)

def options(words):
    a, rest, it = {}, [], iter(words)
    for w in it:
        if w in ("--same-company", "--keep"): a[w[2:]] = True
        elif w == "--set": a.setdefault("set", []).append(next(it))
        elif w.startswith("--"): a[w[2:]] = next(it)
        else: rest.append(w)
    return a, rest
def read(file, who="", values=()):
    """The lines of a case with their numbers. "include <file> <value>..." puts the lines of another file there, for the same player, with the values for $1, $2..."""
    for i, line in enumerate(open(file, encoding="utf-8").read().splitlines(), 1):
        for k, v in enumerate(values, 1): line = line.replace("$%d" % k, v)
        m = re.match(r"\s*(player \d:\s*)?include\s+(\S+)(.*)", line)
        if m: yield from ((i, l) for _, l in read(os.path.join(os.path.dirname(file), m.group(2)), m.group(1) or who, shlex.split(m.group(3))))
        else: yield i, (who + line if who and line.strip() and not line.strip().startswith("#") else line)
def run(file, keep):
    """One case. Every line is an action or an expectation; the first that fails ends it, with a picture."""
    LAST.clear(); FACES.clear(); name = os.path.basename(file).rsplit(".", 1)[0]; lines = open(file, encoding="utf-8").read().splitlines(); print("=== %s: %s" % (name, lines[0].lstrip("# "))); t0 = time.time(); line = ""
    def one(i, line):
        text = line.strip()
        if not text or text.startswith("#"): return
        n = 1; m = re.match(r"player (\d):\s*(.*)", text)
        if m: n, text = int(m.group(1)), m.group(2)
        w = shlex.split(text, comments=True); print("%5.1f %3d %s%s" % (time.time() - t0, i, "player %d: " % n if m else "", text), flush=True)
        if w[0] == "start": start(options(w[1:])[0])
        elif w[0] == "speed": speed(w[1])
        elif w[0] == "expect": Player(n).expect(w[1:], text)
        else: Player(n).act(w)
    def hand(lines, bad):      # what one player does while the others do theirs
        for i, line in lines:
            if bad: return
            try: one(i, line)
            except Exception as e: bad.append((i, line, e)); return
    i, block = 0, None
    try:
        for i, line in read(file):
            if line.strip() == "together": block = {}
            elif line.strip() == "one by one":
                bad = []; hands = [threading.Thread(target=hand, args=(l, bad)) for l in block.values()]; block = None
                for h in hands: h.start()
                for h in hands: h.join()
                if bad: i, line, e = bad[0]; raise e
            elif block is not None: block.setdefault((re.match(r"player \d", line.strip()) or [""])[0], []).append((i, line))
            else: one(i, line)
        everybody(); print("NOTHING IS WRONG  %s, %d seconds" % (name, time.time() - t0)); return True
    except Exception as e:
        pictures = []
        for q in players():
            try: pictures.append(q.look("wrong-" + name))
            except Exception: pass
        print("WRONG  %s, line %d: %s\n    %s\n    %s" % (name, i, line.strip(), e if isinstance(e, Fault) else repr(e), " ".join(pictures))); return False
    finally:
        if not keep: stop()

def main():
    c, *r = sys.argv[1:] or ["help"]; os.makedirs(BASE, exist_ok=True)
    if c == "start": a, _ = options(r); ps = start(a); print("%d in the game" % len(ps))
    elif c == "stop": stop()
    elif c == "run": a, files = options(r); bad = [f for f in files if not run(f, "keep" in a)]; print("=== %d cases, %s" % (len(files), "NOTHING IS WRONG" if not bad else "WRONG: " + ", ".join(os.path.basename(f) for f in bad))); sys.exit(bool(bad))
    elif c == "speed": speed(r[0])
    elif c in ("do", "look", "windows", "state", "news", "con", "ui"):
        p = Player(int(r[0])); r = r[1:]
        if c == "do":      # one action in the words of the command line, or several with a comma between them, or one text with a whole line of a case
            if len(r) == 1 and " " in r[0]: r = shlex.split(r[0])
            part = []
            for w in [q for w in r for q in ([w[:-1], ","] if len(w) > 1 and w.endswith(",") else [w])] + [","]:
                if w != ",": part.append(w); continue
                if part and part[0] == "expect": p.expect(part[1:], " ".join(part))
                elif part: p.act(part)
                part = []
            for k, s in p.said(): print("    %s: %s" % (k, s))
        elif c == "look": print(p.look(*r[:1]))
        elif c == "windows": print(p.tell(all=r == ["all"], name=None if r in ([], ["all"]) else " ".join(r)))
        elif c == "ui": print(json.dumps(p.json("ui"), ensure_ascii=False))
        elif c == "state": print(json.dumps(p.json("state"), ensure_ascii=False, indent=1))
        elif c == "news": print("\n".join(": ".join(l) for l in p.news()))
        elif c == "con": print("\n".join(p.ask(" ".join(r))))
    else: print(__doc__)
if __name__ == "__main__":
    try: main()
    except Fault as e: print("WRONG " + str(e)); sys.exit(1)
