#!/usr/bin/env python3
"""Adds bloom to the staged pictures and cuts the launcher icon and the TV banner out of them.
Usage: make_art.py folder first-colour second-colour out-res-folder masters-folder [icon-x icon-size icon-y]
folder holds wide.ppm, close.ppm and name.ppm from art.sh. The last three are where the square icon sits in the close
picture (0 to 1 across), its size as a share of the height, and where it sits up and down."""
import sys
import numpy as np
from PIL import Image, ImageFilter
src, c1, c2, res, masters, *_ = sys.argv[1:] + ['']
hexa = lambda h: np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], np.float32) / 255

def grade(im):  # light bleeds out of what is bright, and the corners fall away
    a = np.asarray(im, np.float32) / 255
    small = im.resize((im.width // 4, im.height // 4), Image.BILINEAR)
    s = np.asarray(small, np.float32) / 255
    bright = np.clip(s.max(2, keepdims=True) - .62, 0, 1) / .38
    glow = Image.fromarray((np.clip(s * bright, 0, 1) * 255).astype(np.uint8))
    total = sum(np.asarray(glow.filter(ImageFilter.GaussianBlur(r * im.width / 7680)).resize(im.size, Image.BILINEAR), np.float32) / 255 * k for r, k in ((14, .5), (46, .42), (130, .4)))
    a = 1 - (1 - np.clip(a * 1.04, 0, 1)) * (1 - np.clip(total, 0, 1))
    y, x = np.mgrid[-1:1:im.height * 1j, -1:1:im.width * 1j].astype(np.float32)
    a *= (1 - .38 * np.clip((x * x + y * y) - .55, 0, 1))[..., None]
    return Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8))

def mask(box, width):
    m = Image.open(src + '/name.ppm').convert('L').crop(box)
    m = m.filter(ImageFilter.GaussianBlur(9)).point(lambda v: max(0, min(255, (v - 116) * 9)))  # the game's letters are small: smooth their edges
    m = m.crop(m.getbbox())
    return m.resize((width, round(m.height * width / m.width)), Image.LANCZOS)

wide = grade(Image.open(src + '/wide.ppm')).resize((1920, 1080), Image.LANCZOS)
shade = np.asarray(wide, np.float32)
yy, xx = np.mgrid[0:1080, 0:1920]
shade = shade * (1 - .62 * np.clip(1 - np.hypot(xx / 1150, (yy - 260) / 620), 0, 1) ** .7)[..., None]  # a quiet corner for the name
wide = Image.fromarray(shade.astype(np.uint8))
plain = wide.copy()
def put(im, m, at, color, glow):
    soft = Image.new('L', im.size)
    soft.paste(m, at)
    for r, k in ((60, .55), (18, .5)):
        im.paste(Image.new('RGB', im.size, tuple(int(v * 255) for v in glow)), (0, 0), soft.filter(ImageFilter.GaussianBlur(r)).point(lambda v, k=k: int(v * k)))
    dark = Image.new('L', im.size); dark.paste(m, (at[0] + 7, at[1] + 9))
    im.paste(Image.new('RGB', im.size, (8, 6, 22)), (0, 0), dark)
    im.paste(Image.new('RGB', im.size, color), (0, 0), soft)
top, low = mask((0, 0, 3840, 1100), 100), mask((0, 1100, 3840, 2160), 100)
size = 224  # height of the capitals
top = mask((0, 0, 3840, 1100), round(top.width * size / top.height)); low = mask((0, 1100, 3840, 2160), round(low.width * size / low.height))
put(wide, top, (92, 84), (255, 255, 255), hexa(c1)); put(wide, low, (64, 84 + size + 32), (255, 210, 31), hexa(c2))
wide.save(masters + '/banner-1920x1080.png'); plain.save(masters + '/scene-1920x1080.png')
wide.resize((320, 180), Image.LANCZOS).save(res + '/banner.png')
close = grade(Image.open(src + '/close.ppm'))
w, h = close.size
cx = float(sys.argv[6]) if len(sys.argv) > 6 else .5
side = int(h * (float(sys.argv[7]) if len(sys.argv) > 7 else 1)); x = int(w * cx - side / 2); y = int((h - side) * (float(sys.argv[8]) if len(sys.argv) > 8 else 1))
icon = close.crop((x, y, x + side, y + side)).resize((1024, 1024), Image.LANCZOS)
icon.save(masters + '/icon-1024.png'); icon.resize((192, 192), Image.LANCZOS).save(res + '/icon.png')
