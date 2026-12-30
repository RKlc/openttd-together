"""What cut.py knows about one painting: the background, how much of each point the person covers, and the head without the shirt."""
import numpy as np, cv2
from PIL import Image
import landmarks
TOP = 40; W, H = 560, 720 + TOP      # TOP: empty room above every painting, for hats and wild hair
B = lambda a, s: cv2.GaussianBlur(a, (0, 0), s)
EL = lambda n: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (2 * n + 1,) * 2)
step = lambda lo, hi, x: np.clip((x - lo) / (hi - lo), 0, 1)
EYE = [(33, 7, 163, 144, 145, 153, 154, 155, 133, 173, 157, 158, 159, 160, 161, 246), (263, 249, 390, 373, 374, 380, 381, 382, 362, 398, 384, 385, 386, 387, 388, 466)]
BROW = [70, 63, 105, 66, 107, 55, 65, 52, 53, 46, 300, 293, 334, 296, 336, 285, 295, 282, 283, 276]; LIPS = [61, 146, 91, 181, 84, 17, 314, 405, 321, 375, 291, 409, 270, 269, 267, 0, 37, 39, 40, 185]; NOSE = [168, 193, 122, 196, 236, 198, 209, 49, 129, 64, 98, 97, 2, 326, 327, 294, 358, 279, 429, 420, 456, 419, 351, 417]
OVAL = [10, 338, 297, 332, 284, 251, 389, 356, 454, 323, 361, 288, 397, 365, 379, 378, 400, 377, 152, 148, 176, 149, 150, 136, 172, 58, 132, 93, 234, 127, 162, 21, 54, 103, 67, 109]
def read(f): return np.pad(np.asarray(Image.open(f).convert('RGB')), ((TOP, 0), (0, 0), (0, 0)), 'edge')
def parts(im): return [np.pad(cv2.resize(q, (W, H - TOP), interpolation=cv2.INTER_CUBIC), ((TOP, 0), (0, 0)), 'edge') for q in landmarks.parts(Image.fromarray(im[TOP:]))]      # background, hair, body, face, clothes, other
def backdrop(im, sure):
    """The empty background behind the person: it only changes slowly, so a curved surface through what is seen of it is good enough."""
    yy, xx = np.mgrid[0:H, 0:W] / 360. - 1; M = np.stack([np.ones((H, W)), xx, yy, xx * xx, xx * yy, yy * yy], -1); p = np.flatnonzero(sure)[::7]; return M @ np.linalg.lstsq(M.reshape(-1, 6)[p], im.reshape(-1, 3)[p].astype(float), rcond=None)[0]
def matte(im, sure, no, bg=None):
    """How much of each point something covers, exact to a single hair, and its own colour there. im 0..1; bg: the background, whose colour is not taken for white hair near the edge."""
    from pymatting import estimate_alpha_cf, estimate_foreground_ml
    if not sure.any(): return np.zeros((H, W), np.float32), im.astype(np.float32)
    t = np.full((H, W), .5); t[no] = 0; t[sure] = 1; a = np.clip((estimate_alpha_cf(im.astype(np.float64), t) - .05) / .90, 0, 1)
    if bg is not None: far, colour = bg; near = cv2.dilate(np.uint8(far), EL(16)) > 0; a = np.where(near, np.minimum(a, step(.028, .085, np.abs(im - colour).max(-1))), a)
    return a.astype(np.float32), estimate_foreground_ml(im.astype(np.float64), np.clip(a, 0, 1).astype(np.float64)).astype(np.float32)
def person(im):
    """The whole person without the background."""
    q = parts(im); I = im / 255.; far = cv2.erode(np.uint8(q[0] > .9), EL(5)) > 0; colour = backdrop(I, far); seen = (q[0] < .5) | (cv2.morphologyEx(np.uint8(np.abs(I - colour).max(-1) > .16), cv2.MORPH_OPEN, EL(3)) > 0); a, F = matte(I, cv2.erode(np.uint8(seen), EL(6)) > 0, cv2.dilate(np.uint8(seen), EL(6)) == 0, (far, colour))      # what differs clearly from the empty background belongs to the person, whatever the network says
    n, lab, stat, _ = cv2.connectedComponentsWithStats(np.uint8(a > .5)); main = np.uint8(lab == 1 + np.argmax(stat[1:, 4])); solid = cv2.morphologyEx(np.pad(main, 40), cv2.MORPH_CLOSE, EL(9))[40:-40, 40:-40]; out = np.uint8(np.pad(solid, 1) == 0); out[-1, 1:-1] = 0; cv2.floodFill(out, None, (0, 0), 2); solid = np.maximum(solid, np.uint8(out[1:-1, 1:-1] == 1))      # a light edge on the skin is no hole, and what floats beside the person is not part of it
    return np.maximum(a * (cv2.dilate(main, EL(4)) > 0), B(cv2.erode(solid, EL(3)).astype(np.float32), 1.)).astype(np.float32), F
def marks(p): c = p[:, :2]; return np.stack([c[list(EYE[0])].mean(0), c[list(EYE[1])].mean(0), c[2], (c[13] + c[14]) / 2, c[234], c[127]])      # eyes, below the nose, mouth, and before the near ear
def spread(im, hole, keep=None, q=4, steps=1500):
    """The colours at the edge of a hole, spread evenly over it. keep: where the edge counts."""
    w, h = W // q, H // q; s = cv2.resize(B(im, 3), (w, h), interpolation=cv2.INTER_AREA); hole = cv2.resize(hole.astype(np.float32), (w, h), interpolation=cv2.INTER_AREA) > .02; v = s.copy(); good = ~hole if keep is None else ~hole & (cv2.resize(keep.astype(np.float32), (w, h), interpolation=cv2.INTER_AREA) > .95); rim = cv2.dilate(hole.astype(np.uint8), np.ones((5, 5))) > 0
    free = ~good if keep is not None else hole; v[free] = s[rim & good].mean(0)
    for k in range(steps): n = (np.roll(v, 1, 0) + np.roll(v, -1, 0) + np.roll(v, 1, 1) + np.roll(v, -1, 1)) / 4; v[free] = n[free]
    return cv2.resize(v, (W, H), interpolation=cv2.INTER_CUBIC)
def undress(F, A, im):
    """Takes the T-shirt off a head and draws the neck on below it. Gives colours and cover of the head, and of the shirt."""
    q = parts(im); dark = 1 - step(.16, .30, F.max(-1)); cloth = np.maximum(q[4], 0) * (np.mgrid[0:H, 0:W][0] > H * .55); S, C = matte(np.clip(im / 255., 0, 1), cv2.erode(np.uint8(cloth > .8), EL(3)) > 0, cv2.dilate(np.uint8(cloth > .35), EL(6)) == 0); S *= np.minimum(1, dark * 1.6 + step(.6, .95, cloth))
    yy = np.mgrid[0:H, 0:W][0]; skin = (A > .95) & (S < .02); low = [np.flatnonzero(S[:, x] > .5)[0] if (S[:, x] > .5).any() else H for x in range(W)]; neck = [x for x in range(W) if low[x] < H and skin[max(0, low[x] - 14):low[x] - 6, x].all()]
    A2 = np.where(yy > H * .55, step(.12, .92, A - S), A).astype(np.float32); body = np.zeros((H, W), np.float32)
    for x in neck: body[low[x] - 8:min(H, low[x] + 96), x] = 1
    body = np.clip(B(body, 2.5) * 1.3, 0, 1) * np.minimum(1, A + S); wide = B(cv2.dilate(np.uint8((A2 > .5) & (yy > H * .55)), EL(6)).astype(np.float32), 1.3) * np.minimum(1, A + S) * B(cv2.dilate(np.uint8(S > .3), EL(3)).astype(np.float32), 1.)      # the neck goes on a little below the shirt on its sides as well, with a soft edge
    body = np.maximum(body, wide); seam = cv2.dilate((S > .02).astype(np.uint8), EL(7)) > 0; fill = spread(F, seam | (A < .98), skin & ~seam); under = np.clip(B(cv2.dilate((S > .02).astype(np.float32), EL(6)), 1.5) * 1.1, 0, 1)[..., None]; G2 = fill * under + F * (1 - under); return G2.astype(np.float32), np.maximum(A2, np.maximum(body * (S > .02), wide)).astype(np.float32), np.where((S > .98)[..., None], F, C).astype(np.float32), (S * np.where(A > .02, 1, 0)).astype(np.float32)
