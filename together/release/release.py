#!/usr/bin/env python3
"""Makes the files of a release out of the finished game, signs the text about the newest version, and checks all of it the way the game does. README.md says what each file is for.

    release.py files  <game> <files.csv> <sources.csv> <out> --version 1.1 --date 2027-01-14 --news <file> [--computer win64] [--before files.txt] [--tag together-1.1] [--look <address>]
    release.py newest <out> [--needs 1.0]
    release.py sign   <out> <key.pem>
    release.py check  <out> [--game <game>]
    release.py verify <newest.txt> <src/together.h> [--after <newest.txt of the version before>]

<game> is the folder that together/installer/make.py lays out, beside its two lists. <out> gets the parts, files-<computer>.txt and newest.txt. Needs Python 3.11 and, for the signature, openssl.
"""
import argparse, csv, hashlib, io, lzma, os, re, subprocess, sys, tarfile, tempfile
from concurrent.futures import ThreadPoolExecutor

HOME = "https://github.com/RKlc/openttd-together/releases"      # where our own files lie
SMALL = 1_000_000                                                 # our files that are smaller go into one part
STORE = {"newgrf": 2, "base-sounds": 7, "base-music": 8}          # the kinds of content of OpenTTD's server (ContentType)


PLAYER = "save scenario screenshot recording blueprint crash update".split()      # folders and files of the player, which no list may name: as in IsPathOfGameFile of src/game_files.cpp
PLAYER_FILES = "hs.dat session.log running.lock together.txt files.txt".split()


def may_be_ours(path):
    """Does the game take a file with this path? One that it does not take makes it refuse the whole list."""
    if not path or len(path.encode()) > 200 or path.lower().endswith(".cfg") or re.search(r'[\x00-\x1f\\:*?"<>|]', path): return False
    if path.split("/")[0].lower() in PLAYER or path.lower() in PLAYER_FILES: return False
    return not any(not n or n[0] == "." or n[-1] in ". " or re.fullmatch(r"(con|prn|aux|nul|conin\$|conout\$|(com|lpt)[0-9]) *", n.split(".")[0].lower()) for n in path.split("/"))


def checksum(data):
    """The checksum that the game uses: BLAKE2b with 256 bits, as "b2sum -l 256" writes it."""
    return hashlib.blake2b(data, digest_size=32).hexdigest()


COUNTED_ANEW = 10_000_000        # 1.0 is the first public version. The trials before it had numbers up to 7.0, and a game of those has to see that 1.0 is newer


def serial(version):
    """A number that grows with every release, and that none of them shares: 1.0 is 11000099, 1.0.1 is 11000199, and 1.1-trial-3 is 11010003, so that every trial comes before the version that it tries."""
    m = re.fullmatch(r"(\d+)\.(\d+)(?:\.(\d+))?(?:-trial-(\d+))?", version)
    if not m: raise SystemExit("not a version: " + version)
    major, minor, repair = (int(x or 0) for x in m.groups()[:3]); trial = 99 if m[4] is None else int(m[4])
    assert minor < 100 and repair < 100 and (m[4] is None or 0 < trial < 99)
    return COUNTED_ANEW + ((major * 100 + minor) * 100 + repair) * 100 + trial


def pack_xz(data, program=False):
    """Pack with xz as tightly as it can. For a program its jumps are made alike first."""
    filters = [{"id": lzma.FILTER_X86}] if program else []
    return lzma.compress(data, format=lzma.FORMAT_XZ, check=lzma.CHECK_CRC64, filters=filters + [{"id": lzma.FILTER_LZMA2, "preset": 9 | lzma.PRESET_EXTREME, "dict_size": max(4096, min(len(data), 1 << 26))}])


def pack_tar(files):
    """Put files under their paths into a tar that is the same every time."""
    out = io.BytesIO()
    with tarfile.open(fileobj=out, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for path, data in sorted(files):
            info = tarfile.TarInfo(path)
            info.size, info.mode = len(data), 0o644
            tar.addfile(info, io.BytesIO(data))
    return out.getvalue()


def read_list(text):
    """Read a list of files: what it says about the version, the parts with their files, and the files."""
    about, parts, files = {}, [], []
    lines = text.split("\n")
    assert lines[0] == "together-files 1" and lines[-2:] == ["end", ""], "not a whole list of files"
    for line in lines[1:-2]:
        word, rest = line.split(" ", 1)
        if word == "part":
            bytes_, sum_, kind, where = rest.split(" ", 3)
            what = where.split(" ", 4 if where.startswith("store ") else 1)
            parts.append(dict(line=line, bytes=int(bytes_), sum=sum_, kind=kind, address=None if what[0] == "store" else what[0], store=what[1:4] if what[0] == "store" else None, name=what[-1], files=[]))
        elif word in ("file", "run"):
            bytes_, sum_, part, path = rest.split(" ", 3)
            files.append(dict(path=path, bytes=int(bytes_), sum=sum_, part=int(part) - 1, runs=word == "run"))
            parts[int(part) - 1]["files"].append((path, sum_))
        else: about.setdefault(word, []).append(rest)
    return about, parts, files


def read_news(path, version):
    """Read what is new in a version: its name in the first line, then three to five short points."""
    news = [n.strip() for n in open(path, encoding="utf-8") if n.strip()]
    assert news[0] == "Version " + version, "the news are of another version: " + news[0]
    assert 3 <= len(news[1:]) <= 5 and all(len(n) <= 90 for n in news[1:]), "three to five short points, please"
    return news[1:]


def make_files(a):
    """Cut the game into parts, pack what is ours, and write the list."""
    sources = {r["id"]: r for r in csv.DictReader(open(a.sources))}
    game = []
    for r in csv.DictReader(open(a.files)):
        source = sources[r["source"]]
        path = os.path.join(a.game, r["path"])
        fetched = source["url"] and source["how"] != "zip"
        data = None
        if not fetched or os.path.exists(path):                    # what the game fetches from elsewhere need not lie here
            data = open(path, "rb").read()
            assert checksum(data) == r["blake2b"], "not what the list says: " + r["path"]
        game.append(dict(path=r["path"], data=None if fetched else data, bytes=int(r["bytes"]), source=source, sum=r["blake2b"], fetched=fetched, runs=r["source"] == "program"))
    earlier = []
    if a.before:                        # a game may have missed the versions between, so every list that lies beside it counts
        here = os.path.dirname(os.path.abspath(a.before)); texts = [open(os.path.join(here, f), newline="", encoding="utf-8").read() for f in sorted(os.listdir(here)) if f.endswith(".txt")]
        earlier = [read_list(x)[2] for x in texts if x.startswith("together-files ")]
    files_before = [f for files in earlier for f in files]
    folders = lambda paths: {p[:i].lower() for p in paths for i, c in enumerate(p) if c == "/"}
    new, old = [f["path"] for f in game], [f["path"] for f in files_before]
    mixed = folders(new) & {p.lower() for p in old} | folders(old) & {p.lower() for p in new}
    assert not mixed, "a file of an earlier version may not be a folder in this one, nor the other way round, the game cannot change that: " + ", ".join(sorted(mixed))
    tag = a.tag or "together-" + a.version

    # what comes from elsewhere, as it is there; what is ours, each large file for itself, the languages together, and everything small together
    parts = {}
    for f in game:
        s = f["source"]
        where = "elsewhere" if f["fetched"] else "ours"
        if where == "elsewhere" or s["id"] in ("languages", "program"): key = (where, s["id"])
        else: key = (where, f["path"] if f["bytes"] >= SMALL else "small")
        parts.setdefault(key, []).append(f)
    assert len({os.path.basename(k[1]) for k in parts}) == len(parts), "two large files have the same name"
    order = sorted(parts, key=lambda k: (k[0] == "ours", k[1] != "opengfx2", k[1].startswith("4f"), k[1] == "program"))      # the base graphics first, sounds and music after the graphics sets, ours at the end, the program last

    def make(key):
        files = parts[key]
        s = files[0]["source"]
        if key[0] == "elsewhere":
            kind = {"file": "file", "gz": "gz", "gztar": "tar.gz"}[s["how"]]
            where = s["url"]
            if m := re.match(r"https://bananas-cdn\.openttd\.org/([a-z-]+)/([0-9a-f]{8})/([0-9a-f]{32})/", where):
                number = m[2] if m[1] == "newgrf" else bytes.fromhex(m[2])[::-1].hex()      # that server counts the bytes of a name the other way round
                where = "store %d %s %s" % (STORE[m[1]], number, m[3])
            return "part %d %s %s %s %s" % (int(s["bytes"]), s["blake2b"], kind, where, s["name"])

        # every release holds all files of ours, also those that have not changed: no version needs the release of another one. A game that is updated still fetches only what has changed, because it compares its files
        if len(files) == 1 and key[1] != "languages":
            packed, kind, file = pack_xz(files[0]["data"], files[0]["runs"]), "xz", os.path.basename(files[0]["path"]) + ".xz"
        else: packed, kind, file = pack_xz(pack_tar([(f["path"], f["data"]) for f in files])), "tar.xz", ("languages" if key[1] == "languages" else "small-files-" + a.computer) + ".tar.xz"
        name = {"languages": "Languages", "small": "Small files", "program": "The program"}.get(key[1], os.path.basename(key[1]) if s["how"] == "zip" else s["name"])
        assert re.fullmatch(r"[A-Za-z0-9._-]+", file), "GitHub would change this name: " + file
        open(os.path.join(a.out, file), "wb").write(packed)
        return "part %d %s %s %s/download/%s/%s %s" % (len(packed), checksum(packed), kind, HOME, tag, file, name)

    os.makedirs(a.out, exist_ok=True)
    with ThreadPoolExecutor(os.cpu_count()) as pool: lines = list(pool.map(make, order))
    number = {id(f): i + 1 for i, key in enumerate(order) for f in parts[key]}
    head = ["together-files 1", "serial %d" % serial(a.version), "version " + a.version, "date " + a.date, "program " + (a.program or tag), "look " + (a.look or HOME + "/latest/download/newest.txt"), "page " + HOME] + ["new " + n for n in read_news(a.news, a.version)]
    body = ["%s %d %s %d %s" % ("run" if f["runs"] else "file", f["bytes"], f["sum"], number[id(f)], f["path"]) for key in order for f in parts[key]]
    text = "\n".join(head + lines + body + ["end", ""])
    open(os.path.join(a.out, "files-%s.txt" % a.computer), "w", newline="", encoding="utf-8").write(text)
    ours = sum(int(l.split(" ")[1]) for l in lines if "/openttd-together/" in l)
    print("%s: %d files, %d bytes, in %d parts; %d bytes to fetch, %d of them ours, %d new" % (a.version, len(game), sum(f["bytes"] for f in game), len(lines), sum(int(l.split(" ")[1]) for l in lines), ours, sum(int(l.split(" ")[1]) for l in lines if "/%s/" % tag in l)))


def make_newest(a):
    """Write the text about this version. It still lacks its signature."""
    lists = sorted(f for f in os.listdir(a.out) if re.fullmatch(r"files-\w+\.txt", f))
    assert lists, "there is no list of files"
    head, news, files = None, None, []
    for f in lists:
        text = open(os.path.join(a.out, f), "rb").read()
        about = read_list(text.decode())[0]
        mine = [(w, about[w][0]) for w in ("serial", "version", "date", "program")]
        assert head in (None, mine) and news in (None, about["new"]), "the lists are of different versions"
        head, news = mine, about["new"]
        tag = a.tag or "together-" + about["version"][0]
        files.append("files %s %d %s %s/download/%s/%s" % (f[6:-4], len(text), checksum(text), HOME, tag, f))
    needs = ["needs %d" % serial(a.needs)] if a.needs else []
    text = "\n".join(["together-newest 1"] + ["%s %s" % x for x in head] + ["new " + n for n in news] + needs + files + [""])
    open(os.path.join(a.out, "newest.txt"), "w", newline="", encoding="utf-8").write(text)
    print(text, end="")


def unsigned(text):
    """What a signature covers: everything behind the lines with signatures."""
    while text.startswith(b"signature "): text = text.split(b"\n", 1)[1]
    return text


def sign(a):
    """Put a signature before the text. One of another key may stand there already."""
    path = os.path.join(a.out, "newest.txt")
    text = open(path, "rb").read()
    body = path + ".body"
    open(body, "wb").write(unsigned(text))
    try:
        signature = subprocess.run(["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", a.key, "-in", body], capture_output=True, check=True).stdout
        public = subprocess.run(["openssl", "pkey", "-in", a.key, "-pubout", "-outform", "DER"], capture_output=True, check=True).stdout[-32:]
    finally: os.remove(body)
    lines = [l for l in text[:len(text) - len(unsigned(text))].decode().splitlines() if not l.startswith("signature " + public[:4].hex())]
    open(path, "wb").write("".join(l + "\n" for l in lines + ["signature %s %s" % (public[:4].hex(), signature.hex())]).encode() + unsigned(text))
    print("signed with the key " + public.hex())


def check(a):
    """Compare every part with the list, and what comes out of it, as the game does."""
    faults = []
    for f in sorted(os.listdir(a.out)):
        if not re.fullmatch(r"files-\w+\.txt", f): continue
        about, parts, files = read_list(open(os.path.join(a.out, f), newline="", encoding="utf-8").read())
        paths = [x["path"].lower() for x in files]
        if len(set(paths)) != len(paths): faults.append(f + ": a path stands there twice")
        faults += ["%s: the game does not take a file with this path: %s" % (f, path) for path in [x["path"] for x in files] + about.get("gone", []) if not may_be_ours(path)]
        here = 0
        for i, p in enumerate(parts):
            name = p["address"].rsplit("/", 1)[1] if p["address"] else None
            wanted = {x["path"]: x for x in files if x["part"] == i}
            if not wanted: faults.append("%s: nothing comes out of %s" % (f, p["name"]))
            if not name or not os.path.exists(os.path.join(a.out, name)) or "/download/%s/" % (a.tag or "together-" + about["version"][0]) not in p["address"]: continue
            here += 1
            packed = open(os.path.join(a.out, name), "rb").read()
            if len(packed) != p["bytes"] or checksum(packed) != p["sum"]: faults.append("%s: %s is not what the list says" % (f, name))
            data = lzma.decompress(packed)
            if p["kind"] == "xz": out = {next(iter(wanted)): data}
            else:
                with tarfile.open(fileobj=io.BytesIO(data)) as tar: out = {m.name: tar.extractfile(m).read() for m in tar.getmembers()}
            if set(out) != set(wanted): faults.append("%s: %s brings other files than the list says" % (f, name))
            faults += ["%s: %s is not what the list says" % (f, path) for path, d in out.items() if path in wanted and checksum(d) != wanted[path]["sum"]]
        if a.game:
            for x in files:
                path = os.path.join(a.game, x["path"])
                if not os.path.exists(path) and "/openttd-together/" not in (parts[x["part"]]["address"] or ""): continue      # it is fetched from elsewhere
                if not os.path.exists(path) or checksum(open(path, "rb").read()) != x["sum"]: faults.append("%s: the game has another %s" % (f, x["path"]))
        print("%s: %d files in %d parts, %d of them made here" % (f, len(files), len(parts), here))
    print("\n".join(faults) or "everything is as the lists say")
    sys.exit(bool(faults))


def verify(a):
    """Is the text about the newest version signed by one of the keys that the games know, and is its version newer than the one before? Games say nothing about a text that they do not take."""
    text = open(a.text, "rb").read()
    body = unsigned(text)
    keys = re.search(r"RELEASE_KEYS\b[^;]*;", open(a.header, encoding="utf-8").read())[0]
    keys = [bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})\b", k)) for k in re.findall(r"\{([^{}]*)\}", keys)]
    assert keys and all(len(k) == 32 for k in keys), "the keys in %s are not understood" % a.header
    right = False
    for line in text[:len(text) - len(body)].decode().splitlines():
        if len(line.split(" ")) != 3: continue                     # of a kind that came later: the game leaves it out as well
        _, start, signature = line.split(" ")
        for key in keys:
            if key[:4].hex() != start or not any(key): continue      # all zeros is no key
            with tempfile.TemporaryDirectory() as t:
                open(t + "/body", "wb").write(body); open(t + "/signature", "wb").write(bytes.fromhex(signature))
                open(t + "/key", "wb").write(bytes.fromhex("302a300506032b6570032100") + key)      # an Ed25519 key as the tools want it
                right |= subprocess.run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER", "-inkey", t + "/key", "-sigfile", t + "/signature", "-in", t + "/body"], capture_output=True).returncode == 0
    if not right: raise SystemExit("no key that the games know has signed this text")
    number = lambda t: int(re.search(rb"^serial (\d+)$", t, re.M)[1])
    if a.after and number(open(a.after, "rb").read()) >= number(body): raise SystemExit("the version that is offered now is as new, or newer")
    print("signed by a key that the games know, and newer than what was offered before" if a.after else "signed by a key that the games know")


p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
sub = p.add_subparsers(required=True)
q = sub.add_parser("files"); q.set_defaults(run=make_files)
for n in ("game", "files", "sources", "out"): q.add_argument(n)
for n in ("--version", "--date", "--news"): q.add_argument(n, required=True)
q.add_argument("--computer", default="win64", choices=("win64", "linux64"))
for n in ("--before", "--tag", "--look", "--program"): q.add_argument(n)
q = sub.add_parser("newest"); q.set_defaults(run=make_newest); q.add_argument("out"); q.add_argument("--needs"); q.add_argument("--tag")
q = sub.add_parser("sign"); q.set_defaults(run=sign); q.add_argument("out"); q.add_argument("key")
q = sub.add_parser("check"); q.set_defaults(run=check); q.add_argument("out"); q.add_argument("--game"); q.add_argument("--tag")
q = sub.add_parser("verify"); q.set_defaults(run=verify); q.add_argument("text"); q.add_argument("header"); q.add_argument("--after")
a = p.parse_args(); a.run(a)
