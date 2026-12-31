# 建筑表面的贴图：全部用numpy程序生成，四方可平铺，不用任何第三方素材。噪声等底层函数复用 ../Furniture/textures.py。
#   T_B_<套名>_D.png    基础色(sRGB)。"中性"套是灰度，颜色由材质实例的Tint给
#   T_B_<套名>_N.png    法线(DirectX约定)
#   T_B_<套名>_ORM.png  R=遮蔽 G=粗糙 B=接缝蒙版(砖缝、石材纹路、嵌条)：接缝处换成材质实例的JointTint、不带金属度
#   surfaces.json       套名 -> mean(非接缝部分的线性平均亮度，材质里除掉它，Tint就是最终平均色)、size(一张图铺多少米)
# 墙面贴图的上方=墙的上方，U=水平方向。模数按1米/1.2米/0.6米取，和层高(4米为主)、楼体角点对得上。
# 用法： python surfaces.py <out_dir> [套名...]
import json
import os
import sys
import zlib

import numpy as np

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import textures as T  # noqa: E402
from textures import N, U, V, XX, YY, band, blur, cells, fbm, mix, normal_map, ramp, sample, save, to_linear, to_srgb  # noqa: E402

SETS = {}


def surface(name, size, neutral=True):
    def wrap(fn):
        SETS[name] = (fn, size, neutral)
        return fn
    return wrap


def rgb(*c):
    return to_linear(np.array(c, float) / 255.0)


def grey(a):
    return np.repeat(np.clip(a, 0.01, 1)[..., None], 3, 2)


class Cells:
    """砌块网格：nx列×ny行，每行水平错开shift(列宽的比例，可以是每行一个)，缝宽joint(像素)。
    id=块编号，edge=到块边的距离(像素，缝外缘为0)，fu/fv=块内坐标0~1，seam=缝的蒙版0~1。"""

    def __init__(self, nx, ny, shift=0.0, joint=4.0, soft=1.5, seed=0):
        self.j = np.floor(V * ny).astype(int) % ny
        s = np.asarray(shift, float)
        off = s[self.j] if s.ndim else (self.j % 2) * s
        x = U * nx + off
        self.i = np.floor(x).astype(int) % nx
        self.fu, self.fv = x % 1.0, (V * ny) % 1.0
        w, h = N / nx, N / ny
        self.edge = np.minimum(np.minimum(self.fu, 1 - self.fu) * w, np.minimum(self.fv, 1 - self.fv) * h) - joint / 2
        self.seam = np.clip(1 - self.edge / soft, 0, 1) * (self.edge < soft)
        self.id = self.j * nx + self.i
        self.n = nx * ny
        self.seed = seed

    def rand(self, k=0, lo=-1.0, hi=1.0):
        return np.random.default_rng(self.seed * 101 + k).uniform(lo, hi, self.n)[self.id]

    def crop(self, a):
        """每块从底图的不同位置取样，块与块之间不连续。"""
        rng = np.random.default_rng(self.seed * 101 + 77)
        sx, sy = rng.integers(0, N, self.n)[self.id], rng.integers(0, N, self.n)[self.id]
        return a[(YY.astype(int) + sy) % N, (XX.astype(int) + sx) % N]

    def bevel(self, px, depth):
        return np.clip(self.edge / px, 0, 1) ** 0.6 * depth


# ------------------------------------------------------------------ 砖
def brick(nx, ny, depth=5.0, tone=0.10, joint=9.0, seed=1):
    wob = fbm(8, 60, 1.0) * 0.9
    c = Cells(nx, ny, 0.5, joint, 2.0, seed)
    edge = c.edge + wob
    seam = np.clip(1 - edge / 2.5, 0, 1)
    grain, pits = band(150, 0.7), np.clip(band(60, 0.5) - 1.7, 0, 1)
    lum = 0.50 * (1 + tone * c.rand(1) + 0.05 * c.crop(fbm(2, 20, 1.2)) + 0.035 * grain - 0.25 * pits)
    lum *= 1 - 0.30 * (c.rand(2, 0, 1) > 0.93)                         # 零星几块烧得深的
    lum = np.where(seam > 0.5, 0.5 * (1 + 0.05 * band(120, 0.8)), lum)
    h = np.clip(edge / 5, 0, 1) ** 0.7 * depth + grain * 0.35 - pits * 2 + c.rand(3) * 0.5
    return grey(lum), h, 1 - 0.45 * seam, np.clip(0.78 + 0.04 * grain + 0.08 * seam, 0.5, 0.97), seam


@surface("Brick", 1.92)
def _():
    return brick(8, 24)


@surface("LongBrick", 1.92)
def _():
    return brick(4, 32, depth=4.0, tone=0.13, joint=7.0, seed=2)


# ------------------------------------------------------------------ 石材
def granite(seed):
    """花岗岩颗粒(灰度，均值约0.5)。"""
    rng = np.random.default_rng(seed)
    a, b = cells(150, int(rng.integers(999))), band(230, 0.4)
    dark = np.clip(band(130, 0.35) - 1.4, 0, 1)
    light = np.clip(band(110, 0.35) - 1.6, 0, 1)
    return 0.5 + 0.07 * (a - 0.6) + 0.03 * b - 0.22 * dark + 0.16 * light + 0.025 * fbm(1, 10, 1.3)


@surface("StonePanel", 2.4)
def _():
    """干挂石板1.2x0.6米，细缝。"""
    c = Cells(2, 4, 0.0, 4.0, 1.5, 3)
    lum = c.crop(granite(5)) * (1 + 0.05 * c.rand(1))
    return grey(lum), c.bevel(3, 5.0) + band(180, 0.5) * 0.15, 1 - 0.6 * c.seam, np.clip(0.55 + 0.03 * c.rand(2) + 0.03 * band(90, 0.6), 0.3, 0.8), c.seam


@surface("Rubble", 2.4)
def _():
    """毛面砌石：大小不一的石块，凹缝。"""
    rng = np.random.default_rng(8)
    ny, nx = 9, 7
    best, second, idx = np.full((N, N), 9.0), np.full((N, N), 9.0), np.zeros((N, N), int)
    wu, wv = U + fbm(4, 24, 1.3) * 0.006, V + fbm(4, 24, 1.3) * 0.006
    jit = rng.uniform(-0.32, 0.32, (ny, nx, 2))
    for j in range(ny):
        for i in range(nx):
            px, py = (i + 0.5 + 0.5 * (j % 2) + jit[j, i, 0]) / nx, (j + 0.5 + jit[j, i, 1]) / ny
            # 到这块石头的循环距离：两个方向都取最近的那一份
            dx = np.abs((wu - px + 0.5) % 1.0 - 0.5) * 2.4 * 0.8
            dy = np.abs((wv - py + 0.5) % 1.0 - 0.5) * 2.4 * 1.25
            dist = (dx ** 2.6 + dy ** 2.6) ** (1 / 2.6)
            near = dist < best
            second = np.where(near, best, np.minimum(second, dist))
            idx = np.where(near, j * nx + i, idx)
            best = np.where(near, dist, best)
    gap = (second - best) * N / 2.4
    seam = np.clip(1 - (gap - 9) / 5, 0, 1)
    tone = rng.uniform(-1, 1, nx * ny)[idx]
    rough = fbm(6, 120, 1.0)
    lum = 0.5 * (1 + 0.16 * tone + 0.07 * rough + 0.04 * band(160, 0.7))
    h = np.clip((gap - 6) / 40, 0, 1) ** 0.5 * 16 + rough * 2.2 + rng.uniform(-2, 2, nx * ny)[idx]
    return grey(np.where(seam > 0.6, 0.5 + 0.03 * rough, lum)), h * (1 - 0.7 * seam), 1 - 0.65 * seam, np.clip(0.82 + 0.04 * rough, 0.6, 0.98), seam * 0.9


@surface("Slate", 1.6)
def _():
    """叠砌板岩：一层层薄石条，长短和进出不一。"""
    ny = 26
    rng = np.random.default_rng(12)
    c = Cells(4, ny, rng.uniform(0, 1, ny), 3.0, 1.5, 12)
    lum = 0.5 * (1 + 0.20 * c.rand(1) + 0.09 * c.crop(fbm(3, 60, 1.1, ax=3.0)) + 0.03 * band(170, 0.6))
    h = c.bevel(3, 5) + c.rand(2) * 5 + c.crop(fbm(5, 80, 1.0, ax=3.0)) * 1.4
    return grey(lum), h, np.clip(0.75 + 0.06 * c.rand(2) * 3 - 0.5 * c.seam, 0.2, 1), np.clip(0.72 + 0.05 * c.rand(3), 0.5, 0.9), c.seam * 0.8


@surface("Marble", 2.4)
def _():
    """大理石板1.2米见方，纹路记在接缝蒙版里，颜色由JointTint给。"""
    c = Cells(2, 2, 0.0, 2.5, 1.2, 15)
    # 斜向的纹路：沿对角线走的条纹被低频噪声扭弯，粗细和深浅随机断续
    def veins(k, warp, width, seed_low):
        phase = U * k + V * 2 + fbm(1, 9, 1.5) * warp + fbm(6, 50, 1.3) * 0.02
        line = np.abs((phase % 1.0) - 0.5) * 2
        return np.exp(-((1 - line) / width) ** 1.1) * np.clip(0.35 + 0.55 * fbm(1, seed_low, 1.2), 0, 1)
    vein, thin = veins(3, 0.42, 0.045, 6), veins(7, 0.75, 0.05, 9) * 0.6 + veins(-5, 0.8, 0.04, 8) * 0.4
    v = c.crop(np.clip(vein * 0.75 + thin, 0, 0.9))
    lum = 0.5 * (1 + 0.07 * c.crop(fbm(1, 8, 1.3)) + 0.02 * c.rand(1))
    return grey(lum), c.bevel(1.5, 1.2), 1 - 0.3 * c.seam, np.clip(0.20 + 0.05 * v + 0.15 * c.seam, 0.12, 0.5), np.maximum(v * 0.8, c.seam)


@surface("GraniteFloor", 1.8)
def _():
    c = Cells(2, 2, 0.0, 3.0, 1.2, 17)
    lum = c.crop(granite(18)) * (1 + 0.03 * c.rand(1))
    return grey(lum), c.bevel(1.5, 1.2), 1 - 0.3 * c.seam, np.clip(0.26 + 0.02 * c.rand(2) + 0.2 * c.seam, 0.15, 0.6), c.seam


# ------------------------------------------------------------------ 混凝土
def concrete_base(cloud=0.10):
    big, fine = fbm(1, 12, 1.3), band(180, 0.7)
    pit = np.clip(band(40, 0.45) - 2.15, 0, 1)
    streak = fbm(2, 30, 1.2, ax=0.35, ay=3.0)                          # 竖向水渍
    return 0.5 * (1 + cloud * big + 0.03 * fine + 0.04 * streak - 0.35 * pit), big * 0.8 + fine * 0.35 - pit * 6, pit


@surface("FairConcrete", 2.4)
def _():
    """清水混凝土：2.4x1.2米模板缝，每板四个拉杆孔。"""
    lum, h, pit = concrete_base(0.06)
    c = Cells(1, 2, 0.0, 3.0, 1.5, 21)
    hole = np.zeros((N, N))
    for fu in (0.25, 0.75):
        for fv in (0.25, 0.75):
            r = np.hypot((c.fu - fu) * 2.4, (c.fv - fv) * 1.2) * 1000
            hole = np.maximum(hole, np.clip((16 - r) / 3, 0, 1))
    lum = lum * (1 + 0.04 * c.rand(1)) * (1 - 0.35 * hole)
    return grey(lum), h * 0.6 + c.bevel(3, 2.0) - hole * 9, (1 - 0.5 * pit) * (1 - 0.6 * hole), np.clip(0.62 + 0.04 * fbm(1, 20, 1.2), 0.4, 0.85), c.seam * 0.75


@surface("BoardConcrete", 1.8)
def _():
    """木模混凝土：横向一条条木纹印。"""
    lum, h, pit = concrete_base(0.07)
    ny = 12
    c = Cells(1, ny, np.random.default_rng(22).uniform(0, 1, ny), 2.0, 1.5, 22)
    grain = c.crop(fbm(4, 160, 0.9, ax=10.0, ay=0.7))
    seam = np.clip(1 - (np.minimum(c.fv, 1 - c.fv) * N / ny - 1) / 2.5, 0, 1)
    lum = lum * (1 + 0.05 * c.rand(1) + 0.05 * grain) * (1 - 0.25 * seam)
    return grey(lum), h * 0.5 + grain * 1.8 + c.rand(2) * 2.0 - seam * 4, 1 - 0.4 * seam, np.clip(0.80 + 0.03 * grain, 0.6, 0.95), np.zeros((N, N))


@surface("RoughConcrete", 2.4)
def _():
    lum, h, pit = concrete_base(0.13)
    agg = np.clip(band(90, 0.45) - 0.9, 0, 1.2)
    return grey(lum * (1 - 0.08 * agg)), h + agg * 2.2, 1 - 0.5 * pit, np.clip(0.88 + 0.02 * fbm(2, 30, 1.2), 0.7, 0.98), np.zeros((N, N))


@surface("PolishedConcrete", 2.4)
def _():
    cloud, mottle = fbm(1, 8, 1.4), fbm(6, 50, 1.2)
    fleck = np.clip(band(110, 0.4) - 1.5, 0, 1)
    lum = 0.5 * (1 + 0.09 * cloud + 0.05 * mottle - 0.10 * fleck)
    return grey(lum), mottle * 0.1, np.ones((N, N)), np.clip(0.30 + 0.05 * cloud + 0.03 * mottle, 0.18, 0.5), np.zeros((N, N))


@surface("Slabs", 3.0)
def _():
    """室外混凝土板1.5米见方，拉毛面、伸缩缝。"""
    lum, h, pit = concrete_base(0.08)
    c = Cells(2, 2, 0.0, 6.0, 2.0, 25)
    broom = band(220, 0.4, ax=20.0, ay=0.8)
    broom = np.where((c.i + c.j) % 2 == 0, broom, np.swapaxes(broom, 0, 1))
    lum = lum * (1 + 0.04 * c.rand(1) + 0.02 * broom)
    return grey(lum), h * 0.5 + broom * 0.8 + c.bevel(6, 4), 1 - 0.6 * c.seam, np.full((N, N), 0.86), c.seam


# ------------------------------------------------------------------ 抹灰、涂料
@surface("Render", 2.4)
def _():
    """外墙涂料：细腻的滚涂面，带一点抹灰起伏。"""
    trowel, fine = fbm(2, 14, 1.4), band(200, 0.6)
    lum = 0.5 * (1 + 0.022 * trowel + 0.022 * fine + 0.02 * fbm(2, 24, 1.2, ax=0.3, ay=3.0))
    return grey(lum), trowel * 1.1 + fine * 0.5, np.ones((N, N)), np.clip(0.84 + 0.02 * trowel, 0.7, 0.95), np.zeros((N, N))


@surface("Roughcast", 0.8)
def _():
    g = band(70, 0.45)
    peb = np.clip(g + 0.2, 0, 2) ** 0.7
    lum = 0.5 * (1 + 0.05 * (peb - 0.6) + 0.03 * band(170, 0.6))
    return grey(lum), peb * 4.5 + band(170, 0.6) * 0.5, np.clip(0.62 + 0.45 * peb, 0.4, 1), np.full((N, N), 0.92), np.zeros((N, N))


@surface("Mud", 2.4, neutral=False)
def _():
    """夯土/土坯抹面：水平分层、稻草屑、细裂纹。"""
    layer = fbm(4, 10, 1.2, ax=1.5, ay=0.9)
    fine = band(150, 0.7)
    straw = np.clip(band(90, 0.35, ax=5.0, ay=0.9) - 2.3, 0, 1)
    crack = np.clip(1 - np.abs(fbm(3, 20, 1.2)) * 26, 0, 1) * np.clip(fbm(1, 4, 1.0), 0, 1)
    d = ramp(np.clip(0.5 + 0.09 * layer + 0.05 * fine, 0, 1), [(0, (148, 110, 74)), (0.5, (178, 138, 96)), (1, (202, 166, 124))])
    d = mix(d, rgb(222, 198, 150), straw * 0.7) * (1 - 0.35 * crack[..., None])
    return d, layer * 0.7 + fine * 0.8 + straw * 1.5 - crack * 4, 1 - 0.4 * crack, np.full((N, N), 0.93), np.zeros((N, N))


@surface("Latex", 1.2)
def _():
    """室内乳胶漆/石膏板顶：几乎是平的。"""
    roll = band(120, 0.5)
    return grey(0.5 * (1 + 0.006 * roll + 0.006 * fbm(1, 6, 1.2))), roll * 0.22, np.ones((N, N)), np.clip(0.78 + 0.01 * roll, 0.6, 0.9), np.zeros((N, N))


# ------------------------------------------------------------------ 面砖、板材
@surface("SmallTile", 1.2)
def _():
    """外墙小方砖，10厘米见方，釉面。"""
    c = Cells(12, 12, 0.0, 6.0, 1.5, 31)
    glaze = c.crop(fbm(1, 6, 1.4))
    lum = 0.5 * (1 + 0.09 * c.rand(1) + 0.04 * glaze)
    h = np.clip(c.edge / 8, 0, 1) ** 0.5 * 4 + glaze * 0.5
    tilt = (c.fu - 0.5) * c.rand(2) * 1.2 + (c.fv - 0.5) * c.rand(3) * 1.2     # 每块贴得略有歪斜，反光不齐
    return grey(lum), h + tilt, 1 - 0.4 * c.seam, np.clip(0.22 + 0.05 * c.rand(4) + 0.5 * c.seam, 0.12, 0.85), c.seam


@surface("Porcelain", 2.4)
def _():
    """大块瓷板1.2x2.4米竖贴，极细缝。"""
    c = Cells(2, 1, 0.0, 3.5, 1.2, 33)
    cloud = c.crop(fbm(1, 10, 1.4))
    lum = 0.5 * (1 + 0.045 * cloud + 0.02 * c.rand(1) + 0.012 * band(160, 0.6))
    return grey(lum), c.bevel(2, 2.5), 1 - 0.5 * c.seam, np.clip(0.42 + 0.03 * cloud, 0.3, 0.6), c.seam


@surface("GlassPanel", 2.4)
def _():
    """背漆玻璃幕墙板1.2米见方，接缝=铝框。"""
    c = Cells(2, 2, 0.0, 26.0, 1.5, 35)
    lum = 0.5 * (1 + 0.05 * c.rand(1) + 0.03 * (0.5 - c.fv))
    wave = fbm(1, 3, 1.5)
    return grey(lum), np.clip(c.edge / 4, 0, 1) * -4 + wave * 0.6, 1 - 0.15 * np.clip(1 - c.edge / 12, 0, 1), np.clip(0.07 + 0.35 * c.seam, 0.05, 0.6), c.seam


@surface("AluPanel", 2.4)
def _():
    """铝板幕墙1.2米见方，凹缝，边缘折弯。"""
    c = Cells(2, 2, 0.0, 9.0, 1.5, 37)
    fine = band(200, 0.5)
    pillow = (np.sin(np.pi * c.fu) * np.sin(np.pi * c.fv)) ** 0.5
    lum = 0.5 * (1 + 0.025 * c.rand(1) + 0.006 * fine)
    return grey(lum), np.clip(c.edge / 5, 0, 1) ** 0.5 * 7 + pillow * 2.0, 1 - 0.7 * c.seam, np.clip(0.36 + 0.02 * c.rand(2) + 0.01 * fine + 0.3 * c.seam, 0.2, 0.8), c.seam


@surface("Corrugated", 1.2)
def _():
    """压型钢板：竖向梯形波，波距20厘米。"""
    p = (U * 6) % 1.0
    ridge = np.clip((np.abs(p - 0.5) - 0.17) / 0.08, 0, 1)               # 0=波峰平台 1=波谷
    smooth = blur(1 - ridge, 2.0)
    rib = np.exp(-((np.abs(p - 0.0) - 0.0) * 40) ** 2) + np.exp(-((1 - p) * 40) ** 2)
    streak = fbm(2, 30, 1.2, ax=0.3, ay=4.0)
    lum = 0.5 * (1 + 0.02 * streak - 0.10 * (1 - smooth))
    return grey(lum), smooth * 26 + rib * 4, np.clip(0.72 + 0.28 * smooth, 0, 1), np.clip(0.42 + 0.03 * streak, 0.3, 0.6), np.zeros((N, N))


@surface("SteelPanel", 2.4)
def _():
    """洁净车间彩钢板：1.2米一块，竖缝，浅浅的横压纹。"""
    c = Cells(2, 1, 0.0, 5.0, 1.5, 41)
    seam = np.clip(1 - (np.minimum(c.fu, 1 - c.fu) * N / 2 - 2.5) / 2, 0, 1)
    lines = np.sin(V * 2 * np.pi * 48)
    return grey(0.5 * (1 + 0.01 * c.rand(1) + 0.004 * lines)), lines * 0.35 - seam * 5, 1 - 0.5 * seam, np.clip(0.34 + 0.01 * fbm(1, 20, 1.2), 0.2, 0.5), seam * 0.8


# ------------------------------------------------------------------ 木
def planks(nx, ny, colors, along_v, joint, seed, length=None, stagger=True, tone=0.16):
    """一条条木板。along_v=板沿竖直方向走；nx=横着几条，ny=沿长度几段。"""
    rng = np.random.default_rng(seed)
    d, h, ao, r, m = T.wood(colors, 14, 1.2, 1.0, 0.8)
    shift = rng.uniform(0, 1, nx) if stagger else 0.0
    c = Cells(ny, nx, shift, joint, 1.5, seed)
    sx, sy = rng.integers(0, N, c.n)[c.id], rng.integers(0, N, c.n)[c.id]
    ix, iy = (XX.astype(int) + sx) % N, (YY.astype(int) + sy) % N
    k = 1 + tone * c.rand(1)
    d = d[iy, ix] * k[..., None]
    edge = c.edge if ny > 1 else np.minimum(c.fv, 1 - c.fv) * N / nx - joint / 2
    seam = np.clip(1 - edge / 1.5, 0, 1)
    out = [d, h[iy, ix] * 0.8 + np.clip(edge / 3, 0, 1) ** 0.6 * 4, 1 - 0.6 * seam, r[iy, ix] + 0.03 * c.rand(2), seam]
    if along_v:
        out = [np.swapaxes(a, 0, 1) for a in out]
    return out


OAK = [(0, (214, 180, 134)), (0.35, (198, 160, 112)), (0.7, (170, 130, 86)), (1, (130, 94, 58))]
WALNUT = [(0, (138, 100, 70)), (0.35, (116, 80, 54)), (0.7, (86, 57, 38)), (1, (54, 35, 24))]
CEDAR = [(0, (190, 136, 90)), (0.35, (168, 112, 70)), (0.7, (136, 86, 52)), (1, (94, 56, 34))]
GREYWOOD = [(0, (176, 162, 142)), (0.4, (154, 138, 118)), (0.75, (124, 108, 90)), (1, (84, 72, 60))]


@surface("WoodSlat", 1.2, neutral=False)
def _():
    """外墙竖向木饰面条，宽10厘米，深缝。"""
    d, h, ao, r, seam = planks(12, 1, CEDAR, True, 12.0, 45, tone=0.13)
    return d, h * 1.0, ao, np.clip(r + 0.12, 0.4, 0.9), seam


@surface("WoodPanel", 1.2, neutral=False)
def _():
    """室内木饰面板，0.6米一块，细竖缝。"""
    d, h, ao, r, seam = planks(2, 1, OAK, True, 4.0, 46, tone=0.04)
    return d, h * 0.4, ao, np.clip(r - 0.04, 0.3, 0.7), seam


@surface("ParquetOak", 1.2, neutral=False)
def _():
    d, h, ao, r, seam = planks(8, 1, OAK, False, 2.0, 47, tone=0.12)
    return d, h * 0.45, ao, np.clip(r - 0.10, 0.25, 0.6), seam


@surface("ParquetWalnut", 1.2, neutral=False)
def _():
    d, h, ao, r, seam = planks(8, 1, WALNUT, False, 2.0, 48, tone=0.14)
    return d, h * 0.45, ao, np.clip(r - 0.12, 0.22, 0.6), seam


@surface("Deck", 1.12, neutral=False)
def _():
    """室外木栈板，宽14厘米，留缝。"""
    d, h, ao, r, seam = planks(8, 1, GREYWOOD, False, 7.0, 49, tone=0.15)
    return d, h * 1.3, ao, np.clip(r + 0.22, 0.5, 0.95), seam


# ------------------------------------------------------------------ 室内墙地砖、地面
@surface("WallTile", 1.2)
def _():
    c = Cells(6, 12, 0.5, 4.0, 1.5, 51)
    lum = 0.5 * (1 + 0.025 * c.rand(1))
    return grey(lum), np.clip(c.edge / 10, 0, 1) ** 0.5 * 4, 1 - 0.35 * c.seam, np.clip(0.14 + 0.02 * c.rand(2) + 0.55 * c.seam, 0.08, 0.85), c.seam


@surface("FloorTile", 1.2)
def _():
    c = Cells(2, 2, 0.0, 4.0, 1.3, 53)
    cloud = c.crop(fbm(1, 14, 1.3))
    lum = 0.5 * (1 + 0.03 * cloud + 0.02 * c.rand(1) + 0.012 * band(150, 0.6))
    return grey(lum), c.bevel(2, 1.8), 1 - 0.35 * c.seam, np.clip(0.30 + 0.02 * cloud + 0.4 * c.seam, 0.15, 0.85), c.seam


@surface("Checker", 1.2, neutral=False)
def _():
    c = Cells(4, 4, 0.0, 3.0, 1.2, 55)
    cloud = c.crop(fbm(1, 16, 1.3))
    black = (c.i + c.j) % 2 == 0
    d = np.where(black[..., None], rgb(38, 38, 40), rgb(226, 223, 215)) * (1 + 0.05 * cloud + 0.03 * c.rand(1))[..., None]
    return d, c.bevel(2, 1.5), 1 - 0.3 * c.seam, np.clip(0.24 + 0.02 * cloud + 0.4 * c.seam, 0.12, 0.8), c.seam


@surface("Terrazzo", 1.2, neutral=False)
def _():
    """水磨石：大小石子，1.2米一道嵌条(接缝蒙版)。"""
    rng = np.random.default_rng(57)
    d = np.broadcast_to(rgb(206, 200, 190), (N, N, 3)).copy() * (1 + 0.02 * fbm(1, 12, 1.2))[..., None]
    cols = [rgb(150, 142, 132), rgb(232, 228, 220), rgb(112, 106, 100), rgb(184, 158, 128), rgb(168, 162, 152)]
    for k, (freq, cut) in enumerate(((20, 1.15), (28, 1.2), (44, 1.35), (24, 1.3), (70, 1.45))):
        chip = np.clip((band(freq, 0.22, seed=570 + k) - cut) * 7, 0, 1)
        d = mix(d, cols[k], chip * rng.uniform(0.8, 1.0))
    c = Cells(1, 1, 0.0, 5.0, 1.2, 57)
    return d, c.bevel(2, 0.6), np.ones((N, N)), np.clip(0.22 + 0.02 * fbm(1, 10, 1.2), 0.12, 0.4), c.seam


@surface("CarpetTile", 1.0)
def _():
    """方块地毯50厘米，相邻两块纹向转90度。"""
    c = Cells(2, 2, 0.0, 1.5, 1.5, 59)
    loop = band(190, 0.35, ax=1.0, ay=2.4) + 0.5 * band(60, 0.5, ax=1.0, ay=5.0)
    loop = np.where((c.i + c.j) % 2 == 0, loop, np.swapaxes(loop, 0, 1))
    lum = 0.5 * (1 + 0.10 * loop + 0.03 * c.rand(1)) * (1 - 0.18 * c.seam)
    return grey(lum), loop * 1.6, np.clip(0.85 + 0.1 * loop, 0.5, 1), np.full((N, N), 0.97), np.zeros((N, N))


@surface("Epoxy", 2.4)
def _():
    cloud = fbm(1, 10, 1.4)
    return grey(0.5 * (1 + 0.015 * cloud + 0.01 * band(90, 0.6))), fbm(3, 40, 1.2) * 0.25, np.ones((N, N)), np.clip(0.16 + 0.03 * cloud, 0.08, 0.3), np.zeros((N, N))


# ------------------------------------------------------------------ 天花板
@surface("MineralTile", 1.2)
def _():
    """矿棉板吊顶60厘米，接缝=明龙骨。"""
    c = Cells(2, 2, 0.0, 18.0, 1.5, 61)
    hole = np.clip((band(130, 0.3) - 1.5) * 4, 0, 1)
    worm = np.clip((band(70, 0.3, ax=2.5) - 1.9) * 5, 0, 1)
    k = np.maximum(hole * 0.8, worm)
    lum = 0.5 * (1 - 0.28 * k * (1 - c.seam))
    return grey(lum), np.where(c.seam > 0.5, 5.0, 0.0) - k * 3, 1 - 0.4 * k, np.clip(0.90 - 0.4 * c.seam, 0.4, 0.95), c.seam


@surface("AluStrip", 1.2)
def _():
    """铝条板吊顶，15厘米一条，深缝。"""
    c = Cells(1, 8, 0.0, 14.0, 1.5, 63)
    seam = np.clip(1 - (np.minimum(c.fv, 1 - c.fv) * N / 8 - 7) / 1.5, 0, 1)
    return grey(0.5 * (1 + 0.01 * c.rand(1))), -seam * 9, 1 - 0.7 * seam, np.clip(0.34 + 0.3 * seam, 0.2, 0.8), seam


# ------------------------------------------------------------------ 室外地面、屋面
@surface("Paver", 1.2)
def _():
    """人行砖20x10厘米，两块横两块竖的席纹。"""
    k = 6
    gi, gj = np.floor(U * k).astype(int), np.floor(V * k).astype(int)
    fu, fv = (U * k) % 1, (V * k) % 1
    horiz = (gi + gj) % 2 == 0
    w = N / k
    half = np.where(horiz, np.floor(fv * 2), np.floor(fu * 2)).astype(int)
    a = np.where(horiz, np.minimum(fu, 1 - fu) * w, np.minimum(fv, 1 - fv) * w)
    b = np.where(horiz, np.minimum((fv * 2) % 1, 1 - (fv * 2) % 1) * w / 2, np.minimum((fu * 2) % 1, 1 - (fu * 2) % 1) * w / 2)
    edge = np.minimum(a, b) - 2.5 + fbm(8, 60, 1.0) * 0.5
    seam = np.clip(1 - edge / 2, 0, 1)
    ident = (gj * k + gi) * 2 + half
    tone = np.random.default_rng(65).uniform(-1, 1, k * k * 2)[ident]
    grain = band(150, 0.6)
    lum = 0.5 * (1 + 0.13 * tone + 0.05 * grain + 0.04 * fbm(2, 20, 1.2))
    return grey(lum), np.clip(edge / 5, 0, 1) ** 0.6 * 5 + grain * 0.6 + tone * 0.6, 1 - 0.5 * seam, np.clip(0.84 + 0.03 * grain, 0.6, 0.97), seam


@surface("Flagstone", 2.4)
def _():
    """石板铺地：60x40~120x60厘米的错缝石板。"""
    ny = 4
    rng = np.random.default_rng(67)
    c = Cells(3, ny, rng.uniform(0, 1, ny), 8.0, 2.0, 67)
    wob = c.edge + fbm(6, 50, 1.0) * 0.9
    seam = np.clip(1 - wob / 2.5, 0, 1)
    body = c.crop(fbm(2, 40, 1.2))
    lum = 0.5 * (1 + 0.11 * c.rand(1) + 0.06 * body + 0.03 * band(160, 0.6))
    return grey(lum), np.clip(wob / 8, 0, 1) ** 0.6 * 6 + body * 1.2 + c.rand(2) * 0.8, 1 - 0.55 * seam, np.clip(0.78 + 0.03 * body, 0.55, 0.95), seam


@surface("Asphalt", 1.6)
def _():
    stone = cells(130, 69)
    grit = band(220, 0.4)
    patch = fbm(1, 8, 1.3)
    lum = 0.5 * (1 + 0.22 * (stone - 0.6) + 0.08 * grit + 0.07 * patch)
    return grey(lum), stone * 4 + grit * 0.8, np.clip(0.7 + 0.4 * (stone - 0.3), 0.5, 1), np.clip(0.88 + 0.02 * patch, 0.7, 0.97), np.zeros((N, N))


@surface("Grass", 1.6, neutral=False)
def _():
    """修剪过的草皮：密密的短叶。"""
    blade = band(200, 0.4, ax=0.7, ay=1.6) + 0.8 * band(170, 0.4, ax=1.5, ay=0.8) + 0.6 * band(120, 0.5)
    blade /= blade.std()
    clump = fbm(3, 30, 1.0)
    t = np.clip(0.45 + 0.17 * blade + 0.10 * clump, 0, 1)
    d = ramp(t, [(0, (34, 52, 18)), (0.4, (66, 92, 34)), (0.75, (100, 126, 52)), (1, (146, 160, 84))])
    dry = np.clip(fbm(2, 20, 1.1) - 1.2, 0, 1)
    return mix(d, rgb(156, 146, 88), dry * 0.35), blade * 3.5 + clump * 2, np.clip(0.72 + 0.2 * blade * 0.6, 0.35, 1), np.full((N, N), 0.93), np.zeros((N, N))


@surface("Dirt", 2.0, neutral=False)
def _():
    clod, peb = fbm(4, 90, 0.9), np.clip(band(60, 0.4) - 1.6, 0, 1)
    d = ramp(np.clip(0.5 + 0.17 * clod, 0, 1), [(0, (84, 62, 42)), (0.5, (118, 90, 62)), (1, (152, 122, 88))])
    d = mix(d, rgb(160, 150, 136), peb * 0.6)
    return d, clod * 4 + peb * 5, np.clip(0.8 + 0.12 * clod, 0.45, 1), np.full((N, N), 0.95), np.zeros((N, N))


@surface("RoofFelt", 2.0)
def _():
    """屋面卷材：矿物颗粒面，1米一道搭接缝。"""
    c = Cells(1, 2, 0.0, 5.0, 2.0, 73)
    seam = np.clip(1 - (np.minimum(c.fv, 1 - c.fv) * N / 2 - 2) / 4, 0, 1)
    grit, patch = band(220, 0.4), fbm(1, 10, 1.3)
    lum = 0.5 * (1 + 0.07 * grit + 0.06 * patch + 0.03 * c.rand(1)) * (1 - 0.18 * seam)
    return grey(lum), grit * 1.2 + patch * 1.0 + (c.fv < 0.5) * 1.5 - seam * 2, 1 - 0.3 * seam, np.full((N, N), 0.92), np.zeros((N, N))


@surface("Gravel", 1.2)
def _():
    a = cells(44, 75)
    b = cells(80, 76)
    tone = fbm(10, 60, 0.6)
    lum = 0.5 * (1 + 0.30 * (a - 0.55) + 0.10 * (b - 0.55) + 0.10 * tone)
    return grey(lum), a * 13 + b * 3, np.clip(0.35 + 0.75 * a, 0.25, 1), np.full((N, N), 0.93), np.zeros((N, N))


@surface("Macro", 16.0)
def _():
    """大尺度明暗，母材质用它打破大墙面的重复感。"""
    return grey(0.5 + 0.12 * fbm(1, 8, 1.2) + 0.05 * fbm(6, 40, 1.0)), np.zeros((N, N)), np.ones((N, N)), np.full((N, N), 0.8), np.zeros((N, N))


def main():
    out = sys.argv[1]
    only = set(sys.argv[2:])
    os.makedirs(out, exist_ok=True)
    info_path = os.path.join(out, "surfaces.json")
    info = json.load(open(info_path)) if os.path.exists(info_path) else {}
    for name, (fn, size, neutral) in SETS.items():
        if only and name not in only:
            continue
        T.RNG = np.random.default_rng(zlib.crc32(name.encode()))        # 每套各自的随机数，单独重做一套结果不变
        d, h, ao, rough, joint = fn()
        d = np.clip(d, 0, 1)
        full = lambda a: np.broadcast_to(np.clip(np.asarray(a, float), 0, 1), (N, N))
        save(os.path.join(out, "T_B_%s_D.png" % name), to_srgb(d))
        save(os.path.join(out, "T_B_%s_N.png" % name), normal_map(np.broadcast_to(np.asarray(h, float), (N, N)), 0.7))
        save(os.path.join(out, "T_B_%s_ORM.png" % name), np.stack([full(ao), full(rough), full(joint)], axis=-1))
        lum = (d * np.array([0.2126, 0.7152, 0.0722])).sum(-1)
        w = 1 - full(joint)
        info[name] = {"size": size, "neutral": neutral, "mean": round(float((lum * w).sum() / w.sum()), 4) if neutral else 1.0}
        print(name, info[name], flush=True)
    json.dump(info, open(info_path, "w"), indent=1, sort_keys=True)


if __name__ == "__main__":
    main()
