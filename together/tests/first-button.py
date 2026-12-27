#!/usr/bin/env python3
"""Where the first golden button of the main menu is, in a picture of the screen:  first-button.py <picture> [button, counted from 1]     prints "x y", or "0 0" if there is none"""
import sys
import numpy as np
from PIL import Image
a = np.array(Image.open(sys.argv[1]).convert("RGB")).astype(int); h, w, _ = a.shape; gold = np.abs(a - (255, 199, 98)).sum(2) < 60
def longest(row):                                                   # pixels of gold side by side
    edges = np.flatnonzero(np.diff(np.concatenate(([0], row.astype(int), [0])))); runs = edges[1::2] - edges[::2]; return (runs.max(), edges[2 * runs.argmax()]) if len(runs) else (0, 0)
runs = [longest(gold[y]) for y in range(h)]; groups = [[]]
for y in np.flatnonzero(gold.sum(1) > 40):                          # rows with some gold, put together
    if groups[-1] and y - groups[-1][-1] > 1: groups.append([])
    groups[-1].append(y)
dark = lambda y, x: 0 <= x < w and tuple(a[y][x]) == (16, 16, 16)
buttons = []                                                        # a button has rows of nothing but gold above and below its text, the big title over the menu has not
for g in groups:
    full = [y for y in g if runs[y][0] >= w // 16]
    if len(full) < 4: continue
    n, x = max(runs[y] for y in full); y = (full[0] + full[-1]) // 2
    if dark(y, x - 20) and dark(y, x + n + 20): continue            # the bar of the loading screen, on black
    buttons.append((x + n // 2, y))
n = int(sys.argv[2]) if len(sys.argv) > 2 else 1
print(*buttons[n - 1] if len(buttons) >= n else (0, 0))
