#!/usr/bin/env python3
"""Makes the skin HD: upscales every PNG in the skin folder with Real-ESRGAN (x4), then stores it at
FACTOR x its original size. The plugin draws each image into fixed native-pixel rectangles (see SkinLayout.h),
so the layout does not change; only the pixel density does.

usage: upscale_skin.py <realesrgan-ncnn-vulkan executable> <skin dir> [factor, default 2]

Run it after build_skin.py. Colour goes through the network; alpha is resized with Lanczos (the network
only sees RGB). Real-ESRGAN: https://github.com/xinntao/Real-ESRGAN (BSD-3-Clause).
"""
import os, sys, shutil, subprocess, tempfile
from PIL import Image

EXE, SKIN = sys.argv[1], sys.argv[2]
FACTOR = float(sys.argv[3]) if len(sys.argv) > 3 else 2.0
MODEL = 'realesrgan-x4plus'

def native_path(p):
    """The exe may be a Windows build run from WSL: hand it Windows paths."""
    if EXE.lower().endswith('.exe') and shutil.which('wslpath'):
        return subprocess.check_output(['wslpath', '-w', p], text=True).strip()
    return p

LOG = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'upscale_skin.log')
open(LOG, 'w').close()
def log(msg):
    print(msg)
    with open(LOG, 'a') as f: f.write(msg + '\n')

names = sorted(f for f in os.listdir(SKIN) if f.endswith('.png'))
# work next to the exe: a Windows build reads local paths more reliably than \\wsl$ ones
work = tempfile.mkdtemp(prefix='skin_up_', dir=os.path.dirname(os.path.abspath(EXE)))
src_dir, out_dir = os.path.join(work, 'in'), os.path.join(work, 'out')
os.makedirs(src_dir); os.makedirs(out_dir)
try:
    alphas = {}
    for n in names:
        im = Image.open(os.path.join(SKIN, n))
        im.load()
        if im.mode in ('RGBA', 'LA') or 'transparency' in im.info:
            im = im.convert('RGBA'); alphas[n] = (im.getchannel('A'), im.size)
        else:
            alphas[n] = (None, im.size)
        rgb = im.convert('RGB')
        if min(rgb.size) < 16: # the network needs some context: pad tiny patches by edge-replication
            pad = Image.new('RGB', (max(16, rgb.width), max(16, rgb.height)))
            pad.paste(rgb.resize(pad.size, Image.NEAREST)); pad.paste(rgb, (0, 0)); rgb = pad
        rgb.save(os.path.join(src_dir, n))

    cmd = [EXE, '-i', native_path(src_dir), '-o', native_path(out_dir), '-n', MODEL, '-s', '4', '-f', 'png']
    log('run: ' + ' '.join(cmd))
    r = subprocess.run(cmd, cwd=os.path.dirname(os.path.abspath(EXE)), capture_output=True, text=True, errors='replace')
    log(f'exit {r.returncode}\n--- stdout ---\n{r.stdout[-4000:]}\n--- stderr ---\n{r.stderr[-4000:]}')
    missing = [n for n in names if not os.path.exists(os.path.join(out_dir, n))]
    if r.returncode != 0 or missing:
        raise SystemExit(f'Real-ESRGAN failed (exit {r.returncode}, {len(missing)} of {len(names)} outputs missing); see {LOG}')

    for n in names:
        alpha, (w, h) = alphas[n]
        big = Image.open(os.path.join(out_dir, n)).convert('RGB').crop((0, 0, w * 4, h * 4))
        tw, th = round(w * FACTOR), round(h * FACTOR)
        rgb = big.resize((tw, th), Image.LANCZOS)
        if alpha is not None:
            rgb = rgb.convert('RGBA'); rgb.putalpha(alpha.resize((tw, th), Image.LANCZOS))
        rgb.save(os.path.join(SKIN, n), optimize=True)
        log(f'{n}: {w}x{h} -> {tw}x{th}')
except BaseException as e:
    import traceback
    log('FAILED: ' + ''.join(traceback.format_exception(e)))
    raise
finally:
    shutil.rmtree(work, ignore_errors=True)
