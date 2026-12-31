# 生成夜空贴图(numpy)：
#   T_NightStars.hdr  经纬度展开的星图(4096x2048，线性HDR)，导入UE后自动变成立方体贴图，材质按方向取样
#   T_Moon.png        月面反照率(512x512，灰度)，材质贴在月亮圆盘上
# 用法：python make_night_sky.py <输出目录> [--seed N]
# 星星在球面上均匀撒，按球面距离画成小高斯点(靠近两极的星横向自动加宽，转成立方体贴图后仍是圆点)；
# 亮度按幂律分布(暗星多亮星少)，颜色按色温在偏蓝白~偏橙之间；银河是一条倾斜大圆附近的淡光带+更密的暗星。
# 坐标约定同材质：方向(x,y,z)→经度atan2(y,x)、纬度asin(z)；UE导入经纬度HDR时的朝向由导入器决定，
# 星图本身各向同性，朝向差一点不影响效果。
import argparse
import os

import numpy as np

W, H = 4096, 2048


def write_hdr(path, img):
    """写Radiance RGBE(.hdr)，不压缩。img: HxWx3 float32 线性。"""
    h, w, _ = img.shape
    m = np.maximum(np.maximum(img[..., 0], img[..., 1]), img[..., 2])
    rgbe = np.zeros((h, w, 4), np.uint8)
    nz = m > 1e-32
    mant, expo = np.frexp(m[nz])
    scale = mant * 256.0 / m[nz]
    for c in range(3):
        ch = np.zeros((h, w))
        ch[nz] = img[..., c][nz] * scale
        rgbe[..., c] = np.clip(ch, 0, 255).astype(np.uint8)
    e = np.zeros((h, w), np.int32)
    e[nz] = expo + 128
    rgbe[..., 3] = np.clip(e, 0, 255).astype(np.uint8)
    with open(path, "wb") as f:
        f.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n")
        f.write(("-Y %d +X %d\n" % (h, w)).encode())
        f.write(rgbe.tobytes())


def dirs_grid():
    lon = (np.arange(W) + 0.5) / W * 2 * np.pi - np.pi
    lat = np.pi / 2 - (np.arange(H) + 0.5) / H * np.pi
    return lon, lat


def splat(img, d, color, sigma):
    """在方向d(单位向量)处画一个球面角宽sigma(弧度)的高斯点。"""
    lon0 = np.arctan2(d[1], d[0])
    lat0 = np.arcsin(np.clip(d[2], -1, 1))
    r = 3.0 * sigma
    y0 = int((np.pi / 2 - (lat0 + r)) / np.pi * H) - 1
    y1 = int((np.pi / 2 - (lat0 - r)) / np.pi * H) + 2
    ys = np.arange(max(0, y0), min(H, y1))
    if len(ys) == 0:
        return
    lat = np.pi / 2 - (ys + 0.5) / H * np.pi
    coslat = max(np.cos(lat0), 1e-3)
    dl = min(np.pi, r / coslat)
    x0 = int((lon0 - dl + np.pi) / (2 * np.pi) * W) - 1
    x1 = int((lon0 + dl + np.pi) / (2 * np.pi) * W) + 2
    xs = np.arange(x0, x1) % W
    lon = (xs + 0.5) / W * 2 * np.pi - np.pi
    LAT, LON = np.meshgrid(lat, lon, indexing="ij")
    p = np.stack([np.cos(LAT) * np.cos(LON), np.cos(LAT) * np.sin(LON), np.sin(LAT)], -1)
    ang = np.arccos(np.clip(p @ d, -1, 1))
    g = np.exp(-0.5 * (ang / sigma) ** 2)
    img[np.ix_(ys, xs)] += g[..., None] * color


def star_color(rng):
    """按色温给颜色：多数白、一部分偏蓝、一部分偏黄橙。"""
    t = rng.random()
    if t < 0.15:
        return np.array([0.72, 0.82, 1.0])
    if t < 0.70:
        return np.array([1.0, 0.98, 0.95])
    if t < 0.90:
        return np.array([1.0, 0.88, 0.70])
    return np.array([1.0, 0.72, 0.50])


def random_dirs(rng, n):
    v = rng.normal(size=(n, 3))
    return v / np.linalg.norm(v, axis=1, keepdims=True)


def make_stars(rng):
    img = np.zeros((H, W, 3), np.float32)
    lon, lat = dirs_grid()
    LAT, LON = np.meshgrid(lat, lon, indexing="ij")
    P = np.stack([np.cos(LAT) * np.cos(LON), np.cos(LAT) * np.sin(LON), np.sin(LAT)], -1)

    # 银河：法线为galaxy_n的大圆附近，宽约12度，亮度沿带用低频噪声调制
    galaxy_n = np.array([0.35, 0.55, 0.76])
    galaxy_n /= np.linalg.norm(galaxy_n)
    band = np.exp(-0.5 * ((P @ galaxy_n) / np.sin(np.radians(12))) ** 2)
    k = rng.normal(size=(24, 3)) * 3.0
    ph = rng.random(24) * 2 * np.pi
    noise = np.zeros((H, W))
    for i in range(24):
        noise += np.sin(P @ k[i] + ph[i])
    noise = 0.5 + 0.5 * np.tanh(noise / 4.0)
    glow = (band * (0.35 + 0.65 * noise)).astype(np.float32)
    img += glow[..., None] * np.array([0.020, 0.021, 0.026], np.float32)

    # 恒星：亮度幂律分布。亮星少而大，暗星多而小。
    n = 9000
    d = random_dirs(rng, n)
    mag = rng.pareto(1.6, n) + 1.0          # >=1，长尾
    bright = np.clip(mag / 12.0, 0.04, 1.0)
    for i in range(n):
        sigma = np.radians(0.035 + 0.05 * bright[i])
        splat(img, d[i], star_color(rng) * bright[i] * 1.5, sigma)

    # 银河里多撒一层更暗更密的星
    extra = random_dirs(rng, 60000)
    keep = np.abs(extra @ galaxy_n) < np.sin(np.radians(10))
    for v in extra[keep][:6000]:
        splat(img, v, np.array([0.9, 0.92, 1.0]) * rng.uniform(0.04, 0.12), np.radians(0.035))
    return img


def make_moon(rng, size=512):
    """月面反照率：灰底 + 低频大块暗色月海 + 若干环形山(亮边暗底)。圆盘外填中灰(材质只用圆盘内部)。"""
    yy, xx = np.mgrid[0:size, 0:size]
    u = (xx + 0.5) / size * 2 - 1
    v = (yy + 0.5) / size * 2 - 1
    alb = np.full((size, size), 0.62)
    maria = np.zeros((size, size))
    for _ in range(7):
        cx, cy = rng.uniform(-0.6, 0.6, 2)
        r = rng.uniform(0.18, 0.42)
        maria += np.exp(-(((u - cx) ** 2 + (v - cy) ** 2) / (r * r)) ** 2)
    alb -= 0.28 * np.clip(maria, 0, 1)
    for _ in range(50):
        cx, cy = rng.uniform(-1, 1, 2)
        r = rng.uniform(0.01, 0.06) * (1.0 if rng.random() < 0.85 else 2.0)
        dist = np.sqrt((u - cx) ** 2 + (v - cy) ** 2) / r
        rim = np.exp(-((dist - 1.0) / 0.25) ** 2)
        floor = np.exp(-(dist / 0.8) ** 4)
        alb += 0.04 * rim - 0.03 * floor
    fine = rng.normal(0, 0.02, (size // 4, size // 4))
    alb += np.kron(fine, np.ones((4, 4)))
    alb = np.clip(alb, 0.05, 0.95)
    return (alb * 255).astype(np.uint8)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out")
    ap.add_argument("--seed", type=int, default=20261217)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    rng = np.random.default_rng(a.seed)
    stars = make_stars(rng)
    write_hdr(os.path.join(a.out, "T_NightStars.hdr"), stars)
    from PIL import Image
    Image.fromarray(make_moon(rng), "L").save(os.path.join(a.out, "T_Moon.png"))
    # 预览：星图压暗部拉伸后存一张小图
    prev = np.clip((stars / 0.6) ** 0.5, 0, 1)
    Image.fromarray((prev[::4, ::4] * 255).astype(np.uint8)).save(os.path.join(a.out, "preview_stars.png"))
    print("done", a.out, "max", float(stars.max()))


if __name__ == "__main__":
    main()
