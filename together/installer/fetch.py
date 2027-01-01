#!/usr/bin/env python3
"""Fetches the files that come from elsewhere, each compared with what was tested:  fetch.py [--needed]

What is there and right is not fetched again. The sets of OpenTTD's own store go to /opt/px/pinned/gz, everything else to /opt/px/downloads.
With --needed it gets only what make.py unpacks into the files of ours. The game fetches the rest by itself, and a release is made without it.
"""
import csv, glob, hashlib, json, os, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
NEEDED = {f["url"] for m in glob.glob(HERE + "/modules/*/module.json") for f in json.load(open(m))["files"] if f.get("how") == "zip" and "url" in f}
WANTED = [r for r in csv.DictReader(open(HERE + "/pinned.csv")) if "--needed" not in sys.argv or r["url"] in NEEDED]
def right(path, r): return os.path.exists(path) and os.path.getsize(path) == int(r["bytes"]) and hashlib.file_digest(open(path, "rb"), "sha256").hexdigest() == r["sha256"]
def get(r):
    path = os.path.join("/opt/px/pinned/gz" if "bananas" in r["url"] else "/opt/px/downloads", r["file"])
    if right(path, r): return "have   " + r["file"]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with urllib.request.urlopen(urllib.request.Request(r["url"], headers={"User-Agent": "Mozilla/5.0"}), timeout=120) as i, open(path + ".part", "wb") as o:
        while b := i.read(1 << 20): o.write(b)
    if not right(path + ".part", r): os.remove(path + ".part"); return "WRONG  " + r["file"]
    os.replace(path + ".part", path); return "fetched " + r["file"]
with ThreadPoolExecutor(4) as pool: said = list(pool.map(get, WANTED))
print("\n".join(said)); sys.exit(any(s.startswith("WRONG") for s in said))
