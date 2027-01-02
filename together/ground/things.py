#!/usr/bin/env python3
"""Packs the small things that stand on the ground, which hay.py has drawn, into media/baseset/ground_things.dat. src/ground_things.cpp reads it.

    python3 things.py <folder with the pictures> <ground_things.dat>          needs numpy and Pillow

"THING1"; for each thing, in the order of NAMES, its width, its height and where its foot stands in it, two bytes each, the lower one first; then the pixels of each thing in six sizes, each half as large as the one before: red, green
and blue, multiplied with alpha already, and alpha. Width and height are multiples of 32, and everything around the thing and its shadow is cut off."""
import os, sys, numpy as np
from PIL import Image
NAMES = ['cock0', 'cock1', 'cock2', 'cock3', 'bale0', 'bale1', 'bale2', 'bale3', 'stack']
half = lambda a: a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 4).mean((1, 3))
head, data = [], []
for name in NAMES:
    a = np.asarray(Image.open(os.path.join(sys.argv[1], name + '.png')).convert('RGBA')).astype('float32')
    shadow = a[..., :3].max(2) < 8; a[shadow, 3] = np.maximum(0, a[shadow, 3] - 8) * 255 / 247                      # the renderer leaves a faint veil all around
    a[..., :3] *= a[..., 3:] / 255; a = half(a); foot = a.shape[0] // 2
    ys, xs = np.nonzero(a[..., 3] >= .5); y0, x0 = ys.min() // 32 * 32, xs.min() // 32 * 32; y1, x1 = (-(-(v + 1) // 32) * 32 for v in (ys.max(), xs.max())); a = a[y0:y1, x0:x1]; head += [x1 - x0, y1 - y0, foot - x0, foot - y0]; print(name, x1 - x0, y1 - y0)
    for i in range(6): data.append(np.clip(a + .5, 0, 255).astype('uint8').tobytes()); a = half(a) if i < 5 else a
open(sys.argv[2], 'wb').write(b'THING1' + np.array(head, '<u2').tobytes() + b''.join(data)); print(sys.argv[2], os.path.getsize(sys.argv[2]))
