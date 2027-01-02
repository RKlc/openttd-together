#!/usr/bin/env python3
"""Do several programs that play one game over the network stay in sync?

    net.py <name> --save <file> --cfg <openttd.cfg> [--seconds N] [--players linux,windows,hopper,winhopper]
           [--play N] [--all N] [--normal] [--ai NAME,NAME] [--port P] [--set section.key=value ...]

The server is the test build in /opt/px/net (debug-network.py): as fast as the slowest player, and with --play N it sends
random airport commands of the companies through the network, with --all N every other kind of command. --normal takes our own program at normal speed instead.
Players: linux and windows join once and stay. hopper and winhopper join, stay about 20 seconds, leave and join again, so
that the saved game each of them starts from is compared with the running one. windows is the program that is handed out,
/opt/px/win/ours, with Wine. New memory is filled with one byte in the server and with another in the Linux players, so
that a start value somebody forgot shows as a sync error at once and not by chance. A sync error ends a player's game; the server's log says so, and that is what is counted.
"""
import argparse, os, re, shutil, signal, subprocess, time
RUNS = "/opt/px/runs"; ENVW = dict(os.environ, WINEPREFIX="/opt/px/win/prefix", WINEDEBUG="-all", WINEDLLOVERRIDES="mscoree,mshtml=", DISPLAY=":97")
a = argparse.ArgumentParser(); a.add_argument("name"); a.add_argument("--save", required=True); a.add_argument("--cfg", required=True); a.add_argument("--seconds", type=int, default=60)
a.add_argument("--players", default="linux,windows,hopper"); a.add_argument("--play", type=int, default=0); a.add_argument("--all", type=int, default=0); a.add_argument("--normal", action="store_true"); a.add_argument("--ai", default="", help="computer players the server starts, with commas"); a.add_argument("--port", type=int, default=3990)
a.add_argument("--set", action="append", default=[]); a.add_argument("--rev", default=""); a.add_argument("--linux", default="/opt/px/dev", help="another program for the Linux players"); a.add_argument("--windows", default="/opt/px/win/ours", help="another folder for the Windows players"); a.add_argument("--server", default="", help="another program for the server"); a.add_argument("--static", default="server,windows,hopper", help="who has our own graphics set as a static one; the others play without it, which must make no difference"); a = a.parse_args()
R = "%s/net-%s" % (RUNS, a.name); shutil.rmtree(R, ignore_errors=True)
def folder(who, server=False):
    d = R + "/" + who; os.makedirs(d); s = open(a.cfg).read(); extra = {}
    for kv in ["network.max_join_time=32000", "network.max_download_time=32000", "network.max_init_time=32000", "network.max_lag_time=32000", "network.pause_on_join=true", "gui.autosave_interval=0"] + (a.set if server else []):
        k, v = kv.split("=", 1); sec, key = k.split(".", 1); extra.setdefault(sec, {})[key] = v
    out, cur = [], None
    for l in s.splitlines():
        m = re.match(r"\[(.+)\]\s*$", l)
        if m: cur = m.group(1); out.append(l); out += ["%s = %s" % kv for kv in extra.pop(cur, {}).items()]; done = {}
        elif not any(l.split("=")[0].strip() == kv.split("=")[0].split(".", 1)[1] and cur == kv.split(".", 1)[0] for kv in (a.set if server else [])): out.append(l)
    if any(who.startswith(w) for w in filter(None, a.static.split(","))): out += ["", "[newgrf-static]", "Airport_Parts.grf = "]
    for sec, kvs in extra.items(): out += ["[%s]" % sec] + ["%s = %s" % kv for kv in kvs.items()]
    open(d + "/openttd.cfg", "w").write("\n".join(out) + "\n"); open(d + "/private.cfg", "w").write("[private]\nini_version = 8\n\n[network]\nclient_name = %s\nserver_name = Test\n" % who)
    os.symlink("/opt/px/dev/content_download", d + "/content_download")
    for sub in ("game", "ai", "scripts"):
        src = os.path.dirname(a.cfg) + "/" + sub
        if server and os.path.isdir(src) and sub != "scripts": shutil.copytree(src, d + "/" + sub, symlinks=True)
    return d
def rev():   # what the program of these players calls itself in a network game, by the rule of GetNetworkRevisionString(): its tag, or for a build with changes the ten first digits of its source's fingerprint after the last dash
    if a.rev: return a.rev
    t = open(a.windows + "/rev.cpp").read(); said = lambda what: re.search(r'%s\[\] = "([^"]*)"' % what, t).group(1); n = lambda what: int(re.search(r"%s = (\d+)" % what, t).group(1))      # build-windows.sh lays it beside the program
    name, print10 = said("_openttd_revision"), said("simulation_hash")[:10]
    again = re.search(r"TOGETHER_PROGRAM = (\d+)", t); again = int(again.group(1)) if again else 1      # the second program of one version, src/together.h
    if n("_openttd_revision_tagged") and not print10: return name + ("-%d" % again if again > 1 else "")
    return (name[:name.rindex("-")] if "-" in name else name) + "-" + "gum"[n("_openttd_revision_modified")] + (print10 or said("_openttd_revision_hash")[:10])
version = rev(); sd = folder("server", True); log = open(R + "/server.log", "w")
env = dict(os.environ, MALLOC_PERTURB_="165"); srv = (a.server or "/opt/px/dev") + "/openttd"
if not a.normal: env.update(PX_FAST="1", PX_REV=version, PX_PLAY=str(a.play), PX_PLAY_ALL=str(a.all), PX_COSTS="1"); srv = (a.server or "/opt/px/net") + "/openttd"
t0 = time.time(); s = subprocess.Popen([srv, "-D", "127.0.0.1:%d" % a.port, "-c", sd + "/openttd.cfg", "-x", "-g", os.path.abspath(a.save), "-d", "net=3,misc=0,desync=1"], cwd=sd, env=env, stdin=subprocess.PIPE, stdout=log, stderr=subprocess.STDOUT, text=True)
def say(x):
    try: s.stdin.write(x + "\n"); s.stdin.flush()
    except Exception: pass
def text(): return re.sub(r"[^\x20-\x7e\n]", "", open(R + "/server.log", errors="replace").read())
while "Listening on" not in text() and time.time() - t0 < 60 and s.poll() is None: time.sleep(0.3)
def join(who, kind):
    d = R + "/" + who
    if not os.path.isdir(d): folder(who)
    if kind.startswith("win"): cmd, e = ["wine", a.windows + "/openttd.exe", "-c", "Z:" + d + "/openttd.cfg"], ENVW
    else: cmd, e = [a.linux + "/openttd", "-c", d + "/openttd.cfg"], dict(os.environ, PX_REV=version, MALLOC_PERTURB_="60", PX_COSTS="1")
    return subprocess.Popen(cmd + ["-x", "-n", "127.0.0.1:%d#255" % a.port, "-v", "null:until_exit", "-s", "null", "-m", "null", "-d", "net=1"], cwd=d, env=e, stdin=subprocess.DEVNULL, stdout=open(R + "/%s.log" % who, "a"), stderr=subprocess.STDOUT, start_new_session=True)
if "win" in a.players and subprocess.run(["xdotool", "getmouselocation"], env=ENVW, capture_output=True).returncode: subprocess.Popen(["Xvfb", ":97", "-screen", "0", "1024x768x24", "-nolisten", "tcp"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True); time.sleep(1)
players = {}
for i, kind in enumerate(a.players.split(",")): players["%s%d" % (kind, i + 1)] = [kind, join("%s%d" % (kind, i + 1), kind), time.time()]; time.sleep(2)
end = time.time() + a.seconds; hops = 0; again = 0; say("getdate")
for n in filter(None, a.ai.split(",")): say("set difficulty.max_no_competitors 14"); say("start_ai " + n); time.sleep(1)
def leave(p):
    try: os.killpg(p.pid, signal.SIGKILL)
    except ProcessLookupError: pass
while time.time() < end and s.poll() is None:
    time.sleep(1)
    if "Crash encountered" in text() or "Assertion failed" in text(): time.sleep(8); break
    for who, st in players.items():
        kind, p, since = st
        if "hopper" in kind and time.time() - since > (25 if kind == "hopper" else 40): leave(p); p.wait(); time.sleep(0.5); st[1:] = [join(who, kind), time.time()]; hops += 1
        elif p.poll() is not None: st[1:] = [join(who, kind), time.time()]; again += 1; time.sleep(1)
say("getdate"); say("clients"); say("status"); time.sleep(3); running = s.poll() is None and "Assertion failed" not in text(); say("quit"); time.sleep(1)
for st in players.values(): leave(st[1])
try: s.wait(20)
except subprocess.TimeoutExpired: s.kill()
t = text(); dates = re.findall(r"Date: (\d{4}-\d\d-\d\d)", t) or re.findall(r"(\d{4}-\d\d-\d\d|\d{2}-\d{2}-\d{4})", t)
files = sorted(d + "/" + f for d in os.listdir(R) if os.path.isdir(R + "/" + d) for f in os.listdir(R + "/" + d) if f.startswith(("crash", "desync")))
who = [f.split("/")[0] for f in files if f.endswith(".log")]; crashed = ", ".join("%s %d" % (d, who.count(d)) for d in sorted(set(who)))
joins = len(re.findall("has joined the game", t)); wrong = (["CRASHED OR OUT OF STEP: " + crashed] if crashed else []) + (["ONLY %d JOINED" % joins] if joins < len(a.players.split(",")) else [])
left = {}
for r in re.findall(r"has left the game \(([^)]*)\)", t): left[r] = left.get(r, 0) + 1
print("%s: %d s, game time %s to %s, server %s" % (a.name, time.time() - t0, dates[0] if dates else "?", dates[-1] if dates else "?", ("ran to the end" if running else "ENDED EARLY") + ("; WRONG, " + ", ".join(wrong) if wrong else "")))
print("  joined %d times; state at joining: %d the same, %d different" % (joins, len(re.findall("join state digest matches", t)), len(re.findall("join state digest (?!matches)", t))))
own = sum(open(R + "/" + f, errors="replace").read().count("Sync error detected!") for f in os.listdir(R) if f.endswith(".log") and f != "server.log")
print("  SYNC ERRORS: %d by the server's log, %d by the Linux players' own; left: %s; came back by themselves: %d, on purpose: %d" % (left.get("desync error", 0), own, left or "none", again, hops))
for l in re.findall(r"Client #\d+ name: .*status.*", t): print("  " + re.sub(r"\s+company.*", "", l))
for l in re.findall(r"PLAY .*", t)[-1:] + re.findall(r"PLAYALL .*", t)[-1:]: print("  " + l[:700])
for l in sorted(set(re.findall(r".*(?:reported an error|digest (?!matches)|ssert|kicked|too slow|Broken).*", t)))[:6]: print("  > " + l[:230])
for f in files: print("  file:", f)
