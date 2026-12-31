# 材质总览：不开引擎，用一盏斜射光粗略渲染每个材质实例铺 2.4x2.4 米的样子。
# 用法： python preview.py <贴图目录> <输出png> [材质名...]
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import materials  # noqa: E402

SIZE, METERS, COLS = 300, 2.4, 8
src, out, names = sys.argv[1], sys.argv[2], sys.argv[3:] or list(materials.M)
info = json.load(open(os.path.join(src, "surfaces.json")))
lin = lambda c: np.where(np.asarray(c) <= 0.04045, np.asarray(c) / 12.92, ((np.asarray(c) + 0.055) / 1.055) ** 2.4)
srgb = lambda c: np.where(c <= 0.0031308, c * 12.92, 1.055 * np.clip(c, 0, 1) ** (1 / 2.4) - 0.055)


def load(s, k):
    return np.asarray(Image.open(os.path.join(src, "T_B_%s_%s.png" % (s, k))).convert("RGB")).astype(float) / 255


sheet = Image.new("RGB", (SIZE * COLS, (SIZE + 18) * ((len(names) + COLS - 1) // COLS)))
draw = ImageDraw.Draw(sheet)
L = np.array([-0.45, -0.55, 0.70]); L /= np.linalg.norm(L)
Hv = L + np.array([0, 0, 1.0]); Hv /= np.linalg.norm(Hv)
for k, name in enumerate(names):
    m = materials.M[name]
    s = info[m["tex"]]
    d, n, orm = lin(load(m["tex"], "D")), load(m["tex"], "N") * 2 - 1, load(m["tex"], "ORM")
    n[..., :2] *= m["normal"]
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    j = orm[..., 2:3]
    base = np.clip(d / s["mean"] * lin(m["tint"]), 0, 1) * (1 - j) + lin(m["joint"]) * j
    rough = np.clip(orm[..., 1] * m["rough"] + m["rough_add"], 0.05, 1)
    spec = np.clip(n @ Hv, 0, 1) ** (2 / rough ** 2) * (0.04 + 0.9 * m["metal"]) * (1 / rough)
    lit = base * (0.85 * np.clip(n @ L, 0, 1) / L[2] + 0.32 * orm[..., 0])[..., None] + spec[..., None] * 0.25
    img = Image.fromarray((np.clip(srgb(lit), 0, 1) * 255).astype(np.uint8))
    px = int(round(SIZE * s["size"] / METERS))
    img = img.resize((px, px), Image.LANCZOS)
    x0, y0 = (k % COLS) * SIZE, (k // COLS) * (SIZE + 18)
    cell = Image.new("RGB", (SIZE - 4, SIZE - 4))
    for a in range(0, SIZE, px):
        for b in range(0, SIZE, px):
            cell.paste(img, (a, b))
    sheet.paste(cell, (x0, y0 + 16))
    draw.text((x0 + 3, y0 + 2), name, fill=(255, 255, 255))
sheet.save(out)
