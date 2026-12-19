#!/usr/bin/env python3
"""Builds the FriedAmp head skin (Amp page, 5th channel) from the mockup of the Amp page.

usage: build_friedamp.py <ThisFriedMAN.png mockup> <skin dir (Resources/skin)> <layout header (Source/UI/FriedAmpLayout.h)>
                         [realesrgan-ncnn-vulkan executable] [fonts dir with arial.ttf]

The head is cut out of the mockup and resampled to exactly the London head's native size (1412 x 391), so every
amp model shows at the same size on the Amp page. Writes, at 2x that size:
  friedamp.png             the head, with the live parts erased: the six chicken-head knobs (their scales and
                           0 / 10 legends are reprinted crisply), the three mini toggles, the VU needles and the
                           painted channel pills
  friedamp_boost_flip.png  the Boost toggle with its lever down (the artwork has it up = on)
  friedamp_bright_alt.png  the Bright jewel unlit (the artwork has it lit)
and the positions of the live parts, in native pixels, to the layout header.
Upscaled with Real-ESRGAN when the executable is given, else Lanczos.
"""
import sys, os, subprocess, tempfile, shutil
import numpy as np
from PIL import Image, ImageFilter, ImageDraw, ImageFont

SRC, OUT, HEADER = sys.argv[1], sys.argv[2], sys.argv[3]
ESRGAN = sys.argv[4] if len(sys.argv) > 4 else None
FONTS = sys.argv[5] if len(sys.argv) > 5 else '/mnt/c/Windows/Fonts'
full = np.asarray(Image.open(SRC).convert('RGB'), dtype=np.float32)
assert full.shape[:2] == (718, 1340), full.shape

# ---- the head in the mockup, and the map to native pixels (the London head's size) ----
X0, X1, Y0, Y1 = 6, 1334, 15, 438
NW, NH = 1412, 391
img = full[Y0:Y1, X0:X1].copy()
H, W = img.shape[:2]
SX, SY = NW / W, NH / H
def nat(x, y): return ((x - X0) * SX, (y - Y0) * SY)
rng = np.random.default_rng(7)

def inpaint(mask, iters=500):
    """Harmonic fill of the masked pixels from their surroundings, plus a little brushed grain."""
    ys, xs = np.nonzero(mask)
    y0, y1, x0, x1 = max(ys.min() - 3, 0), min(ys.max() + 4, H), max(xs.min() - 3, 0), min(xs.max() + 4, W)
    sub, m = img[y0:y1, x0:x1], mask[y0:y1, x0:x1]
    p = np.pad(m, 2)
    ring = (~m) & (p[:-4, 2:-2] | p[4:, 2:-2] | p[2:-2, :-4] | p[2:-2, 4:])
    sub[m] = sub[ring].mean(axis=0)
    for _ in range(iters):
        q = np.pad(sub, ((1, 1), (1, 1), (0, 0)), mode='edge')
        avg = (q[:-2, 1:-1] + q[2:, 1:-1] + q[1:-1, :-2] + q[1:-1, 2:]) / 4
        sub[m] = avg[m]
    sd = float(np.clip((sub[ring] - sub[ring].mean(axis=0)).std(), 1.0, 5.0)) * 0.5
    noise = rng.normal(0, sd, (y1 - y0, x1 - x0 + 4))
    noise = (noise[:, :-4] + noise[:, 1:-3] + noise[:, 2:-2] + noise[:, 3:-1] + noise[:, 4:]) / 5 * 2.0
    sub[m] += noise[m][:, None]
    img[y0:y1, x0:x1] = sub

YY, XX = np.mgrid[0:H, 0:W]
def disc(cx, cy, r): return (XX - (cx - X0)) ** 2 + (YY - (cy - Y0)) ** 2 <= r * r
def rect(x0, y0, x1, y1):
    m = np.zeros((H, W), bool); m[int(y0 - Y0):int(y1 - Y0), int(x0 - X0):int(x1 - X0)] = True; return m

# ---- live parts, in mockup pixels ----
KNOBS = [(394.3, 347.0), (510.5, 347.0), (602.5, 347.0), (695.4, 347.0), (788.2, 347.0), (880.6, 347.0)]
TOGGLES = [(742.0, 375.0), (832.5, 375.0), (927.5, 375.0)]            # FAT, C45, SAT / VOICE
BOOST = (219, 321, 263, 369)                                          # bat toggle, lever up in the artwork
BRIGHT = (177.7, 344.5, 21.0)                                         # jewel centre and radius, lit in the artwork
VUS = [((1062.5, 350.5), (1037.5, 330.0)), ((1151.5, 350.5), (1130.0, 330.0))]  # needle pivot and tip
PILLS = [(1187, 76, 1268, 89), (1187, 93, 1268, 107), (1187, 111, 1268, 125), (1187, 130, 1268, 143), (1187, 148, 1268, 161)]
label = full[287:300, 375:415].reshape(-1, 3)                          # the ink of the "GAIN" label
INK = tuple(int(v) for v in np.median(label[label.mean(axis=1) < 90], axis=0))

# knobs: body, pointer, tail, cast shadow, and the printed scale (redrawn crisply below)
for (cx, cy) in KNOBS:
    inpaint(disc(cx, cy, 35.5) | disc(cx + 3, cy + 5, 31))
# mini toggles: nut and lever (the labels above and below stay)
for (cx, cy) in TOGGLES:
    inpaint(disc(cx, cy, 10.5) | rect(cx - 4.5, cy - 12.5, cx + 4.5, cy))
# VU needles: a thin line from the hub to the tip
for (pv, tip) in VUS:
    d = np.array(tip) - np.array(pv); L = np.hypot(*d); u = d / L
    px, py = XX + X0 - pv[0], YY + Y0 - pv[1]
    along, across = px * u[0] + py * u[1], np.abs(px * u[1] - py * u[0])
    inpaint((along > 9) & (along < L + 2.5) & (across < 1.9), iters=200)
# the painted channel pills (live ones are drawn on the plate)
inpaint(rect(1183, 72, 1272, 165))

# ---- alpha: the head against the page's cream backdrop ----
bg = np.array([245, 240, 228], np.float32)
fg = np.abs(full[Y0:Y1, X0:X1] - bg).max(axis=2) > 16
alpha = np.zeros((H, W), np.float32)
for y in range(H):                                       # per row from the first to the last run of 4 foreground pixels
    run = np.nonzero(np.convolve(fg[y].astype(int), np.ones(4, int), 'valid') == 4)[0]
    if len(run): alpha[y, run.min():run.max() + 4] = 1

def upscale(rgb):
    im = Image.fromarray(np.clip(rgb, 0, 255).astype(np.uint8))
    if ESRGAN and os.path.exists(ESRGAN):
        tmp = tempfile.mkdtemp()
        try:
            src, dst = os.path.join(tmp, 'in.png'), os.path.join(tmp, 'out.png')
            im.save(src)
            win = lambda p: subprocess.check_output(['wslpath', '-w', p]).decode().strip() if ESRGAN.endswith('.exe') else p
            subprocess.run([ESRGAN, '-i', win(src), '-o', win(dst), '-n', 'realesrgan-x4plus', '-s', '4', '-f', 'png'],
                           check=True, capture_output=True, cwd=os.path.dirname(ESRGAN))
            return Image.open(dst).convert('RGB').resize((NW * 2, NH * 2), Image.LANCZOS)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    return im.resize((NW * 2, NH * 2), Image.LANCZOS)

big = upscale(img)

# ---- knob scales: ticks every 30 degrees from -120 to +120, and the 0 / 10 legends, at 2x native ----
TICK_R0, TICK_R1 = 28.0 * SX, 32.0 * SX
def draw_scales(im2):
    a = np.asarray(im2, np.float32).copy()
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]].astype(np.float32)
    for (mx, my) in KNOBS:
        nx, ny = nat(mx, my)
        cx2, cy2 = nx * 2, ny * 2
        x0, x1, y0, y1 = int(cx2 - 80), int(cx2 + 80), int(cy2 - 80), int(cy2 + 80)
        sx, sy = xx[y0:y1, x0:x1] - cx2, yy[y0:y1, x0:x1] - cy2
        for d in range(-120, 121, 30):
            r = np.radians(d)
            ux, uy = np.sin(r), -np.cos(r)
            along, across = sx * ux + sy * uy, np.abs(sx * uy - sy * ux)
            mid, half = (TICK_R0 + TICK_R1), (TICK_R1 - TICK_R0)
            t = np.clip(1.0 - np.maximum(np.abs(along - mid) - half, 0) * 0.8, 0, 1) * np.clip(2.2 - across, 0, 1) * 0.9
            a[y0:y1, x0:x1] = a[y0:y1, x0:x1] * (1 - t[..., None]) + np.array(INK, np.float32) * t[..., None]
    out = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(out)
    font = ImageFont.truetype(os.path.join(FONTS, 'arial.ttf'), 20)
    for (mx, my) in KNOBS:
        nx, ny = nat(mx, my)
        d.text(((nx - 20.5 * SX) * 2, (ny + 26.5 * SX) * 2), '0', font=font, fill=INK, anchor='mm')
        d.text(((nx + 21.5 * SX) * 2, (ny + 26.5 * SX) * 2), '10', font=font, fill=INK, anchor='mm')
    return out

big = draw_scales(big)

def feather_rect(w, h, inset):
    m = Image.new('L', (w, h), 0)
    ImageDraw.Draw(m).ellipse([inset, inset, w - 1 - inset, h - 1 - inset], fill=255)
    return m.filter(ImageFilter.GaussianBlur(inset * 0.6))

a2 = Image.fromarray((alpha * 255).astype(np.uint8)).resize((NW * 2, NH * 2), Image.BICUBIC).filter(ImageFilter.GaussianBlur(1.2))
head = big.copy(); head.putalpha(a2)
head.save(os.path.join(OUT, 'friedamp.png'), optimize=True)

# Boost toggle with the lever down: the switch flipped top to bottom, feathered into the panel
bx0, by0 = nat(BOOST[0], BOOST[1]); bx1, by1 = nat(BOOST[2], BOOST[3])
box = tuple(int(round(v * 2)) for v in (bx0, by0, bx1, by1))
crop = big.crop(box).transpose(Image.FLIP_TOP_BOTTOM)
crop.putalpha(feather_rect(crop.width, crop.height, 7))
crop.save(os.path.join(OUT, 'friedamp_boost_flip.png'), optimize=True)

# Bright jewel unlit: desaturate and darken the red glass
jx, jy = nat(BRIGHT[0], BRIGHT[1]); jr = BRIGHT[2] * SX
jbox = (jx - jr, jy - jr, jx + jr, jy + jr)
jb2 = tuple(int(round(v * 2)) for v in jbox)
led = np.asarray(big.crop(jb2), np.float32).copy()
red = (led[..., 0] - led[..., 1:].mean(axis=2)) / 255.0
gray = led.mean(axis=2, keepdims=True)
unlit = gray * np.array([0.42, 0.22, 0.20]) + 8
w = np.clip(red * 3.0, 0, 1)[..., None]
led = led * (1 - w) + unlit * w
led_img = Image.fromarray(np.clip(led, 0, 255).astype(np.uint8))
led_img.putalpha(feather_rect(led_img.width, led_img.height, 3))
led_img.save(os.path.join(OUT, 'friedamp_bright_alt.png'), optimize=True)

# ---- layout header ----
def R(x0, y0, x1, y1): return 'juce::Rectangle<float> (%.1ff, %.1ff, %.1ff, %.1ff)' % (x0, y0, x1 - x0, y1 - y0)
def P(x, y): return '{ %.1ff, %.1ff }' % (x, y)
knobs = ', '.join(P(*nat(*k)) for k in KNOBS)
toggles = ', '.join(P(*nat(*t)) for t in TOGGLES)
lengths = [np.hypot(*(np.array(nat(*tip)) - np.array(nat(*pv)))) for (pv, tip) in VUS]
vus = ['{ %s, %.1ff, 0, juce::Colour (42, 34, 26) }' % (P(*nat(*pv)), float(np.mean(lengths))) for (pv, tip) in VUS]
pills = ', '.join(R(*nat(x0, y0), *nat(x1, y1 + 1)) for (x0, y0, x1, y1) in PILLS)
with open(HEADER, 'w') as f:
    f.write('''// Generated by Tools/build_friedamp.py from the mockup. Do not edit by hand.
// Native pixels of the FriedAmp head (the same size as the London head: every amp shows at the same size).
#pragma once
#include "SkinLayout.h"
namespace london::friedamp {
constexpr float width = %d, height = %d;
inline const juce::Point<float> knobs[6] = { %s };
constexpr float knobScale = %.4ff;   // mockup pixels to native, horizontally (the knobs are drawn round)
inline const juce::Point<float> toggles[3] = { %s };
inline const skin::Lever boost = { %s, true };
inline const skin::LampSpot bright = { %s, true };
inline const skin::amp::Vu vu[2] = { %s };
inline const juce::Rectangle<float> pills[5] = { %s };
}
''' % (NW, NH, knobs, SX, toggles, R(bx0, by0, bx1, by1), R(*jbox), ', '.join(vus), pills))
print('scale', SX, SY, 'ink', INK, 'boost box', box, 'jewel box', jb2)
