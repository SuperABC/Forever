# 家具材质库的贴图：全部用numpy程序生成，四方可平铺(噪声在频域里滤波，天然循环)，不用任何第三方素材。
#   T_<套名>_D.png    基础色(sRGB)。"中性"套(布料/漆面/金属)是灰度，颜色由材质实例的Tint给
#   T_<套名>_N.png    法线(DirectX约定，UE直接用；Blender预览时把G反过来)
#   T_<套名>_ORM.png  R=遮蔽 G=粗糙 B=金属
#   textures.json     套名 -> mean(基础色的线性平均亮度，材质里除掉它，Tint就是最终平均色)、size(一张图铺多少米)
# 图集(商品包装、书脊、海报、屏幕)在 prints.py。
# 用法： python textures.py <out_dir> [套名...]
import json
import os
import sys

import numpy as np
from PIL import Image

N = 1024
RNG = np.random.default_rng(20261216)
FX = np.fft.fftfreq(N)[None, :] * N   # 每张图的周期数
FY = np.fft.fftfreq(N)[:, None] * N


def norm(a, lo=0.0, hi=1.0):
    a = a - a.min()
    return lo + (hi - lo) * a / max(a.max(), 1e-9)


def std(a):
    """零均值、单位方差。"""
    return (a - a.mean()) / max(a.std(), 1e-9)


def band(center, width=0.6, ax=1.0, ay=1.0, seed=None):
    """带通噪声：center=每张图多少个起伏，ax/ay>1=沿该方向拉长。"""
    rng = RNG if seed is None else np.random.default_rng(seed)
    spec = np.fft.fft2(rng.standard_normal((N, N)))
    f = np.sqrt((FX * ax) ** 2 + (FY * ay) ** 2) + 1e-6
    return std(np.real(np.fft.ifft2(spec * np.exp(-((np.log(f / center)) ** 2) / (2 * width ** 2)))))


def fbm(low, high, beta=1.0, ax=1.0, ay=1.0):
    """幂律噪声：low~high个起伏之间，幅度随频率按beta衰减。"""
    spec = np.fft.fft2(RNG.standard_normal((N, N)))
    f = np.sqrt((FX * ax) ** 2 + (FY * ay) ** 2) + 1e-6
    mask = (1 / (1 + (low / f) ** 8)) * (1 / (1 + (f / high) ** 8))
    return std(np.real(np.fft.ifft2(spec * mask * f ** (-beta))))


def blur(a, sigma):
    g = np.exp(-2 * (np.pi * sigma / N) ** 2 * (FX ** 2 + FY ** 2))
    return np.real(np.fft.ifft2(np.fft.fft2(a) * g))


def sample(a, x, y):
    """循环双线性采样(像素坐标)。"""
    x0, y0 = np.floor(x).astype(int), np.floor(y).astype(int)
    fx, fy = x - x0, y - y0
    g = lambda i, j: a[j % N, i % N]
    return (g(x0, y0) * (1 - fx) + g(x0 + 1, y0) * fx) * (1 - fy) + (g(x0, y0 + 1) * (1 - fx) + g(x0 + 1, y0 + 1) * fx) * fy


YY, XX = np.mgrid[0:N, 0:N].astype(float)
U, V = XX / N, YY / N


def to_linear(c):
    c = np.asarray(c, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055)


def mix(a, b, t):
    a, b = np.asarray(a, float), np.asarray(b, float)
    t = np.clip(t, 0, 1)
    if a.ndim == 1:
        a = a[None, None, :]
    if b.ndim == 1:
        b = b[None, None, :]
    return a * (1 - t[..., None]) + b * t[..., None]


def ramp(t, stops):
    """t(0..1)按[(位置,sRGB颜色0~255)]插值，返回线性色。"""
    xs = [s[0] for s in stops]
    cols = to_linear(np.array([s[1] for s in stops], float) / 255.0)
    return np.stack([np.interp(t, xs, cols[:, k]) for k in range(3)], axis=-1)


def normal_map(height, strength):
    """height(起伏，像素为单位的高度) -> DirectX法线。"""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * 0.5 * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * 0.5 * strength
    n = np.stack([-dx, -dy, np.ones_like(dx)], axis=-1)  # 图像y向下=DirectX的G方向
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


SETS = {}


def texture_set(name, size, neutral=True):
    def wrap(fn):
        SETS[name] = (fn, size, neutral)
        return fn
    return wrap


# ------------------------------------------------------------------ 木头
def wood(colors, rings, warp, fiber, pores, seed_shift=0):
    """沿U方向走纹的木皮：年轮线被低频扭曲成山纹，加细纤维和导管孔。"""
    w = fbm(1, 5, 1.6, ax=2.6, ay=0.8) * warp + fbm(3, 24, 1.4, ax=3.5, ay=0.9) * warp * 0.18
    phase = V * rings + w
    ring = (phase % 1.0)
    late = np.clip(ring / 0.82, 0, 1) ** 2.2 * (ring < 0.82) + np.clip((1 - ring) / 0.18, 0, 1) * (ring >= 0.82)  # 晚材：慢慢变深、突然变浅
    late = blur(late, 1.2)
    fib = band(150, 0.7, ax=34, ay=0.9)
    fib2 = band(60, 0.8, ax=24, ay=1.0)
    tone = fbm(1, 4, 1.2, ax=1.5, ay=1.0)
    t = 0.18 + 0.52 * late + 0.065 * fib * fiber + 0.05 * fib2 * fiber + 0.06 * tone
    d = ramp(np.clip(t, 0, 1), colors)
    pore = band(210, 0.45, ax=16, ay=0.8)
    pore = np.clip((pore - 1.75) * 1.1, 0, 1) * (0.35 + 0.65 * late) * pores
    d = d * (1 - 0.5 * pore[..., None])
    h = -late * 0.9 + fib * 0.25 - pore * 2.2
    rough = 0.46 + 0.10 * late + 0.035 * fib + 0.18 * pore + 0.025 * tone
    return d, h * 0.5, np.ones((N, N)) - 0.35 * pore, rough, 0.0


@texture_set("Oak", 1.2, neutral=False)
def _():
    return wood([(0, (206, 170, 124)), (0.35, (190, 150, 103)), (0.7, (160, 119, 76)), (1, (118, 82, 50))], 13, 1.25, 1.0, 1.0)


@texture_set("Walnut", 1.2, neutral=False)
def _():
    return wood([(0, (134, 98, 70)), (0.35, (112, 78, 54)), (0.7, (82, 55, 38)), (1, (50, 33, 24))], 12, 1.5, 1.1, 0.8)


@texture_set("Birch", 1.2, neutral=False)
def _():
    return wood([(0, (226, 204, 166)), (0.4, (217, 190, 148)), (0.75, (200, 168, 124)), (1, (170, 134, 92))], 10, 1.2, 0.7, 0.35)


@texture_set("Plank", 1.6, neutral=False)
def _():
    """旧木板：8块板拼，板缝、色差、裂纹(农具架、托盘、木桌)。"""
    d, h, ao, r, m = wood([(0, (176, 148, 112)), (0.4, (150, 121, 88)), (0.75, (118, 91, 64)), (1, (76, 57, 42))], 17, 1.5, 1.5, 1.2)
    k = 8
    row = np.floor(V * k).astype(int) % k
    f = (V * k) % 1.0
    gap = np.minimum(f, 1 - f) * N / k
    seam = np.clip(1 - gap / 3.0, 0, 1)
    tone = np.random.default_rng(5).uniform(0.78, 1.12, k)[row]
    shift = np.random.default_rng(6).integers(0, N, k)[row]
    for c in range(3):
        d[..., c] = sample(d[..., c], XX + shift, YY)
    crack = np.clip(band(70, 0.4, ax=30, ay=0.8) - 2.3, 0, 1)
    d = d * tone[..., None] * (1 - 0.75 * seam[..., None]) * (1 - 0.55 * crack[..., None])
    return d, h * 1.4 - seam * 5 - crack * 4, 1 - 0.8 * seam - 0.4 * crack, np.clip(0.72 + 0.1 * tone * 0 + 0.06 * band(40, 0.8), 0.5, 0.95), 0.0


@texture_set("Lacquer", 1.0)
def _():
    """漆面柜门：极细的橘皮和指纹。"""
    peel = band(95, 0.35)
    smudge = fbm(2, 14, 1.2)
    d = np.ones((N, N, 3)) * (0.80 + 0.006 * smudge)[..., None]
    return d, peel * 0.10, np.ones((N, N)), 0.34 + 0.035 * smudge + 0.01 * peel, 0.0


# ------------------------------------------------------------------ 布料
def weave(threads, depth=1.0, twill=False):
    """平纹/斜纹：返回(高度0~1, 经线遮罩, 线方向的纤维噪声)。"""
    jitter = fbm(2, 40, 1.0) * 0.14
    u, v = U * threads + jitter, V * threads + fbm(2, 40, 1.0) * 0.14
    iu, iv = np.floor(u).astype(int), np.floor(v).astype(int)
    fu, fv = u - iu, v - iv
    over = ((iu + iv) % 2 == 0) if not twill else (((iu + iv) % 4) < 2)
    warp_h = np.sqrt(np.clip(1 - (2 * fu - 1) ** 2, 0, 1)) * (0.55 + 0.45 * np.sin(np.pi * fv))
    weft_h = np.sqrt(np.clip(1 - (2 * fv - 1) ** 2, 0, 1)) * (0.55 + 0.45 * np.sin(np.pi * fu))
    h = np.where(over, warp_h, weft_h * 0.95)
    per_thread = np.where(over, np.random.default_rng(1).uniform(-1, 1, 4096)[iu % threads], np.random.default_rng(2).uniform(-1, 1, 4096)[iv % threads])
    return blur(h, 0.7) * depth, over, per_thread


@texture_set("Linen", 0.35)
def _():
    h, over, thread = weave(96)
    slub = band(40, 0.8, ax=6, ay=0.6) * 0.5 + band(40, 0.8, ax=0.6, ay=6) * 0.5
    fuzz = band(300, 0.4)
    lum = 0.62 + 0.20 * h + 0.045 * thread + 0.030 * slub + 0.018 * fuzz
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, h * 3.0 + slub * 0.35, 0.55 + 0.45 * h, 0.88 - 0.06 * h, 0.0


@texture_set("Upholstery", 0.30)
def _():
    """沙发用的粗花呢：斜纹、双色线。"""
    h, over, thread = weave(64, twill=True)
    tone = np.where(over, 1.0, 0.80)
    fuzz = band(260, 0.5)
    lum = (0.50 + 0.26 * h + 0.06 * thread + 0.03 * fuzz) * tone
    d = np.repeat(np.clip(lum, 0.04, 1)[..., None], 3, 2)
    return d, h * 3.6 + fuzz * 0.2, 0.5 + 0.5 * h, 0.92 - 0.05 * h, 0.0


@texture_set("Velvet", 0.6)
def _():
    crush = fbm(3, 18, 1.1)
    pile = band(330, 0.35)
    lum = 0.62 + 0.026 * crush + 0.03 * pile
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, crush * 0.45 + pile * 0.4, 0.93 + 0.03 * pile, 0.74 - 0.03 * crush, 0.0


@texture_set("Cotton", 0.8)
def _():
    """床品：细平纹+大褶皱(褶皱只进法线和极淡的明暗)。"""
    h, over, thread = weave(220)
    ridge = 1 - np.abs(fbm(2, 14, 1.5))
    ridge2 = 1 - np.abs(fbm(6, 40, 1.4))
    fold = blur(np.clip(ridge, -1, 1), 5) * 14 + blur(np.clip(ridge2, -1, 1), 2.5) * 3.5
    lum = 0.80 + 0.012 * thread + 0.03 * h + 0.02 * std(fold)
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, h * 0.5 + fold * 0.30, np.clip(0.95 + 0.04 * std(fold), 0.7, 1), 0.86 + 0.02 * h, 0.0


@texture_set("Knit", 0.4)
def _():
    """粗针织毯：人字形针脚。"""
    cols, rows = 22, 30
    u = U * cols
    cu = u - np.floor(u)
    side = np.where(cu < 0.5, 1, -1)
    x = np.where(cu < 0.5, cu * 2, (1 - cu) * 2)      # 0=列边 1=列中
    v = (V * rows + x * 0.75) % 1.0
    strand = np.sqrt(np.clip(1 - (2 * v - 1) ** 2, 0, 1)) * np.sqrt(np.clip(1 - (2 * x - 1) ** 2 * 0.85, 0, 1))
    twist = 0.5 + 0.5 * np.sin((v * 3 + x * 2 * side) * 2 * np.pi)
    fuzz = band(200, 0.6)
    h = strand + 0.10 * twist * strand
    lum = 0.42 + 0.36 * strand + 0.04 * fuzz + 0.05 * twist * strand
    d = np.repeat(np.clip(lum, 0.04, 1)[..., None], 3, 2)
    return d, blur(h, 1.0) * 9 + fuzz * 0.5, 0.35 + 0.65 * strand, 0.95 - 0.04 * strand, 0.0


@texture_set("Carpet", 0.6)
def _():
    tuft = band(150, 0.28)
    tuft2 = band(260, 0.35)
    tone = fbm(2, 20, 1.0)
    lum = 0.55 + 0.11 * tuft + 0.06 * tuft2 + 0.035 * tone
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, tuft * 2.0 + tuft2 * 0.9, np.clip(0.78 + 0.13 * tuft, 0.35, 1), np.full((N, N), 0.96), 0.0


@texture_set("Leather", 0.45)
def _():
    """皮革：细胞状皮纹(最近种子点距离)+毛孔+淡褶。"""
    h = cells(90, 5)
    h2 = cells(220, 6)
    crease = np.clip(0.9 - np.abs(fbm(3, 10, 1.2)) * 5, 0, 1)
    grain = h * 0.75 + h2 * 0.25
    tone = fbm(2, 12, 1.2)
    lum = 0.62 + 0.10 * grain + 0.03 * tone - 0.05 * blur(crease, 2)
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, grain * 3.4 - blur(crease, 2) * 2.2, 0.75 + 0.25 * grain, 0.50 - 0.10 * grain + 0.03 * tone, 0.0


def cells(count, seed):
    """Worley：到最近两个种子点的距离差，格线处=0，格心=1(循环)。"""
    rng = np.random.default_rng(seed)
    g = count
    px = (np.arange(g)[None, :] + rng.uniform(0.08, 0.92, (g, g))) / g
    py = (np.arange(g)[:, None] + rng.uniform(0.08, 0.92, (g, g))) / g
    iu, iv = np.floor(U * g).astype(int), np.floor(V * g).astype(int)
    d1 = np.full((N, N), 9.0)
    d2 = np.full((N, N), 9.0)
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            ci, cj = iu + di, iv + dj
            qx = px[cj % g, ci % g] + np.floor_divide(ci, g)
            qy = py[cj % g, ci % g] + np.floor_divide(cj, g)
            dist = np.hypot(U - qx, V - qy) * g
            nearer = dist < d1
            d2 = np.where(nearer, d1, np.minimum(d2, dist))
            d1 = np.where(nearer, dist, d1)
    return np.clip((d2 - d1) * 2.2, 0, 1) ** 0.6


@texture_set("Wicker", 0.30)
def _():
    """藤编：横向藤条绕过竖骨架。"""
    rows, cols = 22, 10
    iv = np.floor(V * rows).astype(int)
    fv = V * rows - iv
    s = np.where(iv % 2 == 0, 1, -1)
    bulge = 0.5 + 0.5 * s * np.cos(U * cols * np.pi * 2 / 2 * 2)
    strand = np.sqrt(np.clip(1 - (2 * fv - 1) ** 2, 0, 1))
    h = strand * (0.35 + 0.65 * bulge)
    tone = np.random.default_rng(8).uniform(-1, 1, rows)[iv % rows]
    fib = band(160, 0.6, ax=14, ay=0.9)
    lum = 0.30 + 0.42 * h + 0.05 * tone + 0.035 * fib
    d = np.repeat(np.clip(lum, 0.03, 1)[..., None], 3, 2)
    return d, blur(h, 1.0) * 14 + fib * 0.3, 0.25 + 0.75 * h, 0.62 - 0.1 * h, 0.0


# ------------------------------------------------------------------ 金属
@texture_set("Steel", 0.8)
def _():
    """拉丝不锈钢，丝沿U。"""
    brush = band(330, 0.5, ax=90, ay=0.7) * 0.6 + band(170, 0.6, ax=60, ay=0.8) * 0.4
    smudge = fbm(2, 12, 1.2)
    d = np.repeat((0.60 + 0.010 * brush + 0.003 * smudge)[..., None], 3, 2) * np.array([1.0, 0.99, 0.975])
    return d, brush * 0.08, np.ones((N, N)), np.clip(0.34 + 0.018 * brush + 0.006 * smudge, 0.16, 0.6), 1.0


@texture_set("PaintMetal", 0.6)
def _():
    """粉末喷涂金属：橘皮+零星划痕。"""
    peel = band(120, 0.4)
    smudge = fbm(2, 16, 1.2)
    scratch = np.clip(band(60, 0.35, ax=40, ay=0.6) - 3.0, 0, 1)
    d = np.repeat((0.80 + 0.008 * smudge - 0.10 * scratch)[..., None], 3, 2)
    return d, peel * 0.38 - scratch * 0.8, np.ones((N, N)), np.clip(0.48 + 0.05 * smudge + 0.02 * peel, 0.25, 0.8), 0.0


@texture_set("Galvanized", 0.6)
def _():
    """镀锌板：锌花晶粒+轻微氧化白斑。"""
    rng = np.random.default_rng(12)
    g = 26
    px = (np.arange(g)[None, :] + rng.uniform(0, 1, (g, g))) / g
    py = (np.arange(g)[:, None] + rng.uniform(0, 1, (g, g))) / g
    value = rng.uniform(-1, 1, (g, g))
    wu, wv = U + fbm(6, 60, 1.2) * 0.004, V + fbm(6, 60, 1.2) * 0.004
    iu, iv = np.floor(wu * g).astype(int), np.floor(wv * g).astype(int)
    best = np.full((N, N), 9.0)
    tone = np.zeros((N, N))
    for dj in (-1, 0, 1):
        for di in (-1, 0, 1):
            ci, cj = iu + di, iv + dj
            qx = px[cj % g, ci % g] + np.floor_divide(ci, g)
            qy = py[cj % g, ci % g] + np.floor_divide(cj, g)
            dist = np.hypot(wu - qx, (wv - qy) * 1.2)
            near = dist < best
            best = np.where(near, dist, best)
            tone = np.where(near, value[cj % g, ci % g], tone)
    stain = np.clip(fbm(2, 24, 1.1) - 0.9, 0, 1.4)
    lum = 0.52 + 0.022 * tone + 0.012 * stain
    d = np.repeat(lum[..., None], 3, 2) * np.array([0.985, 1.0, 1.01])
    return d, tone * 0.05 + band(200, 0.5) * 0.10, np.ones((N, N)), np.clip(0.46 + 0.018 * tone + 0.04 * stain, 0.3, 0.85), np.clip(1.0 - 0.08 * stain, 0.4, 1)


@texture_set("Chrome", 1.0)
def _():
    smudge = fbm(3, 30, 1.0)
    d = np.repeat((0.78 + 0.006 * smudge)[..., None], 3, 2)
    return d, smudge * 0.03, np.ones((N, N)), np.clip(0.10 + 0.03 * smudge, 0.05, 0.25), 1.0


@texture_set("CastIron", 0.5)
def _():
    bump = band(110, 0.6)
    pit = np.clip(band(60, 0.5) - 1.6, 0, 1)
    tone = fbm(2, 14, 1.1)
    d = np.repeat((0.070 + 0.006 * bump + 0.006 * tone)[..., None], 3, 2) * np.array([1.02, 1.0, 0.98])
    return d, bump * 1.0 - pit * 2.5, 1 - 0.4 * pit, np.clip(0.60 + 0.05 * bump + 0.04 * tone, 0.35, 0.9), 0.4


@texture_set("Rust", 0.8, neutral=False)
def _():
    """掉漆生锈的金属(屋顶旧设备的支架、卸货架)。"""
    blot = fbm(2, 40, 1.15)
    rust = np.clip((blot + 0.1) * 1.6, 0, 1)
    fine = band(140, 0.8)
    base = ramp(np.clip(0.5 + 0.12 * fine, 0, 1), [(0, (120, 122, 120)), (1, (150, 152, 150))])
    red = ramp(np.clip(0.5 + 0.22 * fine + 0.12 * fbm(4, 60, 0.8), 0, 1), [(0, (64, 36, 24)), (0.5, (112, 62, 36)), (1, (156, 98, 58))])
    d = base * (1 - rust[..., None]) + red * rust[..., None]
    return d, rust * 1.6 + fine * rust * 1.1, 1 - 0.15 * rust, 0.50 + 0.38 * rust, 0.55 * (1 - rust)


# ------------------------------------------------------------------ 塑料/陶瓷/石材/其他
@texture_set("Plastic", 0.35)
def _():
    """磨砂塑料：细咬花。"""
    grain = cells(190, 21)
    smudge = fbm(2, 16, 1.2)
    d = np.repeat((0.80 + 0.008 * smudge)[..., None], 3, 2)
    return d, grain * 0.55, 0.95 + 0.05 * grain, np.clip(0.50 + 0.04 * smudge - 0.04 * grain, 0.3, 0.75), 0.0


@texture_set("Gloss", 1.0)
def _():
    """亮面塑料/搪瓷/陶瓷釉：几乎平，带很淡的水渍。"""
    wave = fbm(2, 8, 1.6)
    smudge = fbm(3, 40, 1.0)
    d = np.repeat((0.80 + 0.005 * smudge)[..., None], 3, 2)
    return d, wave * 0.5, np.ones((N, N)), np.clip(0.13 + 0.03 * smudge, 0.06, 0.32), 0.0


@texture_set("Marble", 1.5, neutral=False)
def _():
    warp = fbm(1, 10, 1.4)
    vein = np.exp(-(np.abs(fbm(2, 9, 1.5) + 0.25 * warp) * 13) ** 0.9)
    thin = np.exp(-(np.abs(fbm(4, 26, 1.3)) * 22) ** 0.9) * 0.5
    cloud = fbm(1, 8, 1.3)
    t = np.clip(0.30 + 0.10 * cloud, 0, 1)
    d = ramp(t, [(0, (240, 238, 233)), (1, (212, 209, 204))])
    d = mix(d, to_linear(np.array([128, 124, 122]) / 255.0), np.clip(vein * 0.8 + thin * 0.55, 0, 0.85))
    return d, np.zeros((N, N)), np.ones((N, N)), np.clip(0.16 + 0.02 * cloud + 0.05 * vein, 0.08, 0.4), 0.0


@texture_set("Quartz", 0.5)
def _():
    """人造石台面：细颗粒(中性，靠Tint出深浅)。"""
    chips = cells(120, 31)
    rng = np.random.default_rng(32)
    speck = band(230, 0.35)
    lum = 0.70 + 0.035 * speck + 0.05 * (chips - 0.6) + 0.16 * np.clip(band(130, 0.3, seed=33) - 2.0, 0, 1) - 0.30 * np.clip(band(130, 0.3, seed=34) - 2.1, 0, 1)
    d = np.repeat(np.clip(lum, 0.08, 1)[..., None], 3, 2)
    return d, speck * 0.05, np.ones((N, N)), np.clip(0.22 + 0.02 * speck, 0.1, 0.4), 0.0


@texture_set("Concrete", 1.2, neutral=False)
def _():
    cloud = fbm(1, 12, 1.3)
    fine = band(180, 0.7)
    pit = np.clip(band(48, 0.5) - 2.0, 0, 1)
    d = ramp(np.clip(0.5 + 0.16 * cloud + 0.05 * fine, 0, 1), [(0, (128, 126, 121)), (1, (184, 181, 174))]) * (1 - 0.5 * pit[..., None])
    return d, cloud * 0.8 + fine * 0.5 - pit * 6, 1 - 0.6 * pit, np.clip(0.80 + 0.04 * cloud, 0.6, 0.95), 0.0


@texture_set("Terracotta", 0.8, neutral=False)
def _():
    cloud = fbm(1, 18, 1.2)
    ring = band(60, 0.5, ax=60, ay=0.8)
    salt = np.clip(fbm(2, 20, 1.2) - 1.0, 0, 1)
    d = ramp(np.clip(0.5 + 0.17 * cloud + 0.05 * ring, 0, 1), [(0, (140, 76, 50)), (0.5, (172, 98, 66)), (1, (198, 128, 92))])
    d = mix(d, to_linear(np.array([205, 182, 160]) / 255.0), salt * 0.5)
    return d, ring * 0.7 + band(160, 0.6) * 0.4, np.ones((N, N)), 0.82 + 0.03 * cloud, 0.0


@texture_set("Rubber", 0.3)
def _():
    grain = band(200, 0.5)
    d = np.repeat((0.80 + 0.02 * grain)[..., None], 3, 2)
    return d, grain * 0.6, np.ones((N, N)), np.clip(0.78 + 0.03 * grain, 0.6, 0.95), 0.0


@texture_set("Cardboard", 0.8, neutral=False)
def _():
    flute = np.sin(U * 2 * np.pi * 110)
    fiber = band(120, 0.8, ax=2.0)
    cloud = fbm(1, 10, 1.3)
    d = ramp(np.clip(0.55 + 0.05 * flute + 0.07 * fiber + 0.08 * cloud, 0, 1), [(0, (138, 104, 68)), (0.5, (176, 138, 94)), (1, (202, 168, 124))])
    return d, flute * 0.45 + fiber * 0.35, np.ones((N, N)), 0.86 + 0.02 * fiber, 0.0


@texture_set("Soil", 0.5, neutral=False)
def _():
    clod = cells(46, 41)
    fine = band(120, 0.8)
    d = ramp(np.clip(0.2 + 0.45 * clod + 0.12 * fine, 0, 1), [(0, (34, 24, 17)), (0.5, (66, 48, 34)), (1, (104, 80, 58))])
    return d, clod * 9 + fine * 1.8, 0.4 + 0.6 * clod, np.full((N, N), 0.96), 0.0


@texture_set("Leaf", 0.25)
def _():
    """叶片：U沿主脉，侧脉斜出(V=0.5是主脉)。"""
    across = np.abs(V - 0.5) * 2
    side = np.abs(((U * 14 - across * 2.2) % 1.0) - 0.5) * 2
    side_vein = np.clip(1 - side / 0.16, 0, 1) * (1 - across * 0.4)
    mid = np.clip(1 - across / 0.05, 0, 1)
    vein = np.clip(side_vein * 0.6 + mid, 0, 1)
    mottled = fbm(4, 60, 1.0)
    cellsy = cells(150, 51)
    lum = 0.50 + 0.10 * vein + 0.05 * mottled + 0.03 * cellsy
    d = np.repeat(np.clip(lum, 0.05, 1)[..., None], 3, 2)
    return d, -blur(vein, 2) * 7 + cellsy * 0.5 + mottled * 0.6, 1 - 0.15 * vein, np.clip(0.42 + 0.05 * mottled, 0.25, 0.7), 0.0


@texture_set("Solar", 1.0, neutral=False)
def _():
    """太阳能电池片：1米6x6格，单晶倒角、细栅线、主栅。"""
    k = 6
    fu, fv = (U * k) % 1.0, (V * k) % 1.0
    ex, ey = np.minimum(fu, 1 - fu), np.minimum(fv, 1 - fv)
    gap = (ex < 0.012) | (ey < 0.012) | (ex + ey < 0.12)
    finger = np.abs(((V * k * 28) % 1.0) - 0.5) * 2 < 0.10
    bus = np.abs(((U * k * 3) % 1.0) - 0.5) * 2 < 0.05
    tone = fbm(1, 10, 1.0) * 0.06 + np.random.default_rng(3).uniform(-0.1, 0.1, (k, k))[np.floor(V * k).astype(int) % k, np.floor(U * k).astype(int) % k]
    d = ramp(np.clip(0.5 + tone, 0, 1), [(0, (10, 16, 40)), (1, (20, 32, 72))])
    d = np.where(finger[..., None], to_linear(np.array([60, 72, 104]) / 255.0), d)
    d = np.where(bus[..., None], to_linear(np.array([176, 182, 190]) / 255.0), d)
    d = np.where(gap[..., None], to_linear(np.array([214, 218, 222]) / 255.0), d)
    return d, np.zeros((N, N)), np.ones((N, N)), np.full((N, N), 0.09), 0.0


@texture_set("Grille", 0.2)
def _():
    """冲孔/百叶面板：圆孔阵列(压在法线和遮蔽里，孔内发黑)。"""
    k = 16
    row = np.floor(V * k)
    fu, fv = (U * k + 0.5 * (row % 2)) % 1.0 - 0.5, (V * k) % 1.0 - 0.5
    r = np.hypot(fu, fv)
    hole = np.clip((0.33 - r) * N / k / 2.2, 0, 1)
    lum = 0.80 * (1 - hole) + 0.02 * hole
    d = np.repeat(lum[..., None], 3, 2)
    return d, -hole * 5.0, 1 - 0.95 * hole, 0.45 + 0.4 * hole, 0.0


# ------------------------------------------------------------------ 输出
# ------------------------------------------------------------------ 树皮(Tools/Internal/Props/treelib.py：U 绕树干一圈，V 沿树干往上)
@texture_set("BarkFurrow", 0.8)
def _():
    """深纵裂树皮(槐、松、柳；灰度，颜色由材质给)：竖向连续的裂沟把树皮分成一条条脊，脊上有细碎的横裂。"""
    n1 = band(7, 0.45, ax=1.0, ay=7.0)
    n2 = band(15, 0.5, ax=1.0, ay=6.0)
    crack = np.clip(1 - np.abs(n1) / 0.22, 0, 1) + 0.6 * np.clip(1 - np.abs(n2) / 0.16, 0, 1)      # 噪声过零的地方是连续的竖线
    crack = np.clip(blur(crack, 1.0), 0, 1)
    ridge = np.clip(np.abs(n1) * 0.6 + np.abs(n2) * 0.25, 0, 1)
    fine = band(90, 0.6, ax=1.0, ay=5.0)
    cross = np.clip(band(30, 0.5, ax=3.0, ay=1.0) - 1.4, 0, 1) * (1 - crack)
    lum = 0.50 + 0.14 * ridge - 0.34 * crack + 0.04 * fine - 0.10 * cross
    d = np.repeat(np.clip(lum, 0.04, 1)[..., None], 3, 2)
    return d, ridge * 6 - crack * 9 + fine * 0.6 - cross * 2, 1 - 0.5 * crack, np.clip(0.86 + 0.05 * fine, 0, 1), 0.0


@texture_set("BarkSmooth", 0.8)
def _():
    """光滑树皮(杨树、樱树；灰度)：底子平，横向的皮孔短线，零星的菱形疤和几道竖裂。"""
    mottled = fbm(2, 12, 1.2)
    lent = np.clip(band(34, 0.35, ax=4.5, ay=1.0) - 1.35, 0, 1) * 1.6
    scar = np.clip(band(9, 0.35, ax=2.2, ay=1.0) - 1.9, 0, 1) * 2.5
    crack = np.clip(band(7, 0.5, ax=1.0, ay=7.0) - 2.0, 0, 1) * 2.0
    mark = np.clip(lent + scar + crack, 0, 1)
    mark = blur(mark, 0.8)
    lum = 0.58 + 0.05 * mottled - 0.36 * mark
    d = np.repeat(np.clip(lum, 0.04, 1)[..., None], 3, 2)
    return d, -mark * 5 + mottled * 0.8, 1 - 0.3 * mark, np.clip(0.80 + 0.08 * mark, 0, 1), 0.0


@texture_set("BarkPlane", 1.0, neutral=False)
def _():
    """悬铃木(法国梧桐)：灰褐老皮一块块剥落，露出米白和灰绿的新皮，斑驳像迷彩。"""
    n1, n2, n3 = fbm(4, 14, 0.8, ay=1.6), fbm(5, 16, 0.8, ay=1.6), fbm(3, 12, 0.9, ay=1.4)
    fine = band(70, 0.7)
    base = to_linear(np.array([168, 164, 148]) / 255.0)
    cream = to_linear(np.array([206, 200, 178]) / 255.0)
    olive = to_linear(np.array([146, 150, 128]) / 255.0)
    old = to_linear(np.array([128, 118, 106]) / 255.0)
    a = np.clip((n1 - 0.45) * 14, 0, 1)
    b = np.clip((n2 - 0.75) * 14, 0, 1)
    c = np.clip((n3 - 0.55) * 14, 0, 1) * (1 - a)
    d = mix(mix(mix(base, cream, a), olive, b * (1 - a)), old, c)
    d = d * (1 + 0.05 * fine[..., None])
    h = c * 4 - a * 2 + fine * 0.4          # 老皮高一层，新皮凹下去
    return d, h, np.ones((N, N)), np.clip(0.78 + 0.08 * c, 0, 1), 0.0


def save(path, rgb):
    Image.fromarray((np.clip(rgb, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)


def main():
    out = sys.argv[1]
    only = set(sys.argv[2:])
    os.makedirs(out, exist_ok=True)
    info_path = os.path.join(out, "textures.json")
    info = json.load(open(info_path)) if os.path.exists(info_path) else {}
    for name, (fn, size, neutral) in SETS.items():
        if only and name not in only:
            continue
        d, h, ao, rough, metal = fn()
        d = np.clip(d, 0, 1)
        save(os.path.join(out, "T_%s_D.png" % name), to_srgb(d))
        save(os.path.join(out, "T_%s_N.png" % name), normal_map(np.broadcast_to(h, (N, N)), 1.0))
        orm = np.stack([np.broadcast_to(np.clip(a, 0, 1), (N, N)) for a in (ao, rough, metal)], axis=-1)
        save(os.path.join(out, "T_%s_ORM.png" % name), orm)
        lum = float((d * np.array([0.2126, 0.7152, 0.0722])).sum(-1).mean())
        info[name] = {"size": size, "neutral": neutral, "mean": round(lum, 4) if neutral else 1.0}
        print(name, info[name])
    json.dump(info, open(info_path, "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
