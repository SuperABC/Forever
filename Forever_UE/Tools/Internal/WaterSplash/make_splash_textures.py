# 生成水花粒子用的贴图(numpy + PIL，用 Tools/Internal/bpy_env 里的 python 跑)：
#   T_WaterSplash.png   512x512，2x2 四个格子，每个粒子随机挑一格：
#       左上 一簇细水滴   右上 几颗大水滴   左下 一大把很细的水珠(带一点点雾)   右下 一片被甩起来的水(竖着的条)
#   没有整团的雾：一团团软的白东西飞起来像烟不像水。水花看着像水靠的是一颗颗分得开的亮点。
#   RGB 全白，A=形状。格子边上都收到 0，相邻格子不串。
# 用法：python make_splash_textures.py <输出目录>
import os
import sys

import numpy as np
from PIL import Image

CELL = 256


def blobs(rng, count, spread, sigma_x, sigma_y, power=1.0):
    """count 个高斯点叠起来。位置在格子中心附近(半径 spread，越靠中心越密)，sigma 是(最小, 最大)像素。"""
    ys, xs = np.mgrid[0:CELL, 0:CELL].astype(np.float32)
    out = np.zeros((CELL, CELL), np.float32)
    for _ in range(count):
        angle = rng.random() * 2 * np.pi
        radius = rng.random() ** power * spread * CELL
        cx = CELL / 2 + np.cos(angle) * radius
        cy = CELL / 2 + np.sin(angle) * radius
        sx = sigma_x[0] + rng.random() * (sigma_x[1] - sigma_x[0])
        sy = sigma_y[0] + rng.random() * (sigma_y[1] - sigma_y[0])
        out += (0.5 + 0.5 * rng.random()) * np.exp(-((xs - cx) / sx) ** 2 - ((ys - cy) / sy) ** 2)
    return out


def smooth_noise(rng, cells):
    """cells x cells 个随机数双线性放大到整格：一层平滑噪声。"""
    grid = rng.random((cells + 1, cells + 1)).astype(np.float32)
    image = Image.fromarray((grid * 255).astype(np.uint8)).resize((CELL, CELL), Image.BICUBIC)
    return np.asarray(image).astype(np.float32) / 255.0


def edge_mask():
    """离格子中心越远越淡，到边上是 0。"""
    ys, xs = np.mgrid[0:CELL, 0:CELL].astype(np.float32)
    r = np.sqrt((xs - CELL / 2) ** 2 + (ys - CELL / 2) ** 2) / (CELL / 2)
    return np.clip((1.0 - r) / 0.25, 0.0, 1.0)


def finish(shape, gain):
    shape = np.clip(shape * gain, 0.0, 1.0) * edge_mask()
    return shape


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out_dir, exist_ok=True)
    rng = np.random.default_rng(20261223)
    fine = finish(blobs(rng, 70, 0.36, (1.3, 3.2), (1.3, 3.2), 0.7), 1.5)
    coarse = finish(blobs(rng, 12, 0.30, (4.0, 9.0), (4.0, 9.0), 0.8) + blobs(rng, 30, 0.36, (1.2, 2.4), (1.2, 2.4), 0.7), 1.4)
    haze = smooth_noise(rng, 5) * 0.6 + smooth_noise(rng, 12) * 0.4
    ys, xs = np.mgrid[0:CELL, 0:CELL].astype(np.float32)
    r = np.sqrt((xs - CELL / 2) ** 2 + (ys - CELL / 2) ** 2) / (CELL / 2)
    haze = np.clip(haze * 1.5 - 0.45, 0.0, 1.0) * np.clip(1.0 - r, 0.0, 1.0) ** 1.5 * 0.22
    mist = finish(blobs(rng, 220, 0.40, (0.9, 2.0), (0.9, 2.0), 0.8) * 1.4 + haze, 1.0)
    sheet = finish(blobs(rng, 22, 0.26, (1.6, 3.6), (14.0, 40.0), 0.9) + blobs(rng, 50, 0.36, (1.2, 2.6), (1.2, 2.6), 0.6) * 0.9, 1.2)
    atlas = np.zeros((CELL * 2, CELL * 2, 4), np.float32)
    atlas[..., :3] = 1.0
    atlas[:CELL, :CELL, 3] = fine
    atlas[:CELL, CELL:, 3] = coarse
    atlas[CELL:, :CELL, 3] = mist
    atlas[CELL:, CELL:, 3] = sheet
    path = os.path.join(out_dir, "T_WaterSplash.png")
    Image.fromarray((atlas * 255).astype(np.uint8), "RGBA").save(path)
    print(path, "coverage", [round(float(c.mean()), 3) for c in (fine, coarse, mist, sheet)])


main()
