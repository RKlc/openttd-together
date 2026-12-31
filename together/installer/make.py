#!/usr/bin/env python3
"""Builds the package that installs the same game on every computer, out of modules. Runs on Linux, after build-windows.sh.

    make.py <version of the package> <folder with modules/, INSTALL.cmd, install.ps1, REMOVE-OLD.cmd, remove-old.ps1, openttd.cfg, READ-ME.txt and our own files> [name of the package]

A module is a folder modules/<number>-<name> with a module.json: what it is, its version, its licence and its files. To add something to
the game, add a folder; nothing here has to change. The package, the list of files, the READ-ME, the page and the way by hand come from
the modules, in the order of their numbers. Each entry of "files" is one of these:
    our own file        {"id", "name", "file", "to", "what"}               found beside its module.json or in the folder above modules/; with "how": "zip" what is in it is laid down
    from the internet   {"id", "name", "how", "url", "to", "what"}         how: file, gz, gztar or zip; "leave_out" names what stays in the zip, "lang/" a whole folder
                        url "store" is the file of that id in OpenTTD's own store, as pinned.csv names it
"to" is the folder below the game's. "always_on" is the number of a graphics set that the settings load in every game. "beside" of a module
names files that go into the package and are not installed.

It lays out the finished installation by itself, in Python, from the files that fetch.py got (/opt/px/downloads, /opt/px/pinned/gz), and writes
from it sources.csv and files.csv. The installer, in PowerShell, must come to the same files on its own way: that is what test.sh
compares. Output: /opt/px/package/<name>-<version>-win.zip, reference in /opt/px/package/reference, table.json for the page.
"""
import csv, gzip, hashlib, io, json, os, re, shutil, subprocess, sys, tarfile, textwrap, time, zipfile, zlib
from concurrent.futures import ThreadPoolExecutor
V, SRC = sys.argv[1], sys.argv[2]; assert json.load(open(SRC + "/version.json"))["version"] == V, "version.json names another version"; NAME = sys.argv[3] if len(sys.argv) > 3 else "OpenTTD-Together"; P = "/opt/px"; OUT = P + "/package"; REF = OUT + "/reference"; PACK = OUT + "/PX-Together"; EXE = "openttd-together.exe"
sha = lambda b: hashlib.sha256(b).hexdigest(); crlf = lambda b: b.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
def grf_md5(d):                                    # the fingerprint the game writes into its settings: without the pictures
    end = 14 + int.from_bytes(d[10:14], "little"); return hashlib.md5(d[:end]).hexdigest().upper()     # in capitals, as the game writes it, so that its own line counts as the same
said = lambda what: re.search(r'%s\[\] = "([^"]*)"' % what, open(P + "/build-win/generated/rev.cpp").read()).group(1)
rev = said("_openttd_revision") + ("-m" + said("simulation_hash")[:10] if said("simulation_hash") else "")   # what the program calls itself; built from the tag of its version, the tag alone
pinned = {r["file"]: r for r in csv.DictReader(open(SRC + "/pinned.csv"))}; store = {r["id"]: r["url"] for r in pinned.values()}      # the very files from the internet that were tested
def texts(): return int(re.search(r"LANGUAGE_PACK_VERSION += (0x[0-9A-Fa-f]+)", open(P + "/build-win/generated/table/strings.h").read())[1], 16)      # the fingerprint of all texts of the program
def program():                                     # ours, never the one with test hooks, never an old one
    exe = P + "/win/ours/openttd.exe"; assert os.path.getmtime(exe) >= os.path.getmtime(P + "/build-win/openttd.exe"), "win/ours is older than the last build: strip it again"
    d = open(exe, "rb").read()
    for hook in (b"PX_PLAY", b"PX_RECOUNT", b"PX_PARTS", b"PX_EDITS", b"PX_AIRDUMP", b"PX_FAST", b"PX_REV", b"PX_CONTRAST", b"PX_CUT", b"PX_TRAINS", b"PX_DEPOTS", b"scene-station"): assert hook not in d, "a test hook is in the program: " + hook.decode()
    assert said("_openttd_revision") == "together-" + V and ("together-%s-m" % V).encode() not in d, "the program was built from a source that is not the one of its tag, for example with a test hook in it"
    assert ("OpenTTD Together " + V).encode() + b"\0" in d, "the program calls itself by another version: src/together.h"
    assert texts().to_bytes(4, "little") in d, "the program is older than the texts of its languages, and would refuse them: build it again"
    return d
def languages():                                   # they carry a fingerprint of all texts of the program, which refuses every other one: so they come from the same build, and not from the published game
    want = texts(); out = io.BytesIO(); folder = P + "/build-win/lang/"; names = sorted(n for n in os.listdir(folder) if n.endswith(".lng"))
    assert len(names) == 66, "%d languages instead of 66" % len(names)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for n in names: b = open(folder + n, "rb").read(); assert int.from_bytes(b[4:8], "little") == want, n + " does not fit the program"; z.writestr(zipfile.ZipInfo("lang/" + n, (2026, 1, 1, 0, 0, 0)), b, zipfile.ZIP_DEFLATED, 9)
    return out.getvalue()
def own(folder, file):                             # a file of ours
    if file == EXE: return program()
    if file == "languages.zip": return languages()
    for d in (folder, SRC):
        if os.path.exists(os.path.join(d, file)): return open(os.path.join(d, file), "rb").read()
    raise SystemExit("not found: " + file)
PATCH = "changes-to-the-PX-patch.patch"
def changes():                                     # what this edition changes in the program, out of its history: the release is the branch px-patch. The pictures and letters it names lie in the package themselves
    return subprocess.run(["git", "-C", P + "/src", "diff", "px-patch", "HEAD", "--", "src", "media", "cmake", "CMakeLists.txt", ":!media/baseset/toolbar_icons.grf", ":!media/baseset/loading_screen.dat", ":!media/baseset/CZTR_Rails_hall_end.grf", ":!media/baseset/CZTR_Rails_depots.grf", ":!media/baseset/OpenGFX2_depots.grf", ":!media/baseset/headquarters.grf", ":!media/baseset/ships.grf", ":!media/baseset/trees.grf", ":!media/baseset/cargo_icons.grf", ":!media/baseset/zoning_squares.grf", ":!media/baseset/painted_faces.dat", ":!media/baseset/OpenTTD-*.ttf"], capture_output=True, check=True).stdout
def fetched(name, how):                            # a file from the internet, as it was tested
    for d in ("/downloads/", "/pinned/gz/"):
        if os.path.exists(P + d + name): b = open(P + d + name, "rb").read(); assert sha(b) == pinned[name]["sha256"], "not the file that was tested: " + name; return b
    raise SystemExit("not here: %s; fetch.py gets it" % name)
shutil.rmtree(REF, ignore_errors=True); shutil.rmtree(PACK, ignore_errors=True); os.makedirs(PACK + "/files")
sources, files, table, modules, static = [], [], [], [], []
def put(path, data, source, inside=""):
    t = os.path.join(REF, path); os.makedirs(os.path.dirname(t), exist_ok=True); open(t, "wb").write(data); assert path not in {f["path"] for f in files}, "two modules lay down " + path
    files.append(dict(path=path, bytes=len(data), sha256=sha(data), source=source, inside=inside))
def pack(path, data): t = os.path.join(PACK, "files", path); os.makedirs(os.path.dirname(t), exist_ok=True); open(t, "wb").write(data)
for folder in sorted(os.listdir(SRC + "/modules")):
    here = os.path.join(SRC, "modules", folder); m = json.loads(open(here + "/module.json").read().replace("@VERSION@", V)); short = folder.split("-", 1)[1]; m["version"] = m["version"].replace("@REV@", rev); mine = []
    for f in m["files"]:
        to = f["to"] + "/" if f["to"] else ""
        if "url" in f:
            url = store[f["id"]] if f["url"] == "store" else f["url"]; file = url.rsplit("/", 1)[1]; data, how, at = fetched(file, f["how"]), f["how"], file
        else: url, file, how, data = "", f["file"], f.get("how", "file"), own(here, f["file"]); at = "modules/%s/%s" % (short, file); pack(at, data); mine.append(f)
        row = dict(id=f["id"], name=f["name"], version=f.get("version", m["version"]), how=how, file=at, url=url, bytes=len(data), sha256=sha(data)); assert row["id"] not in {s["id"] for s in sources}, "two files with the id " + row["id"]
        sources.append(row); table.append(dict(row, file=file, what=f["what"], where=f["to"], module=m["name"]))
        if how == "file": put(to + file, data, f["id"])
        elif how == "gz": put(to + file[:-3], gzip.decompress(data), f["id"])
        elif how == "gztar":
            with tarfile.open(fileobj=io.BytesIO(gzip.decompress(data))) as t: [put(to + file[:-7] + "/" + i.name.split("/", 1)[1], t.extractfile(i).read(), f["id"], i.name) for i in t.getmembers() if i.isfile()]
        elif how == "zip":
            with zipfile.ZipFile(io.BytesIO(data)) as z:
                for i in z.infolist():
                    rel = i.filename.split("/", 1)[1] if "/" in i.filename else ""
                    if not i.is_dir() and rel and not any(rel == x or x.endswith("/") and rel.startswith(x) for x in f.get("leave_out", ())): put(to + rel, z.read(i), f["id"], i.filename)
        else: raise SystemExit("unknown way: " + how)
        if "always_on" in f: static.append("%s|%s|%s = " % (f["always_on"], grf_md5(data), file))
    for n in m.get("beside", ()): pack("modules/%s/%s" % (short, n), changes() if n == PATCH else open(os.path.join(SRC, n), "rb").read())
    if mine: pack("modules/%s/module.txt" % short, crlf(("%s, %s\n%s\n\n%s\n\n%s\n" % (m["name"], m["version"], m["what"], "\n".join("%s goes into %s" % (("what is in " if f.get("how") == "zip" else "") + f["file"], ("the folder " + f["to"].replace("/", "\\")) if f["to"] else "the folder of the game") for f in mine), textwrap.fill(m["licence"], 110))).encode()))
    modules.append(dict(name=m["name"], version=m["version"], what=m["what"], licence=m["licence"], folder=short, own=[dict(file=f["file"], to=f["to"]) for f in mine]))
assert files[-1]["path"] == EXE, "the program has to come last, so that nobody starts half an installation"
for name, rows in (("sources.csv", sources), ("files.csv", files)):
    with open(PACK + "/files/" + name, "w", newline="") as o: w = csv.DictWriter(o, rows[0].keys(), lineterminator="\r\n"); w.writeheader(); w.writerows(rows)
code = sha("".join("%s|%s\n" % (f["path"], f["sha256"]) for f in files).encode()).upper(); code = code[:4] + "-" + code[4:8]
listed = "\n".join("  %-31s%s" % ("modules\\" + m["folder"], textwrap.fill(m["what"][0].lower() * 0 + m["what"], 98).replace("\n", "\n" + " " * 33)) for m in modules if m["own"]); licences = "\n".join(textwrap.fill(m["licence"], 128, initial_indent="  ", subsequent_indent="  ") for m in modules)
fill = lambda b: crlf(b).replace(b"@CODE@", code.encode()).replace(b"@VERSION@", V.encode()).replace(b"@NAME@", NAME.replace("-", " ").encode()).replace(b"@MODULES@", crlf(listed.encode())).replace(b"@LICENCES@", crlf(licences.encode())).replace(b"@STATIC@", crlf("\n".join(static).encode()))
for n in ("INSTALL.cmd", "REMOVE-OLD.cmd", "READ-ME.txt"): open(PACK + "/" + n, "wb").write(fill(open(SRC + "/" + n, "rb").read()))
for n in ("install.ps1", "remove-old.ps1", "openttd.cfg"): open(PACK + "/files/" + n, "wb").write(fill(open(SRC + "/" + n, "rb").read()))
# ---- the zip, packed as tightly as its format allows (zopfli; any Windows opens it). What was packed once is kept, by its fingerprint.
CACHE = P + "/package/packed"; os.makedirs(CACHE, exist_ok=True); inside = [os.path.join(d, f) for d, _, fs in sorted(os.walk(PACK)) for f in sorted(fs)]
def tight(path):
    raw = open(path, "rb").read(); keep = "%s/%s" % (CACHE, sha(raw))
    if not os.path.exists(keep): d = subprocess.run(["zopfli", "--deflate", "--i%d" % (5 if len(raw) > 2e7 else 15), "-c", path], capture_output=True, check=True).stdout; assert zlib.decompress(d, -15) == raw, path; open(keep + ".new", "wb").write(d); os.replace(keep + ".new", keep)
    os.utime(keep); return raw, open(keep, "rb").read()
class Packed:                                      # hands zipfile what is packed already
    def __init__(self, d): self.d = d
    def compress(self, raw): return b""
    def flush(self): return self.d
name = "%s-%s-win.zip" % (NAME, V); when = time.strptime(json.load(open(SRC + "/version.json"))["date"], "%d %B %Y")
with ThreadPoolExecutor(4) as pool: ready = dict(zip(inside, pool.map(tight, inside)))
with zipfile.ZipFile(OUT + "/" + name, "w", zipfile.ZIP_DEFLATED) as o:
    for path in inside: raw, d = ready[path]; zipfile._get_compressor = lambda *_, d=d: Packed(d); i = zipfile.ZipInfo(os.path.relpath(path, PACK), (*when[:3], 12, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; o.writestr(i, raw)
with zipfile.ZipFile(OUT + "/" + name) as o: assert o.testzip() is None and all(o.read(os.path.relpath(p, PACK)) == ready[p][0] for p in inside), "the zip does not give back what went in"
data = open(OUT + "/" + name, "rb").read()
json.dump(dict(code=code, files=len(files), final=sum(f["bytes"] for f in files), fetch=sum(s["bytes"] for s in sources if s["url"]), package=name, package_bytes=len(data), package_sha256=sha(data), rev=rev, table=table, modules=modules), open(OUT + "/table.json", "w"), indent=1)
print(name, len(data), "bytes", sha(data)); print(len(modules), "modules,", len(files), "files,", sum(f["bytes"] for f in files), "bytes; to fetch", sum(s["bytes"] for s in sources if s["url"]), "; code", code, "; program", rev)
if len(data) > 30 * 2 ** 20: print("TOO LARGE to be sent in one piece: %.1f MiB, the limit is 30" % (len(data) / 2 ** 20))
