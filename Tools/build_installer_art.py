#!/usr/bin/env python3
"""Builds the Windows installer artwork from the installer mockup.

usage: build_installer_art.py <Installer_page.png mockup> <out dir (installer/)> [realesrgan-ncnn-vulkan executable] [fonts dir]

Writes:
  wizard_side.png  the tall art panel (swallow, logo, amp head) shown on the left of every wizard page
  wizard_card.png  the app icon on its rounded card, captioned "London Amp Suite.exe", for the welcome page
Both are upscaled with Real-ESRGAN when the executable is given (the mockup is small), else Lanczos.
"""
import sys, os, subprocess, tempfile, shutil
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

SRC, OUT = sys.argv[1], sys.argv[2]
ESRGAN = sys.argv[3] if len(sys.argv) > 3 else None
FONTS = sys.argv[4] if len(sys.argv) > 4 else '/mnt/c/Windows/Fonts'
os.makedirs(OUT, exist_ok=True)
mock = Image.open(SRC).convert('RGB')

def upscale4(im):
    """4x upscale (Real-ESRGAN if available)."""
    if ESRGAN and os.path.exists(ESRGAN):
        tmp = tempfile.mkdtemp()
        try:
            src, dst = os.path.join(tmp, 'in.png'), os.path.join(tmp, 'out.png')
            im.save(src)
            win = lambda p: subprocess.check_output(['wslpath', '-w', p]).decode().strip() if ESRGAN.endswith('.exe') else p
            subprocess.run([ESRGAN, '-i', win(src), '-o', win(dst), '-n', 'realesrgan-x4plus', '-s', '4', '-f', 'png'],
                           check=True, capture_output=True, cwd=os.path.dirname(ESRGAN))
            return Image.open(dst).convert('RGB')
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    return im.resize((im.width * 4, im.height * 4), Image.LANCZOS)

# ---- side panel: the framed dark art on the left of the mockup ----
side = upscale4(mock.crop((3, 45, 296, 621)))           # 293 x 576 -> 1172 x 2304
side = side.resize((600, 1180), Image.LANCZOS)
side.save(os.path.join(OUT, 'wizard_side.png'), optimize=True)

# ---- icon card: rounded cream card, icon, caption ----
icon = upscale4(mock.crop((755, 292, 905, 442)))         # 150 x 150 -> 600 x 600
S = 2                                                    # card drawn at 2x of its 230 x 240 design size
W, H = 230 * S, 240 * S
card = Image.new('RGBA', (W, H), (0, 0, 0, 0))
d = ImageDraw.Draw(card)
d.rounded_rectangle([1, 1, W - 2, H - 2], radius=14 * S, fill=(241, 236, 226, 255), outline=(222, 214, 200, 255), width=2)
isz = 160 * S
ic = icon.resize((isz, isz), Image.LANCZOS)
# the icon's own rounded corners: mask out the card colour around them
mask = Image.new('L', (isz, isz), 0)
ImageDraw.Draw(mask).rounded_rectangle([0, 0, isz - 1, isz - 1], radius=int(isz * 0.2), fill=255)
mask = mask.filter(ImageFilter.GaussianBlur(1.2))
card.paste(ic, ((W - isz) // 2, 22 * S), mask)
font = ImageFont.truetype(os.path.join(FONTS, 'segoeui.ttf'), 15 * S)
d.text((W / 2, 212 * S), 'London Amp Suite.exe', font=font, fill=(40, 36, 32, 255), anchor='mm')
card.save(os.path.join(OUT, 'wizard_card.png'), optimize=True)
print('wrote', os.path.join(OUT, 'wizard_side.png'), side.size, 'and wizard_card.png', card.size)
