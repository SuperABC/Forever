# 把预览图拼成总览： python contact.py <预览目录> <输出.png> [每行几张] [名字,...]
import os
import sys

from PIL import Image, ImageDraw

d, out = sys.argv[1], sys.argv[2]
cols = int(sys.argv[3]) if len(sys.argv) > 3 else 5
names = sys.argv[4].split(",") if len(sys.argv) > 4 else sorted(f[:-4] for f in os.listdir(d) if f.endswith(".png") and not f.endswith("_hit.png"))
s = 400
sheet = Image.new("RGB", (cols * s, -(-len(names) // cols) * s))
for i, n in enumerate(names):
    im = Image.open(os.path.join(d, n + ".png")).convert("RGB").resize((s, s))
    ImageDraw.Draw(im).text((6, 4), n, fill=(255, 255, 255))
    sheet.paste(im, (i % cols * s, i // cols * s))
sheet.save(out)
