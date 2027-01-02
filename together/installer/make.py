#!/usr/bin/env python3
"""Lays out the finished game for Windows out of its modules, and writes the lists that a release is made of. Runs on Linux, after build/build-windows.sh.

    make.py [<out>] [--pin]

A module is a folder modules/<number>-<name> with a module.json: what it is, its version, its licence and its files. To add something to the game, add a folder; nothing here has to change.
Each entry of "files" is one of these:
    our own file        {"id", "name", "file", "to", "what"}               found beside its module.json, in media/baseset or, packed, in together/airports, together/bridges and together/older-sets; with "how": "zip" what is in it is laid down
    from the internet   {"id", "name", "how", "url", "to", "what"}         how: file, gz, gztar or zip; "leave_out" names what stays in the zip, "lang/" a whole folder
                        url "store" is the file of that id on OpenTTD's own server, as pinned.csv names it
"to" is the folder below the game's. "always_on" is the number of a graphics set that the settings load in every game.

<out>, /opt/px/package if none is given, gets
    reference/          the finished game. What is fetched from elsewhere is in it only when fetch.py got it; a release needs only what elsewhere.csv says about it
    files.csv           every file: its size, its checksums, and where it comes from
    sources.csv         everything that a file comes from
    openttd.cfg         the settings for the first start
    table.json          the parts, for a page about the game
With --pin the checksums of what comes from elsewhere are written anew into pinned.csv and elsewhere.csv, out of the files that fetch.py got.
"""
import csv, gzip, hashlib, io, json, lzma, os, re, shutil, sys, tarfile, textwrap, zipfile

PIN = "--pin" in sys.argv
SRC = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.abspath(([a for a in sys.argv[1:] if a != "--pin"] or ["/opt/px/package"])[0])
REF = OUT + "/reference"
P = "/opt/px"
EXE = "openttd-together.exe"
V = json.load(open(SRC + "/version.json"))["version"]
HOOKS = (b"PX_PLAY", b"PX_RECOUNT", b"PX_PARTS", b"PX_EDITS", b"PX_AIRDUMP", b"PX_FAST", b"PX_REV", b"PX_CONTRAST", b"PX_CUT", b"PX_TRAINS", b"PX_DEPOTS", b"PX_UPDATES", b"scene-station")


def sha(data): return hashlib.sha256(data).hexdigest()
def blake(data): return hashlib.blake2b(data, digest_size=32).hexdigest()
def crlf(data): return data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")


def grf_md5(data):
    """The fingerprint that the game writes into its settings: without the pictures, and in capitals."""
    return hashlib.md5(data[:14 + int.from_bytes(data[10:14], "little")]).hexdigest().upper()


def said(what):
    """What the build has written about the program."""
    return re.search(r'%s\[\] = "([^"]*)"' % what, open(P + "/build-win/generated/rev.cpp").read())[1]


def texts():
    """The fingerprint of all texts of the program."""
    return int(re.search(r"LANGUAGE_PACK_VERSION += (0x[0-9A-Fa-f]+)", open(P + "/build-win/generated/table/strings.h").read())[1], 16)


def program():
    """The program: ours, never one with test hooks, never an old one."""
    exe = P + "/win/ours/openttd.exe"
    assert os.path.getmtime(exe) >= os.path.getmtime(P + "/build-win/openttd.exe"), "win/ours is older than the last build: strip it again"
    data = open(exe, "rb").read()
    for hook in HOOKS: assert hook not in data, "a test hook is in the program: " + hook.decode()
    assert said("_openttd_revision") == "together-" + V and ("together-%s-m" % V).encode() not in data, "the program was built from a source that is not the one of its tag, for example with a test hook in it"
    assert ("OpenTTD Together " + V).encode() + b"\0" in data, "the program calls itself by another version: src/together.h"
    assert texts().to_bytes(4, "little") in data, "the program is older than the texts of its languages, and would refuse them: build it again"
    return data


def languages():
    """The languages, in a zip. They carry a fingerprint of all texts of the program, which refuses every other one, so they come from the same build."""
    out = io.BytesIO()
    folder = P + "/build-win/lang/"
    names = sorted(n for n in os.listdir(folder) if n.endswith(".lng"))
    assert len(names) == 66, "%d languages instead of 66" % len(names)
    with zipfile.ZipFile(out, "w") as z:
        for n in names:
            data = open(folder + n, "rb").read()
            assert int.from_bytes(data[4:8], "little") == texts(), n + " does not fit the program"
            z.writestr(zipfile.ZipInfo("lang/" + n), data)
    return out.getvalue()


def own(folder, file):
    """A file of ours."""
    if file == EXE: return program()
    if file == "languages.zip": return languages()
    for d in (folder, SRC + "/../../media/baseset", SRC + "/../icons/font"):
        if os.path.exists(os.path.join(d, file)): return open(os.path.join(d, file), "rb").read()
    for d in ("airports", "bridges", "older-sets"):
        packed = "%s/../%s/%s.xz" % (SRC, d, file)
        if os.path.exists(packed): return lzma.open(packed).read()
    raise SystemExit("not found: " + file)


def fetched(name):
    """A file from the internet, as it was tested, or nothing if fetch.py did not get it."""
    for d in ("/downloads/", "/pinned/gz/"):
        if os.path.exists(P + d + name):
            data = open(P + d + name, "rb").read()
            assert sha(data) == pinned[name]["sha256"], "not the file that was tested: " + name
            return data
    return None


def unpack(file, how, data, to, leave_out):
    """What comes out of a file: paths in the game, and what is in them."""
    if how == "file": yield to + file, data
    elif how == "gz": yield to + file[:-3], gzip.decompress(data)
    elif how == "gztar":
        with tarfile.open(fileobj=io.BytesIO(gzip.decompress(data))) as tar:
            for i in tar.getmembers():
                if i.isfile(): yield to + file[:-7] + "/" + i.name.split("/", 1)[1], tar.extractfile(i).read()
    elif how == "zip":
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            for i in z.infolist():
                rel = i.filename.split("/", 1)[1] if "/" in i.filename else ""
                if not i.is_dir() and rel and not any(rel == x or x.endswith("/") and rel.startswith(x) for x in leave_out): yield to + rel, z.read(i)
    else: raise SystemExit("unknown way: " + how)


pinned = {r["file"]: r for r in csv.DictReader(open(SRC + "/pinned.csv"))}                # the very files from the internet that were tested
store = {r["id"]: r["url"] for r in pinned.values()}
elsewhere = {}                                                                             # what comes out of those that the game fetches by itself
if os.path.exists(SRC + "/elsewhere.csv"):
    for r in csv.DictReader(open(SRC + "/elsewhere.csv")): elsewhere.setdefault(r["id"], []).append(r)
shutil.rmtree(REF, ignore_errors=True)
os.makedirs(REF)
sources, files, table, modules, static, pins = [], [], [], [], [], []


def put(path, data, source):
    """Lay down a file."""
    assert path not in {f["path"] for f in files}, "two modules lay down " + path
    target = os.path.join(REF, path)
    os.makedirs(os.path.dirname(target), exist_ok=True)
    open(target, "wb").write(data)
    files.append(dict(path=path, bytes=len(data), sha256=sha(data), blake2b=blake(data), source=source))


def read_me():
    """The text that lies in the game: what it is, whose work, and the licence of every part."""
    parts = "\n\n".join(textwrap.fill("%s, %s: %s." % (m["name"], m["version"], m["what"]), 116, initial_indent="  ", subsequent_indent="  ") + "\n" + textwrap.fill(m["licence"], 112, initial_indent="      ", subsequent_indent="      ") for m in modules)
    return crlf(open(SRC + "/READ-ME.txt", "rb").read().replace(b"@VERSION@", V.encode()).replace(b"@PARTS@", parts.encode()))


for folder in sorted(os.listdir(SRC + "/modules")):
    here = os.path.join(SRC, "modules", folder)
    m = json.loads(open(here + "/module.json").read().replace("@VERSION@", V))
    modules.append(dict(name=m["name"], version=m["version"], what=m["what"], licence=m["licence"], folder=folder.split("-", 1)[1]))
    for f in m["files"]:
        to = f["to"] + "/" if f["to"] else ""
        url = store[f["id"]] if f.get("url") == "store" else f.get("url", "")
        file = url.rsplit("/", 1)[1] if url else f["file"]
        how = f.get("how", "file")
        data = fetched(file) if url else own(here, file)
        row = dict(id=f["id"], name=f["name"], version=f.get("version", m["version"]), how=how, file=file, url=url)
        assert row["id"] not in {s["id"] for s in sources}, "two files with the id " + row["id"]
        if data is None:                                                                   # the game fetches it, and what it is stands in the lists
            assert how != "zip" and not PIN, "not here: %s; fetch.py gets it" % file
            row.update(bytes=int(pinned[file]["bytes"]), sha256=pinned[file]["sha256"], blake2b=pinned[file]["blake2b"])
            files += [dict(path=r["path"], bytes=int(r["bytes"]), sha256=r["sha256"], blake2b=r["blake2b"], source=f["id"]) for r in elsewhere[f["id"]]]
        else:
            row.update(bytes=len(data), sha256=sha(data), blake2b=blake(data))
            first = len(files)
            if f["id"] == "program": put("OpenTTD-Together.txt", read_me(), "read-me")     # it knows every part, and the program has to come last
            for path, content in unpack(file, how, data, to, f.get("leave_out", ())): put(path, content, f["id"])
            if url: pins.append((file, row["blake2b"]))
            if url and how != "zip":
                laid = [{k: str(r[k]) for k in ("path", "bytes", "sha256", "blake2b")} for r in files[first:]]
                assert PIN or laid == [{k: r[k] for k in ("path", "bytes", "sha256", "blake2b")} for r in elsewhere[f["id"]]], "elsewhere.csv says something else about %s: make.py --pin" % file
                elsewhere[f["id"]] = laid
        sources.append(row)
        table.append(dict(row, what=f["what"], where=f["to"], module=m["name"]))
        if "always_on" in f: static.append("%s|%s|%s" % (f["always_on"], grf_md5(data), file))
assert files[-1]["path"] == EXE, "the program has to come last, so that nobody starts half an installation"
sources.append(dict(id="read-me", name="Read me", version=V, how="file", file="OpenTTD-Together.txt", url="", bytes=0, sha256="", blake2b=""))


def write(path, rows):
    with open(path, "w", newline="") as out:
        w = csv.DictWriter(out, rows[0].keys(), lineterminator="\n")
        w.writeheader()
        w.writerows(rows)


def sets_of_new_worlds():
    """The settings for the first start, whose sets have to be those that the program puts into the settings of a player who has an earlier version, and those that the game fetches."""
    text = open(SRC + "/openttd.cfg").read()
    program = [(i, md5, file, parameters) for i, md5, file, parameters in re.findall(r'^\t\{"(\w{8})", "(\w{32})", [^,]+, "([^"]+)", "([^"]*)"\},$', open(SRC + "/../../src/new_world_sets.cpp").read(), re.M)]
    fetched = {tuple(s["url"].split("/")[4:6]) for s in sources if "/newgrf/" in s["url"]} | {("4f540301", grf_md5(open(REF + "/newgrf/CZTR_Bridges_roads.grf", "rb").read()).lower())}
    for group in ("newgrf", "preset-Beautiful"):
        lines = [l for l in re.search(r"^\[%s\]\n(.*?)(?=^\[)" % group, text, re.M | re.S)[1].splitlines() if l]
        here = [(*re.split(r"[|=]", l)[:2], *(x.strip() for x in re.split(r"[|=]", l)[2:])) for l in lines]
        assert here == program, "[%s] of openttd.cfg has other sets than src/new_world_sets.cpp: %s" % (group, sorted(set(here) ^ set(program)))
        assert not (missing := [l for l in here if (l[0].lower(), l[1]) not in fetched]), "new worlds begin with sets that the game does not bring: %s" % missing
    return text


write(OUT + "/files.csv", files)
write(OUT + "/sources.csv", sources)
open(OUT + "/openttd.cfg", "wb").write(crlf(sets_of_new_worlds().replace("@STATIC@", "\n".join(s + " = " for s in static)).encode()))
json.dump(dict(version=V, files=len(files), final=sum(f["bytes"] for f in files), fetch=sum(s["bytes"] for s in sources if s["url"] and s["how"] != "zip"), table=table, modules=modules), open(OUT + "/table.json", "w"), indent=1)
if PIN:
    known = dict(pins)
    write(SRC + "/pinned.csv", [dict(id=r["id"], file=r["file"], bytes=r["bytes"], sha256=r["sha256"], blake2b=known.get(r["file"], r.get("blake2b", "")), url=r["url"]) for r in pinned.values()])
    write(SRC + "/elsewhere.csv", [dict(id=i, **r) for i in (f["id"] for f in table) if i in elsewhere for r in elsewhere[i]])
here = sum(os.path.exists(REF + "/" + f["path"]) for f in files)
print("version %s: %d modules, %d files, %d bytes, %d of the files laid down; the game fetches %d bytes" % (V, len(modules), len(files), sum(f["bytes"] for f in files), here, sum(s["bytes"] for s in sources if s["url"] and s["how"] != "zip")))
