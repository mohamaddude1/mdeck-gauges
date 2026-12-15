#!/usr/bin/env python3
"""release/icon.png: 256x256 RGBA, original artwork drawn from shapes.

Dark tile, twin dial rings with needles (the MDeck mark), "MDECK"
wordmark. No bitmaps are pasted and no third-party artwork is used.
Output is non-interlaced PNG (Pillow default), well under 128 KiB.
"""
import math, os
from PIL import Image, ImageDraw, ImageFont
APP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
img = Image.new("RGBA", (256, 256), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
d.rounded_rectangle([8, 8, 248, 248], 44, fill=(16, 20, 28, 255),
                    outline=(70, 90, 120, 255), width=4)
for cx, col, ang in [(78, (64, 156, 255, 255), -225),
                     (178, (230, 238, 248, 255), -45)]:
    d.ellipse([cx-52, 44, cx+52, 148], outline=col, width=10)
    a = math.radians(ang)
    d.line([(cx, 96), (cx+36*math.cos(a), 96+36*math.sin(a))],
           fill=(255, 140, 0, 255), width=9)
    d.ellipse([cx-8, 88, cx+8, 104], fill=(230, 238, 248, 255))
try:
    font = ImageFont.truetype(
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 40)
except OSError:
    font = ImageFont.load_default()
d.text((128, 196), "MDECK", font=font, fill=(230, 238, 248, 255),
       anchor="mm")
out = os.path.join(APP, "release", "icon.png")
img.save(out, interlace=0)
print(out, os.path.getsize(out), "bytes")
