#!/usr/bin/env python3
"""Lays out a small game that looks after its files, and the internet that has its versions, for test.sh. Runs on the machine where the program was built.

    make-try.py <finished game> <program with the hook debug-updates.py> <its languages> <out>        the program may be the one for Windows

<out>/internet is for internet.py: releases together-6.2 and together-6.3, signed with a key of its own, and what comes from elsewhere. <out>/6.2 and <out>/6.3 are the finished games, <out>/setup is version 6.2 as a setup file leaves it: without the graphics.
The key is written into <out>/key.txt; the program has to know it (RELEASE_KEYS in src/together.h).
"""
import csv, hashlib, os, shutil, subprocess, sys
GAME, PROGRAM, LANG, OUT = sys.argv[1:5]; COMPUTER, EXE = ("win64", "openttd-together.exe") if open(PROGRAM, "rb").read(2) == b"MZ" else ("linux64", "openttd-together"); HERE = os.path.dirname(os.path.abspath(__file__)); TOOL = HERE + "/../../release/release.py"; NET = OUT + "/internet"
SETS = ["4d490320", "4d490401", "54454d09", "4f534658", "4f4d5358"]      # small graphics sets, sounds and music
pinned = {r["id"]: r for r in csv.DictReader(open(HERE + "/../../installer/pinned.csv"))}
sha = lambda d: hashlib.sha256(d).hexdigest(); blake = lambda d: hashlib.blake2b(d, digest_size=32).hexdigest()
for d in ("internet", "6.2", "6.3", "setup"): shutil.rmtree(OUT + "/" + d, ignore_errors=True)
for d in ("github", "elsewhere", "store"): os.makedirs(NET + "/" + d)

# ---- where the parts come from
sources = [dict(id="opengfx2", name="OpenGFX2 High Def", how="file")] + [dict(id=i, name=os.path.basename(pinned[i]["file"]).split("-")[1].replace("_", " "), how="gztar" if i == "4f4d5358" else "gz") for i in SETS]
for s in sources:
    r = pinned[s["id"]]; s.update(file=r["file"], url=r["url"], sha256=r["sha256"], bytes=r["bytes"])
    folder, to = ("/opt/px/downloads/", "elsewhere") if s["id"] == "opengfx2" else ("/opt/px/pinned/gz/", "store"); s["blake2b"] = blake(open(folder + r["file"], "rb").read()); os.link(folder + r["file"], "%s/%s/%s" % (NET, to, r["file"]))
KIND = {"newgrf": 2, "base-sounds": 7, "base-music": 8}
with open(NET + "/store.csv", "w") as o:
    print("type,number,md5,file", file=o)
    for i in SETS:
        kind, number, md5 = pinned[i]["url"].split("/")[3:6]; print(KIND[kind], number if kind == "newgrf" else bytes.fromhex(number)[::-1].hex(), md5, pinned[i]["file"], sep=",", file=o)
sources += [dict(id=i, name=n, how=h, url=u, file="", sha256="", bytes="", blake2b="") for i, n, h, u in (("game", "The game", "zip", "x"), ("pictures", "Pictures", "file", ""), ("languages", "Languages", "zip", ""), ("program", "The program", "file", ""))]

# ---- the game: the program, its languages, a few of our pictures, some texts, and the graphics from elsewhere
listed = {r["path"]: r["source"] for r in csv.DictReader(open(os.path.dirname(GAME) + "/files.csv"))}
def files(version):
    program = open(PROGRAM, "rb").read()
    yield "ai/readme.txt", b"the same in both versions\n", "game"
    for path, source in listed.items():
        if source in [s["id"] for s in sources[:6]]: yield path, open(GAME + "/" + path, "rb").read(), source
        elif path.startswith("baseset/") and source == "game": yield path, open(GAME + "/" + path, "rb").read(), "game"
    for n in ("toolbar_icons.grf", "loading_screen.dat", "ships.grf"):
        d = open(GAME + "/baseset/" + n, "rb").read(); yield "baseset/" + n, d, "pictures"
    yield "docs/changes.txt", b"version " + version.encode(), "game"
    if version == "6.2": yield "docs/only in 6.2.txt", b"this one goes", "game"
    if version == "6.3": yield "docs/new/only in 6.3.txt", b"this one comes", "game"
    if version == "6.3": yield "baseset/large.dat", os.urandom(3_000_000), "pictures"
    for n in sorted(os.listdir(LANG)):
        if n.endswith(".lng"): yield "lang/%s/%s" % (version, n), open(LANG + "/" + n, "rb").read(), "languages"
    yield EXE, program + b"version " + version.encode(), "program"      # what stands behind the end of a program does it no harm

subprocess.run(["openssl", "genpkey", "-algorithm", "ed25519", "-out", OUT + "/key.pem"], check=True) if not os.path.exists(OUT + "/key.pem") else None
open(OUT + "/key.txt", "w").write(subprocess.run(["openssl", "pkey", "-in", OUT + "/key.pem", "-pubout", "-outform", "DER"], capture_output=True, check=True).stdout[-32:].hex() + "\n")
before = []
for version in ("6.2", "6.3"):
    rows = []
    for path, data, source in files(version):
        t = "%s/%s/%s" % (OUT, version, path); os.makedirs(os.path.dirname(t), exist_ok=True); open(t, "wb").write(data); rows.append(dict(path=path, bytes=len(data), sha256=sha(data), blake2b=blake(data), source=source))
    os.chmod("%s/%s/%s" % (OUT, version, EXE), 0o755)
    for name, r in (("files.csv", rows), ("sources.csv", sources)):
        with open(OUT + "/" + name, "w", newline="") as o: w = csv.DictWriter(o, r[0].keys()); w.writeheader(); w.writerows(r)
    out = "%s/github/together-%s" % (NET, version); run = lambda *a: subprocess.run([sys.executable, TOOL, *a], check=True)
    open(OUT + "/news.txt", "w").write("Version %s\nThe first point says what is new, in one line.\nThe second one too. There are three to five of them.\nA repair says what went wrong, and that it works now.\n" % version)
    run("files", OUT + "/" + version, OUT + "/files.csv", OUT + "/sources.csv", out, "--version", version, "--date", "2027-01-14", "--news", OUT + "/news.txt", "--computer", COMPUTER, *before)
    run("newest", out); run("sign", out, OUT + "/key.pem"); run("check", out, "--game", OUT + "/" + version)
    shutil.copy("%s/files-%s.txt" % (out, COMPUTER), "%s/%s/files.txt" % (OUT, version)); before = ["--before", "%s/files-%s.txt" % (out, COMPUTER)]
open(NET + "/github/latest", "w").write("together-6.2")

# ---- version 6.2 as the setup file leaves it
elsewhere = {s["id"] for s in sources[:6]}
for path, data, source in files("6.2"):
    if source in elsewhere: continue
    t = OUT + "/setup/" + path; os.makedirs(os.path.dirname(t), exist_ok=True); open(t, "wb").write(data)
os.chmod(OUT + "/setup/" + EXE, 0o755); shutil.copy(OUT + "/6.2/files.txt", OUT + "/setup/files.txt")
