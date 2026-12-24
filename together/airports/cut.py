"""Cuts the rendered buildings and places them on the tile: colour, company mask, three sizes, offsets from the tile's point.

    python3 cut.py <raw folder> <out folder>
"""
import glob, json, os, sys
import numpy as np
from PIL import Image
W, H, RAISE = 512, 768, 200
X0, Y0 = 4 - W // 2, 62 - RAISE - H // 2                      # the picture's corner, measured from the tile's point at four times the size
DIA = np.zeros((127, 256), bool)
for r in range(127): k = 2 * (r + 1 if r < 64 else 127 - r); DIA[r, 128 - k:128 + k] = True
FLOOR = np.zeros((H, W), bool); FLOOR[-2 - Y0:-2 - Y0 + 127, -124 - X0:-124 - X0 + 256] = DIA
def small(rgb, a, cc, k):                                         # a size k times smaller, averaged
    h, w = a.shape; al = a.astype(float) / 255; p = (rgb * al[..., None]).reshape(h // k, k, w // k, k, 3).mean((1, 3)); q = al.reshape(h // k, k, w // k, k).mean((1, 3)); m = cc.reshape(h // k, k, w // k, k).mean((1, 3))
    return np.clip(np.round(p / np.maximum(q, 1e-6)[..., None]), 0, 255).astype(np.uint8), np.round(q * 255).astype(np.uint8), m
def cut(raw, out, name):
    im = np.asarray(Image.open(raw + '/%s@raw.png' % name).convert('RGBA')); rgb, a = im[..., :3].astype(float), im[..., 3].copy()
    dark = (a > 0) & (im[..., :3].max(2) < 6) & ~FLOOR; a[dark & (a < 200)] = 0; a[a < 4] = 0          # a shadow stays on its own tile
    f = raw + '/%s@cc.png' % name; cc = np.zeros(a.shape)
    if os.path.exists(f): c = np.asarray(Image.open(f).convert('RGBA')).astype(float); cc = (c[..., 0] / 255) ** 1.0 * (c[..., 3] / 255)
    ys, xs = np.where(a > 0)
    if len(ys) == 0: raise SystemExit('nothing to see: ' + name)
    # the corner must fall on a multiple of four from the tile's point, so that all three sizes lie on the same place
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1; y0 -= (y0 + Y0) % 4; x0 -= (x0 + X0) % 4; y1 += (y0 - y1) % 4; x1 += (x0 - x1) % 4
    pad = lambda q: np.pad(q, ((0, 8), (0, 8)) + ((0, 0),) * (q.ndim - 2))[y0:y1, x0:x1]; rgb, a, cc = pad(rgb), pad(a), pad(cc); pl = {}
    for z, k in ((4, 1), (2, 2), (1, 4)):
        c, q, m = small(rgb, a, cc, k); s = m > .5; img = np.dstack([c, q])
        if s.any():                                               # where the company's colour goes: grey here, a palette index in the mask
            g = np.clip(c[s].max(1).astype(float) * 1.0, 24, 255); img[s, 0] = img[s, 1] = img[s, 2] = g; mask = np.zeros(q.shape, np.uint8); mask[s] = 0xC9; p = Image.fromarray(mask, 'P'); p.putpalette(PAL); p.save('%s/%s@%d.mask.png' % (out, name, z))
        elif os.path.exists('%s/%s@%d.mask.png' % (out, name, z)): os.remove('%s/%s@%d.mask.png' % (out, name, z))
        Image.fromarray(img, 'RGBA').save('%s/%s@%d.png' % (out, name, z), compress_level=3); pl[str(z)] = [int((x0 + X0) // k), int((y0 + Y0) // k)]
    return pl
PAL = sum(([i, i, i] for i in range(256)), [])
if __name__ == '__main__':
    raw, out = sys.argv[1:3]; os.makedirs(out, exist_ok=True); names = sorted(os.path.basename(f)[:-8] for f in glob.glob(raw + '/*@raw.png')); P = {n: cut(raw, out, n) for n in names}
    json.dump(P, open(out + '/places.json', 'w'), indent=0); print(len(P), 'buildings cut')
