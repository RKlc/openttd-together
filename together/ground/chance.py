#!/usr/bin/env python3
"""Four fields of chance that decide where the border between two kinds of ground runs, each value equally often.    python3 chance.py <folder>
ground_chance.dat: 4096 x 2048 in six sizes as the pictures of the ground."""
import sys, os, numpy as np
sys.argv, out = [sys.argv[0], sys.argv[1], 'none'], sys.argv[1]
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ground as g
def even(a): r = np.argsort(np.argsort(a.ravel(), kind='stable'), kind='stable'); return (r.reshape(a.shape) / (a.size - 1) * 255).astype('float32')
plan = np.stack([even(1.15 * g.band(g.Q * 1.05, .45, 200 + 9 * i) + .85 * g.band(g.Q * .42, .4, 201 + 9 * i) + .45 * g.band(g.Q * .17, .4, 202 + 9 * i) + .26 * g.band(g.Q * .07, .4, 203 + 9 * i)) for i in range(4)], 2); a = g.turned(plan)
with open(out + '/ground_chance.dat', 'wb') as f:
    for i in range(6): f.write(np.clip(a + .5, 0, 255).astype('uint8').tobytes()); a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 4).mean((1, 3))
print('chance written')
