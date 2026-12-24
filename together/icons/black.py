#!/usr/bin/env python3
"""Finds surfaces that lie in the same place: the renderer draws them black, and no colour of ours is that dark.  black.py <folder of drawings>...

Prints every drawing with pure black in it and how much of the thing that is, in thousandths."""
import os, sys
import numpy as np
from PIL import Image
for d in sys.argv[1:]:
    found = []
    for n in sorted(os.listdir(d)):
        if not n.endswith(".png"): continue
        a = np.array(Image.open(os.path.join(d, n)).convert("RGBA")).astype(int); solid = a[..., 3] > 250; k = (a[..., :3].max(2) <= 2) & solid; q = 1000 * k.sum() / max(1, solid.sum())
        if q >= .3: found.append((q, n[:-4]))
    print(d, len(found), "with black:", ", ".join("%s %.0f" % (n, q) for q, n in sorted(found, reverse=True)))
