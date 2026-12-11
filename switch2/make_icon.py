"""Original 256x256 hbmenu icon (no Valve artwork): dark gradient, a blue and an orange ring,
the title in DejaVu Sans Bold. python3 switch2/make_icon.py <fonts dir> switch2/icon.jpg"""
import sys
from PIL import Image, ImageDraw, ImageFilter, ImageFont

S = 4 * 256   # drawn 4x, downscaled for antialiasing
img = Image.new('RGB', (S, S))
px = img.load()
for y in range(S):
    t = y / S
    row = tuple(int(a + (b - a) * t) for a, b in zip((18, 26, 42), (5, 7, 12)))
    for x in range(S):
        px[x, y] = row
glow = Image.new('RGB', (S, S))
g = ImageDraw.Draw(glow)
g.ellipse((110, 40, 570, 720), fill=(20, 70, 160))
g.ellipse((454, 40, 914, 720), fill=(150, 70, 10))
img = Image.blend(img, glow.filter(ImageFilter.GaussianBlur(120)), 0.45)
d = ImageDraw.Draw(img)
d.ellipse((210, 100, 470, 660), outline=(77, 163, 255), width=34)
d.ellipse((554, 100, 814, 660), outline=(255, 154, 46), width=34)
font = ImageFont.truetype(f'{sys.argv[1]}/DejaVuSans-Bold.ttf', 150)
small = ImageFont.truetype(f'{sys.argv[1]}/DejaVuSans.ttf', 72)
for text, f, y, color in (('PORTAL 2', font, 850, (244, 247, 252)), ('Switch 2', small, 965, (150, 162, 182))):
    w = d.textlength(text, font=f)
    d.text(((S - w) / 2 + 6, y + 6), text, font=f, fill=(0, 0, 0), anchor='ls')
    d.text(((S - w) / 2, y), text, font=f, fill=color, anchor='ls')
img.resize((256, 256), Image.LANCZOS).save(sys.argv[2], quality=92)
