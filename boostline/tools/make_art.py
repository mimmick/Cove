#!/usr/bin/env python3
"""Draws the launcher icon and TV banner. Usage: make_art.py font.ttf gameplay-1280x720.png"""
import sys
from PIL import Image, ImageDraw, ImageFont
F = lambda s: ImageFont.truetype(sys.argv[1], s)
INK, BLUE, ORANGE, YEL = (20, 18, 43), (47, 123, 255), (255, 122, 26), (255, 210, 31)
PANEL, CYAN, AMBER = (36, 29, 99), (85, 230, 255), (255, 168, 61)  # the game's light strips
out = 'android/res/drawable-xhdpi/'
shot = Image.open(sys.argv[2]).convert('RGB')
b = shot.crop((160, 200, 800, 560))
d = ImageDraw.Draw(b)
d.polygon([(0, 0), (390, 0), (310, 360), (0, 360)], PANEL)
d.line([(390, 0), (310, 360)], CYAN, 5)
d.text((36, 60), 'BOOST', 'white', F(112)); d.text((36, 158), 'LINE', YEL, F(112))
d.polygon([(38, 288), (150, 288), (147, 298), (35, 298)], CYAN); d.polygon([(154, 288), (266, 288), (263, 298), (151, 298)], AMBER)
if len(sys.argv) > 3: b.save(sys.argv[3])
b.resize((320, 180), Image.LANCZOS).save(out + 'banner.png')
i = Image.new('RGB', (768, 768), INK); d = ImageDraw.Draw(i)
d.polygon([(0, 0), (420, 0), (250, 768), (0, 768)], BLUE); d.polygon([(420, 0), (768, 0), (768, 768), (250, 768)], ORANGE)
d.text((384, 390), 'BL', 'white', F(520), anchor='mm', stroke_width=26, stroke_fill=INK)
i.resize((192, 192), Image.LANCZOS).save(out + 'icon.png')
