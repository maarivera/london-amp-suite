#!/usr/bin/env python3
"""Builds the photographic UI skin from the reference artwork.

usage: build_skin.py <dir with "HD AMP.webp", "HD pedal _ 01.webp", "HD post pedals.webp", cabinet/> <out dir for PNGs> <out header>

Then run upscale_skin.py on the output folder for the 2x (HD) images.

Every live element (knob pointers, VU needles, the mic, channel pills, badge subtitle, pedal text
on the post-FX re-skins) is removed from the artwork here and redrawn by the plugin at run time;
positions are written into a C++ header in crop-local pixels.
"""
import sys, os, json, math
import numpy as np
from PIL import Image

SRC, OUT, HDR = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(OUT, exist_ok=True)

def load(p):
    return np.asarray(Image.open(p).convert('RGB'), dtype=np.float32)

def lum(a):
    return a[..., 0] * 0.299 + a[..., 1] * 0.587 + a[..., 2] * 0.114

def save(a, name, alpha=None):
    a = np.clip(a, 0, 255).astype(np.uint8)
    if alpha is not None:
        a = np.dstack([a, np.clip(alpha * 255, 0, 255).astype(np.uint8)])
    Image.fromarray(a).save(os.path.join(OUT, name), optimize=True)

def bilinear(img, xs, ys):
    h, w = img.shape[:2]
    xs = np.clip(xs, 0, w - 1.001); ys = np.clip(ys, 0, h - 1.001)
    x0 = np.floor(xs).astype(int); y0 = np.floor(ys).astype(int)
    fx = (xs - x0)[..., None]; fy = (ys - y0)[..., None]
    a = img[y0, x0]; b = img[y0, x0 + 1]; c = img[y0 + 1, x0]; d = img[y0 + 1, x0 + 1]
    return (a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy

def dilate(m, n):
    out = m.copy()
    for _ in range(n):
        o = out.copy()
        o[1:] |= out[:-1]; o[:-1] |= out[1:]; o[:, 1:] |= out[:, :-1]; o[:, :-1] |= out[:, 1:]
        out = o
    return out

def grid(shape):
    ys, xs = np.mgrid[0:shape[0], 0:shape[1]].astype(np.float32)
    return xs, ys

def ray_profile(L, c, r1, r2):
    angs = np.arange(0, 360, 1.0)
    rs = np.arange(r1, r2, 0.75)
    A, R = np.meshgrid(np.radians(angs), rs, indexing='ij')
    xs = c[0] + R * np.sin(A); ys = c[1] - R * np.cos(A)
    vals = bilinear(L[..., None], xs, ys)[..., 0]
    return angs, vals.mean(axis=1)

def refine_center(L, c, R, search=4):
    best, bc = 1e18, c
    for dy in range(-search, search + 1):
        for dx in range(-search, search + 1):
            cc = (c[0] + dx, c[1] + dy)
            score = 0
            for rr in np.linspace(0.35 * R, 0.85 * R, 6):
                a = np.radians(np.arange(0, 360, 4.0))
                v = bilinear(L[..., None], cc[0] + rr * np.sin(a), cc[1] - rr * np.cos(a))[..., 0]
                score += np.var(np.sort(v)[4:-12])  # ignore the pointer / brightest specular samples
            if score < best: best, bc = score, cc
    return bc

def find_pointer(L, c, r1, r2, dark=True):
    angs, prof = ray_profile(L, c, r1, r2)
    k = 25
    ext = np.concatenate([prof[-k:], prof, prof[:k]])
    med = np.array([np.median(ext[i:i + 2 * k + 1]) for i in range(len(prof))])
    d = (prof - med) if dark else (med - prof)
    i = int(np.argmin(d))
    return float(angs[i]), float(-d[i])

def wedge_mask(shape, c, ang, r1, r2, half_deg, pad_px):
    xs, ys = grid(shape)
    dx, dy = xs - c[0], ys - c[1]
    r = np.hypot(dx, dy)
    t = np.degrees(np.arctan2(dx, -dy)) % 360
    dt = np.abs(((t - ang + 180) % 360) - 180)
    lim = half_deg + np.degrees(np.arctan2(pad_px, np.maximum(r, 1)))
    return (r >= r1) & (r <= r2) & (dt <= lim)

def wedge_fill(img, c, ang, r1, r2, W, delta=None):
    """Replace a wedge with texture rotated in from outside it, with the lighting corrected so the
    result matches the untouched image exactly along both wedge edges."""
    xs, ys = grid(img.shape[:2])
    dx, dy = xs - c[0], ys - c[1]
    r = np.hypot(dx, dy)
    t = np.degrees(np.arctan2(dx, -dy))
    u = ((t - ang + 180) % 360) - 180
    m = (r >= r1) & (r <= r2) & (np.abs(u) <= W)
    def at(theta_deg, rad):
        th = np.radians(theta_deg)
        return bilinear(img, c[0] + rad * np.sin(th), c[1] - rad * np.cos(th))
    if delta is None: delta = 2 * W + 12
    rr = r[m]; uu = u[m]; tt = t[m]
    src = at(tt + delta, rr)
    A = at(ang - W, rr) - at(ang - W + delta, rr)
    B = at(ang + W, rr) - at(ang + W + delta, rr)
    f = ((uu + W) / (2 * W))[:, None]
    out = img.copy()
    out[m] = src + A * (1 - f) + B * f
    return out

def speck_fill(img, c, R, thr, win=11):
    """Remove small dark specks inside a knob: pixels much darker than their local median."""
    x0, y0 = int(c[0] - R - win), int(c[1] - R - win)
    x1, y1 = int(c[0] + R + win + 1), int(c[1] + R + win + 1)
    sub = lum(img[y0:y1, x0:x1])
    h = win // 2
    pad = np.pad(sub, h, mode='edge')
    win_stack = np.lib.stride_tricks.sliding_window_view(pad, (win, win))
    med = np.median(win_stack.reshape(sub.shape[0], sub.shape[1], -1), axis=2)
    xs, ys = grid(sub.shape)
    inside = np.hypot(xs + x0 - c[0], ys + y0 - c[1]) < R
    spots = inside & (sub < med - thr)
    m = np.zeros(img.shape[:2], bool); m[y0:y1, x0:x1] = dilate(spots, 2) & dilate(inside, 0)
    if not m.any(): return img
    return harmonic_fill(img, m, iters=200, noise_from=1.0)

def dark_outliers(L, c, R, thr):
    """Pixels inside a cap that are much darker than their ring neighbourhood (pointer remnants)."""
    xs, ys = grid(L.shape)
    r = np.hypot(xs - c[0], ys - c[1]); t = np.degrees(np.arctan2(xs - c[0], -(ys - c[1]))) % 360
    out = np.zeros(L.shape, bool)
    inside = r < R
    yy, xx = np.nonzero(inside)
    for y, x in zip(yy, xx):
        ring = inside & (np.abs(r - r[y, x]) < 1.5)
        dt = np.abs(((t - t[y, x] + 180) % 360) - 180)
        nb = ring & (dt < 45) & (dt > 6)
        if nb.sum() > 6 and L[y, x] < np.median(L[nb]) - thr: out[y, x] = True
    return dilate(out, 1)

def ray_mask(shape, c, ang, r1, r2, hw):
    xs, ys = grid(shape)
    dx, dy = xs - c[0], ys - c[1]
    ux, uy = math.sin(math.radians(ang)), -math.cos(math.radians(ang))
    along = dx * ux + dy * uy
    perp = np.abs(-dx * uy + dy * ux)
    return (along >= r1) & (along <= r2) & (perp <= hw)

def rot_fill(img, mask, c, deltas=None, hub_r=11):
    """Fill masked pixels with the same radius at another angle (radially symmetric parts)."""
    xs, ys = grid(mask.shape)
    band = dilate(mask, 3) & ~mask
    if deltas is None: deltas = [d for d in range(-70, 71) if abs(d) >= 14]
    def sample(delta):
        t = math.radians(delta); ct, st = math.cos(t), math.sin(t)
        dx, dy = xs - c[0], ys - c[1]
        return bilinear(img, c[0] + dx * ct - dy * st, c[1] + dx * st + dy * ct)
    best, bd = 1e18, deltas[0]
    for d in deltas:
        s = sample(d)
        err = np.mean((s[band] - img[band]) ** 2)
        if err < best: best, bd = err, d
    s = sample(bd)
    out = img.copy(); out[mask] = s[mask]
    # near the hub a rotation barely moves pixels, so it would copy the pointer onto itself
    hub = mask & (np.hypot(xs - c[0], ys - c[1]) < hub_r)
    if hub.any(): out = harmonic_fill(out, dilate(hub, 1) & dilate(mask, 1), iters=200)
    return out

def harmonic_fill(img, mask, iters=400, noise_from=None, seed=1):
    out = img.copy()
    ys, xs = np.nonzero(mask)
    if len(ys) == 0: return out
    y0, y1, x0, x1 = max(ys.min() - 2, 0), ys.max() + 3, max(xs.min() - 2, 0), xs.max() + 3
    sub = out[y0:y1, x0:x1].copy(); m = mask[y0:y1, x0:x1]
    # start from the mean of the border to converge faster
    border = dilate(m, 2) & ~m
    sub[m] = sub[border].mean(axis=0)
    for _ in range(iters):
        avg = (np.roll(sub, 1, 0) + np.roll(sub, -1, 0) + np.roll(sub, 1, 1) + np.roll(sub, -1, 1)) / 4
        sub[m] = avg[m]
    # add back grain so the patch does not look airbrushed
    rng = np.random.default_rng(seed)
    ref = out[y0:y1, x0:x1][border]
    sd = float(np.std(ref - ref.mean(axis=0))) * 0.55 if noise_from is None else noise_from
    sub[m] += rng.normal(0, sd, (int(m.sum()), 1)).astype(np.float32)
    out[y0:y1, x0:x1] = sub
    return out

def feather(shape, n):
    h, w = shape[:2]
    ys, xs = np.mgrid[0:h, 0:w]
    d = np.minimum(np.minimum(xs, w - 1 - xs), np.minimum(ys, h - 1 - ys)).astype(np.float32)
    return np.clip(d / n, 0, 1)

def colour_at(img, mask):
    return [int(v) for v in np.clip(img[mask].mean(axis=0), 0, 255)]

def darkest(img, mask, frac=0.3):
    L = lum(img)[mask]; px = img[mask]
    idx = np.argsort(L)[: max(3, int(len(L) * frac))]
    return [int(v) for v in px[idx].mean(axis=0)]

def rgb_to_hsv(a):
    a = a / 255.0
    mx = a.max(axis=2); mn = a.min(axis=2); d = mx - mn
    h = np.zeros_like(mx)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    nz = d > 1e-6
    rm = nz & (mx == r); gm = nz & (mx == g) & ~rm; bm = nz & ~rm & ~gm
    h[rm] = ((g - b)[rm] / d[rm]) % 6; h[gm] = (b - r)[gm] / d[gm] + 2; h[bm] = (r - g)[bm] / d[bm] + 4
    h = h * 60
    s = np.where(mx > 0, d / np.maximum(mx, 1e-6), 0)
    return h, s, mx

def hsv_to_rgb(h, s, v):
    h = (h % 360) / 60; i = np.floor(h).astype(int) % 6; f = h - np.floor(h)
    p = v * (1 - s); q = v * (1 - s * f); t = v * (1 - s * (1 - f))
    r = np.choose(i, [v, q, p, p, t, v]); g = np.choose(i, [t, v, v, q, p, p]); b = np.choose(i, [p, p, t, v, v, q])
    return np.dstack([r, g, b]) * 255

layout = {}

def erode(m, n):
    return ~dilate(~m, n)

def component(m, seed):
    """Connected region of mask m containing (or nearest to) seed=(x, y)."""
    from collections import deque
    ys, xs = np.nonzero(m)
    if len(ys) == 0: return m.copy()
    i = int(np.argmin((xs - seed[0]) ** 2 + (ys - seed[1]) ** 2))
    out = np.zeros_like(m); q = deque([(ys[i], xs[i])])
    while q:
        y, x = q.popleft()
        if y < 0 or x < 0 or y >= m.shape[0] or x >= m.shape[1] or out[y, x] or not m[y, x]: continue
        out[y, x] = True; q.extend(((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)))
    return out

def disc_alpha(shape, c, r):
    xs, ys = grid(shape)
    return np.clip(r + 0.5 - np.hypot(xs - c[0], ys - c[1]), 0, 1)

def find_box(img, x_lo, x_hi, y_lo=0, y_hi=None, thr=40, pad=3):
    """Bounding box of whatever differs clearly from the page colour inside a column band."""
    sub = img[y_lo:y_hi, x_lo:x_hi]
    page = np.median(np.concatenate([img[:4].reshape(-1, 3), img[-4:].reshape(-1, 3)]), axis=0)
    m = np.abs(sub - page).sum(axis=2) > thr
    cols = np.nonzero(m.sum(axis=0) > 25)[0]; rows = np.nonzero(m.sum(axis=1) > 25)[0]
    return (int(x_lo + cols.min() - pad), int(y_lo + rows.min() - pad), int(x_lo + cols.max() + 1 + pad), int(y_lo + rows.max() + 1 + pad))

# ------------------------------------------------------------------------------------------ toggles
def lever_assets(img, nut, tip, half_w, name, baked_up=True):
    """Bat toggle. The artwork shows one position (baked_up says which); this makes a patch showing the
    other one: the switch mirrored about its nut, the old tip replaced by paint from beside it."""
    if not baked_up:
        H = img.shape[0]
        r = lever_assets(img[::-1].copy(), (nut[0], H - 1 - nut[1]), H - 1 - tip, half_w, name, True)
        p = Image.open(os.path.join(OUT, name + '_flip.png'))
        p.transpose(Image.FLIP_TOP_BOTTOM).save(os.path.join(OUT, name + '_flip.png'))
        x, y, w, h = r['patch']
        return {'patch': [x, H - (y + h), w, h], 'bakedUp': False}
    nx, ny = int(round(nut[0])), int(round(nut[1]))
    R = 22
    box = img[ny - R:ny + R, nx - R:nx + R]
    bg = np.median(np.concatenate([box[:3].reshape(-1, 3), box[:, :3].reshape(-1, 3), box[:, -3:].reshape(-1, 3)]), axis=0)
    fg = np.abs(box - bg).sum(axis=2) > 45
    fg = component(erode(dilate(fg, 1), 1), (R, R))
    ys, xs = np.nonzero(fg)
    cx = nx - R + (xs.min() + xs.max()) / 2.0
    D = float(xs.max() - xs.min())
    cy = ny - R + ys.max() - D / 2.0
    top = min(float(tip), ny - R + float(ys.min()))
    h = int(math.ceil(cy - top)) + 2
    hw = int(math.ceil(D / 2)) + 3
    x0, x1 = int(round(cx)) - hw, int(round(cx)) + hw + 1
    icy = int(round(cy))
    y0, y1 = icy - h, icy + h + 1
    patch = img[y0:y1, x0:x1].copy()
    # 1) above the ring: paint from beside the switch (whichever side is plainer), same rows
    ring_top = int(math.floor(cy - D / 2)) - 1
    shift = 2 * hw + 4
    cands = [img[y0:ring_top, x0 + s:x1 + s] for s in (shift, -shift) if 0 <= x0 + s and x1 + s <= img.shape[1]]
    src = min(cands, key=lambda c: float(np.std(lum(c))))
    patch[:ring_top - y0] = src
    # 2) mirrored switch: whole ring, plus the lever tip below it
    flip = img[y0:y1, x0:x1][::-1].copy()
    pxs, pys = grid(patch.shape)
    d = np.hypot(pxs - (cx - x0), pys - (cy - y0))
    a_ring = np.clip(D / 2 + 2.5 - d, 0, 1)
    tipdiff = np.abs(flip - bg).sum(axis=2)
    a_tip = np.clip((tipdiff - 25) / 50, 0, 1) * (pys > cy - y0) * (np.abs(pxs - (cx - x0)) <= half_w + 1)
    a = np.maximum(a_ring, a_tip)[..., None]
    patch = patch * (1 - a) + flip * a
    save(patch, name + '_flip.png', feather(patch.shape, 2))
    return {'patch': [x0, y0, x1 - x0, y1 - y0], 'bakedUp': True}

# ------------------------------------------------------------------------------------------ lamps
def lamp_is_lit(img, c, r):
    xs, ys = grid(img.shape[:2])
    m = np.hypot(xs - c[0], ys - c[1]) < max(2.0, r * 0.45)
    h, s, v = rgb_to_hsv(img[m][None])
    mv, ms = float(np.mean(v)), float(np.mean(s))
    return bool((ms > 0.45 and mv > 0.6) or (mv > 0.9 and ms > 0.25)), mv, ms

LIT = {}  # kind -> RGB crop of a lit lamp (taken from the artwork) for lamps the artwork shows unlit

def lamp_assets(img, c, r, name, kind):
    """The alternate look of a lamp: dimmed if the artwork shows it lit, lit (borrowed from a lit lamp of
    the same kind elsewhere in the artwork) if it shows it unlit."""
    x0, y0, x1, y1 = int(c[0] - r), int(c[1] - r), int(c[0] + r + 1), int(c[1] + r + 1)
    p = img[y0:y1, x0:x1].copy()
    lit, v, s = lamp_is_lit(img, c, r)
    xs, ys = grid(p.shape)
    d = np.hypot(xs - (c[0] - x0), ys - (c[1] - y0))
    a = np.clip((r - d) / (r * 0.35), 0, 1)
    if lit:
        g = lum(p)[..., None]
        alt = (p * 0.35 + g * 0.65) * (0.42 if kind != 'led' else 0.6) + 12
    else:
        srcp = LIT[kind]
        alt = np.asarray(Image.fromarray(np.clip(srcp, 0, 255).astype(np.uint8)).resize((x1 - x0, y1 - y0), Image.LANCZOS), np.float32)
        # keep the lamp's own bezel: only the inner part comes from the lit donor
        a = a * np.clip((r * 0.78 - d) / 2.0, 0, 1) if kind != 'led' else a
    save(alt, name + '_alt.png', a)
    print(f'  lamp {name}: {"lit" if lit else "unlit"} (v {v:.2f} s {s:.2f})')
    return {'rect': [x0, y0, x1 - x0, y1 - y0], 'lit': lit}

# ------------------------------------------------------------------------------------------ knobs
KINDS = {  # radii as fractions of the knob radius R
    'cream':   dict(det=(0.14, 0.70), erase=(0.10, 1.12), wedge=12, hub=0.27, speck=(0.8, 24)),
    'gold':    dict(det=(0.55, 1.04), erase=(0.50, 1.20), wedge=8,  hub=None, speck=(0.6, 30)),
    'chrome':  dict(det=(0.25, 0.95), erase=(0.16, 1.07), wedge=16, hub=0.23, speck=(0.6, 48)),
    'ampgold': dict(det=(0.20, 0.97), erase=(0.20, 1.01), wedge=17, hub=None, speck=None),
}

def measure_pointer(L, c, ang, rmax):
    """Where the painted pointer actually is along its ray, and how wide it is."""
    a = math.radians(ang); ux, uy = math.sin(a), -math.cos(a)
    rs = np.arange(0, rmax, 0.5)
    on = bilinear(L[..., None], c[0] + rs * ux, c[1] + rs * uy)[..., 0]
    offs = []
    for da in (-25, 25):
        b = math.radians(ang + da)
        offs.append(bilinear(L[..., None], c[0] + rs * math.sin(b), c[1] - rs * math.cos(b))[..., 0])
    diff = np.mean(offs, axis=0) - on
    k = int(np.argmax(diff)); thr = max(10.0, 0.35 * float(diff[k]))
    i0 = k; i1 = k
    while i0 > 0 and diff[i0 - 1] > thr: i0 -= 1
    while i1 < len(rs) - 1 and diff[i1 + 1] > thr: i1 += 1
    r1, r2 = float(rs[i0]), float(rs[i1])
    # width: perpendicular profile at the middle of the run
    rm = (r1 + r2) / 2; ps = np.arange(-6, 6.01, 0.25)
    prof = bilinear(L[..., None], c[0] + rm * ux - ps * uy, c[1] + rm * uy + ps * ux)[..., 0]
    depth = np.median(prof) - prof
    w = float((depth > depth.max() / 2).sum() * 0.25)
    return round(r1, 1), round(r2, 1), round(float(np.clip(w, 2.2, 7.0)), 1)

def refine_sym(L, c, R, search=5):
    """Knob centre: the point about which the knob is most nearly symmetric under a half turn. Robust to
    flutes and knurls, and a linear lighting gradient does not move the optimum."""
    ys_, xs_ = np.mgrid[-R:R + 1:1.5, -R:R + 1:1.5]
    keep = (np.hypot(xs_, ys_) < 0.92 * R) & (np.hypot(xs_, ys_) > 0.15 * R)
    vx, vy = xs_[keep], ys_[keep]
    best, bc = 1e18, c
    for dy in np.arange(-search, search + 0.01, 0.5):
        for dx in np.arange(-search, search + 0.01, 0.5):
            cx, cy = c[0] + dx, c[1] + dy
            a = bilinear(L[..., None], cx + vx, cy + vy)[..., 0]; b = bilinear(L[..., None], cx - vx, cy - vy)[..., 0]
            sc = float(np.mean(np.abs(a - b)))
            if sc < best: best, bc = sc, (cx, cy)
    return bc

def pointer_knob(img, c0, kind, R, search=4):
    """Erases a painted pointer from a knob; returns the new image and the knob's layout entry."""
    k = KINDS[kind]
    L = lum(img)
    c = refine_sym(L, c0, R, search)
    d0, d1 = k['det'][0] * R, k['det'][1] * R
    ang, _ = find_pointer(L, c, d0, d1)
    r1, r2, w = measure_pointer(L, c, ang, k['erase'][1] * R)
    col = darkest(img, ray_mask(L.shape, c, ang, max(0, r1), r2, 1.2), 0.3)
    img = wedge_fill(img, c, ang, k['erase'][0] * R, k['erase'][1] * R, k['wedge'])
    if k['speck']:
        img = speck_fill(img, c, R * k['speck'][0], k['speck'][1])
    if k['hub']:
        xs_, ys_ = grid(L.shape)
        img = harmonic_fill(img, np.hypot(xs_ - c[0], ys_ - c[1]) < k['hub'] * R, iters=300, noise_from=1.2)
    return img, {'c': [round(float(c[0]), 1), round(float(c[1]), 1)], 'r': R, 'orig': ang, 'pointer': col, 'r1': r1, 'r2': r2, 'w': w}

def unify(knobs):
    """Knobs of one group share pointer length and width (the median of what was measured)."""
    ks = [k for k in knobs if 'r1' in k]
    if len(ks) < 2: return
    for key in ('r1', 'r2', 'w'):
        med = float(np.median([k[key] for k in ks]))
        for k in ks: k[key] = round(med, 1)

def chicken_knob(img, c0, name, idx):
    c = refine_center(lum(img), c0, 25, 3)
    h_, s_, v_ = rgb_to_hsv(img)
    paint = ((h_ > 220) & (h_ < 330) & (s_ > 0.12)) | (v_ < 0.42)
    blob = component(dilate(erode(erode(dilate(~paint, 3), 3), 3), 3), c)
    yy, xx = np.nonzero(blob)
    c = (float(xx.mean()), float(yy.mean()))
    th = np.degrees(np.arctan2(xx - c[0], c[1] - yy)) % 360
    dist = np.hypot(xx - c[0], yy - c[1])
    ext = [dist[(th >= a0) & (th < a0 + 10)].max() for a0 in range(0, 360, 10) if ((th >= a0) & (th < a0 + 10)).any()]
    R = float(np.median(ext)) + 0.5
    ang, _ = find_pointer(lum(img), c, 10, R - 3)
    sx0, sy0 = int(c[0] - R - 2), int(c[1] - R - 2)
    sx1, sy1 = int(c[0] + R + 3), int(c[1] + R + 3)
    spr = img[sy0:sy1, sx0:sx1].copy()
    sname = f'{name}_knob{idx}.png'
    save(spr, sname, disc_alpha(spr.shape, (c[0] - sx0, c[1] - sy0), R))
    return {'c': [round(c[0], 1), round(c[1], 1)], 'r': round(R, 1), 'orig': ang, 'sprite': sname, 'spriteRect': [sx0, sy0, sx1 - sx0, sy1 - sy0]}

# ======================================================================================= AMP
sheet = load(os.path.join(SRC, 'HD AMP.webp'))
AX0, AY0, AX1, AY1 = 12, 15, 1424, 406
amp = sheet[AY0:AY1, AX0:AX1].copy()
loc = lambda x, y: (x - AX0, y - AY0)
amp_layout = {'size': [AX1 - AX0, AY1 - AY0], 'knobs': [], 'vu': []}
print('amp')
for x in (189, 385, 586, 790, 990, 1191):
    amp, kn = pointer_knob(amp, loc(x, 281), 'ampgold', 38, search=5)
    amp_layout['knobs'].append(kn)
    print('  knob', kn['c'], 'ptr', kn['orig'], kn['r1'], kn['r2'], kn['w'])

L = lum(amp)
for (px, py) in ((1333, 262), (1334, 352)):
    pv = loc(px, py)
    ang, _ = find_pointer(L, pv, 8, 28)
    if ang > 180: ang -= 360
    m = ray_mask(L.shape, pv, ang, 3, 32, 2.0)
    col = darkest(amp, m)
    xs, ys = grid(m.shape)
    mir = bilinear(amp, 2 * pv[0] - xs, ys)
    amp[m] = mir[m]
    L = lum(amp)
    amp_layout['vu'].append({'pivot': [round(pv[0], 1), round(pv[1], 1)], 'len': 33, 'orig': ang, 'colour': col})
    print('  vu', pv, ang)

# channel plate: lift pill sprites (Glass is lit in the artwork), then clear the plate under them
PX0, PX1 = 1267, 1358
pill_rows = [(65, 86), (90, 111), (114, 135), (139, 160)]
def pill_sprite(y0, y1):
    p = sheet[y0:y1, PX0:PX1].copy()
    clean = p[:, 10:13].mean(axis=1, keepdims=True)
    p[:, 13:-13] = clean
    return p
pill_on = pill_sprite(*pill_rows[0]); pill_off = pill_sprite(*pill_rows[1])
h, w = pill_off.shape[:2]; rr = h / 2 - 0.5
ys_, xs_ = np.mgrid[0:h, 0:w]
cxx = np.clip(xs_, rr, w - 1 - rr)
pa = np.clip(rr + 0.5 - np.hypot(xs_ - cxx, ys_ - (h - 1) / 2), 0, 1)
save(pill_off, 'pill_off.png', pa); save(pill_on, 'pill_on.png', pa)
txt = sheet[94:108, 1285:1340]
pill_text = [int(v) for v in txt[lum(txt) < np.percentile(lum(txt), 12)].mean(axis=0)]
qx0, qy0 = loc(PX0 - 3, 61); qx1, qy1 = loc(PX1 + 3, 164)
for yy in range(qy0, qy1):
    left = amp[yy, qx0 - 4:qx0].mean(axis=0); right = amp[yy, qx1:qx1 + 4].mean(axis=0)
    t = np.linspace(0, 1, qx1 - qx0)[:, None]
    amp[yy, qx0:qx1] = left * (1 - t) + right * t
amp[qy0:qy1, qx0:qx1] += np.random.default_rng(3).normal(0, 3.0, (qy1 - qy0, qx1 - qx0, 1)).astype(np.float32)
amp_layout['pills'] = [[PX0 - AX0, y0 - AY0, PX1 - PX0, y1 - y0] for (y0, y1) in pill_rows]
amp_layout['pillText'] = pill_text

# lamps: a lit donor for each kind first (drive's jewel and LED are lit in the pedal artwork)
ped_sheet = load(os.path.join(SRC, 'HD pedal _ 01.webp'))
post_sheet = load(os.path.join(SRC, 'HD post pedals.webp'))
LIT['jewel'] = ped_sheet[550 - 18:550 + 19, 456 - 18:456 + 19].copy()
LIT['led'] = ped_sheet[580 - 6:580 + 7, 550 - 6:550 + 7].copy()

amp_layout['bright'] = lever_assets(amp, loc(75, 237), loc(75, 250)[1], 7, 'amp_bright', baked_up=False)
amp_layout['boost'] = lamp_assets(amp, loc(76, 344), 20, 'amp_boost', 'jewel')
unify(amp_layout['knobs'])
save(amp, 'amp.png', feather(amp.shape, 3))
layout['amp'] = amp_layout

# ======================================================================================== EQ
EX0, EY0, EX1, EY1 = 10, 416, 1423, 698
eq = sheet[EY0:EY1, EX0:EX1].copy()
eloc = lambda x, y: (x - EX0, y - EY0)
print('eq')
Lq = lum(eq)
tracks = []
for x in (100, 209, 318, 427, 536, 645, 754, 863, 972):
    lx = x - EX0
    band = Lq[eloc(0, 485)[1]:eloc(0, 530)[1], lx - 9:lx + 10].mean(axis=0)
    dark = np.clip(band.max() - band - 0.5 * (band.max() - band.min()), 0, None)
    tracks.append(round(lx - 9 + float((dark * np.arange(len(band))).sum() / dark.sum()), 1))
print('  tracks', tracks)
# thumb sprite from the first fader (rounded rect 40x23, centre y 554.5 in the sheet)
TW, TH, TCY = 40, 23, 554.5
tcx = tracks[0] + EX0
tx0, ty0 = int(round(tcx - TW / 2)) - 1, int(round(TCY - TH / 2)) - 1
thumb = sheet[ty0:ty0 + TH + 2, tx0:tx0 + TW + 2].copy()
h, w = thumb.shape[:2]; rr = 8.0
ys_, xs_ = np.mgrid[0:h, 0:w].astype(np.float32)
cxx = np.clip(xs_, rr + 1, w - 2 - rr); cyy = np.clip(ys_, rr + 1, h - 2 - rr)
save(thumb, 'eq_thumb.png', np.clip(rr + 0.5 - np.hypot(xs_ - cxx, ys_ - cyy), 0, 1))
lm = np.zeros(sheet.shape[:2], bool); lm[556:561, 150:190] = True
line_col = darkest(sheet, lm, 0.25)
# erase thumbs: the track and its ticks repeat every 13 px, so rebuild from 3 periods higher up
PERIOD = 13
# Each fader strip is periodic in y (ticks every 13 px, the track is constant), so the part under the thumb is
# rebuilt from a template: per column and tick phase, the median of the clean rows above and below the thumb.
TICK0 = 481
for tx in tracks:
    x0, x1 = int(tx) - 27, int(tx) + 31
    y0, y1 = eloc(0, 534)[1], eloc(0, 588)[1]
    clean = [y for y in list(range(eloc(0, 486)[1], y0 - 1)) + list(range(y1 + 1, eloc(0, 633)[1]))]
    tmpl = np.zeros((PERIOD, x1 - x0, 3), np.float32)
    for ph in range(PERIOD):
        rows = [y for y in clean if (y + EY0 - TICK0) % PERIOD == ph]
        tmpl[ph] = np.median(eq[rows, x0:x1], axis=0)
    def fill(y): return tmpl[(y + EY0 - TICK0) % PERIOD]
    # brightness: match the real rows just above and below (smoothed across columns)
    def offset(ys):
        d = np.mean([eq[y, x0:x1] - fill(y) for y in ys], axis=0)
        k = 11; ker = np.ones(k) / k
        return np.stack([np.convolve(np.pad(d[:, c], k // 2, mode='edge'), ker, 'valid') for c in range(3)], axis=1)
    top, bot = offset(range(y0 - 6, y0)), offset(range(y1, y1 + 6))
    rng = np.random.default_rng(int(tx))
    for y in range(y0, y1):
        t = (y - y0) / (y1 - y0 - 1)
        eq[y, x0:x1] = fill(y) + top * (1 - t) + bot * t + rng.normal(0, 0.8, (x1 - x0, 1))
# erase the connecting line between faders: plain panel one period higher
ly0, ly1 = eloc(0, 555)[1], eloc(0, 563)[1]
for x in range(eloc(75, 0)[0], eloc(1010, 0)[0]):
    if min(abs(x - t) for t in tracks) > 26:
        eq[ly0:ly1, x] = eq[ly0 - PERIOD:ly1 - PERIOD, x]
eq_layout = {'size': [EX1 - EX0, EY1 - EY0], 'tracks': tracks,
             'zeroY': round(TCY - EY0, 1), 'travel': 78, 'thumb': [TW + 2, TH + 2], 'lineOffset': 3.5, 'lineColour': line_col, 'cuts': []}
for x in (1100, 1220):
    eq, kn = pointer_knob(eq, eloc(x, 560), 'chrome', 30, search=5)
    eq_layout['cuts'].append(kn)
    print('  cut knob', kn['c'], kn['orig'], kn['r1'], kn['r2'])
unify(eq_layout['cuts'])
eq_layout['lamp'] = lamp_assets(eq, eloc(1334, 554), 16, 'eq_lamp', 'jewel')
eq_layout['namRow'] = [360 - EX0, 429 - EY0, 840, 28]
save(eq, 'eq.png', feather(eq.shape, 3))
layout['eq'] = eq_layout

# =================================================================================== PEDALS
FS_PRE, FS_POST = 76, 84
pedal_defs = {
    'comp':    {'sheet': 'pre', 'band': (0, 366), 'knobs': [((109, 252), 'cream', 48), ((257, 252), 'cream', 48), ((109, 406), 'cream', 48), ((257, 406), 'cream', 48)],
                'jewel': ((92, 550), 18), 'led': (182, 580), 'fs': ((182, 631), FS_PRE)},
    'drive':   {'sheet': 'pre', 'band': (366, 735), 'knobs': [((476, 248), 'gold', 47), ((625, 248), 'gold', 47), ((476, 402), 'gold', 47), ((625, 402), 'gold', 47)],
                'jewel': ((456, 550), 18), 'led': (550, 580), 'fs': ((550, 631), FS_PRE), 'toggle': ((645, 550), 536, True)},
    'fuzz':    {'sheet': 'pre', 'band': (735, 1100), 'knobs': [((842, 255), 'chicken', 0), ((991, 255), 'chicken', 0), ((917, 407), 'chicken', 0)],
                'jewel': ((1012, 549), 18), 'led': (917, 580), 'fs': ((917, 631), FS_PRE), 'toggle': ((820, 549), 536, True)},
    'mod':     {'sheet': 'pre', 'band': (1100, 1468), 'knobs': [((1210, 277), 'chrome', 47), ((1361, 277), 'chrome', 47), ((1285, 430), 'chrome', 47)],
                'jewel': ((1380, 549), 16), 'led': (1285, 580), 'fs': ((1285, 631), FS_PRE), 'toggle': ((1187, 549), 562, False),
                'combo': (1145, 122, 1425, 155), 'comboText': (1158, 126, 1300, 152)},
    'doubler': {'sheet': 'post', 'band': (0, 430), 'knobs': [((130, 262), 'cream', 55), ((295, 262), 'cream', 55), ((130, 431), 'cream', 55), ((295, 431), 'cream', 55)],
                'jewel': ((112, 592), 20), 'led': (211, 625), 'fs': ((212, 682), FS_POST)},
    'echo':    {'sheet': 'post', 'band': (430, 860), 'knobs': [((560, 265), 'gold', 54), ((724, 265), 'gold', 54), ((560, 431), 'gold', 54), ((724, 431), 'gold', 54)],
                'jewel': ((537, 592), 20), 'led': (641, 625), 'fs': ((642, 682), FS_POST), 'toggle': ((748, 597), 611, False)},
    'reverb':  {'sheet': 'post', 'band': (860, 1339), 'knobs': [((991, 290), 'chrome', 54), ((1155, 290), 'chrome', 54), ((1072, 459), 'chrome', 54)],
                'jewel': ((1178, 592), 17), 'led': (1072, 626), 'fs': ((1072, 682), FS_POST), 'toggle': ((965, 595), 609, False),
                'combo': (915, 115, 1230, 152), 'comboText': (935, 120, 1050, 148)},
}
ped_layout = {}
for name, d in pedal_defs.items():
    full = ped_sheet if d['sheet'] == 'pre' else post_sheet
    x0, y0, x1, y1 = find_box(full, *d['band'])
    img = full[y0:y1, x0:x1].copy()
    print(name, (x0, y0, x1, y1))
    pl = {'size': [x1 - x0, y1 - y0], 'knobs': []}
    loc = lambda p: (p[0] - x0, p[1] - y0)
    for i, (kc, kind, R) in enumerate(d['knobs']):
        if kind == 'chicken':
            kn = chicken_knob(img, loc(kc), name, i)
        else:
            img, kn = pointer_knob(img, loc(kc), kind, R)
        pl['knobs'].append(kn)
        print('  knob', kn['c'], 'ptr', kn['orig'], kn.get('r1'), kn.get('r2'), kn.get('w'))
    unify(pl['knobs'])
    jc, jr = d['jewel']
    pl['jewel'] = lamp_assets(img, loc(jc), jr, f'{name}_jewel', 'jewel')
    pl['led'] = lamp_assets(img, loc(d['led']), 7, f'{name}_led', 'led')
    (fc, fsz) = d['fs']; fc = loc(fc)
    pl['footswitch'] = [round(fc[0] - fsz / 2), round(fc[1] - fsz / 2), fsz, fsz]
    if 'toggle' in d:
        (tc, tip, up) = d['toggle']
        pl['toggle'] = lever_assets(img, loc(tc), tip - y0, 7, f'{name}_toggle', baked_up=up)
    if 'combo' in d:
        cx0, cy0, cx1, cy1 = d['combo']; pl['combo'] = [cx0 - x0, cy0 - y0, cx1 - cx0, cy1 - cy0]
        tx0, ty0, tx1, ty1 = d['comboText']
        m = np.zeros(img.shape[:2], bool); m[ty0 - y0:ty1 - y0, tx0 - x0:tx1 - x0] = True
        sub = img[m]; Ls = lum(sub[None])[0]
        pl['comboTextColour'] = [int(v) for v in sub[Ls < np.percentile(Ls, 6)].mean(axis=0)]
        pl['comboText'] = [tx0 - x0, ty0 - y0, tx1 - tx0, ty1 - ty0]
        img = harmonic_fill(img, m, iters=500, noise_from=0.8)
    save(img, f'pedal_{name}.png', feather(img.shape, 4))
    ped_layout[name] = pl
layout['pedals'] = ped_layout

# =================================================================================== CABS
cab_layout = {}
CX0, CY0, CX1, CY1 = 26, 72, 891, 690
cabs = {
    'cab1x12': ('cabinet_single.webp', [((457, 380), 230)], (458, 340), None),
    'cab2x12': ('dual cabinet.webp',   [((275, 382), 172), ((640, 382), 172)], (275, 352), (365, 0)),
    'cab4x12': ('Cabinet 4x12.webp',   [((281, 256), 124), ((637, 256), 124), ((281, 506), 124), ((637, 506), 124)], (274, 254), (0, 250)),
}
for cname, (fname, speakers, dot, copy_off) in cabs.items():
    full = load(os.path.join(SRC, 'cabinet', fname))
    Lc = lum(full)
    # refine the mic dot: it is a bright white ring
    m = np.zeros(Lc.shape, bool)
    xs, ys = grid(Lc.shape)
    m = np.hypot(xs - dot[0], ys - dot[1]) < 21
    # include the dot's drop shadow
    m |= np.hypot(xs - dot[0] - 2, ys - dot[1] - 3) < 22
    if copy_off is not None:
        # copy the same region from an untouched speaker
        src = bilinear(full, xs + copy_off[0], ys + copy_off[1])
        full[m] = src[m]
    else:
        full = rot_fill(full, m, speakers[0][0], [d for d in range(-120, 121, 2) if abs(d) >= 40])
    crop = full[CY0:CY1, CX0:CX1]
    save(crop, f'{cname}.png', feather(crop.shape, 3))
    sp = speakers[0]
    cab_layout[cname] = {'size': [CX1 - CX0, CY1 - CY0], 'speaker': [sp[0][0] - CX0, sp[0][1] - CY0, sp[1]]}
layout['cabs'] = cab_layout

# ================================================================================ HEADER
def cpp_col(c): return 'juce::Colour (%d, %d, %d)' % tuple(c[:3])
def rect(r): return 'juce::Rectangle<float> (%g, %g, %g, %g)' % tuple(r)
L_ = []
w = L_.append
w('// Generated by Tools/build_skin.py from the reference artwork. Do not edit by hand.')
w('// All coordinates are in native artwork pixels; the images are stored at a higher density (see upscale_skin.py).')
w('#pragma once')
w('#include <juce_graphics/juce_graphics.h>')
w('namespace london::skin {')
w('struct PointerKnob { juce::Point<float> c; float r, origDeg; bool sprite; juce::Colour pointer; float r1, r2, width; const char* spriteName; juce::Rectangle<float> spriteRect; };')
w('/** A bat toggle: the artwork shows it up (bakedUp) or down; patch shows the other position. */')
w('struct Lever { juce::Rectangle<float> patch; bool bakedUp; };')
w('/** A lamp: the artwork shows it lit or not; the "_alt" image shows the other state. */')
w('struct LampSpot { juce::Rectangle<float> rect; bool lit; };')
def knob_line(k):
    if 'sprite' in k:
        return '{ { %g, %g }, %g, %g, true, juce::Colour(), 0, 0, 0, "%s", %s }' % (k['c'][0], k['c'][1], k['r'], k['orig'], k['sprite'].replace('.', '_').replace('-', ''), rect(k['spriteRect']))
    return '{ { %g, %g }, %g, %g, false, %s, %g, %g, %g, nullptr, {} }' % (k['c'][0], k['c'][1], k['r'], k['orig'], cpp_col(k['pointer']), k['r1'], k['r2'], k['w'])
def lever_line(l): return '{ %s, %s }' % (rect(l['patch']), 'true' if l['bakedUp'] else 'false')
def lamp_line(l): return '{ %s, %s }' % (rect(l['rect']), 'true' if l['lit'] else 'false')

a = layout['amp']
w('namespace amp {')
w('constexpr float width = %d, height = %d;' % tuple(a['size']))
w('inline const PointerKnob knobs[6] = { %s };' % ', '.join(knob_line(k) for k in a['knobs']))
w('struct Vu { juce::Point<float> pivot; float length, origDeg; juce::Colour colour; };')
w('inline const Vu vu[2] = { %s };' % ', '.join('{ { %g, %g }, %g, %g, %s }' % (v['pivot'][0], v['pivot'][1], v['len'], v['orig'], cpp_col(v['colour'])) for v in a['vu']))
w('inline const juce::Rectangle<float> pills[4] = { %s };' % ', '.join(rect(p) for p in a['pills']))
w('inline const juce::Colour pillText = %s;' % cpp_col(a['pillText']))
w('inline const Lever bright = %s;' % lever_line(a['bright']))
w('inline const LampSpot boost = %s;' % lamp_line(a['boost']))
w('}')

e = layout['eq']
w('namespace eq {')
w('constexpr float width = %d, height = %d;' % tuple(e['size']))
w('inline const float tracks[9] = { %s };' % ', '.join('%g' % t for t in e['tracks']))
w('constexpr float zeroY = %g, travel = %g, thumbW = %g, thumbH = %g, lineOffset = %g;' % (e['zeroY'], e['travel'], e['thumb'][0], e['thumb'][1], e['lineOffset']))
w('inline const juce::Colour lineColour = %s;' % cpp_col(e['lineColour']))
w('inline const PointerKnob cuts[2] = { %s };' % ', '.join(knob_line(k) for k in e['cuts']))
w('inline const LampSpot lamp = %s;' % lamp_line(e['lamp']))
w('inline const juce::Rectangle<float> namRow = %s;' % rect(e['namRow']))
w('}')

w('struct Pedal { float width, height; int numKnobs; PointerKnob knobs[4]; LampSpot jewel, led; juce::Rectangle<float> footswitch;')
w('               bool hasToggle; Lever toggle; bool hasCombo; juce::Rectangle<float> combo, comboText; juce::Colour comboTextColour; };')
for pname, p in layout['pedals'].items():
    ks = [knob_line(k) for k in p['knobs']]
    while len(ks) < 4: ks.append('{}')
    tog = lever_line(p['toggle']) if 'toggle' in p else '{}'
    combo = 'true, %s, %s, %s' % (rect(p['combo']), rect(p['comboText']), cpp_col(p['comboTextColour'])) if 'combo' in p else 'false, {}, {}, {}'
    w('inline const Pedal %s { %d, %d, %d, { %s }, %s, %s, %s, %s, %s, %s };' % (
        pname, p['size'][0], p['size'][1], len(p['knobs']), ', '.join(ks), lamp_line(p['jewel']), lamp_line(p['led']), rect(p['footswitch']),
        'true' if 'toggle' in p else 'false', tog, combo))

w('struct Cab { float width, height; juce::Point<float> speaker; float speakerRadius; };')
for cname, c in layout['cabs'].items():
    w('inline const Cab %s { %d, %d, { %g, %g }, %g };' % (cname, c['size'][0], c['size'][1], c['speaker'][0], c['speaker'][1], c['speaker'][2]))
w('}')
open(HDR, 'w').write('\n'.join(L_) + '\n')
json.dump(layout, open(os.path.join(OUT, 'layout.json'), 'w'), indent=1)
print('ok', len(os.listdir(OUT)), 'files')
