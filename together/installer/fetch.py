#!/usr/bin/env python3
"""Fetches the files of the package that come from the internet, each compared with what was tested:  fetch.py [pinned.csv]

What is there and right is not fetched again. The sets of OpenTTD's own store go to /opt/px/pinned/gz, everything else to /opt/px/downloads.
"""
import csv, hashlib, os, sys, urllib.request
from concurrent.futures import ThreadPoolExecutor
LIST = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "pinned.csv")
def right(path, r): return os.path.exists(path) and os.path.getsize(path) == int(r["bytes"]) and hashlib.file_digest(open(path, "rb"), "sha256").hexdigest() == r["sha256"]
def get(r):
    path = os.path.join("/opt/px/pinned/gz" if "bananas" in r["url"] else "/opt/px/downloads", r["file"])
    if right(path, r): return "have   " + r["file"]
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with urllib.request.urlopen(urllib.request.Request(r["url"], headers={"User-Agent": "Mozilla/5.0"}), timeout=120) as i, open(path + ".part", "wb") as o:
        while b := i.read(1 << 20): o.write(b)
    if not right(path + ".part", r): os.remove(path + ".part"); return "WRONG  " + r["file"]
    os.replace(path + ".part", path); return "fetched " + r["file"]
with ThreadPoolExecutor(4) as pool: said = list(pool.map(get, csv.DictReader(open(LIST))))
print("\n".join(said)); sys.exit(any(s.startswith("WRONG") for s in said))
