#!/usr/bin/env python3
"""Generate minimalist 1024x768 GRUB2 background PNG matching Velqi OS 0.2.1 identity."""
import os
import sys
from PIL import Image, ImageDraw, ImageFont

OUT = sys.argv[1] if len(sys.argv) > 1 else "velqi/assets/boot/velqi-splash.png"
os.makedirs(os.path.dirname(OUT), exist_ok=True)

W, H = 1024, 768
img = Image.new("RGB", (W, H), (20, 21, 24))  # Neutral charcoal #141518
draw = ImageDraw.Draw(img)

# Compact top brand strip (56px tall — sits cleanly ABOVE GRUB2's menu frame with zero overlap)
draw.rectangle([0, 0, W, 56], fill=(26, 27, 32))
draw.line([(0, 56), (W, 56)], fill=(48, 52, 60), width=1)

# Velqi folded geometric V-mark at top-left
cx, cy, s = 44.0, 28.0, 0.48
rx = [(cx + 18*s, cy - 28*s), (cx + 34*s, cy - 28*s), (cx + 12*s, cy + 16*s), (cx - 1*s, cy + 16*s)]
lx = [(cx - 34*s, cy - 28*s), (cx - 18*s, cy - 28*s), (cx + 4*s, cy + 28*s), (cx - 8*s, cy + 28*s)]
draw.polygon(rx, fill=(123, 168, 140))  # Sage accent blade
draw.polygon(lx, fill=(234, 236, 239))  # Soft off-white blade

def load_font(size):
    for p in (
        "/usr/share/fonts/truetype/inter/Inter-SemiBold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Bold.ttf",
    ):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()

def load_reg(size):
    for p in (
        "/usr/share/fonts/truetype/inter/Inter-Regular.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
    ):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()

draw.text((74, 15), "Velqi OS 0.2.1", fill=(236, 238, 242), font=load_font(22))
draw.text((W - 295, 20), "Hybrid BIOS + UEFI Boot Manager", fill=(154, 159, 169), font=load_reg(14))

# Subtle bottom footer bar
draw.line([(0, H - 40), (W, H - 40)], fill=(48, 52, 60), width=1)
draw.rectangle([0, H - 39, W, H], fill=(26, 27, 32))
draw.text((36, H - 28), "Velqi OS 0.2.1  ·  Enter: Boot  ·  e: Edit Parameters  ·  c: Console", fill=(140, 145, 156), font=load_reg(13))

img.save(OUT, "PNG", optimize=True)
print(f"Generated {OUT} ({os.path.getsize(OUT)} bytes)")
