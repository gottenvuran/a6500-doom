# usage: make_icon.py <res-dir> [preview.png]
# Draws CamDoom's launcher icon (original artwork): a camera whose lens is a gun sight, on dark red.
import os, sys
from PIL import Image, ImageDraw

def draw(size=384):
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    s = size / 96.0
    def R(x0, y0, x1, y1): return [x0 * s, y0 * s, x1 * s, y1 * s]
    d.rounded_rectangle(R(2, 2, 94, 94), radius=16 * s, fill=(120, 14, 10), outline=(60, 0, 0), width=int(2 * s))
    d.rounded_rectangle(R(6, 6, 90, 50), radius=12 * s, fill=(160, 28, 18))            # top highlight
    d.rounded_rectangle(R(14, 30, 82, 78), radius=8 * s, fill=(28, 28, 30))            # camera body
    d.rectangle(R(20, 24, 40, 32), fill=(28, 28, 30))                                   # viewfinder hump
    d.rectangle(R(66, 25, 76, 30), fill=(90, 90, 96))                                   # shutter button
    d.ellipse(R(30, 36, 66, 72), fill=(70, 70, 76))                                     # lens barrel
    d.ellipse(R(35, 41, 61, 67), fill=(10, 10, 12))                                     # glass
    red = (255, 70, 30)
    d.ellipse(R(39, 45, 57, 63), outline=red, width=int(2.2 * s))                       # sight ring
    for a in ((48, 40, 48, 47), (48, 61, 48, 68), (33, 54, 40, 54), (56, 54, 63, 54)):  # cross hairs
        d.line(R(*a), fill=red, width=int(2.2 * s))
    d.ellipse(R(46.6, 52.6, 49.4, 55.4), fill=red)
    return im

out = sys.argv[1]
big = draw()
for name, px in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96)):
    os.makedirs(f"{out}/drawable-{name}", exist_ok=True)
    big.resize((px, px), Image.LANCZOS).save(f"{out}/drawable-{name}/ic_launcher.png")
if len(sys.argv) > 2:   # optional preview file
    big.resize((192, 192), Image.LANCZOS).save(sys.argv[2])
