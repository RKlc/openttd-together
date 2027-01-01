#!/usr/bin/env python3
"""The earth of the walls of an excavation:   python3 earth.py <excavation_earth.dat> [<picture.png>]
It goes on without a visible joint after 16 squares. Six sizes one after the other, 2048 x 768 first, each row red, green, blue. One level is 32 pixels high, a square 128 wide."""
import sys, numpy as np
from PIL import Image, ImageFilter, ImageDraw
W, H, L = 2048, 768, 32
def noise(w, h, seed):                                    # smooth, and the same at both ends
    n, m = max(2, round(W / w)), max(2, round(H / h)); r = np.random.default_rng(seed).random((m + 3, n)); r = np.concatenate([r, r, r], 1)
    im = Image.fromarray((r * 255).astype('uint8')).resize((3 * W, int(H * (m + 3) / m)), Image.BICUBIC); return np.asarray(im)[:H, W:2 * W] / 255. - .5
y = np.arange(H)[:, None] * np.ones((1, W)); depth = y / L
long, mid, small, grain, fine = noise(210, 16, 9), noise(58, 30, 1), noise(15, 11, 2), noise(3.4, 3.4, 3), noise(1.6, 1.6, 4)
layers = [(-9, (60, 82, 34)), (.10, (50, 35, 21)), (.55, (88, 62, 38)), (1.5, (121, 89, 54)), (2.6, (104, 78, 52)), (3.3, (139, 108, 70)), (4.6, (112, 92, 72)), (5.6, (92, 82, 72)), (8.5, (80, 72, 64)), (12, (70, 66, 62))]
e = depth + .30 * mid + .24 * long + .08 * small
col = np.zeros((H, W, 3))
for a, c in layers: col[e >= a] = c
im = Image.fromarray(np.concatenate([col, col, col], 1).astype('uint8')).filter(ImageFilter.GaussianBlur(1.6)); col = np.asarray(im)[:, W:2 * W].astype(float)
col *= (1 + .30 * grain + .22 * fine + .20 * small + .28 * long)[..., None]
st = Image.new('RGBA', (3 * W, H), (0, 0, 0, 0)); dr = ImageDraw.Draw(st); rng = np.random.default_rng(7)
for i in range(620):
    x, yy = rng.uniform(0, W), 30 + (H - 30) * rng.random() ** 1.25; r = rng.uniform(2.2, 7.5) * (1 if yy < 3.6 * L else 1.35); q = rng.uniform(.55, .8); g = int(rng.uniform(96, 150)); w = rng.uniform(-6, 10)
    for X in (x, x + W, x + 2 * W):
        dr.ellipse([X - r, yy - r * q + r * .22, X + r, yy + r * q + r * .22], fill=(30, 22, 15, 150)); dr.ellipse([X - r, yy - r * q, X + r, yy + r * q], fill=(int(g + w), int(g * .94), int(g * .84), 255)); dr.ellipse([X - r * .7, yy - r * q * .8, X + r * .25, yy + r * q * .1], fill=(int(min(255, g * 1.24 + w)), int(min(255, g * 1.18)), int(min(255, g * 1.06)), 190))
st = np.asarray(st.filter(ImageFilter.GaussianBlur(.6)))[:, W:2 * W].astype(float); al = st[..., 3:] / 255.; col = col * (1 - al) + st[..., :3] * al * (1 + .2 * fine[..., None])
col = np.clip(col, 0, 255)
with open(sys.argv[1], 'wb') as f:
    a = col
    for i in range(6):
        f.write(np.clip(a + .5, 0, 255).astype('uint8').tobytes()); a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 3).mean((1, 3))
if len(sys.argv) > 2: Image.fromarray(col.astype('uint8')).save(sys.argv[2])
