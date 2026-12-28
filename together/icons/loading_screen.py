"""Packs the pictures of the loading screen and of the bar with the train into one small file, which the program reads before everything else:

    loading_screen.py <drawings/loading> <out/loading_screen.dat> <sign, smallest>...<largest>          needs numpy and PIL, half a minute

The file: "OTLS", then as numbers of two bytes the version, 1, and how many pictures there are; for each of them its kind (0 the sign, 1 the train, 2 the smoke), the bytes of a pixel, how many pictures it has
one after the other, its width and its height, and as a number of four bytes where its pixels begin. All of them the lowest byte first. The pixels stand row by row, not compressed: red, green, blue and how much they
cover, or for the smoke grey and how much it covers.

The smoke is that of the chimneys in CZTR Effects 1.0.0 (the pictures 59 to 62, which are repeated there), and drifts without end. It begins at a point and gets wider. A wisp moves away from that point at an even
speed and grows as the plume does. Two such movements, half a turn apart, fade into each other, so nothing jumps, and the last picture goes over into the first one."""
import struct, sys
import numpy as np
from PIL import Image

FRAMES, WIDTH, HEIGHT = 32, 304, 120                    # of the smoke
SOURCE = (.985, .84)                                    # where it begins in its picture. The program knows it too: src/loading_pictures.cpp
STRETCH, MOUTH, MOVE = .72, 6.5, 78.0                   # how flat it is, how wide at the chimney, and how far a wisp goes before it has faded, in pixels of the source

def smoke(folder):
    F = []
    for i, (ax, ay) in enumerate([(288, 150), (288, 150), (288, 149), (288, 149)]):      # where the chimney is
        im = np.asarray(Image.open(f"{folder}/smoke-{i}.png").convert("RGBA")).astype(float) / 255
        pad = np.zeros((190, 320, 4)); pad[10:10 + im.shape[0], 8:8 + im.shape[1]] = im; pad[..., :3] *= pad[..., 3:]; F.append((pad, ax + 8, ay + 10))

    def shape(pad, ax, ay):                             # the middle of the plume and its width, by the distance from the chimney
        d = []; al = pad[..., 3]
        for x in range(ax, 7, -1):
            c = al[:, x]; s = c.sum()
            if s < .5: d.append((np.nan, np.nan)); continue
            y = np.arange(len(c)); m = (c * y).sum() / s; d.append((m - ay, np.sqrt((c * (y - m) ** 2).sum() / s)))
        return np.array(d)
    S = [shape(*f) for f in F]; L = min(len(s) for s in S); S = np.nanmean([s[:L] for s in S], 0); x = np.arange(L); ok = ~np.isnan(S[:, 0])
    mid = np.polyval(np.polyfit(x[ok], S[ok, 0], 3), x); mid -= mid[0]; wid = np.maximum(np.polyval(np.polyfit(x[ok], S[ok, 1], 3), x), 2.2)

    def sample(pad, px, py):
        x0 = np.floor(px).astype(int); y0 = np.floor(py).astype(int); fx = (px - x0)[..., None]; fy = (py - y0)[..., None]
        g = lambda yy, xx: np.where(((yy >= 0) & (yy < pad.shape[0]) & (xx >= 0) & (xx < pad.shape[1]))[..., None], pad[np.clip(yy, 0, pad.shape[0] - 1), np.clip(xx, 0, pad.shape[1] - 1)], 0)
        return (g(y0, x0) * (1 - fx) + g(y0, x0 + 1) * fx) * (1 - fy) + (g(y0 + 1, x0) * (1 - fx) + g(y0 + 1, x0 + 1) * fx) * fy
    fine = 2; oh, ow = HEIGHT * fine, WIDTH * fine; yy, xx = np.mgrid[0:oh, 0:ow] + .5; scale = (L - 1) / (WIDTH * .97 * fine)
    dist = (SOURCE[0] * ow - xx) * scale; up = (yy - SOURCE[1] * oh) * scale / STRETCH      # from the chimney, in pixels of the source

    def layer(n, ph):
        pad, ax, ay = F[n % 4]; d0 = dist - MOVE * (ph - .5); d1 = np.clip(d0, 0, L - 1); d = dist.clip(0, L - 1)
        m = np.interp(d, x, mid); w = np.hypot(np.interp(d, x, wid), MOUTH * np.exp(-dist.clip(0) / 40)); v = (up - m) / w * np.interp(d1, x, wid) + np.interp(d1, x, mid)
        near = np.clip((1.7 + dist.clip(0) / 28 - np.abs(up - m) / w) / .5, 0, 1)      # at the chimney a stray wisp would be drawn out into a thorn
        return sample(pad, ax - d1, ay + v) * near[..., None], np.clip(d0 / 14, 0, 1)
    out = []
    for k in range(FRAMES):
        acc = np.zeros((oh, ow, 4)); tot = np.zeros((oh, ow))
        for j in (0, 1):
            t = 2 * k / FRAMES + j / 2; turn = int(np.floor(t)); ph = t - turn; c, i = layer((turn * 2 + j) % 4, ph); w = (1 - abs(2 * ph - 1)) * i + 1e-6; acc += w[..., None] * c; tot += w
        fade = np.clip((dist.max() - dist) / 70, 0, 1) ** .9 * np.clip(dist / 3 + .5, 0, 1); acc *= (fade / tot)[..., None]
        a = acc.reshape(HEIGHT, fine, WIDTH, fine, 4).mean((1, 3)); al = np.clip(a[..., 3], 0, 1); grey = (a[..., :3] / np.maximum(al, 1e-4)[..., None]).mean(-1)
        out.append((np.dstack([np.clip(grey, 0, 1), al]) * 255 + .5).astype("uint8"))
    return np.stack(out)

def main():
    folder, target, signs = sys.argv[1], sys.argv[2], sys.argv[3:]
    train = Image.open(folder + "/train.png").convert("RGBA").transpose(Image.FLIP_LEFT_RIGHT)      # it heads to the right
    train = train.crop(train.getchannel("A").point(lambda a: 255 if a > 96 else 0).getbbox())        # so its last row is where the wheels stand, and its last column the front
    pictures = [(1, np.asarray(train)[None]), (2, smoke(folder))] + [(0, np.asarray(Image.open(f).convert("RGBA"))[None]) for f in signs]
    at = 8 + 16 * len(pictures); head = b"OTLS" + struct.pack("<HH", 1, len(pictures)); body = b""
    for kind, p in pictures:
        frames, height, width, size = p.shape; head += struct.pack("<HHHHHHI", kind, size, frames, width, height, 0, at + len(body)); body += p.tobytes(); print(("sign", "train", "smoke")[kind], frames, "x", width, "x", height)
    with open(target, "wb") as f: f.write(head + body)
    print(len(head + body), "bytes")

if __name__ == "__main__": main()
