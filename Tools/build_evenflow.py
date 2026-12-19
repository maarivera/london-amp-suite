#!/usr/bin/env python3
"""Builds the Evenflow pedal skin (Crazy page) from the mockup.

usage: build_evenflow.py <evenflow.png mockup> <out png> [realesrgan-ncnn-vulkan executable] [fonts dir]

The fonts dir (default /mnt/c/Windows/Fonts) needs georgiai.ttf, YuGothM.ttc and YuGothB.ttc for the
header, which is printed into the artwork like the other pedals' titles.

Cuts the pedal out of the mockup (background -> transparent), erases the printed header text, the
badge under the buttons and the "SYSTEM" label (the plugin draws its own text there), and upscales
2x (Real-ESRGAN if given, else Lanczos) so it is about as sharp as the other pedals.
Everything live (screen, knobs, encoder, buttons, LEDs) is drawn on top by the plugin at the positions
in Source/UI/Evenflow.h, which are in the 1x pixels of this crop (360 x 488).
"""
import sys, os, subprocess, tempfile, shutil
import numpy as np
from PIL import Image, ImageFilter, ImageDraw, ImageFont

SRC, OUT = sys.argv[1], sys.argv[2]
ESRGAN = sys.argv[3] if len(sys.argv) > 3 else None
FONTS = sys.argv[4] if len(sys.argv) > 4 else '/mnt/c/Windows/Fonts'

# the pedal inside the mockup (the mockup has other pedals around it)
CROP = (556 + 8, 52 + 4, 556 + 368, 52 + 492)   # 360 x 488
img = np.asarray(Image.open(SRC).convert('RGB').crop(CROP), dtype=np.float32)
H, W = img.shape[:2]

# ---- alpha: flood-fill the cream page background from the border ----
bg = np.array([248, 242, 230], np.float32)
near = np.abs(img - bg).max(axis=2) < 9
mask = np.zeros((H, W), bool)
stack = [(y, x) for x in range(W) for y in (0, H - 1)] + [(y, x) for y in range(H) for x in (0, W - 1)]
while stack:
    y, x = stack.pop()
    if 0 <= y < H and 0 <= x < W and near[y, x] and not mask[y, x]:
        mask[y, x] = True
        stack += [(y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)]
alpha = (~mask).astype(np.float32)
alpha = np.asarray(Image.fromarray((alpha * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8)), np.float32) / 255

def fill_rows(x0, x1, y0, y1, ref_cols):
    """Replace a box with, per row, the median colour of reference columns (for flat-ish areas)."""
    for y in range(y0, y1):
        ref = np.concatenate([img[y, a:b] for a, b in ref_cols])
        img[y, x0:x1] = np.median(ref, axis=0)

# header: title + subtitle (keep the screws at x~19 and x~340)
fill_rows(28, 300, 16, 70, [(300, 326)])
# badge under the buttons and the SYSTEM label above them (enclosure white)
fill_rows(282, 342, 312, 330, [(276, 282), (344, 350)])
fill_rows(282, 342, 224, 236, [(276, 282), (344, 350)])

# light grain on the filled header so it doesn't look flat
rng = np.random.default_rng(3)
img[16:70, 28:300] += rng.normal(0, 1.2, (54, 272, 1))

rgba = np.dstack([np.clip(img, 0, 255), alpha * 255]).astype(np.uint8)
base = Image.fromarray(rgba, 'RGBA')

def upscale(im):
    if ESRGAN and os.path.exists(ESRGAN):
        tmp = tempfile.mkdtemp()
        try:
            src, dst = os.path.join(tmp, 'in.png'), os.path.join(tmp, 'out.png')
            im.convert('RGB').save(src)
            win = lambda p: subprocess.check_output(['wslpath', '-w', p]).decode().strip() if ESRGAN.endswith('.exe') else p
            subprocess.run([ESRGAN, '-i', win(src), '-o', win(dst), '-n', 'realesrgan-x4plus', '-s', '4', '-f', 'png'],
                           check=True, capture_output=True, cwd=os.path.dirname(ESRGAN))
            rgb = Image.open(dst).convert('RGB').resize((W * 2, H * 2), Image.LANCZOS)
            a = im.getchannel('A').resize((W * 2, H * 2), Image.LANCZOS)
            rgb.putalpha(a)
            return rgb
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    up = im.resize((W * 2, H * 2), Image.LANCZOS)
    return up.filter(ImageFilter.UnsharpMask(radius=1.2, percent=60, threshold=2))

out = upscale(base)

# header text, at 2x: "Pitch Harmony / ピッチハーモニー" and the subtitle (cream on the black header)
d = ImageDraw.Draw(out)
cream = (244, 234, 214, 255)
title = ImageFont.truetype(os.path.join(FONTS, 'georgiai.ttf'), 34)
jp = ImageFont.truetype(os.path.join(FONTS, 'YuGothM.ttc'), 30)
sub = ImageFont.truetype(os.path.join(FONTS, 'YuGothB.ttc'), 14)
x, base_y = 60, 74                          # left edge and text baseline (2x pixels)
latin = 'Pitch Harmony / '
d.text((x, base_y), latin, font=title, fill=cream, anchor='ls')
x += d.textlength(latin, font=title)
d.text((x, base_y), 'ピッチハーモニー', font=jp, fill=cream, anchor='ls')
d.text((60, 114), 'MULTI-VOICE PITCH SHIFTER / ピッチシフター', font=sub, fill=(244, 234, 214, 220), anchor='ls')

out.save(OUT, optimize=True)
print('wrote', OUT, (W * 2, H * 2))
