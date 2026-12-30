#!/usr/bin/env python3
"""Cuts the painted people into layers that hang on anchor points, and joins them to one kit, <folder>/kit.json:

    python3 cut.py <a new folder> [<name> ...]       everybody, or only these; the others have been cut into it before

A person is painted twice: finished, and bare (without hair, beard, glasses, hat and suit). Out of the bare picture come the head without brows, eyes, nose and mouth; and these, each as a layer of its own.
Out of the difference of the two pictures come beard, hair, glasses, hat and clothes. Nothing is bent and nothing is made larger or smaller here: every layer keeps the points of the painting it was painted in.
Every head has its anchor points; the program moves or bends a layer until they lie on the points of the head that wears it. What traced/ holds was drawn by eye on the enlarged paintings."""
import json, os, subprocess, sys, numpy as np, cv2
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); import landmarks
from painting import W, H, TOP, B, EL, EYE, BROW, LIPS, NOSE, OVAL, read, step, matte, spread, person, parts, backdrop, undress, marks
D = lambda m, n: cv2.dilate(np.float32(m), EL(n)); E = lambda m, n: cv2.erode(np.float32(m), EL(n)); lum = lambda c: (c * [.3, .55, .15]).sum(-1); sat = lambda c: 1 - c.min(-1) / np.maximum(c.max(-1), .02)
yy, xx = np.mgrid[0:H, 0:W]
def poly(p, soft=0): m = np.zeros((H * 4, W * 4), np.uint8); cv2.fillPoly(m, [np.round(np.asarray(p) * 4 * 16 + 24).astype(np.int32)], 1, shift=4); m = cv2.resize(np.float32(m), (W, H), interpolation=cv2.INTER_AREA); return B(m, soft) if soft else m
def hull(p, grow=0, soft=0): m = np.zeros((H, W), np.uint8); cv2.fillConvexPoly(m, cv2.convexHull(np.round(p).astype(np.int32)), 1); m = D(m, grow) if grow else np.float32(m); return np.clip(B(m, soft) * 1.06 - .03, 0, 1) if soft else m
def curve(p, closed=True, n=24):
    """A smooth line through the points (Catmull-Rom)."""
    p = np.asarray(p, float); q = np.vstack([p[-1], p, p[0], p[1]]) if closed else np.vstack([2 * p[0] - p[1], p, 2 * p[-1] - p[-2]]); t = np.linspace(0, 1, n, endpoint=False)[:, None]; o = []
    for a, b, c, d in zip(q, q[1:], q[2:], q[3:]): o.append(.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3))
    return np.vstack(o + ([] if closed else [p[-1:]]))
def stroke(line, w, closed=True): m = np.zeros((H * 4, W * 4), np.uint8); cv2.polylines(m, [np.round(line * 4 * 16 + 24).astype(np.int32)], closed, 1, max(1, int(round(w * 4))), cv2.LINE_8, 4); return cv2.resize(np.float32(m), (W, H), interpolation=cv2.INTER_AREA)
def nearest(F, sure):
    """The colours of the sure points, carried on to all others."""
    _, lab = cv2.distanceTransformWithLabels(np.uint8(~sure), cv2.DIST_L2, 5, labelType=cv2.DIST_LABEL_PIXEL); at = np.zeros((lab.max() + 1, 3), np.float32); at[lab[sure]] = F[sure]; return np.where(sure[..., None], F, at[lab]).astype(np.float32)
def clean(f, a):
    """Half covered points take the colour of the nearest hair that covers fully, so that nothing of the skin or the background comes along; and crumbs go."""
    n, lab, st, _ = cv2.connectedComponentsWithStats(np.uint8(a > .12)); a = a * np.isin(lab, [q for q in range(1, n) if st[q, 4] > 30]); sure = a > .88
    if sure.sum() > 50: k = np.clip((.95 - a) / .35, 0, 1)[..., None] * .85; f = f * (1 - k) + nearest(f, sure) * k
    return np.float32(f), np.float32(a)
def even(f, a, s=.8, k=5, least=60):
    """Cloth, felt and leather have an even edge: no single points, and nothing of the background in the colour."""
    a = step(.2, .8, B(cv2.medianBlur(np.float32(a), k), s)); n, lab, st, _ = cv2.connectedComponentsWithStats(np.uint8(a > .1)); a = a * np.isin(lab, [q for q in range(1, n) if st[q, 4] > least]); sure = E(a > .97, 1) > 0
    if not sure.any(): return f.astype(np.float32), np.float32(a)
    f = np.where(sure[..., None], f, nearest(f, sure)).astype(np.float32); rim = np.clip(B(np.float32(~(E(a > .97, 2) > 0)), .7) * 1.3, 0, 1)[..., None]; return (f * (1 - rim) + B(f, 1.3) * rim).astype(np.float32), np.float32(a)
def path(a, right):
    """Six points along the middle of a brow, from its left to its right end, found on what is painted."""
    m = np.where((xx > right) if right > 0 else (xx < -right), a, 0) * (a > .25); c = m.sum(0); t = np.cumsum(c) / max(c.sum(), 1e-6); x0, x1 = np.searchsorted(t, .012), np.searchsorted(t, .988); x = np.arange(x0, x1 + 1); y = (m * yy).sum(0)[x0:x1 + 1] / np.maximum(c[x0:x1 + 1], 1e-6); k = np.polynomial.Polynomial.fit(x, y, 3, w=np.sqrt(c[x0:x1 + 1])); return [[round(float(v), 1), round(float(k(v)), 1)] for v in np.linspace(x0, x1, 6)]
def membrane(F, U, inside):
    """Fills U from its rim as a stretched skin would: no edge anywhere. Only the rim within the head counts, so nothing of the outline is drawn in."""
    from scipy.sparse import coo_matrix; from scipy.sparse.linalg import splu
    V = U & inside; V[0] = V[-1] = False; V[:, 0] = V[:, -1] = False; n = V.sum(); no = -np.ones((H, W), int); no[V] = np.arange(n); y, x = np.nonzero(V); r, c, v, b, deg = [], [], [], np.zeros((n, 3)), np.zeros(n)
    for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
        k = no[y + dy, x + dx]; i = k >= 0; rim = ~i & inside[y + dy, x + dx]; r.append(np.arange(n)[i]); c.append(k[i]); v.append(np.full(i.sum(), -1.)); b[rim] += F[y + dy, x + dx][rim]; deg += i | rim
    r.append(np.arange(n)); c.append(np.arange(n)); v.append(np.maximum(deg, 1) + 1e-6); o = F.copy(); o[V] = splu(coo_matrix((np.concatenate(v), (np.concatenate(r), np.concatenate(c))), (n, n)).tocsc()).solve(b)
    out = U & ~inside; o[out] = nearest(o, inside)[out]; return np.float32(o)      # beside the head: the colour of the nearest point of the head, for soft edges
def mended(im, s):
    """Small slips of the painter are covered with the skin around them: mend: [[x, y, radius], ...]"""
    for x, y, r in s.get('mend', []): im = np.uint8(np.round(np.clip(membrane(im / 255., np.hypot(xx - x, yy - y - TOP) < r, np.ones((H, W), bool)), 0, 1) * 255))
    return im
def skull(A, c, deg):
    r = {}
    for t in deg: q = np.arange(360, 40, -.5); a = np.radians(t); x, y = c[0] + q * np.sin(a), c[1] - q * np.cos(a); v = cv2.remap(np.float32(A), x.astype(np.float32)[None], y.astype(np.float32)[None], cv2.INTER_LINEAR, borderValue=0)[0]; k = np.argmax(v > .5); r['skull%d' % t] = [x[k], y[k]]
    return r
def anchors(p, A, skin, shirt, hand):
    """p: the 478 points of the face; A: what the head covers; skin: where skin is seen."""
    a = dict(eye1=p[list(EYE[0])].mean(0), eye2=p[list(EYE[1])].mean(0), eye1out=p[33], eye1in=p[133], eye2in=p[362], eye2out=p[263], root=p[168], bridge=p[6], tip=p[4], nose=p[2], wing1=p[129], wing2=p[358], mouth=(p[13] + p[14]) / 2, mouth1=p[61], mouth2=p[291], lip=p[17], chin=p[152], jaw1=p[172], jaw2=p[397], jawear=p[58], cheek1=p[234], cheek2=p[454], temple1=p[54], temple2=p[284], forehead=p[10], brow1=p[[70, 63, 105, 66, 107]].mean(0), brow2=p[[336, 296, 334, 293, 300]].mean(0))
    a |= skull(A, [262, 240 + TOP], (-70, -50, -30, -10, 10, 30, 48, 65)); left = np.array([np.flatnonzero(A[y] > .5)[0] if (A[y] > .5).any() else W for y in range(H)], float); left = cv2.GaussianBlur(left[:, None], (1, 9), 2)[:, 0]
    if 'ear' in hand: a['eartop'], a['earback'], a['earlow'] = np.array(hand['ear'], float) + [0, TOP]
    else:
        y0, y1 = int(a['eye1'][1] - 40), int(a['nose'][1] + 50); b = y0 + np.argmin(left[y0:y1]); a['earback'] = [left[b], b]; e = np.arange(b, min(b + 165, H)); n = left[e].max(); a['earlow'] = [(left[b] + n) / 2 + 11, e[np.argmax(left[e] > (left[b] + n) / 2)]]; tall = a['earlow'][1] - b; a['eartop'] = [left[b] + .5 * tall, b - .46 * tall]
    y = int(a['earlow'][1] + 24); a['nape'] = [left[y], y]      # the neck below the ear
    # the base of the neck, by the neckline of the T-shirt that everybody wears: its two ends, its lowest point, and the outline of the neck a little higher
    on = shirt > .5; top = np.where(on.any(0), on.argmax(0), H); m = int(a['mouth'][0]); lx = np.arange(max(0, int(a['earlow'][0]) - 60), m - 70); rx = np.arange(m - 25, min(W, m + 110)); L_, R_ = lx[np.argmin(top[lx])], rx[np.argmin(top[rx])]; near_l, near_r = lx[top[lx] < top[L_] + 3], rx[top[rx] < top[R_] + 3]; a['neckl'] = [near_l.max(), top[L_]]; a['neckr'] = [near_r.min(), top[R_]]; c = np.arange(int(a['neckl'][0]) + 20, int(a['neckr'][0]) - 15); x = c[np.argmax(top[c])]; a['pit'] = [c[top[c] > top[x] - 3].mean(), top[x]]
    row = lambda y, end: [np.median([np.flatnonzero(skin[k] > .5)[end] if (skin[k] > .5).any() else W / 2 for k in range(int(y) - 3, int(y) + 4)]), y]; a['neckl2'] = row(a['neckl'][1] - 34, 0); a['neckr2'] = row(max(a['neckr'][1] - 30, a['chin'][1] + 9), -1); a |= {k_: np.array(hand[k_], float) + [0, TOP] for k_ in ('neckl', 'neckr', 'pit', 'neckl2', 'neckr2') if k_ in hand}
    return {k: [round(float(v[0]), 1), round(float(v[1]), 1)] for k, v in a.items()}
def onto(full, bare, kb, q):
    """The finished picture, laid on the bare one by the pictures themselves: first around eyes, nose and cheeks, then by all skin that is the same in both."""
    g = lambda i: cv2.cvtColor(i, cv2.COLOR_RGB2GRAY).astype(np.float32) / 255; m = np.zeros((H, W), np.uint8); e = kb[:3]; cv2.fillConvexPoly(m, cv2.convexHull(np.round(np.r_[e + [0, -14], e + [0, 14], e + [-26, 0], e + [26, 0]]).astype(np.int32)), 255); ecc = lambda M, kind, m: cv2.findTransformECC(g(bare), g(full), M, kind, (3, 300, 1e-7), m, 5)
    lay = lambda M: cv2.warpAffine(full, M, (W, H), flags=cv2.INTER_CUBIC | cv2.WARP_INVERSE_MAP, borderMode=cv2.BORDER_REPLICATE); c, M = ecc(np.eye(2, 3, dtype=np.float32), cv2.MOTION_EUCLIDEAN, m); best = (c, M)
    for again in range(3):
        same = (np.abs(B(lay(best[1]).astype(np.float32), 2) - B(bare.astype(np.float32), 2)).max(-1) < 26) & (q[2] + q[3] > .8); c, M = ecc(best[1].copy(), cv2.MOTION_AFFINE, np.uint8(E(same, 2) > 0) * 255)
        if max(abs(M[0, 0] - 1), abs(M[1, 1] - 1)) > .06 or max(abs(M[0, 1]), abs(M[1, 0])) > .06: break      # too little skin is seen, such as beside a full beard: the first way was the better one
        best = (c, M)
    return lay(best[1]), best[1], best[0]
def alike(I, bare, seeds):
    """How much more a point looks like the hair at the seeds than like the skin at the same place: 0 skin, 1 hair. Colour counts, light and shade less, so a shadow on the skin stays skin."""
    lab = lambda a: cv2.cvtColor(np.float32(np.clip(a, 0, 1)), cv2.COLOR_RGB2LAB); x, s = lab(I), lab(B(np.float32(bare), 2.5)); m = np.median(x[seeds], 0); d = lambda t, w: np.sqrt(((x - t)[..., 1:] ** 2).sum(-1) + (w * (x - t)[..., 0]) ** 2); h, k = d(m, .25), d(s, .5); return k / (h + k + 1e-3)
def together(m, seeds, least=.02):
    """Only the pieces of m that hold a seed and are not crumbs."""
    n, lab, st, _ = cv2.connectedComponentsWithStats(np.uint8(m > .5)); big = max(st[1:, 4]) if n > 1 else 0; ok = [q for q in range(1, n) if st[q, 4] > least * big and seeds[lab == q].any()]; return m * D(np.isin(lab, ok), 2)
def main(out, who, name):
    os.makedirs(out, exist_ok=True); who = {name: json.load(open(who))[name]}; brims, GL, HAND, BR = [json.load(open(HERE + '/traced/%s.json' % n)) for n in ('brims', 'glasses', 'points', 'brows')]; files, heads, layers = [], [], {k: [] for k in ('brows', 'eyes', 'nose', 'mouth', 'beard', 'hair', 'glasses', 'hat', 'clothes')}
    def put(n, *a): Image.fromarray(np.uint8(np.round(np.clip(np.dstack(a), 0, 1) * 255))).save('%s/%s.webp' % (out, n), lossless=True, quality=60, method=4, exact=True); files.append(n + '.webp'); return n + '.webp'
    def crop(m): b, a = np.nonzero(m > .004); x0, y0 = max(0, a.min() // 8 * 8), max(0, b.min() // 8 * 8); return [int(x0), int(y0), int(min(W - x0, (a.max() - x0 + 8) // 8 * 8)), int(min(H - y0, (b.max() - y0 + 8) // 8 * 8))]
    def boxed(l, h, f, a): x, y, w, k = crop(a); return dict(by=h, box=[x, y, w, k], file=put('%s-%s' % (l, h), f[y:y + k, x:x + w], a[y:y + k, x:x + w]))
    for h, s in who.items():
        kind = s.get('wears', '').split(); proto = os.path.exists(HERE + '/heads/%s.png' % h); bare = mended(read(HERE + ('/heads/%s.png' if proto else '/people/%s-bare.png') % h), s); p = landmarks.points(Image.fromarray(bare[TOP:]))[:, :2] + [0, TOP]; q = parts(bare); hand = HAND[h] if h in HAND else {}; A, F = person(bare)
        # the head, bare
        im = np.uint8((F * A[..., None] + .82 * (1 - A[..., None])) * 255); F, A, C, S = undress(F, A, im); _, lab, _, _ = cv2.connectedComponentsWithStats(np.uint8(A > .3)); A = A * np.clip(B(D(lab == lab[int(p[4][1]), int(p[4][0])], 2), .6), 0, 1); pts = anchors(p, A, (np.maximum(q[2], q[3]) > .5) & (A > .5) & (S < .1), S, hand); T = {k: np.array(v) for k, v in pts.items()}
        if T['neckr'][1] - T['neckr2'][1] <= 22: A = (A * (1 - step(T['neckr'][0] + 1, T['neckr'][0] + 6, xx) * (S > .02) * (yy > T['chin'][1] - 60))).astype(np.float32)      # where the chin covers the far side of the neck, no neck goes on below the chin
        eye = np.clip(B(np.maximum(poly(p[list(EYE[0])]), poly(p[list(EYE[1])])), 1.2), 0, 1); iris = np.zeros((H, W), np.float32)
        for c0, four in ((468, (469, 470, 471, 472)), (473, (474, 475, 476, 477))): rad = np.linalg.norm(p[list(four)] - p[c0], axis=1).mean(); iris = np.maximum(iris, np.clip(rad * 1.02 - np.hypot(xx - p[c0][0], yy - p[c0][1]) + .5, 0, 1))
        out_ = [poly(curve(np.array(BR[h][k], float) + [0, TOP], n=8)) for k in ('near', 'far')]; iris = B(np.float32(iris * eye), .8); b = sum(out_) > .5; ring = (D(b, 20) > 0) & ~(D(b, 11) > 0) & (A > .95) & (eye < .02); skin = np.median(F[ring], 0)
        lash = (np.abs(yy - p[263][1]) < 46) & (xx > p[263][0] - 26); A0 = A; A = np.where(lash, np.minimum(A, B(D(E(A, 21), 21), .7)), A); inside = A > .7      # the head without the lashes that stand out beside it
        ys_ = np.flatnonzero((out_[1] > .5).any(1)); y0_, y1_ = [v + TOP for v in s['edge']] if 'edge' in s else (ys_[0] - 7, ys_[-1] + 6); edge_ = np.array([np.flatnonzero(A[y_] > .5)[-1] for y_ in range(y0_ - 16, y1_ + 13)], float); r_ = np.arange(y0_ - 16, y1_ + 13); k_ = (r_ <= y0_) | (r_ >= y1_); line_ = np.polynomial.Polynomial.fit(r_[k_], edge_[k_], 3)(yy[:, 0]); in_ = (yy > y0_) & (yy < y1_); A = np.where(in_, A * np.clip(line_[:, None] - xx + .5, 0, 1), A).astype(np.float32); inside = A > .7
        empty = backdrop(bare / 255., E(q[0] > .9, 5) > 0); dark = lash & (A0 > .95) & (lum(F) < .17); out_l = lash & (D(A > .5, 1) == 0)
        if dark.sum() > 20 and out_l.any(): dark = np.median(F[dark], 0); F = np.where(out_l[..., None], dark, F).astype(np.float32); A0 = np.where(out_l, np.minimum(A0 * 3, step(.10, .85, (lum(empty) - lum(bare / 255.)) / (lum(empty) - lum(dark)))), A0).astype(np.float32)
        lids = np.interp(np.arange(W), [p[33][0] - 60, p[133][0], p[362][0], p[263][0] + 60], [p[159][1] - 8, p[159][1] - 10, p[386][1] - 10, p[386][1] - 8])[None]; more = BR[h]['hairs']
        hole = (D(b, more + 4) > 0) & (D(eye, 4) == 0) | (D(b, 17) > 0) & (np.cumsum(b, 0) > 0) & (yy < lids + 3) & (D(eye, 5) == 0); hole = hole & ~out_l; bald = membrane(F, hole, inside)      # the forehead without brows, and without the shadow below them
        ab, fb = matte(F, E(b, 3) > 0, D(b, more) == 0); ab = ab * A0; ab = np.where(E(b, 1) > 0, ab, ab * step(.35, .55, alike(F, bald, E(b, 3) > 0))); fb, ab = clean(fb, ab) if more > 3 else even(fb, ab, .7, 3); between = float(p[168][0]); pts['brow'] = path(np.float32(b), -between) + path(np.float32(b), between)
        me, mn, mm = hull(p[list(EYE[0]) + list(EYE[1]) + [111, 340, 117, 346, 168]], 13, 6), hull(p[NOSE], 13, 6), hull(p[LIPS], 17, 6); mn = mn * (1 - np.clip(B(D(eye, 5), 2.5) * 1.1, 0, 1)); both = np.maximum(me + mn + mm, 1); me, mn, mm = me / both, mn / both, mm / both; U = (me + mn + mm) > .004; own_ = hull(p[LIPS + [57, 287, 186, 410, 216, 436, 212, 432, 206, 426]], 14) > .5 if proto else np.zeros((H, W), bool); blank = membrane(F, U | hole | own_, inside); jaw = np.clip(B(poly(p[OVAL]), 1.2), 0, 1)
        e = dict(id=h, blank=put('blank-' + h, blank, A), shirt=put('shirt-' + h, C, S), jaw=put('jaw-' + h, jaw, jaw, jaw), pts=pts, proto=proto); near = (A > .95) & (S < .02) & (yy > pts['chin'][1] + 14); e['neck'] = [round(float(v), 4) for v in F[near].mean(0)]; heads.append(e)
        if proto: print(h, 'head only', flush=True); continue
        pale_ = np.maximum(B(np.float32(iris), 1), 1 - step(.26, .44, sat(bald)) * step(.20, .34, lum(bald))); keep = np.maximum(eye * pale_, step(.35, .7, 1 - sat(bald) / sat(skin)) * step(.25, .5, 1 - bald.max(-1) / skin.max()) * (D(eye, 14) > 0))      # the eyeball, and lashes: they keep their colours on every skin
        for n, m in (('eyes', me), ('nose', mn), ('mouth', mm)):
            x, y, w, k = crop(m); cell = (max(8, w // 8), max(8, k // 8)); at = np.s_[y:y + k, x:x + w]; l = dict(by=h, box=[x, y, w, k], file=put('%s-%s' % (n, h), bald[at], m[at] * A0[at]), around=put('%s-around-%s' % (n, h), cv2.resize(blank[at], cell, interpolation=cv2.INTER_AREA)))
            if n == 'eyes': l['keep'] = put('eyes-keep-' + h, iris[at], keep[at], 0 * eye[at])
            if n == 'nose': l['line'] = [[x, y + TOP] for x, y in hand['nose']]
            layers[n].append(l)
        g = lum(fb)[ab > .9]; layers['brows'].append(boxed('brows', h, fb, ab) | dict(grey=[float(np.quantile(g, v).round(3)) for v in (.02, .5, .985)]))
        # what was put on, out of the finished picture
        kb = marks(np.c_[p, p[:, 0]]); full, M, c = onto(mended(read(HERE + '/people/%s.png' % h), s), bare, kb, q); there = lambda z: (np.array(z, float) + [0, TOP] - M[:, 2]) @ np.linalg.inv(M[:, :2]).T
        Image.fromarray(full).save('%s/laid-%s.webp' % (out, h), lossless=True)      # to compare with, not for the kit
        q = parts(full); I = full / 255.; bg, hair, body, fskin, cloth, other = [np.clip(a, 0, 1) for a in q]; far = E(q[0] > .9, 5) > 0; back = (far, backdrop(I, far)); whole = person(full)[0]; cut = lambda sure, maybe, back=back: matte(I, sure > .5, maybe < .5, back)
        new = np.maximum(step(.07, .17, B(np.abs(I - bare / 255.).max(-1).astype(np.float32), .8)), step(.4, .7, whole - A0)) * (whole > .3); eyes, nose, mouth, ear = kb[:2], kb[2], kb[3], kb[4:].mean(0); low = (D(poly(p[OVAL]), 46) > 0) * step(nose[1] - 50, nose[1] - 14, yy) * step(ear[0] + 26, ear[0] + 40, xx); r = {}; bareI, inner = bare / 255., A0 > .9; pale = step(.35, .62, 1 - sat(I) / sat(skin))      # white and grey hair has less colour than any skin
        if 'hat' in kind:
            if h + '-outline' in brims: a = np.clip(poly(there(curve(brims[h + '-outline'], n=6)), .5), 0, 1); r['hat'] = (a, nearest(I, E(a > .98, 2) > 0)); line = r['hat'][0] > .5; edge = np.array([np.flatnonzero(line[:, x])[-1] if line[:, x].any() else -1 for x in range(W)], float); cols = np.flatnonzero(edge >= 0); edge = np.interp(np.arange(W), cols, edge[cols])[None]
            if h + '-under' in brims: seen = E(poly(there(curve(brims[h + '-seen'], n=6))) > .5, 1) > 0; r['hat under'] = (np.clip(poly(there(curve(brims[h + '-under'], n=6)), .6), 0, 1), nearest(I, seen))
            if h + '-strap' in brims: k_ = np.clip(poly(there(curve(brims[h + '-strap'], n=6)), .6), 0, 1); r['strap'] = (k_, nearest(I, poly(there(curve(brims[h + '-strapseen'], n=6))) > .9))      # what hangs down on the far side, behind the cheek
            if h + '-outline' not in brims: line = there(brims[h]); edge = np.interp(np.arange(W), line[:, 0], line[:, 1])[None]; u = whole * (yy < edge); r['hat'] = cut(E(u > .6, 3), D(u > .3, 3) * (yy < edge + 4))
        on = 1 - np.clip(D(r['hat'][0] > .3, 3), 0, 1) if 'hat' in r else np.ones((H, W)); zone = poly(there(curve(brims[h + '-beard'], n=6))) if h + '-beard' in brims else None
        cloth_ = cloth
        if zone is not None: low = np.float32(D(zone, 2) > .5); under = np.array([np.flatnonzero(zone[:, x] > .5)[-1] if (zone[:, x] > .5).any() else pts['chin'][1] - 40 for x in range(W)])[None]; cloth = whole * (1 - zone) * (yy > under) * (1 - np.maximum(body, fskin)); hair = np.where((yy > under) | (zone > .5), 0, np.maximum(hair, pale * whole * on * (yy < 262 + TOP) * (yy > 170 + TOP) * (xx < pts['brow'][0][0]) * ~(fskin > .5)))
        if 'hairlow' in s: below_ = yy > s['hairlow'] + TOP; cloth = np.where(below_, np.maximum(cloth, hair), cloth); hair = np.where(below_, 0, hair); other = np.where(below_, 0, other)
        for z_ in s.get('cloth', []) + s.get('sure', []): z_ = (poly(there(z_)) > .5) & ((whole > .5) | (z_ in s.get('sure', []))); cloth = np.where(z_, 1, cloth); hair, body, fskin, other = [np.where(z_, 0, x_) for x_ in (hair, body, fskin, other)]
        u = np.maximum(cloth, step(.5, .8, 1 - np.maximum(np.maximum(bg, hair), np.maximum(body, fskin))) * (yy > pts['chin'][1] + 60)) * on; a, f = cut(E(u > .8, 4), D(u > .3, 5)); 
        n_, l_, st_, _ = cv2.connectedComponentsWithStats(np.uint8((a > .3) & (lum(I) < .20) & (yy < T['pit'][1] + 34) & (xx > s.get('gap', [W, W])[0]) & (xx < s.get('gap', [W, W])[1]))); near_ = D((np.maximum(body, fskin) > .5) & (yy > T['mouth'][1] + 30), 5) > 0; a = a * (1 - np.clip(D(np.isin(l_, [q_ for q_ in range(1, n_) if st_[q_, 4] < 1500 and near_[l_ == q_].any()]), 1), 0, 1)); r['clothes'] = (np.float32(a), f); ok = free = (1 - np.clip(r['clothes'][0] * 1.3, 0, 1)) * on; add = np.maximum(hair, other) * free * np.maximum(new, step(.6, .9, hair))
        if 'pearl' in kind: z = (np.abs(xx - ear[0]) < 70) & (yy > ear[1] - 10) & (yy < ear[1] + 120); u = other * z; r['pearl'] = cut(E(u > .7, 1), D(u > .25, 3), None)
        hoop_far = None
        if 'hoops' in s: o_, i_, c_ = [poly(there(curve(x_) if n_ < 2 else x_)) for n_, x_ in enumerate(s['hoops']['near'])]; a = o_ * (1 - i_) * c_; r['pearl'] = (np.float32(a), nearest(I, E(a > .95, 1) > 0)); a = poly(there(s['hoops']['far'])); hoop_far = (np.float32(a), nearest(I, (E(a > .95, 1) > 0) & (A0 < .05)))
        if 'pearl' in kind:  k_ = 1 - np.clip(D(np.maximum(r['pearl'][0], hoop_far[0] if hoop_far else 0), 1 if hoop_far else 0) * 1.5, 0, 1); add = add * k_; ok = ok * k_
        if 'beard' in kind or 'moustache' in kind:
            z = new * free * low * (whole > .5) * (yy < mouth[1] + 190); like = np.maximum(alike(I, bareI, (z > .8) & (np.maximum(np.maximum(hair, other), 0 if zone is None else cloth_) > .6)), pale * (yy > nose[1] - 8)) if zone is None else pale; u = together(z * np.where(inner, step(.45, .62, like), 1), np.maximum(hair, other) > .5 if zone is None else z > .5, .08); r['beard'] = cut(E(u > .6, 2) * (like > .55), D(u > .3, 6) * ~(inner & (like < .3))); k_ = 1 - low * (D(u > .3, 8) > 0); add = add * k_; ok = ok * k_
        if 'glasses' in kind:                         # their outlines stand in glasses.json: rims, bridge, near arm; and the far arm, which lies behind the head
            from pymatting import estimate_foreground_ml
            g = GL[h]; rings = [there(curve(x)) for x in g['rings']]; bridge = [there(curve(x, False)) for x in g.get('lines', [])]; ends = [poly(there(x)) for x in g['blocks']]; arm = poly(there(g['arm'])); z = np.abs(I - B(np.float32(np.where(inner[..., None], bareI, back[1])), 1)).max(-1); right = lambda m: (m * xx).sum() / m.sum() > rings[1][:, 0].mean()
            front = [m for m in ends if not right(m)] + [arm] + [stroke(x, g['lw'], False) for x in bridge]; side = [m for m in ends if right(m)]; ny = np.array(hand['nose'], float) + [0, TOP]; hidden = (xx < np.interp(yy, ny[:, 1], ny[:, 0]) + 2) & (yy > ny[0, 1]) & (yy < ny[-1, 1]) & (xx > rings[0][:, 0].max() + 1)
            def snap(x):                             # onto the middle of what is seen there, across the line
                n = np.roll(x, -1, 0) - np.roll(x, 1, 0); n = np.stack([-n[:, 1], n[:, 0]], 1) / np.maximum(np.linalg.norm(n, axis=1), 1e-6)[:, None]; k = np.arange(-4, 4.01, .5); at = x[:, None] + n[:, None] * k[None, :, None]; v = cv2.remap(np.float32(z * ~hidden), at[..., 0].astype(np.float32), at[..., 1].astype(np.float32), cv2.INTER_LINEAR); v = np.maximum(v - v.min(1, keepdims=True), 0) ** 2; d = (v * k).sum(1) / np.maximum(v.sum(1), 1e-3); w = 15; d = np.convolve(np.r_[d[-w:], d, d[:w]], np.ones(2 * w + 1) / (2 * w + 1), 'valid'); return x + n * d[:, None]
            def rim(x, w, soft=3.):                  # colours and cover of a rim, from its cross section
                n = np.roll(x, -1, 0) - np.roll(x, 1, 0); long = np.linalg.norm(n, axis=1).mean() / 2; n = np.stack([-n[:, 1], n[:, 0]], 1) / np.maximum(np.linalg.norm(n, axis=1), 1e-6)[:, None]; k = np.linspace(-(w / 2 - .8), w / 2 - .8, 13); at = x[:, None] + n[:, None] * k[None, :, None]; get = lambda m: cv2.remap(np.float32(m), at[..., 0].astype(np.float32), at[..., 1].astype(np.float32), cv2.INTER_LINEAR)
                c = np.stack([get(I[..., q_]) for q_ in range(3)], -1); v = (get(D(hidden, 7)) < .02).all(1).astype(float); N_ = len(x); t = np.minimum(np.arange(N_), N_ - np.arange(N_)) * long; o_ = np.zeros_like(c); have = np.zeros(N_)
                for s_ in (soft, 14, 40, 120): G_ = np.exp(-(t / s_) ** 2 / 2); fc = np.fft.rfft(G_); con = lambda y: np.fft.irfft(np.fft.rfft(y, axis=0) * fc.reshape(-1, *[1] * (y.ndim - 1)), N_, axis=0); m_ = con(v); g_ = (have == 0) & (m_ > .15 * G_.sum()); o_[g_] = (con(c * v[:, None, None]) / np.maximum(m_, 1e-6)[:, None, None])[g_]; have[g_] = 1
                ys, xs = np.nonzero(D(poly(x) > .5, 8) - E(poly(x) > .5, 8)); near_, best_ = np.zeros(len(ys), int), np.full(len(ys), 1e9)
                for a_ in range(0, N_, 64): d_ = np.hypot(xs[:, None] - x[None, a_:a_ + 64, 0], ys[:, None] - x[None, a_:a_ + 64, 1]); i_ = d_.argmin(1); m_ = d_[np.arange(len(ys)), i_]; u_ = m_ < best_; best_[u_], near_[u_] = m_[u_], a_ + i_[u_]
                off = ((np.stack([xs, ys], 1) - x[near_]) * n[near_]).sum(1); j_ = np.clip((off - k[0]) / (k[-1] - k[0]) * 12, 0, 12); q_ = np.minimum(j_.astype(int), 11); w_ = (j_ - q_)[:, None]; f_, a_ = np.zeros((H, W, 3), np.float32), np.zeros((H, W), np.float32); f_[ys, xs] = o_[near_, q_] * (1 - w_) + o_[near_, q_ + 1] * w_; a_[ys, xs] = np.clip(w / 2 + .5 - np.abs(off), 0, 1); return a_, f_
            paint = lambda a: estimate_foreground_ml(I.astype(np.float64), np.float64(np.clip(a, 0, 1))).astype(np.float32); mix_ = lambda f, a, f2, a2: (np.where((a2 > .02)[..., None], f2, f), np.maximum(a, a2))
            if g['how'] == 'line':
                R_ = [rim(snap(x), g['w']) for x in rings]; o_ = [np.clip(np.max(z_, 0), 0, 1) if z_ else np.zeros((H, W), np.float32) for z_ in (front, side)]; (f1, a1), (f2, a2) = [mix_(paint(o_[q_]), o_[q_], R_[q_][1], R_[q_][0]) for q_ in (0, 1)]
            elif g['how'] == 'shape':                 # frames of different thickness: the outer and the inner outline of each
                a1, a2 = [np.clip(np.clip(sum(o_), 0, 1) + poly(x) * (1 - poly(there(curve(y)))), 0, 1) if o_ else poly(x) * (1 - poly(there(curve(y)))) for x, y, o_ in zip(rings, g['inner'], (front, side))]; n_ = there(g['nose']) if 'nose' in g else None; hid_ = (xx < np.interp(yy, n_[:, 1], n_[:, 0]) + 2) & (yy > n_[0, 1]) & (yy < n_[-1, 1]) & (xx > rings[0][:, 0].max()) if n_ is not None else np.zeros((H, W), bool); f1, f2 = [nearest(I, (E(a_ > .95, 1) > 0) & ~hid_) for a_ in (a1, a2)]; a1, a2 = B(np.float32(a1), .4), B(np.float32(a2), .4)
            else:
                band = [stroke(x, 2 * g['w']) for x in rings]; solid = np.clip(sum(front + side), 0, 1); u = together(step(.10, .24, z) * np.maximum(np.maximum(*band), solid) * ~hidden, solid > .5, .02); a, _ = cut(E(u > .7, 1), D(u > .3, 3), None); x0 = there([[g['x'], 0]])[0, 0]
                a = np.where(xx < x0 - 2, np.minimum(a, B(arm, .6)), a * np.clip(sum(band) + D(solid, 1), 0, 1)); m = np.clip(D(band[1], 1) + D(sum(side), 2) - (xx < rings[1][:, 0].min() - 8), 0, 1) * (1 - np.clip(sum(front), 0, 1)); a1 = a * (1 - m); f1 = paint(a1); by_ = D(hidden, 8) > 0; a2 = np.where(by_, 0, a * m); f2 = paint(a * m); ra, rf = rim(rings[1], 6.6); wedge = np.clip(poly(there(g['wedge']), .5), 0, 1); dark_ = (wedge > .9) & ~hidden & (lum(I) < .42); f2 = np.where((by_ & (wedge > .02))[..., None], nearest(B(I.astype(np.float32), .8), dark_), np.where(by_[..., None], rf, f2)); a2 = np.where(by_, np.maximum(wedge, ra), a2)
            r['glasses'] = (np.float32(a1), np.float32(f1)); g['far lens'] = (np.float32(a2), np.float32(f2)); k_ = 1 - np.clip(D(np.maximum(np.maximum(a1, a2), poly(there(g['far']))) > .3, 3), 0, 1); add = add * k_; ok = ok * k_; a = B(poly(there(g['far'])), .5); t = there([g['far'][1], g['far'][-2]])[:, 0].max() + 4; g['behind'] = (np.float32(a), nearest(I, (E(a > .95, 1) > 0) & (xx > t)))
        if 'hat' in r: add = add * (yy > edge - 6) * (1 - np.clip(D(r['hat under'][0] > .3, 3), 0, 1) if 'hat under' in r else 1)
        k_ = (1 - np.clip(D(ab > .25, 2), 0, 1)) * (((xx < pts['brow'][0][0] + 6) | (A0 < .5)) if 'hat' in kind else 1); add = add * k_; ok = ok * k_; seeds = (add > .8) & (hair > .6)
        if seeds.sum() > 1500 and 'hat' not in kind: more_ = new * ok * step(.62, .80, alike(I, bareI, seeds)) * (1 - np.clip(D(b, 9) + D(eye, 16), 0, 1)) * (yy < T['mouth'][1]); add = np.maximum(add, more_ * together(np.maximum(add, more_), hair > .6, .3))
        like = np.maximum(alike(I, bareI, seeds if seeds.sum() > 200 else add > .8), step(.8, .97, hair)); add = add * np.where(inner, step(.35, .55, like), 1); u = together(add, hair + other > .6, .01); r['hair'] = cut(E(u > .6, 4) * ((like > .5) | ~inner), D(u > .22, 9) * ~(inner & (like < .2)))
        if 'hair' in r:
            a, f = r['hair']
            for z_ in s.get('hairin', []):            # an outline by hand, where hair has the colour of the background
                z_ = poly(there(curve(z_, n=5)), .7); in_ = E(z_ > .5, 2) > 0; f = np.where(in_[..., None], I, nearest(I, in_)).astype(np.float32); a = np.where(in_, 1, np.maximum(a * np.clip(D(z_, 4), 0, 1), z_)).astype(np.float32)
            for z_ in s.get('skin', []): a = a * (1 - np.clip(poly(there(curve(z_, n=6)), .7), 0, 1))
            shut = lambda n: cv2.morphologyEx(np.pad(np.uint8(a > .5), 40), cv2.MORPH_CLOSE, EL(n))[40:-40, 40:-40] > 0; there_ = (np.abs(I - back[1]).max(-1) > .08) & ~far
            full_ = np.float32(shut(13) & (np.maximum(body, fskin) < .45) & (whole > .95) & (a < .97) & (on > .9) & (np.maximum(hair, ok) > .3) & there_); full_ = np.minimum(np.clip(B(D(E(full_, 1), 2), .8), 0, 1), np.float32(there_ & (np.maximum(body, fskin) < .6))); f = np.where((full_ > .02)[..., None], I, f).astype(np.float32); a = np.maximum(a, full_)
            beside_ = shut(16) & (A < .5) & (a < .97) & (lum(I) < .40) & (D(eye, 34) > 0) & (xx > T['eye2out'][0]) & there_       # what lashes covered of the hair beside the face
            if beside_.any(): f = np.where((D(beside_, 1) > 0)[..., None] & (a < .97)[..., None], nearest(f, E(a > .98, 1) > 0), f); a = np.maximum(a, np.clip(B(np.float32(beside_), .6), 0, 1))
            if 'glasses' in r:                       # and what the arm of the glasses covered
                z_ = (D(r['glasses'][0] > .3, 4) > 0) & shut(18)
                if z_.sum() > 20: f = np.where(z_[..., None], cv2.inpaint(np.uint8(np.clip(I, 0, 1) * 255), np.uint8(D(z_, 1) > 0), 5, cv2.INPAINT_TELEA) / 255., f).astype(np.float32); a = np.maximum(a, np.clip(B(np.float32(z_), .7), 0, 1))
            if np.median(lum(I)[a > .97]) < .36: h_ = np.median(I[a > .97], 0) - back[1]; t_ = ((I - back[1]) * h_).sum(-1) / np.maximum((h_ ** 2).sum(-1), 1e-4); a = np.where(A0 < .5, np.minimum(a, step(.10, .48, t_)), a); open_ = (D(t_ < .34, 4) > 0) & (A0 < .5) & ('curls' in s); a = np.where(open_, np.minimum(a, step(.06, .88, t_)), a); pure = (a > .97) & (t_ > .84); f = np.where((open_ & (t_ < .9) | (a < .9) & (A0 < .5) & ('curls' in s))[..., None], nearest(f, pure), f)      # between the curls and at the rim half covered points are half transparent, in the colour of the hair
            if hoop_far: z_ = D(r['pearl'][0] > .15, 3) > 0; f = np.where(z_[..., None], nearest(f, (a > .95) & ~z_), f).astype(np.float32); a = np.maximum(a * (1 - np.clip(hoop_far[0] * 1.3, 0, 1)), np.float32(z_ & shut(12)))
            r['hair'] = (np.float32(a), np.float32(f))
        pearl, hat_under, strap = r.pop('pearl', None), r.pop('hat under', None), r.pop('strap', None)
        if strap: a_ = hat_under[0]; hat_under = (np.maximum(a_, strap[0]), np.where((strap[0] > a_)[..., None], strap[1], hat_under[1]))
        cast = [l for l in ('hair', 'beard', 'hat') if l in r and (r[l][0] > .5).sum() >= 200]; shade = {}
        if cast:
            cover = np.max([a for a, f in r.values()] + ([GL[h]['far lens'][0]] if 'glasses' in r else []) + ([pearl[0]] if pearl else []) + [ab, D(eye, 3)], 0); V = np.float32((E(A0 > .97, 6) > 0) & (S < .02) & (D(cover > .06, 1) == 0) & ((np.maximum(body, fskin) > .6) | ('hat' in kind))); soft_ = lambda x: B(np.float32(x * V), 3) / np.maximum(B(V, 3), .02); ratio = soft_(lum(I)) / np.maximum(soft_(lum(bareI)), .02); dist = np.array([cv2.distanceTransform(np.uint8(r[l][0] < .5), cv2.DIST_L2, 5) for l in cast]); free_ = (V > 0) & (dist.min(0) > 60); tone = np.median(ratio[free_]) if free_.sum() > 500 else 1.; Sh = np.clip(1 - ratio / tone, 0, .62 if 'hat' in kind else .45) * (V > 0); known = V > 0; at_ = nearest(np.repeat(np.float32(Sh)[..., None], 3, 2), known)[..., 0]; Sh = np.where(known, Sh, at_ * (dist.min(0) < 26) * np.clip(1.4 - cv2.distanceTransform(np.uint8(~known), cv2.DIST_L2, 5) / 40, 0, 1)); Sh = B(np.float32(np.clip(Sh - .03, 0, 1)), 2.5 if 'hat' in kind else 6)
            for i_, l in enumerate(cast): shade[l] = np.float32(Sh * np.clip(1.3 - dist[i_] / 44, 0, 1) * (dist.argmin(0) == i_)); shade[l] = B(shade[l], 2 if 'hat' in kind else 4)
        for l in ('hair', 'beard'):
            if l in r and (r[l][0] > .97).sum() > 200:
                a, f = r[l]
                if np.median(sat(I)[a > .97]) < .22 and np.median(lum(I)[a > .97]) > .36: a = np.where(D(A0 > .5, 2) > 0, a * (1 - step(.30, .46, sat(B(I.astype(np.float32), .8)))), a)
                for z_ in s.get('nobeard', []) if l == 'beard' else []: a = a * (1 - np.clip(poly(there(curve(z_, n=6)), .6), 0, 1))
                r[l] = (np.float32(a), f)
        for l, (a, f) in r.items():
            if (a > .5).sum() < 200: continue
            f, a = even(f, a, least=400) if l == 'clothes' and 'fur' not in kind or l == 'hat' else clean(f, np.where(a < .02, 0, a).astype(np.float32)); r[l] = (a, f); e = dict(by=h)
            if l in shade and shade[l].max() > .05: x, y, w, k = crop(shade[l]); e['shade'] = dict(box=[x, y, w, k], file=put('shade-%s-%s' % (l, h), *[cv2.resize(shade[l][y:y + k, x:x + w], (w // 4, k // 4), interpolation=cv2.INTER_AREA)] * 3))
            if l in ('hair', 'beard'): g = lum(f)[a > .9]; e['grey'] = [float(np.quantile(g, v).round(3)) for v in (.02, .5, .985)]
            if l == 'beard': e['hang'] = 'moustache' if 'moustache' in kind else 'beard'
            if l == 'glasses': e['behind'] = boxed('far', h, *GL[h]['behind'][::-1]); e['far'] = boxed('lens', h, *GL[h]['far lens'][::-1])
            if l == 'hair':
                if 'hat' in kind: e['needs'] = 'hat'      # it is painted only as far as it is seen below the hat
                else: z = np.clip((1 - whole) * np.where(xx < T['skull30'][0], 1 - step(T['cheek1'][1] - 60, T['cheek1'][1] - 20, yy), 1 - step(T['temple2'][1] - 70, T['temple2'][1] - 40, yy)) * (D(A > .02, 6) > 0), 0, 1); e['trim'] = put('trim-' + h, z, z, z)      # the scalp ends where this hair ends
                z = whole * (D(a > .5, 34) > 0) * step(T['cheek1'][1] - 50, T['cheek1'][1] - 20, yy) * (1 - step(T['cheek1'][0] + 60, T['cheek1'][0] + 90, xx)); z = np.clip(B(E(z > .5, 2), 1.2), 0, 1); n = np.clip(B(E((D(a > .5, 9) > 0) & (whole > .9), 1), 1.), 0, 1) * (1 - r['clothes'][0]); full_ = np.float32((np.cumsum(a > .5, 1) > 0) & (np.cumsum((a > .5)[:, ::-1], 1)[:, ::-1] > 0) & (yy > T['mouth'][1]) & (((a > .5) & (xx > T['chin'][0])).sum(1) > 6)[:, None]); full_ = np.clip(B(E(full_, 2), 1.5), 0, 1); z = np.maximum(z, full_); v = np.maximum(z, n); v = v if 'hat' in kind else v * np.clip(B(np.float32(np.cumsum(a > .5, 1) > 0), 1.5) * 1.6 - .3, 0, 1); deep = B(np.float32(z * (a < .5)), 5)[..., None]
                fb_ = nearest(f, a > .98); fb_ = np.where((a > .6)[..., None], fb_, B(fb_.astype(np.float32), 7)) * (1 - .58 * np.clip(deep * 1.6, 0, 1))
                if h + '-lock' in brims: k_ = np.clip(poly(there(curve(brims[h + '-lock'], n=6)), .7), 0, 1); fb_ = np.where((k_ > .02)[..., None], nearest(I, (k_ > .95) & (A0 < .02)), fb_); v = np.maximum(v, k_)
                if h + '-lockdark' in brims: h_ = np.median(I[a > .97], 0) - back[1]; k_ = np.clip(poly(there(curve(brims[h + '-lockdark'], n=6)), .8), 0, 1) * step(.10, .55, ((I - back[1]) * h_).sum(-1) / np.maximum((h_ ** 2).sum(-1), 1e-4)); ok_ = (k_ > .9) & (A0 < .02) & (r['clothes'][0] < .02); fb_ = np.where((k_ > .02)[..., None], nearest(I, ok_), fb_); v = np.maximum(v, k_)      # dark strands on the far side, below the chin
                if 'hat' not in kind:
                    w_ = step(T['temple2'][1] - 4, T['temple2'][1] + 16, yy) * step(T['neckr2'][0] - 14, T['neckr2'][0] - 4, xx) * (1 - np.clip(B(E(A0 > .5, 6), 1.2) * 2 - .6, 0, 1)); far_ = a * w_
                    if (far_ > .5).sum() > 150: in_ = np.clip(B(D(far_ > .5, 34) * (A0 > .05), 2), 0, 1) * step(T['temple2'][1], T['temple2'][1] + 30, yy); m_ = np.maximum(far_, in_); fb_ = np.where((far_ > .3)[..., None], f, np.where(((in_ > .02) & (v < .5))[..., None], nearest(f, far_ > .97) * (1 - .5 * np.clip(B(np.float32(in_ * (far_ < .5)), 5)[..., None] * 1.4, 0, 1)), fb_)); v = np.maximum(v, m_); a = a * (1 - w_)
                n_, lab_, st_, _ = cv2.connectedComponentsWithStats(np.uint8(a > .06)); a = np.where((lab_ > 0) & (st_[lab_, 4] < 70), 0, a).astype(np.float32)      # crumbs
                if (v > .5).sum() > 200: e['behind'] = boxed('behind', h, fb_, v)      # hair behind ear and neck, which nobody has painted: dark. And a rim under the edge of the face, so that no background shines through between face and hair
                if hoop_far: e['withfar'] = boxed('hoop', h, *hoop_far[::-1])
                if pearl is not None: e['with'] = boxed('pearl', h, pearl[1], pearl[0])      # an earring goes with the hair, but does not take its colour
            if l == 'hat' and hat_under is not None: e['under'] = boxed('under', h, hat_under[1], hat_under[0] * (1 - .0 * a))
            if l == 'hat': on = a > .5; cols = np.flatnonzero(on.any(0)); low_ = np.array([np.flatnonzero(on[:, x])[-1] for x in cols]); d_ = np.clip(np.maximum(cols[0] - np.arange(W), np.arange(W) - cols[-1]), 0, 104); z = np.clip(B(np.float32(yy < (np.interp(np.arange(W), cols, low_) + 105 - np.sqrt(105. ** 2 - d_ ** 2))[None] - 3), 1.2), 0, 1); e['hide'] = put('hide-' + h, 0 * z, 0 * z, 0 * z, z)      # above the lower edge of the hat no hair and no head is seen
            if l == 'clothes':
                for z_ in s.get('nocloth', []): a = a * (1 - np.clip(poly(there(curve(z_, n=5)), .8), 0, 1))
                for z_, (px_, py_, pr_), *over_ in s.get('patch', []):      # what a beard or long hair hides of a collar: painted on in the colour that is seen beside it, a little darker toward the rim
                    z_ = np.clip(poly(there(curve(z_, n=5)), .8), 0, 1); q_ = there([[px_, py_]])[0]; c_ = np.median(f[(np.hypot(xx - q_[0], yy - q_[1]) < pr_) & (a > .95)], 0); g_ = B(z_, 5); g_ = .80 + .20 * np.clip((g_ / g_.max() - .35) / .5, 0, 1); m_ = z_ if over_ else z_ * (1 - np.clip(B(np.float32(a > .5), 2.5) * 2 - 1, 0, 1)); f = np.where((a < .5)[..., None], c_ * g_[..., None], f * (1 - m_[..., None]) + c_ * g_[..., None] * m_[..., None]); f = np.where((np.maximum(a, z_) > .01)[..., None], f, 0).astype(np.float32); a = np.maximum(a, z_)
                for z_ in s.get('heal', []): z_ = poly(there(curve(z_, n=5)), .6); z2_ = (z_ > .02) | (D(z_, 9) > 0) & (lum(f) < .55); f = np.where(z2_[..., None], cv2.inpaint(np.uint8(np.clip(np.where(((a > .9) & ~z2_)[..., None], f, nearest(f, (a > .95) & ~z2_)), 0, 1) * 255), np.uint8(z2_), 4, cv2.INPAINT_TELEA) / 255., f).astype(np.float32); a = np.maximum(a, z_)
                if 'hold' in s: e['hold'] = [dict(at=[round(float(v), 1) for v in there([z_])[0]], to=t_, off=o_) for z_, t_, o_ in s['hold']]
                under = S * (r['hair'][0] > .02) * (a < .98) * (yy > T['mouth'][1] + 66)
                close_ = cv2.morphologyEx(np.pad(np.uint8(a > .5), 90, mode='edge'), cv2.MORPH_CLOSE, EL(42))[90:-90, 90:-90] > 0; under = np.maximum(under, np.float32(close_ & (D(r['hair'][0] > .05, 3) > 0) & (a < .98) & (yy > T['mouth'][1] + 66) & ((xx < T['mouth'][0] - 66) | (xx > T['neckr'][0] + 8))))
                under = under * s.get('under', 1)
                if (under > .5).sum() > 300: a0_ = a; a = np.maximum(a, np.maximum(S, close_) * np.clip(B(np.float32(under > .3), 2) * 1.4, 0, 1)); f = np.where((a0_ > .98)[..., None], f, np.where((under > .02)[..., None], spread(f, a0_ < .98, a0_ > .98), f))      # what long hair covered of the clothes
                z = (1 - np.maximum(np.maximum(A, whole * (1 - np.clip(hair * 1.4, 0, 1))), a)) * step(0, 12, T['mouth'][0] - 66 - xx) * step(T['mouth'][1] + 62, T['mouth'][1] + 82, yy)
                for z_ in s.get('cut', []): z = np.maximum(z, np.minimum(poly(there(z_), 1), 1 - a))
                e['cut'] = put('cut-' + h, z, z, z)      # where nobody's neck is seen beside these clothes
                on = a > .5; left, right = np.cumsum(on, 1) > 0, np.cumsum(on[:, ::-1], 1)[:, ::-1] > 0; gap = np.float32(left & right & (yy > T['mouth'][1] + 44)); gap = np.maximum(gap, D(gap, 3) * on); ends = [np.argwhere(on & k & (yy > T['mouth'][1] + 44))[0][::-1] for k in (xx < T['mouth'][0] - 40, xx > T['mouth'][0] + 10)]; hang = np.array([ends[0], ends[1], [ends[1][0], ends[1][1] + 90], [ends[0][0], ends[0][1] + 90]], float); gap = np.maximum(gap, poly(hang) * (yy > np.interp(xx, [ends[0][0], (ends[0][0] + ends[1][0]) / 2, ends[1][0]], [ends[0][1], max(ends[0][1], ends[1][1]) + 14, ends[1][1]])) * np.clip(D(whole > .5, 1), 0, 1)); light = f[(a > .98) & (f.min(-1) > .6) & (yy < T['mouth'][1] + 290)]; tone = (light.mean(0) if len(light) > 200 else f[a > .98].mean(0)) * [.36, .33, .32]
                if gap.sum() > 100: gap = gap * np.clip(D(whole > .5, 1), 0, 1); e['inside'] = put('inside-' + h, np.ones((H, W, 3)) * tone * (.55 + .45 * np.clip((yy - T['mouth'][1] - 66) / 100, 0, 1))[..., None], np.clip(B(gap, 1.2), 0, 1))      # the inside of the collar, in shadow, behind the neck
                z = np.maximum(body, fskin) * (S > .3) * (a < .5) * (yy > T['mouth'][1] + 44)
                if (z > .6).sum() > 250 and 'fur' not in kind: m_ = cv2.medianBlur(np.uint8(z > .5), 5) > 0; m_ = together(np.float32(m_), m_, .1) > .5; c_ = np.clip(B(D(m_, 3), 2.2), 0, 1); d_ = nearest(B(I.astype(np.float32), 1), E(m_, 2) > 0); d_ = np.where((E(m_, 2) > 0)[..., None], I, d_); e['chest'] = put('chest-' + h, d_, c_); e['neck'] = heads[-1]['neck']      # skin that these clothes show and the T-shirt covered, such as an open collar. It takes the tone of whoever wears it
            layers[l].append(e | {k: v for k, v in boxed(l, h, f, a).items() if k != 'by'})
        print(h, 'laid on: %.4f, size %.3f %.3f, turn %.4f %.4f' % (c, M[0, 0], M[1, 1], M[0, 1], M[1, 0]), {l: int((a > .5).sum()) for l, (a, f) in r.items()}, 'brows', int((ab > .5).sum()), flush=True)
    json.dump(dict(heads=heads, layers=layers, files=files), open(out + '/part-%s.json' % name, 'w'))
def join(out, who):
    k = dict(w=W, h=H, heads=[], layers={}, files=[])
    for n in json.load(open(who)):
        p = json.load(open(out + '/part-%s.json' % n)); k['heads'] += p['heads']; k['files'] += p['files']; [k['layers'].setdefault(l, []).extend(v) for l, v in p['layers'].items()]
    json.dump(k, open(out + '/cut.json', 'w')); print('CUT', len(k['files']), 'files', sum(os.path.getsize('%s/%s' % (out, f)) for f in k['files']) // 1024, 'KB')
def everybody(out, names):
    """Each person in a process of its own, six at a time."""
    who = HERE + '/traced/people.json'; names = names or list(json.load(open(who))); run = lambda n: subprocess.Popen([sys.executable, os.path.abspath(__file__), '-one', out, who, n]); at = []
    for n in names:
        if len(at) == 6: at.pop(0).wait()
        at.append(run(n))
    [p.wait() for p in at]; join(out, who); import join as kit; kit.kit(out)
if __name__ == '__main__': main(*sys.argv[2:5]) if sys.argv[1] == '-one' else everybody(sys.argv[1], sys.argv[2:])
