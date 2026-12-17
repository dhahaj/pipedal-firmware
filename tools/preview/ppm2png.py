#!/usr/bin/env python3
"""Upscale preview frames 4x (nearest, like real pixels) and build a contact sheet."""
import glob, os, sys
from PIL import Image, ImageDraw
out = sys.argv[1] if len(sys.argv) > 1 else "out"
frames = []
for p in sorted(glob.glob(os.path.join(out, "*.ppm"))):
    im = Image.open(p).convert("RGB").resize((640, 320), Image.NEAREST)
    im.save(p[:-4] + ".png")
    os.remove(p)
    frames.append((os.path.basename(p)[:-4], im))
cols, pad, label = 2, 16, 18
rows = (len(frames) + cols - 1) // cols
sheet = Image.new("RGB", (cols * (640 + pad) + pad, rows * (320 + pad + label) + pad), (60, 60, 66))
d = ImageDraw.Draw(sheet)
for i, (name, im) in enumerate(frames):
    x = pad + (i % cols) * (640 + pad)
    y = pad + (i // cols) * (320 + pad + label)
    d.text((x, y), name, fill=(220, 220, 220))
    sheet.paste(im, (x, y + label))
sheet.save(os.path.join(out, "contact_sheet.png"))
print(f"{len(frames)} frames -> {out}/contact_sheet.png")
