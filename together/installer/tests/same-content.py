#!/usr/bin/env python3
"""Do two folders of the game hold the same files, wherever they lie and packed or not?   same-content.py <by hand> <by the installer>
The installer leaves the sets packed, the way by hand unpacks them. Both are read inside the archives, by name and content."""
import hashlib, os, sys, tarfile
def content(root):
    found = {}
    for d, _, names in os.walk(root):
        for n in names:
            f = os.path.join(d, n)
            if n == "openttd.cfg": continue      # the game writes it again
            if n.endswith(".tar"):
                with tarfile.open(f) as t:
                    for m in t:
                        if m.isfile(): found.setdefault((os.path.basename(m.name), hashlib.md5(t.extractfile(m).read()).hexdigest()), f)
            else: found.setdefault((n, hashlib.md5(open(f, "rb").read()).hexdigest()), f)
    return found
hand, ours = content(sys.argv[1]), content(sys.argv[2])
for k in sorted(set(hand) ^ set(ours)): print("only", "by hand:" if k in hand else "by the installer:", k[0], (hand.get(k) or ours.get(k)).replace("/opt/px/", ""))
if set(hand) != set(ours): sys.exit("DIFFERENT")
print("the same content: %d files" % len(hand))
