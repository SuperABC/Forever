# 餐饮家具：餐桌卡座吧台、商用厨房、路边摊。占地尺寸由布局代码写死，用dims锁住。
# 坐标约定见flib.py：+X正面、-X背面、原点底面中心。通用曲面工具和瓶罐小件借用fam_shop。
import math

from mathutils import Matrix, Vector

from fam_home import mug, rounded, vase
from fam_shop import bag, bar_frame, bottle, casters, ering, loft, sheet, smooth_keys, tin, towel_stack, wob
from flib import asset, rounded_rect


# ------------------------------------------------------------------ 餐具
def plate(a, x, y, z, r=0.10, mat="Ceramic", rim=None):
    a.lathe([(0, 0), (r * 0.55, 0), (r * 0.62, 0.004), (r * 0.98, 0.015), (r, 0.018), (r * 0.975, 0.0185), (r * 0.62, 0.0075), (0, 0.006)], mat, seg=36, center=(x, y, z), smooth=60, rings=False)
    if rim:
        a.lathe([(r * 0.95, 0.0168), (r * 0.90, 0.0155)], rim, seg=36, center=(x, y, z))


def rice_bowl(a, x, y, z, r=0.056, mat="Ceramic", fill=None, rim=None):
    h = r * 1.0
    a.lathe([(0, 0), (r * 0.42, 0), (r * 0.44, 0.006), (r * 0.80, h * 0.45), (r, h), (r * 0.955, h), (r * 0.74, h * 0.45), (0, 0.012)], mat, seg=28, center=(x, y, z), smooth=70, rings=False)
    if rim:
        a.lathe([(r * 0.93 + 0.0006, h * 0.80), (r * 0.975 + 0.0006, h * 0.93)], rim, seg=28, center=(x, y, z))
    if fill:
        a.lathe([(r * 0.90, h * 0.80), (r * 0.5, h * 0.93), (0, h * 0.98)], fill, seg=24, center=(x, y, z), smooth=80)


def cup(a, x, y, z, r=0.030, h=0.055, mat="Ceramic", tea=True):
    a.lathe([(0, 0), (r * 0.62, 0), (r * 0.70, 0.004), (r * 0.95, h * 0.6), (r, h), (r * 0.94, h), (r * 0.80, h * 0.4), (0, h * 0.10)], mat, seg=22, center=(x, y, z), smooth=70, rings=False)
    if tea:
        a.lathe([(r * 0.90, h * 0.72), (0, h * 0.722)], "FruitOrange", seg=18, center=(x, y, z))


def glass(a, x, y, z, kind="tumbler", s=1.0, fill=None):
    """玻璃杯：tumbler直杯 / wine高脚 / beer扎啤。"""
    if kind == "wine":
        a.lathe([(0, 0), (0.034, 0), (0.034, 0.002), (0.006, 0.006), (0.0038, 0.02), (0.0038, 0.085), (0.010, 0.092), (0.034, 0.115), (0.040, 0.145), (0.033, 0.200), (0.0315, 0.200), (0.0385, 0.145), (0.032, 0.117), (0, 0.098)], "Glass", seg=24, center=(x, y, z), smooth=70, rings=False)
        if fill:
            a.lathe([(0, 0.0985), (0.0315, 0.118), (0.0375, 0.140), (0, 0.1402)], fill, seg=22, center=(x, y, z), smooth=60, rings=False)
        return
    r, h = (0.033 * s, 0.105 * s) if kind == "tumbler" else (0.040 * s, 0.135 * s)
    a.lathe([(0, 0), (r * 0.86, 0), (r, h), (r * 0.94, h), (r * 0.81, h * 0.08), (0, h * 0.08)], "Glass", seg=20, center=(x, y, z), smooth=50, rings=False)
    if fill:
        a.lathe([(0, h * 0.085), (r * 0.80, h * 0.085), (r * 0.92, h * 0.80), (0, h * 0.802)], fill, seg=18, center=(x, y, z), smooth=50, rings=False)
    if kind == "beer":
        a.tube([(x, y + r * 0.95, z + h * 0.82), (x, y + r + 0.030, z + h * 0.78), (x, y + r + 0.030, z + h * 0.28), (x, y + r * 0.90, z + h * 0.22)], 0.0055, "Glass", seg=8, fillet=0.014)
        if fill:
            a.lathe([(r * 0.93, h * 0.80), (r * 0.97, h * 0.98), (r * 0.7, h * 1.05), (0, h * 1.06)], "FlowerWhite", seg=18, center=(x, y, z), smooth=80)


def chopsticks(a, x, y, z, rot=0.0, mat="WalnutDark", l=0.235):
    """一双筷子放在筷架上，沿X，头朝-X。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.box((-0.075, 0, 0.005), (0.018, 0.045, 0.010), "Ceramic", bevel=0.003)
        for s in (-1, 1):
            a.cyl((-l / 2, s * 0.0045, 0.0135), (l / 2, s * 0.0075, 0.0045), 0.0022, mat, r2=0.0038, seg=8)


def spoon(a, x, y, z, rot=0.0, mat="Ceramic"):
    with a.at((x, y, z), (0, 0, rot)):
        rows = []
        for px, hw, zz in smooth_keys([(-0.065, 0.004, 0.010), (-0.052, 0.018, 0.006), (-0.030, 0.023, 0.004), (-0.010, 0.016, 0.006), (0.006, 0.008, 0.012), (0.040, 0.0075, 0.018), (0.070, 0.0085, 0.020), (0.076, 0.004, 0.020)], 18):
            rows.append([Vector((px, hw * math.cos(t), zz + 0.0022 * math.sin(t) + (0.010 * (math.cos(t) ** 2) if px < 0 else 0))) for t in (2 * math.pi * k / 10 for k in range(10))])
        loft(a, rows, mat, smooth=90)


def chopstick_cup(a, x, y, z, n=14):
    a.lathe([(0, 0), (0.036, 0), (0.038, 0.004), (0.038, 0.125), (0.035, 0.125), (0.034, 0.006), (0, 0.006)], "Walnut", seg=24, center=(x, y, z), rings=False)
    for s in (0.02, 0.105):
        a.lathe([(0.0383, s), (0.0392, s + 0.002), (0.0392, s + 0.008), (0.0383, s + 0.010)], "Steel", seg=24, center=(x, y, z))
    for i in range(n):
        t, q = i * 2.4, 0.026 * math.sqrt((i + 0.5) / n)
        a.cyl((x + q * 0.6 * math.cos(t), y + q * 0.6 * math.sin(t), z + 0.008), (x + q * 1.15 * math.cos(t), y + q * 1.15 * math.sin(t), z + 0.228 + 0.006 * (i % 3)), 0.0022, ("Oak", "Walnut", "Oak")[i % 3], r2=0.0034, seg=6)


def tissue_box(a, x, y, z, rot=0.0, mat="Walnut"):
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.035), (0.115, 0.185, 0.070), mat, bevel=0.005, grain="y")
        a.box((0, 0, 0.0703), (0.030, 0.120, 0.001), "Black", bevel=0)
        sheet(a, lambda u, v: (0.012 * math.sin(u * 6.5) * (0.4 + v), (u - 0.5) * (0.085 - 0.02 * v), 0.066 + 0.048 * v - 0.016 * v * math.cos(u * 8)), 12, 5, "LinenWhite", 0.0012)


def condiments(a, x, y, z, rot=0.0):
    """小托盘：酱油醋瓶+辣椒罐+盐罐。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.prism(rounded(0.09, 0.20, 0.02), 0.008, "Steel", plane="xy", offset=0.004, bevel=0.002)
        for i, (m, c) in enumerate((("Black", "PlasticRed"), ("Meat", "PlasticYellow"))):
            bottle(a, 0, -0.070 + i * 0.048, 0.008, "slim", "Glass", c, 0.020, 0.135)
            a.cyl((0, -0.070 + i * 0.048, 0.010), (0, -0.070 + i * 0.048, 0.062), 0.0185, m, seg=14)
        a.lathe([(0, 0), (0.024, 0), (0.026, 0.004), (0.026, 0.045), (0.022, 0.050), (0, 0.050)], "Glass", seg=20, center=(0, 0.030, 0.008))
        a.cyl((0, 0.030, 0.011), (0, 0.030, 0.042), 0.0235, "Tomato", seg=18)
        a.cyl((0, 0.030, 0.056), (0, 0.030, 0.066), 0.027, "Steel", seg=20)
        a.rod((0.006, 0.032, 0.05), (0.018, 0.046, 0.105), 0.0025, "Steel", seg=6)
        a.lathe([(0, 0), (0.017, 0), (0.019, 0.004), (0.015, 0.050), (0.012, 0.062), (0, 0.066)], "Ceramic", seg=18, center=(0, 0.076, 0.008))


# ------------------------------------------------------------------ 食材
def lump(a, x, y, z, r, mat, s=(1, 1, 0.8), seg=8):
    """一坨不规则食物。"""
    with a.at((x, y, z), (a.rnd.uniform(-25, 25), a.rnd.uniform(-25, 25), a.rnd.uniform(0, 360)), (s[0] * a.rnd.uniform(0.8, 1.2), s[1] * a.rnd.uniform(0.8, 1.2), s[2] * a.rnd.uniform(0.85, 1.15))):
        a.sphere((0, 0, 0), r, mat, seg=seg)


def carrot(a, p, rot, l=0.16):
    with a.at(p, rot):
        a.lathe([(0, 0), (0.004, 0.005), (0.011, l * 0.35), (0.016, l * 0.75), (0.018, l * 0.94), (0.010, l), (0, l)], "FruitOrange", seg=12, matrix=Matrix.Rotation(math.pi / 2, 4, "Y"), smooth=70)
        for k in range(4):
            a.leaf((l * 0.99, 0, 0), (1, 0.35 * math.sin(k * 2.1), 0.35 * math.cos(k * 2.1) + 0.2), 0.07, 0.016, "Leaf", droop=0.5, seg=4)


def cucumber(a, p, rot, l=0.19, r=0.018, mat="GlossGreen"):
    with a.at(p, rot):
        a.tube([(0, 0, 0), (l * 0.5, 0.008, 0), (l, 0, 0)], r, mat, seg=12, fillet=l * 0.4)
        a.sphere((0, 0, 0), r * 0.99, mat, seg=12, scale=(0.7, 1, 1))
        a.sphere((l, 0, 0), r * 0.99, mat, seg=12, scale=(0.7, 1, 1))


def cabbage(a, x, y, z, r=0.07):
    a.sphere((x, y, z + r * 0.92), r * 0.90, "LeafLight", seg=16, scale=(1, 1, 0.95))
    for k in range(9):
        t = k * 2.4
        zz = z + r * (0.25 + 0.05 * (k % 3))
        a.leaf((x + r * 0.55 * math.cos(t), y + r * 0.55 * math.sin(t), zz), (math.cos(t), math.sin(t), 1.6), r * 1.7, r * 1.5, "Lettuce" if k % 2 else "LeafLight", droop=-1.15 if k % 3 else -0.6, fold=0.35, seg=6, tip=2.6)


def pepper(a, x, y, z, mat="Tomato", r=0.034, rot=(0, 0, 0)):
    with a.at((x, y, z), rot):
        rows = []
        for rr, zz in ((0.35, 0.0), (0.75, 0.05), (0.92, 0.35), (1.0, 0.9), (0.95, 1.45), (0.55, 1.65), (0.18, 1.52)):
            rows.append([Vector((r * rr * (1 + 0.10 * math.cos(4 * t)) * math.cos(t), r * rr * (1 + 0.10 * math.cos(4 * t)) * math.sin(t), zz * r)) for t in (2 * math.pi * k / 24 for k in range(24))])
        loft(a, rows, mat, smooth=100)
        a.rod((0, 0, 1.5 * r), (0.004, 0.002, 1.95 * r), r * 0.11, "Leaf", seg=8)


def gn_pan(a, x, y, z, dx, dy, depth, mat="Steel"):
    """份数盆：口沿中心高z，往下深depth，内外壁都有。"""
    def ring(gx, gy, zz, r):
        return [Vector((x + p, y + q, zz)) for p, q in rounded(dx + gx, dy + gy, r)]
    loft(a, [ring(-0.030, -0.030, z - depth, 0.025), ring(-0.020, -0.020, z - 0.004, 0.022), ring(0, 0, z - 0.003, 0.016), ring(0, 0, z, 0.016), ring(-0.022, -0.022, z, 0.022), ring(-0.034, -0.034, z - depth + 0.004, 0.024)], mat, smooth=40)


def crate(a, x, y, z, dx, dy, h, mat="PlasticBlue", fill=None):
    """敞口塑料周转筐：壁上一排竖孔和提手口。fill=(材质,...)时装满圆滚滚的菜。"""
    def ring(g, zz, r):
        return [Vector((x + p, y + q, z + zz)) for p, q in rounded_rect(dx + g, dy + g, r)]
    loft(a, [ring(-0.030, 0, 0.02), ring(-0.012, h - 0.030, 0.02), ring(0, h - 0.028, 0.022), ring(0, h, 0.022), ring(-0.026, h, 0.018), ring(-0.048, 0.010, 0.016)], mat, smooth=35)
    for k in range(int(dy / 0.030) - 1):
        yy = y - dy / 2 + 0.045 + k * (dy - 0.09) / max(1, int(dy / 0.030) - 2)
        for s in (-1, 1):
            a.box((x + s * (dx / 2 - 0.0095), yy, z + h * 0.38), (0.003, 0.014, h * 0.46), "Black", bevel=0, rot=(0, s * 3, 0))
    for s in (-1, 1):
        a.box((x + s * (dx / 2 - 0.0062), y, z + h * 0.76), (0.003, 0.11, 0.024), "Black", bevel=0, rot=(0, s * 3, 0))
    if fill:
        r = 0.040
        nx, ny = max(2, int((dx - 0.06) / (2 * r))), max(2, int((dy - 0.06) / (2 * r)))
        for i in range(nx):
            for j in range(ny):
                lump(a, x - dx / 2 + 0.065 + i * (dx - 0.13) / (nx - 1), y - dy / 2 + 0.065 + j * (dy - 0.13) / (ny - 1), z + h - 0.020 + a.rnd.uniform(-0.01, 0.012), r, fill[(i * 2 + j) % len(fill)], (1.15, 1, 0.95), 12)


def heap(a, x0, x1, y0, y1, z, kind, n=None):
    """在盆/托盘里铺一层食物：矩形范围，z=食物顶面附近。"""
    cx, cy, w, d = (x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0
    base = {"greens": "Leaf", "carrot": "FruitOrange", "tomato": "Tomato", "meat": "Meat", "fried": "Bread", "dumpling": "Wax", "corn": "FlowerYellow", "onion": "FlowerWhite", "noodle": "Cheese", "soup": "Meat", "rice": "LinenWhite", "purple": "FruitPurple"}[kind]

    def top(u, v):
        return x0 + w * u, y0 + d * v, z - 0.012 + 0.010 * (1 - (2 * u - 1) ** 2) * (1 - (2 * v - 1) ** 2) + 0.006 * wob(u * 5, v * 5, cx * 7)
    sheet(a, top, 8, 8, base, 0.003)
    n = n or max(6, int(w * d / 0.0008))
    for i in range(n):
        px, py = a.rnd.uniform(x0 + 0.012, x1 - 0.012), a.rnd.uniform(y0 + 0.012, y1 - 0.012)
        pz = z + a.rnd.uniform(-0.004, 0.006)
        if kind == "greens":
            t = a.rnd.uniform(0, 6.28)
            a.leaf((px, py, pz), (math.cos(t), math.sin(t), 0.5), 0.045, 0.026, a.rnd.choice(["Lettuce", "Leaf", "LeafLight"]), droop=0.8, seg=3)
        elif kind in ("carrot", "corn", "purple", "onion"):
            a.box((px, py, pz), (0.016, 0.012, 0.010), base, bevel=0.002, seg=1, rot=(a.rnd.uniform(-40, 40), a.rnd.uniform(-40, 40), a.rnd.uniform(0, 90)))
        elif kind == "tomato":
            a.cyl((px, py, pz), (px + a.rnd.uniform(-0.003, 0.003), py, pz + 0.006), 0.018, "Tomato", seg=12)
            a.cyl((px, py, pz + 0.0055), (px, py, pz + 0.0068), 0.013, "FruitOrange", seg=10)
        elif kind == "noodle":
            t = a.rnd.uniform(0, 6.28)
            a.tube([(px, py, pz - 0.004), (px + 0.02 * math.cos(t), py + 0.02 * math.sin(t), pz + 0.008), (px + 0.035 * math.cos(t + 1), py + 0.035 * math.sin(t + 1), pz + 0.002)], 0.0022, "Cheese", seg=5, fillet=0.015)
        elif kind == "dumpling":
            lump(a, px, py, pz + 0.004, 0.020, "Wax", (1.3, 0.8, 0.8), 10)
        elif kind != "rice" and kind != "soup":
            lump(a, px, py, pz, 0.015, base if a.rnd.random() < 0.8 else "Meat", (1.2, 1, 0.8))


def skewer(a, p, rot, kind=0, l=0.24):
    """一串烤串，沿X，签尾朝+X。"""
    with a.at(p, rot):
        a.cyl((-l * 0.45, 0, 0), (l * 0.55, 0, 0), 0.0016, "OakPale", seg=6)
        seq = (("Meat", "Meat", "Meat", "Meat", "Meat"), ("Meat", "Tomato", "Meat", "LeafLight", "Meat"), ("Bread", "Bread", "Bread", "Bread"), ("Wax", "Wax", "Wax", "Wax"))[kind % 4]
        for i, m in enumerate(seq):
            x = -l * 0.40 + i * 0.029
            if kind % 4 == 3:
                a.sphere((x, 0, 0), 0.0145, m, seg=10)
            else:
                a.box((x, 0, 0), (0.024, 0.026, 0.015), m, bevel=0.005, seg=2, rot=(a.rnd.uniform(-20, 20), a.rnd.uniform(-8, 8), a.rnd.uniform(-12, 12)))


# ------------------------------------------------------------------ 锅具
def wok(a, x, y, z, r=0.19, handle=0.0, fill=None, tool=True):
    """炒锅，z=锅底；handle=长柄方向(度)。"""
    h = r * 0.42
    prof = [(0, 0), (r * 0.35, r * 0.035), (r * 0.68, r * 0.17), (r * 0.90, r * 0.32), (r, h), (r * 0.975, h), (r * 0.875, r * 0.335), (r * 0.66, r * 0.195), (r * 0.34, r * 0.065), (0, r * 0.030)]
    a.lathe(prof, "CastIron", seg=40, center=(x, y, z), smooth=60, rings=False)
    with a.at((x, y, z + h * 0.82), (0, 0, handle)):
        a.tube([(r * 0.93, 0, 0), (r * 1.12, 0, 0.03), (r * 1.35, 0, 0.055)], None, "Steel", flat=(0.024, 0.006), fillet=0.02)
        a.cyl((r * 1.30, 0, 0.050), (r * 1.30 + 0.13, 0, 0.078), 0.013, "Walnut", seg=14, bevel=0.005)
        a.tube([(-r * 0.93, -0.035, 0.0), (-r * 1.08, -0.03, 0.02), (-r * 1.08, 0.03, 0.02), (-r * 0.93, 0.035, 0.0)], 0.005, "Steel", seg=8, fillet=0.015)
    if fill:
        q = r * 0.60
        a.lathe([(r * 0.74, r * 0.21), (0, r * 0.235)], "Meat" if fill != "greens" else "Leaf", seg=28, center=(x, y, z))
        for i in range(34):
            t, d = i * 2.4, q * math.sqrt((i + 0.5) / 34)
            px, py, pz = x + d * math.cos(t), y + d * math.sin(t), z + r * 0.25 + 0.012 * (1 - d / q)
            m = a.rnd.choice(("Lettuce", "Leaf", "FruitOrange", "Meat") if fill == "greens" else ("Bread", "Cheese", "Tomato", "LeafLight"))
            if m in ("Lettuce", "Leaf"):
                a.leaf((px, py, pz), (math.cos(t * 1.3), math.sin(t * 1.3), 0.4), 0.05, 0.026, m, droop=0.7, seg=3)
            else:
                lump(a, px, py, pz, 0.013, m, (1.3, 1, 0.7))
    if tool:
        with a.at((x, y, z), (0, 0, handle + 115)):
            a.tube([(0.02, 0, r * 0.27), (r * 0.80, 0, r * 0.47), (r * 1.55, 0, r * 0.92)], 0.005, "Steel", seg=10, fillet=0.06)
            a.cyl((r * 1.35, 0, r * 0.80), (r * 1.85, 0, r * 1.10), 0.010, "Walnut", seg=12, bevel=0.004)


def stockpot(a, x, y, z, r=0.14, h=0.20, lid=True, fill=None, mat="Steel", rot=0.0):
    a.lathe([(0, 0), (r * 0.94, 0), (r, 0.008), (r, h - 0.004), (r + 0.006, h), (r + 0.002, h + 0.003), (r - 0.005, h), (r - 0.005, 0.012), (0, 0.010)], mat, seg=40, center=(x, y, z), smooth=45)
    with a.at((x, y, z), (0, 0, rot)):
        for s in (-1, 1):
            a.tube([(-0.045, s * (r - 0.002), h * 0.80), (-0.040, s * (r + 0.035), h * 0.83), (0.040, s * (r + 0.035), h * 0.83), (0.045, s * (r - 0.002), h * 0.80)], 0.006, "Steel", seg=10, fillet=0.015)
            for k in (-1, 1):
                a.box((k * 0.045, s * (r + 0.001), h * 0.80), (0.022, 0.005, 0.030), "Steel", bevel=0.002)
    if lid:
        a.lathe([(r + 0.002, h + 0.003), (r + 0.004, h + 0.008), (r * 0.75, h + 0.022), (r * 0.2, h + 0.030), (0, h + 0.030)], mat, seg=40, center=(x, y, z), smooth=60)
        a.tube([(x - 0.030, y, z + h + 0.028), (x - 0.026, y, z + h + 0.055), (x + 0.026, y, z + h + 0.055), (x + 0.030, y, z + h + 0.028)], 0.006, "Steel", seg=10, fillet=0.012)
    elif fill:
        a.lathe([(r - 0.0055, h * 0.80), (0, h * 0.805)], fill, seg=36, center=(x, y, z))
        a.tube([(x + r * 0.2, y, z + h * 0.5), (x + r * 0.9, y + 0.01, z + h + 0.04), (x + r * 1.35, y + 0.02, z + h + 0.16)], 0.005, "Steel", seg=10, fillet=0.05)
        for i in range(9):
            t, d = i * 2.4, r * 0.75 * math.sqrt((i + 0.5) / 9)
            lump(a, x + d * math.cos(t), y + d * math.sin(t), z + h * 0.81, 0.016, ("LeafLight", "FruitOrange", "Wax")[i % 3], (1, 1, 0.5))


# ------------------------------------------------------------------ 餐厅
def place_setting(a, z, cloth=False):
    """一人份餐具：坐在+X一侧，以盘心为原点。"""
    if cloth:
        a.box((0.0, 0, z + 0.0012), (0.22, 0.34, 0.0024), "LinenBeige", bevel=0.0008, seg=1)
        z += 0.0026
    plate(a, 0, 0, z, 0.095, "Ceramic", "GlossBlue")
    rice_bowl(a, 0, 0, z + 0.007, 0.052, "Ceramic", rim="GlossBlue")
    chopsticks(a, 0.0, 0.130, z)
    spoon(a, 0.01, 0.0, z + 0.050, 35)
    cup(a, -0.095, 0.115, z)


@asset("TableSquare", (0.80, 0.80, None))
def table_square(a):
    """四方餐桌：木面+铸铁底盘，两人份餐具。"""
    a.prism(rounded_rect(0.80, 0.80, 0.03), 0.030, "Walnut", plane="xy", offset=0.735, bevel=0.005, seg=3, grain="y", smooth=60)
    a.prism(rounded_rect(0.50, 0.50, 0.03), 0.012, "MetalBlack", plane="xy", offset=0.714, bevel=0.003)
    a.cyl((0, 0, 0.045), (0, 0, 0.710), 0.036, "MetalBlack", seg=28)
    a.lathe([(0.075, 0.710), (0.040, 0.655), (0.036, 0.655)], "MetalBlack", seg=28, smooth=60)
    rows = [[Vector((p, q, z)) for p, q in rounded_rect(w, w, w * 0.12)] for w, z in ((0.46, 0.0), (0.47, 0.006), (0.465, 0.018), (0.30, 0.032), (0.12, 0.050), (0.085, 0.070))]
    loft(a, rows, "CastIron", smooth=40)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.20, s * 0.20, 0.018), (sx * 0.20, s * 0.20, 0.028), 0.009, "Steel", seg=12)
    z = 0.75
    for side in (0, 180):
        with a.at((0, 0, 0), (0, 0, side)):
            with a.at((0.255, -0.05, 0)):
                place_setting(a, z, True)
    condiments(a, -0.02, -0.275, z, 4)
    tissue_box(a, 0.02, 0.285, z, -5)
    a.lathe([(0, 0), (0.045, 0), (0.062, 0.018), (0.066, 0.045), (0.048, 0.082), (0.026, 0.092), (0, 0.094)], "Ceramic", seg=30, center=(0.0, 0.07, z), smooth=70)      # 茶壶
    a.sphere((0.0, 0.07, z + 0.100), 0.009, "GlossBlue", seg=12)
    a.lathe([(0.0660, 0.048), (0.0632, 0.054)], "GlossBlue", seg=30, center=(0.0, 0.07, z))
    a.tube([(0.055, 0.07, z + 0.030), (0.085, 0.07, z + 0.055), (0.100, 0.07, z + 0.085)], 0.0085, "Ceramic", seg=12, fillet=0.02)
    a.tube([(-0.055, 0.07, z + 0.065), (-0.095, 0.07, z + 0.070), (-0.095, 0.07, z + 0.028), (-0.060, 0.07, z + 0.022)], 0.005, "Ceramic", seg=10, fillet=0.02)
    a.hit(-0.40, 0.40, -0.40, 0.40, 0.70, 0.75)
    a.hit_capsule((0, 0, 0.05), (0, 0, 0.70), 0.045)
    a.hit(-0.23, 0.23, -0.23, 0.23, 0.0, 0.045)


@asset("TableRound", (0.95, 0.95, None))
def table_round(a):
    """西餐圆桌：垂褶桌布、三人份刀叉酒杯、烛台花瓶。"""
    a.lathe([(0, 0), (0.235, 0), (0.240, 0.008), (0.225, 0.022), (0.09, 0.040), (0.045, 0.065), (0.036, 0.10), (0.036, 0.70), (0, 0.70)], "MetalBlack", seg=44, smooth=50)
    a.cyl((0, 0, 0.700), (0, 0, 0.735), 0.425, "Plywood", seg=48)
    seg, k = 132, 11

    def ring(r, z, f, ph=0.0):
        return [Vector(((r + f * (math.cos(k * t + ph) + 0.35 * math.cos(5 * t + 1))) * math.cos(t), (r + f * (math.cos(k * t + ph) + 0.35 * math.cos(5 * t + 1))) * math.sin(t), z + (0.12 * f * math.cos(k * t + ph) if f else 0))) for t in (2 * math.pi * i / seg for i in range(seg))]
    rows = [ring(0.4265, 0.705, 0), ring(0.427, 0.55, 0.008), ring(0.436, 0.34, 0.024)]   # 桌布内层 -> 下摆 -> 外层 -> 桌面
    rows += [ring(0.441, 0.336, 0.0245)]
    for i in range(9):
        t = i / 8
        rows.append(ring(0.442 - 0.010 * t, 0.345 + (0.715 - 0.345) * t, 0.0245 * (1 - t) ** 0.8))
    rows += [ring(0.431, 0.728, 0), ring(0.426, 0.736, 0), ring(0.416, 0.7395, 0), ring(0.30, 0.7395, 0)]
    loft(a, rows, "LinenWhite", False, True, smooth=110)
    rows = [[Vector((p * s, q * s, z)) for p, q in rounded_rect(0.56, 0.56, 0.012)] for s, z in ((1.0, 0.7400), (1.0, 0.7418), (0.996, 0.7424), (0.6, 0.7424))]                 # 对角铺的小方巾
    with a.at((0, 0, 0), (0, 0, 45)):
        loft(a, rows, "LinenRed", smooth=60)
    z = 0.740
    for i in range(3):
        with a.at((0, 0, 0), (0, 0, i * 120)):
            with a.at((0.300, 0, z + (0.0026 if i >= 0 else 0))):
                plate(a, 0, 0, 0, 0.115, "Ceramic", "Gold")
                plate(a, 0, 0, 0.007, 0.080, "Ceramic")
                with a.at((0.0, 0, 0.0155)):                     # 叠成三角的餐巾
                    a.prism([(-0.050, -0.045), (0.050, 0.0), (-0.050, 0.045)], 0.012, "LinenWhite", plane="xy", offset=0.006, bevel=0.004)
                for y, kind in ((0.140, "knife"), (-0.140, "fork")):
                    a.tube([(0.085, y, 0.004), (0.0, y, 0.004), (-0.015, y, 0.004)], None, "Steel", flat=(0.010, 0.0035))
                    if kind == "knife":
                        a.prism([(-0.012, y - 0.005), (-0.105, y - 0.004), (-0.118, y + 0.004), (-0.095, y + 0.010), (-0.012, y + 0.006)], 0.0022, "Steel", plane="xy", offset=0.004, bevel=0.0006, seg=1)
                    else:
                        a.prism([(-0.012, y - 0.004), (-0.045, y - 0.011), (-0.065, y - 0.011), (-0.065, y + 0.011), (-0.045, y + 0.011), (-0.012, y + 0.004)], 0.0022, "Steel", plane="xy", offset=0.004, bevel=0.0006, seg=1)
                        for q in (-1, 0, 1):
                            a.box((-0.085, y + q * 0.0088, 0.004), (0.045, 0.0040, 0.0022), "Steel", bevel=0.0005, seg=1)
                glass(a, -0.135, 0.085, 0, "wine", fill="FruitPurple" if i < 2 else None)
    vase(a, 0.0, 0.0, z + 0.003, "Ceramic", h=0.13, flowers=5, flower="FlowerRed")
    for t in (1.05, 3.6):                                       # 蜡烛杯
        x, y = 0.11 * math.cos(t), 0.11 * math.sin(t)
        a.lathe([(0, 0), (0.026, 0), (0.030, 0.05), (0.028, 0.05), (0.024, 0.004), (0, 0.004)], "Glass", seg=20, center=(x, y, z + 0.003))
        a.cyl((x, y, z + 0.008), (x, y, z + 0.032), 0.022, "Wax", seg=18)
        a.sphere((x, y, z + 0.041), 0.004, "LightPanel", seg=8, scale=(1, 1, 2.0))
    for t in (0, 45, 90, 135):                                 # 四块错开，贴着圆
        a.hit(-0.425, 0.425, -0.18, 0.18, 0.34, 0.74, rot=(0, 0, t))
    a.hit_capsule((0, 0, 0.05), (0, 0, 0.40), 0.05)
    a.hit(-0.20, 0.20, -0.20, 0.20, 0.0, 0.04)


@asset("BoothSofa", (0.70, 1.30, 1.15))
def booth_sofa(a):
    """卡座：竖向绗缝高靠背，木踢脚和木压顶。"""
    f = "LeatherGreen"
    a.span(-0.33, 0.27, -0.62, 0.62, 0.0, 0.11, "WalnutDark", bevel=0.003)
    a.span(-0.345, 0.315, -0.645, 0.645, 0.11, 0.335, "Walnut", bevel=0.004, grain="y")
    for y in (-0.43, 0.0, 0.43):                                # 座箱面板线
        a.span(0.3155, 0.322, y - 0.205, y + 0.205, 0.135, 0.312, "Walnut", bevel=0.003, grain="y")
    a.cushion((0.055, 0, 0.405), (0.57, 1.285, 0.160), f, puff=0.022, round_=0.045, piping=f, dent=0.010, wrinkle=0.004, res=0.035)
    a.span(-0.345, -0.265, -0.645, 0.645, 0.335, 1.105, "Walnut", bevel=0.004, grain="y")
    with a.at((-0.255, 0, 0.44), (0, -5, 0)):
        n = 9
        for i in range(n):                                     # 竖向泡
            y = (i - (n - 1) / 2) * 1.272 / n
            a.cushion((0.035, y, 0.325), (0.665, 1.272 / n + 0.004, 0.125), f, puff=0.030, round_=0.045, rot=(0, 90, 0), wrinkle=0.0025, res=0.035)
    a.span(-0.350, -0.215, -0.650, 0.650, 1.105, 1.150, "Walnut", bevel=0.008, seg=3, grain="y")
    for y in (-0.60, 0.60):
        a.cyl((-0.2145, y, 1.128), (-0.2125, y, 1.128), 0.009, "Brass", seg=14)
    a.hit(-0.345, -0.16, -0.65, 0.65, 0.0, 1.15)
    a.hit(-0.16, 0.345, -0.645, 0.645, 0.0, 0.485)


@asset("BarCounter", (0.70, 2.40, None))
def bar_counter(a):
    """吧台：+X竖条木面+大理石高台面+黄铜脚踏；-X低工作台、咖啡机、杯架、冰柜。"""
    a.span(-0.30, 0.16, -1.15, 1.15, 0.0, 0.10, "LacCharcoal", bevel=0.002)
    for s in (-1, 1):
        a.span(-0.32, 0.20, s * 1.17 - 0.018, s * 1.17 + 0.018, 0.0, 0.86, "WalnutDark", bevel=0.003, grain="z")
        a.span(0.02, 0.20, s * 1.17 - 0.018, s * 1.17 + 0.018, 0.86, 1.04, "WalnutDark", bevel=0.003, grain="z")
    a.span(0.165, 0.185, -1.152, 1.152, 0.10, 1.04, "WalnutDark", bevel=0.002)
    n = 46                                                     # 正面半圆竖条
    for i in range(n):
        y = -1.13 + 2.26 * i / (n - 1)
        a.cyl((0.186, y, 0.135), (0.186, y, 0.965), 0.0215, "LacGreen", seg=12, bevel=0.003)
    a.span(0.18, 0.212, -1.191, 1.191, 0.965, 0.985, "Brass", bevel=0.003)
    a.span(0.18, 0.212, -1.191, 1.191, 0.115, 0.135, "Brass", bevel=0.003)
    a.box((0.222, 0, 1.030), (0.016, 2.26, 0.010), "LightPanel", bevel=0.003)
    a.span(0.00, 0.35, -1.20, 1.20, 1.04, 1.075, "Marble", bevel=0.006, seg=3, grain="y")                 # 高台面
    a.span(0.00, 0.02, -1.152, 1.152, 0.88, 1.04, "WalnutDark", bevel=0.002)
    a.span(-0.35, 0.012, -1.19, 1.19, 0.86, 0.89, "Steel", bevel=0.004, grain="y")                        # 工作台面
    for s in (-1.02, -0.34, 0.34, 1.02):                         # 脚踏杆
        a.tube([(0.185, s, 0.20), (0.295, s, 0.20)], 0.009, "Brass", seg=12)
        a.cyl((0.205, s, 0.20), (0.212, s, 0.20), 0.026, "Brass", seg=20)
    a.rod((0.295, -1.15, 0.20), (0.295, 1.15, 0.20), 0.019, "Brass", seg=20)
    for s in (-1, 1):
        a.sphere((0.295, s * 1.155, 0.20), 0.023, "Brass", seg=16)
    with a.at((0, 0, 0), (0, 0, 180)):                          # 吧员侧
        a.span(-0.16, 0.30, -1.15, -0.42, 0.10, 0.855, "MetalDark", bevel=0.003)                        # 双门玻璃冰柜
        for i in (0, 1):
            y0 = -1.14 + i * 0.36
            a.span(0.302, 0.325, y0, y0 + 0.35, 0.185, 0.845, "MetalBlack", bevel=0.004)
            a.box((0.326, y0 + 0.175, 0.515), (0.003, 0.28, 0.58), "LightCool", bevel=0.001)
            for k in range(3):
                for q in range(4):
                    m = ("GlossGreen", "GlossRed", "FruitOrange", "GlassDark")[(q // 2 + k + i) % 4]
                    with a.at((0.3285, y0 + 0.07 + q * 0.070, 0.250 + k * 0.185), (0, 0, 0), (0.12, 1, 1)):      # 玻璃后面压扁的瓶子
                        bottle(a, 0, 0, 0, "slim", m, "Steel", 0.024, 0.165)
                a.box((0.332, y0 + 0.175, 0.245 + k * 0.185), (0.006, 0.28, 0.004), "Chrome", bevel=0.001, seg=1)
            a.box((0.3385, y0 + 0.175, 0.515), (0.002, 0.29, 0.59), "Glass", bevel=0)
            for p in ((0.015, 0.33), (0.335, 0.33)):
                a.box((0.332, y0 + p[0], 0.515), (0.016, 0.030, 0.66), "MetalBlack", bevel=0.002)
            for zz in (0.202, 0.828):
                a.box((0.332, y0 + 0.175, zz), (0.016, 0.35, 0.034), "MetalBlack", bevel=0.002)
            a.handle((0.340, y0 + (0.325 if i == 0 else 0.025), 0.515), 0.26, "Steel", "z", out=0.022, r=0.006)
        a.span(0.302, 0.312, -1.14, -0.43, 0.11, 0.175, "GrilleDark", bevel=0.002)
        a.span(-0.16, 0.28, -0.40, 1.15, 0.10, 0.12, "WalnutDark", bevel=0.002)                          # 中间和右边开放杯架
        for z in (0.36, 0.61):
            a.span(-0.16, 0.27, -0.40, 0.60, z, z + 0.018, "WalnutDark", bevel=0.002)
        a.span(-0.16, 0.30, -0.42, -0.40, 0.10, 0.855, "WalnutDark", bevel=0.002)
        a.span(-0.16, 0.30, 0.60, 0.62, 0.10, 0.855, "WalnutDark", bevel=0.002)
        for k, z in enumerate((0.628, 0.378, 0.120)):
            for i in range(11):
                for r in range(2):
                    x, y = 0.205 - r * 0.095, -0.345 + i * 0.087
                    if k == 0:
                        glass(a, x, y, z, "wine")
                    elif k == 1:
                        glass(a, x, y, z, "tumbler")
                        if (i + r) % 3 == 0:
                            glass(a, x, y, z + 0.022, "tumbler")
                    elif i < 6:
                        bottle(a, x, y, z, "slim", ("GlossGreen", "GlassDark", "Black", "FruitPurple")[(i + r) % 4], ("Gold", "GlossRed")[i % 2], 0.037, 0.225 if i % 2 else 0.215, None)
            if k == 2:
                a.box((0.10, 0.39, 0.205), (0.28, 0.34, 0.17), "Oak", bevel=0.004)
                for q in range(3):
                    a.box((0.2415, 0.39, 0.15 + q * 0.055), (0.006, 0.34, 0.045), "Oak", bevel=0.002)
        a.span(-0.16, 0.30, 0.62, 1.15, 0.10, 0.855, "WalnutDark", bevel=0.002)
        for q in range(3):
            a.door(0.3005, 0.62, 1.15, 0.105 + q * 0.25, 0.353 + q * 0.25, "Walnut", handle="lip", hmat="Brass")
        # 咖啡机(冲煮头朝吧员)
        with a.at((0.155, 0.62, 0.89)):
            a.box((0.0, 0, 0.033), (0.34, 0.62, 0.050), "Steel", bevel=0.010, seg=3)
            for sx in (-1, 1):
                for s in (-1, 1):
                    a.cyl((sx * 0.13, s * 0.26, 0), (sx * 0.13, s * 0.26, 0.012), 0.020, "Rubber", seg=14)
            a.box((-0.105, 0, 0.175), (0.124, 0.60, 0.25), "GlossRed", bevel=0.012, seg=3)
            a.box((0.0, 0, 0.305), (0.34, 0.62, 0.080), "GlossRed", bevel=0.018, seg=4)
            a.box((0.1705, 0, 0.308), (0.004, 0.50, 0.045), "Steel", bevel=0.0015)
            a.picture("Screens/clock", (0.1732, 0, 0.308), 0.06, 0.032)
            a.box((0.06, 0, 0.0595), (0.20, 0.56, 0.005), "Grille", bevel=0.001)
            for s in (-1, 1):
                a.cyl((0.065, s * 0.14, 0.268), (0.065, s * 0.14, 0.215), 0.036, "Chrome", seg=28)
                a.cyl((0.065, s * 0.14, 0.222), (0.065, s * 0.14, 0.186), 0.033, "Steel", seg=28, r2=0.029)
                a.cyl((0.095, s * 0.14, 0.205), (0.215, s * 0.14, 0.196), 0.012, "Walnut", seg=14, bevel=0.005)
                a.tube([(0.065, s * 0.14, 0.188), (0.065, s * 0.14, 0.172), (0.065, s * 0.14 + 0.016, 0.160)], 0.005, "Chrome", seg=8, fillet=0.008)
                cup(a, 0.065, s * 0.14, 0.062, 0.030, 0.050, "Ceramic")
                a.tube([(0.10, s * 0.265, 0.265), (0.145, s * 0.275, 0.22), (0.155, s * 0.285, 0.10)], 0.0045, "Chrome", seg=8, fillet=0.03)
                a.cyl((0.172, s * 0.255, 0.308), (0.190, s * 0.255, 0.308), 0.016, "PlasticBlack", seg=16)
            for i in range(6):                                 # 顶上倒扣的杯子
                for r in range(2):
                    with a.at((-0.07 + r * 0.085, -0.22 + i * 0.088, 0.397), (180, 0, 0)):
                        cup(a, 0, 0, 0, 0.036, 0.052, "Ceramic", False)
            a.tube([(p, q, 0.375) for p, q in rounded_rect(0.31, 0.59, 0.03)], 0.004, "Chrome", seg=8, closed=True)
            for p in ((0.15, 0.24), (0.15, -0.24), (-0.15, 0.24), (-0.15, -0.24)):
                a.rod((p[0], p[1], 0.342), (p[0], p[1], 0.376), 0.0035, "Chrome", seg=6)
        with a.at((0.13, 0.13, 0.89)):                           # 磨豆机
            a.box((0, 0, 0.09), (0.17, 0.13, 0.18), "MetalBlack", bevel=0.018, seg=3)
            a.box((0.06, 0, 0.012), (0.20, 0.13, 0.024), "MetalBlack", bevel=0.006)
            a.lathe([(0.030, 0.18), (0.062, 0.245), (0.062, 0.330), (0.059, 0.330), (0.058, 0.247), (0.027, 0.183)], "Glass", seg=28, smooth=40)
            a.lathe([(0, 0.185), (0.027, 0.185), (0.056, 0.248), (0.056, 0.285), (0, 0.293)], "Soil", seg=24, smooth=40)
            a.cyl((0, 0, 0.330), (0, 0, 0.340), 0.064, "PlasticBlack", seg=28)
            a.cyl((0.085, 0, 0.130), (0.115, 0, 0.115), 0.018, "Steel", seg=16)
        a.prism(rounded_rect(0.22, 0.30, 0.02), 0.016, "Oak", plane="xy", offset=0.898, bevel=0.003, loc=(0.16, -0.24, 0))
        for i in range(3):
            lump(a, 0.14 + 0.03 * (i % 2), -0.30 + i * 0.065, 0.932, 0.030, ("FruitOrange", "FruitGreen", "FruitOrange")[i], (1, 1, 1), 14)
        bottle(a, 0.10, -0.62, 0.89, "slim", "GlossGreen", "Gold", 0.038, 0.30)
        bottle(a, 0.10, -0.72, 0.89, "slim", "FruitPurple", "Gold", 0.038, 0.31)
        bottle(a, 0.12, -0.82, 0.89, "slim", "Glass", "PlasticBlack", 0.038, 0.29)
        bottle(a, 0.12, -0.92, 0.89, "pump", "FruitOrange", "PlasticBlack", 0.033, 0.26)
    z = 1.075                                                  # 客人侧台面：蛋糕罩、菜单架、酒杯、生啤龙头
    with a.at((0.19, -0.72, z)):
        a.lathe([(0, 0), (0.075, 0), (0.030, 0.012), (0.018, 0.030), (0.018, 0.055), (0.05, 0.066), (0.140, 0.070), (0.142, 0.078), (0, 0.078)], "Ceramic", seg=40, smooth=50)
        a.lathe([(0, 0.0785), (0.095, 0.0785), (0.098, 0.084), (0.098, 0.125), (0.092, 0.131), (0, 0.133)], "Bread", seg=36, smooth=50)
        a.lathe([(0.0985, 0.098), (0.0985, 0.108)], "FlowerWhite", seg=36)
        a.lathe([(0.099, 0.118), (0.097, 0.130), (0.085, 0.137), (0, 0.140)], "FlowerPink", seg=36, smooth=70)
        for i in range(8):
            a.sphere((0.072 * math.cos(i * math.pi / 4), 0.072 * math.sin(i * math.pi / 4), 0.146), 0.011, "Tomato", seg=10)
        a.lathe([(0.130, 0.0785), (0.130, 0.140), (0.115, 0.180), (0.075, 0.207), (0, 0.215)], "Glass", seg=36, smooth=80)
        a.lathe([(0, 0.212), (0.006, 0.215), (0.006, 0.222), (0.014, 0.230), (0.010, 0.242), (0, 0.245)], "Brass", seg=16, smooth=70)
    with a.at((0.17, 0.05, z)):                                 # 三头生啤塔
        a.box((0, 0, 0.008), (0.11, 0.34, 0.016), "Brass", bevel=0.004)
        for s in (-1, 1):
            a.cyl((0, s * 0.10, 0.016), (0, s * 0.10, 0.15), 0.022, "Brass", seg=22)
        a.cyl((0, -0.17, 0.165), (0, 0.17, 0.165), 0.033, "Brass", seg=28, bevel=0.010)
        for i in (-1, 0, 1):
            y = i * 0.105
            a.cyl((-0.030, y, 0.165), (-0.065, y, 0.165), 0.012, "Chrome", seg=14)
            a.tube([(-0.062, y, 0.165), (-0.080, y, 0.150), (-0.084, y, 0.110)], 0.009, "Chrome", seg=12, fillet=0.015)
            a.lathe([(0, 0), (0.008, 0.002), (0.010, 0.02), (0.015, 0.075), (0.011, 0.088), (0, 0.090)], ("GlossBlack", "GlossRed", "GlossGreen")[i + 1], seg=16, center=(-0.064, y, 0.172), smooth=60)
    with a.at((0.20, 0.52, z), (0, 0, 10)):                     # 菜单立牌
        a.box((0, 0, 0.009), (0.06, 0.16, 0.018), "Walnut", bevel=0.003)
        a.picture("Posters/menu", (0.003, 0, 0.116), 0.145, 0.199, thick=0.005, back="Walnut", tilt=6)
    glass(a, 0.24, 0.80, z, "beer", fill="FruitOrange")
    a.cyl((0.24, 0.80, z), (0.24, 0.80, z + 0.002), 0.05, "Cardboard", seg=24)
    glass(a, 0.22, 0.95, z, "wine", fill="FruitPurple")
    plate(a, 0.17, -0.33, z, 0.085, "Ceramic")
    for i in range(9):
        lump(a, 0.17 + 0.04 * math.cos(i * 2.4) * (i / 9) ** 0.5, -0.33 + 0.04 * math.sin(i * 2.4) * (i / 9) ** 0.5, z + 0.016, 0.011, ("Bread", "Cheese", "FruitGreen")[i % 3], (1.2, 0.9, 0.8))
    a.hit(0.0, 0.35, -1.20, 1.20, 0.86, 1.075)
    a.hit(-0.34, 0.21, -1.20, 1.20, 0.0, 0.89)
    a.hit(-0.33, 0.0, -0.95, -0.05, 0.89, 1.24)


@asset("BarStool", (0.42, 0.42, None))
def bar_stool(a):
    """吧椅：圆盘底+气杆+脚圈+矮背软座，坐的人朝+X。"""
    a.lathe([(0, 0), (0.200, 0), (0.205, 0.006), (0.198, 0.014), (0.06, 0.030), (0.034, 0.048), (0, 0.048)], "Brass", seg=48, smooth=50)
    a.cyl((0, 0, 0.045), (0, 0, 0.42), 0.026, "Brass", seg=24)
    a.cyl((0, 0, 0.42), (0, 0, 0.67), 0.017, "Chrome", seg=20)
    a.cyl((0, 0, 0.405), (0, 0, 0.430), 0.031, "Brass", seg=24)
    a.tube([(0.03 + 0.155 * math.cos(2 * math.pi * k / 36), 0.155 * math.sin(2 * math.pi * k / 36), 0.285) for k in range(36)], 0.010, "Brass", seg=12, closed=True)
    for s in (-1, 1):
        a.rod((0.0, s * 0.015, 0.285), (0.105, s * 0.130, 0.285), 0.008, "Brass", seg=10)
    a.cyl((0, 0, 0.270), (0, 0, 0.300), 0.034, "Brass", seg=24)
    a.box((0, 0, 0.675), (0.20, 0.20, 0.018), "MetalBlack", bevel=0.005)
    a.tube([(0.02, -0.05, 0.668), (0.04, -0.15, 0.655), (0.05, -0.19, 0.650)], 0.005, "Chrome", seg=8, fillet=0.03)
    f = "VelvetMustard"
    rows = [ering(0.005, 0, z, r, r * 1.01, 48, 2.3) for r, z in ((0.150, 0.682), (0.188, 0.688), (0.203, 0.706), (0.206, 0.730), (0.198, 0.752), (0.170, 0.766), (0.11, 0.772), (0.05, 0.770))]
    loft(a, rows, f, smooth=100)
    for z, r in ((0.712, 0.206), (0.744, 0.2035)):
        a.tube([p for p in ering(0.005, 0, z, r, r * 1.01, 48, 2.3)], 0.0032, f, seg=6, closed=True)
    n = 13                                                     # 弧形矮背：一排竖泡

    def back(t, r, z):
        return Vector((0.005 + r * math.cos(t), r * 1.01 * math.sin(t), z))
    for i in range(n):
        t0 = math.pi * (0.56 + 0.88 * i / n)
        t1 = math.pi * (0.56 + 0.88 * (i + 1) / n)
        rows = []
        edge = 0.035 * abs((i + 0.5) / n * 2 - 1) ** 2.5         # 两头低一点
        for z, g in ((0.728, 0.6), (0.740, 1.0), (0.83, 1.05), (0.925 - edge, 1.0), (0.948 - edge, 0.6), (0.953 - edge, 0.15)):
            r = []
            for k in range(14):
                q = 2 * math.pi * k / 14
                c, s = math.cos(q), math.sin(q)
                tt = (t0 + t1) / 2 + (t1 - t0) / 2 * math.copysign(abs(s) ** 0.6, s)
                r.append(back(tt, 0.186 + 0.021 * g * math.copysign(abs(c) ** 0.75, c), z))
            rows.append(r)
        loft(a, rows, f, smooth=100)
    a.tube([back(math.pi * (0.55 + 0.90 * k / 20), 0.2095, 0.790) for k in range(21)], None, "Brass", flat=(0.004, 0.016))
    a.hit(-0.15, 0.15, -0.15, 0.15, 0.0, 0.03)
    a.hit_capsule((0, 0, 0.05), (0, 0, 0.66), 0.035)
    for t in (0, 45, 90, 135):
        a.hit(-0.195, 0.195, -0.08, 0.08, 0.67, 0.77, rot=(0, 0, t))
    a.hit(-0.205, -0.14, -0.17, 0.17, 0.77, 0.95)


# ------------------------------------------------------------------ 商用厨房
def steel_feet(a, dx, dy, h=0.12, r=0.020):
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * dx, s * dy, 0.035), (sx * dx, s * dy, h), r, "Steel", seg=18)
            a.lathe([(0, 0), (r * 1.25, 0), (r * 1.3, 0.005), (r * 0.8, 0.030), (r * 0.8, 0.04), (0, 0.04)], "MetalBlack", seg=18, center=(sx * dx, s * dy, 0))


@asset("StoveRange", (0.85, 1.60, None))
def stove_range(a):
    """六眼商用灶+双烤箱，厨师站+X。"""
    steel_feet(a, 0.34, 0.74, 0.14, 0.022)
    a.span(-0.42, 0.335, -0.795, 0.795, 0.13, 0.80, "Steel", bevel=0.004, grain="y")
    for i in (0, 1):                                           # 烤箱门
        y0 = -0.79 + i * 0.79
        a.span(0.336, 0.366, y0 + 0.008, y0 + 0.782, 0.165, 0.655, "Steel", bevel=0.008, seg=3, grain="y")
        a.span(0.365, 0.369, y0 + 0.14, y0 + 0.65, 0.255, 0.500, "GlossBlack", bevel=0.002)
        a.tube([(0.371, y0 + 0.14, 0.255), (0.371, y0 + 0.65, 0.255), (0.371, y0 + 0.65, 0.500), (0.371, y0 + 0.14, 0.500)], 0.004, "Steel", seg=6, closed=True)
        a.handle((0.366, y0 + 0.395, 0.590), 0.60, "Steel", "y", out=0.040, r=0.011)
        for k in range(8):
            a.box((0.367, y0 + 0.28 + k * 0.034, 0.200), (0.002, 0.020, 0.006), "Black", bevel=0)
    a.span(0.30, 0.385, -0.797, 0.797, 0.665, 0.800, "Steel", bevel=0.012, seg=3, grain="y")                # 旋钮面板
    for i in range(8):
        y = -0.665 + i * 0.19
        big = i in (0, 7)
        a.cyl((0.385, y, 0.735), (0.389, y, 0.735), 0.034, "SteelDark", seg=28)
        a.cyl((0.389, y, 0.735), (0.418, y, 0.735), 0.025, "PlasticRed" if not big else "PlasticBlack", seg=28, bevel=0.005, r2=0.022)
        a.box((0.4185, y, 0.746), (0.002, 0.004, 0.020), "LacWhite", bevel=0.0005, seg=1)
        a.sphere((0.386, y + 0.052, 0.772), 0.0045, "LedGreen" if big else "LedRed", seg=8)
    a.tube([(0.385, -0.76, 0.690), (0.415, -0.76, 0.690), (0.415, 0.76, 0.690), (0.385, 0.76, 0.690)], 0.007, "Chrome", seg=10, fillet=0.015)          # 防撞横杆
    a.span(-0.42, 0.395, -0.80, 0.80, 0.800, 0.830, "Steel", bevel=0.005, grain="y")                       # 灶面
    a.span(-0.345, 0.335, -0.765, 0.765, 0.8295, 0.8315, "SteelDark", bevel=0.0005, grain="y")
    a.span(-0.425, -0.405, -0.80, 0.80, 0.800, 1.09, "Steel", bevel=0.003, grain="y")                      # 后挡板+搁架
    a.span(-0.42, -0.24, -0.80, 0.80, 1.085, 1.10, "Steel", bevel=0.003, grain="y")
    a.box((-0.243, 0, 1.103), (0.006, 1.60, 0.022), "Steel", bevel=0.002)
    for y in (-0.55, 0.0, 0.55):
        a.prism([(-0.405, 1.085), (-0.27, 1.085), (-0.405, 0.99)], 0.005, "Steel", plane="xz", offset=y, bevel=0.001, seg=1)
    for c in range(3):                                         # 六个灶眼+铸铁锅架
        y = -0.51 + c * 0.51
        for x in (-0.17, 0.16):
            a.lathe([(0, 0), (0.085, 0), (0.090, 0.004), (0.062, 0.012), (0.058, 0.026), (0.066, 0.030), (0.066, 0.038), (0.030, 0.042), (0, 0.042)], "CastIron", seg=32, center=(x, y, 0.831), smooth=40)
            a.cyl((x, y, 0.872), (x, y, 0.878), 0.040, "Brass", seg=24)
            for k in range(14):
                t = 2 * math.pi * k / 14
                a.box((x + 0.0665 * math.cos(t), y + 0.0665 * math.sin(t), 0.865), (0.002, 0.006, 0.005), "Black", bevel=0, rot=(0, 0, math.degrees(t)))
            for k in range(8):                                 # 八根辐条
                t = math.pi * (k + 0.5) / 4
                r0, r1 = 0.055, 0.205 if k % 2 == 0 else 0.205
                c0, s0 = math.cos(t), math.sin(t)
                q = min(0.158 / max(abs(c0), 1e-6), 0.235 / max(abs(s0), 1e-6))
                a.box((x + c0 * (r0 + q) / 2, y + s0 * (r0 + q) / 2, 0.894), (q - r0, 0.013, 0.016), "CastIron", bevel=0.002, rot=(0, 0, math.degrees(t)))
        for x in (-0.333, -0.005, 0.323):
            a.box((x, y, 0.889), (0.014, 0.494, 0.024), "CastIron", bevel=0.002)
        for s in (-1, 1):
            a.box((-0.005, y + s * 0.240, 0.889), (0.655, 0.014, 0.024), "CastIron", bevel=0.002)
            for x in (-0.333, 0.323):
                a.box((x, y + s * 0.240, 0.854), (0.018, 0.018, 0.048), "CastIron", bevel=0.002)
    z = 0.902
    wok(a, 0.14, -0.50, z - 0.012, 0.185, 20, "greens")
    stockpot(a, -0.17, -0.51, z, 0.135, 0.16, True, rot=90)
    stockpot(a, -0.17, 0.0, z, 0.115, 0.13, False, "FruitOrange", rot=90)
    a.lathe([(0, 0), (0.105, 0), (0.135, 0.045), (0.131, 0.045), (0.101, 0.005), (0, 0.005)], "CastIron", seg=36, center=(0.16, 0.51, z), smooth=50)       # 平底锅煎蛋
    a.tube([(0.285, 0.525, z + 0.038), (0.33, 0.54, z + 0.05), (0.41, 0.565, z + 0.06)], None, "CastIron", flat=(0.024, 0.010), fillet=0.02)
    for x, y in ((0.13, 0.48), (0.18, 0.555)):
        a.lathe([(0.045, 0.006), (0.040, 0.010), (0, 0.011)], "FlowerWhite", seg=20, center=(x, y, z), smooth=80)
        a.sphere((x, y, z + 0.011), 0.017, "Cheese", seg=14, scale=(1, 1, 0.55))
    for i, (k, m, c) in enumerate((("round", "GlossYellow", "PlasticRed"), ("slim", "GlossBlack", "PlasticRed"), ("slim", "GlossRed", "PlasticGreen"), ("jar", "GlossWhite", "Steel"), ("jar", "GlossWhite", "Steel"), ("jar", "Steel", "Steel"))):
        bottle(a, -0.33, 0.20 + i * 0.095, 1.10, k, m, c, 0.036, 0.0 + (0.20 if k != "jar" else 0.09), None) if i > 2 else None
    for i in range(3):
        a.lathe([(0, 0), (0.030, 0), (0.033, 0.06), (0.031, 0.06), (0.028, 0.004), (0, 0.004)], "Steel", seg=20, center=(-0.33, -0.60 + i * 0.09, 1.10))
        a.cyl((-0.33, -0.60 + i * 0.09, 1.105), (-0.33, -0.60 + i * 0.09, 1.145), 0.0285, ("FlowerWhite", "Tomato", "Leaf")[i], seg=16)
    a.hit(-0.425, 0.40, -0.80, 0.80, 0.0, 0.90)
    a.hit(-0.425, -0.24, -0.80, 0.80, 0.90, 1.10)
    a.hit(-0.31, -0.03, -0.65, 0.12, 0.90, 1.06)


@asset("PrepTable", (0.75, 1.60, None))
def prep_table(a):
    """备餐台：不锈钢台面+下层搁板+后面双柱吊架，砧板蔬菜份数盆。"""
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.33, s * 0.75, 0.03), (sx * 0.33, s * 0.75, 0.81), 0.019, "Steel", seg=18)
            a.lathe([(0, 0), (0.024, 0), (0.025, 0.005), (0.016, 0.03), (0, 0.04)], "MetalBlack", seg=16, center=(sx * 0.33, s * 0.75, 0))
    a.span(-0.375, 0.375, -0.80, 0.80, 0.805, 0.845, "Steel", bevel=0.005, seg=3, grain="y")
    a.span(-0.375, -0.360, -0.80, 0.80, 0.84, 0.94, "Steel", bevel=0.003, grain="y")
    a.span(-0.35, 0.35, -0.77, 0.77, 0.200, 0.222, "Steel", bevel=0.003, grain="y")
    for s in (-1, 1):                                          # 吊架
        a.cyl((-0.325, s * 0.70, 0.845), (-0.325, s * 0.70, 1.195), 0.014, "Steel", seg=16)
        a.cyl((-0.325, s * 0.70, 0.845), (-0.325, s * 0.70, 0.855), 0.026, "Steel", seg=18)
        a.prism([(-0.36, 1.196), (-0.06, 1.196), (-0.06, 1.188), (-0.31, 1.150), (-0.36, 1.150)], 0.006, "Steel", plane="xz", offset=s * 0.70, bevel=0.001, seg=1)
    a.span(-0.365, -0.045, -0.80, 0.80, 1.196, 1.215, "Steel", bevel=0.003, grain="y")
    a.tube([(-0.07, -0.68, 1.165), (-0.07, 0.68, 1.165)], 0.006, "Chrome", seg=10)                         # 票夹杆+挂的勺子
    for i in range(6):
        y = -0.50 + i * 0.075
        a.tube([(-0.070, y, 1.176), (-0.062, y, 1.170), (-0.064, y, 1.140), (-0.068, y, 0.985)], None, "Steel", flat=(0.012, 0.0025), fillet=0.006)
        if i % 2 == 0:
            a.sphere((-0.066, y, 0.965), 0.028, "Steel", seg=16, scale=(0.45, 1, 1))
        else:
            a.prism([(y - 0.030, 0.925), (y + 0.030, 0.925), (y + 0.026, 0.990), (y - 0.026, 0.990)], 0.0025, "Steel", plane="yz", offset=-0.068, bevel=0.0008, seg=1)
    z = 0.845
    a.prism(rounded_rect(0.34, 0.50, 0.015), 0.030, "Oak", plane="xy", offset=z + 0.015, bevel=0.004, loc=(0.13, -0.20, 0), rot=(0, 0, 0), grain="y")         # 砧板+菜刀
    with a.at((0.20, -0.02, z + 0.0315), (0, 0, 78)):
        a.prism([(-0.10, -0.040), (0.09, -0.040), (0.09, 0.035), (-0.085, 0.035), (-0.10, 0.025)], 0.0025, "Steel", plane="xy", bevel=0.0006, seg=1)
        a.box((0.145, 0.015, 0.0035), (0.12, 0.028, 0.016), "Walnut", bevel=0.005)
        for q in (0.115, 0.145, 0.175):
            a.cyl((q, 0.015, 0.0105), (q, 0.015, 0.0122), 0.0035, "Steel", seg=8)
    zc = z + 0.030
    for i in range(9):                                         # 切好的黄瓜片、胡萝卜片
        a.cyl((0.10 + a.rnd.uniform(-0.004, 0.004), -0.40 + i * 0.013, zc + 0.016), (0.10, -0.396 + i * 0.013, zc + 0.018), 0.017, "LeafLight", seg=14, bevel=0.0005)
        a.cyl((0.055 + 0.018 * (i % 3), -0.22 + 0.022 * (i // 3), zc + 0.001), (0.055 + 0.018 * (i % 3), -0.22 + 0.022 * (i // 3), zc + 0.005), 0.013, "FruitOrange", seg=12)
    cucumber(a, (0.10, -0.27, zc + 0.018), (0, 0, 88), 0.10)
    carrot(a, (0.02, -0.40, zc + 0.016), (0, 0, 80))
    cabbage(a, 0.05, -0.60, z, 0.085)
    for i, (x, y, m) in enumerate(((0.22, -0.56, "Tomato"), (0.28, -0.62, "Tomato"), (0.20, -0.66, "Tomato"), (0.26, -0.70, "Cheese"))):
        if m == "Tomato":
            a.sphere((x, y, z + 0.030), 0.033, m, seg=18, scale=(1, 1, 0.86))
            for k in range(5):
                a.leaf((x, y, z + 0.058), (math.cos(k * 1.26), math.sin(k * 1.26), 0.1), 0.018, 0.007, "Leaf", droop=0.4, seg=3)
        else:
            pepper(a, x, y, z, "Cheese", 0.036)
    pepper(a, 0.13, -0.72, z, "Tomato", 0.034)
    pepper(a, -0.02, -0.73, z + 0.034, "GlossGreen", 0.034, (90, 0, 40))
    for i, kind in enumerate(("greens", "carrot", "tomato", "meat", "corn", "purple")):         # 份数盆一排两列
        x, y = -0.15 + 0.185 * (i % 2), 0.25 + 0.175 * (i // 2)
        gn_pan(a, x, y, z + 0.075, 0.176, 0.162, 0.070)
        heap(a, x - 0.068, x + 0.068, y - 0.062, y + 0.062, z + 0.063, kind, 16)
    a.lathe([(0, 0), (0.07, 0), (0.125, 0.07), (0.130, 0.078), (0.124, 0.078), (0.066, 0.006), (0, 0.006)], "Steel", seg=36, center=(0.235, 0.35, z), smooth=60)         # 打蛋盆
    a.lathe([(0.105, 0.052), (0, 0.053)], "Cheese", seg=28, center=(0.235, 0.35, z))
    with a.at((0.235, 0.35, z + 0.05), (0, 42, 30)):
        a.cyl((0, 0, 0.09), (0, 0, 0.21), 0.009, "Steel", seg=12)
        for k in range(4):
            c, s = math.cos(k * math.pi / 4), math.sin(k * math.pi / 4)
            a.tube([(0.004 * c, 0.004 * s, 0.09), (0.028 * c, 0.028 * s, 0.03), (0, 0, -0.005), (-0.028 * c, -0.028 * s, 0.03), (-0.004 * c, -0.004 * s, 0.09)], 0.0012, "Chrome", seg=5, fillet=0.02)
    a.box((0.22, 0.65, z + 0.004), (0.22, 0.24, 0.006), "CottonBlue", bevel=0.002, rot=(0, 0, 7))
    z = 1.215                                                  # 吊架上：调料桶、摞碗、砧板
    for i in range(5):
        a.lathe([(0, 0), (0.046, 0), (0.048, 0.004), (0.048, 0.110), (0.044, 0.114), (0, 0.114)], "PlasticWhite", seg=24, center=(-0.205, -0.70 + i * 0.112, z))
        a.cyl((-0.205, -0.70 + i * 0.112, z + 0.112), (-0.205, -0.70 + i * 0.112, z + 0.130), 0.050, ("PlasticRed", "PlasticYellow", "PlasticGreen", "PlasticBlue", "PlasticOrange")[i], seg=24)
        a.lathe([(0.0484, 0.030), (0.0484, 0.070)], ("LacRed", "LacYellow", "LacGreen", "LacBlue", "LacOrange")[i], seg=24, center=(-0.205, -0.70 + i * 0.112, z))
    for k, (y, r) in enumerate(((0.0, 0.075), (0.18, 0.065))):
        for i in range(6):
            a.lathe([(0, 0), (r * 0.45, 0), (r * 0.85, r * 0.45), (r, r * 0.62), (r * 0.96, r * 0.62), (r * 0.8, r * 0.45), (0, 0.008)], "Ceramic", seg=28, center=(-0.205, y, z + i * 0.016), smooth=60, rings=False)
    for i in range(10):
        plate(a, -0.205, 0.38, z + i * 0.0075, 0.105)
    for i, m in enumerate(("PlasticGreen", "PlasticRed", "PlasticBlue")):                         # 竖插的彩色砧板
        a.box((-0.20, 0.60 + i * 0.035, z + 0.095), (0.26, 0.014, 0.19), m, bevel=0.005, rot=(5, 0, 0))
    for x in (-0.29, -0.11):
        a.box((x, 0.635, z + 0.010), (0.012, 0.16, 0.020), "Steel", bevel=0.002)
    z = 0.222                                                  # 下层：面粉袋、塑料筐、大锅
    bag(a, "Goods/pack20", 0.10, -0.56, z, 0.34, 0.44, 0.16, 4)
    bag(a, "Goods/pack12", 0.10, -0.20, z, 0.32, 0.42, 0.15, -5)
    stockpot(a, 0.02, 0.22, z, 0.17, 0.27, True)
    crate(a, 0.0, 0.595, z, 0.46, 0.32, 0.21, "PlasticBlue", ("Cardboard", "Cardboard", "FruitGreen"))
    a.hit(-0.375, 0.375, -0.80, 0.80, 0.80, 0.85)
    a.hit(-0.35, 0.35, -0.77, 0.77, 0.10, 0.55)
    a.hit(-0.365, -0.045, -0.80, 0.80, 1.19, 1.36)
    a.hit(-0.375, -0.31, -0.72, 0.72, 0.85, 1.19)


@asset("HoodWall", (0.90, 1.80, 0.65))
def hood_wall(a):
    """壁挂烟罩：不锈钢罩壳(中空，能看到里面)、三块挡油网、两盏灯、接油槽、顶上风管口。"""
    a.ground = False
    a.wall = True
    side = [(-0.45, 0.0), (0.45, 0.0), (0.45, 0.13), (-0.02, 0.56), (-0.45, 0.56)]
    for s in (-1, 1):
        a.prism(side, 0.006, "Steel", plane="xz", offset=s * 0.897, bevel=0.0015, grain="z")
    a.span(0.444, 0.450, -0.894, 0.894, 0.0, 0.13, "Steel", bevel=0.0015, grain="y")                      # 前唇
    ang = math.degrees(math.atan2(0.43, 0.47))
    a.box((0.2135, 0, 0.3435), (math.hypot(0.43, 0.47), 1.788, 0.006), "Steel", bevel=0.0012, rot=(0, ang, 0), grain="y")             # 斜面
    a.span(-0.45, -0.02, -0.894, 0.894, 0.554, 0.560, "Steel", bevel=0.0015, grain="y")
    a.span(-0.45, -0.444, -0.894, 0.894, 0.0, 0.554, "Steel", bevel=0.0015, grain="y")
    for s in (-1, 1):                                          # 下口一圈卷边+接油槽
        a.box((0.0, s * 0.8785, 0.010), (0.884, 0.030, 0.020), "Steel", bevel=0.003)
    a.box((0.4265, 0, 0.0105), (0.034, 1.725, 0.020), "Steel", bevel=0.003)
    a.box((-0.417, 0, 0.018), (0.050, 1.74, 0.036), "SteelDark", bevel=0.004)
    a.box((0.452 - 0.004, 0, 0.065), (0.008, 1.30, 0.006), "Steel", bevel=0.002)
    for i in range(3):                                         # 挡油网：框+竖条，斜放
        y = -0.585 + i * 0.585
        with a.at((-0.195, y, 0.255), (0, 44, 0)):
            for s in (-1, 1):
                a.box((0, s * 0.283, 0), (0.60, 0.018, 0.040), "Steel", bevel=0.002)
                a.box((s * 0.291, 0, 0), (0.018, 0.566, 0.040), "Steel", bevel=0.002)
            n = 13
            for k in range(n):
                yy = -0.255 + 0.51 * k / (n - 1)
                a.box((0, yy, -0.008), (0.57, 0.026, 0.004), "Steel", bevel=0.001, seg=1)
                a.box((0, yy + 0.0212, 0.010), (0.57, 0.026, 0.004), "SteelDark", bevel=0.001, seg=1)
            for s in (-1, 1):                                  # 提手
                a.tube([(0.16, s * 0.09 - 0.035, -0.012), (0.16, s * 0.09 - 0.035, -0.034), (0.16, s * 0.09 + 0.035, -0.034), (0.16, s * 0.09 + 0.035, -0.012)], 0.004, "Chrome", seg=8, fillet=0.008)
    for s in (-1, 1):                                          # 防爆灯
        with a.at((0.275, s * 0.45, 0.262), (0, ang, 0)):
            a.box((0, 0, -0.018), (0.13, 0.34, 0.022), "Steel", bevel=0.004)
            a.box((0, 0, -0.036), (0.10, 0.30, 0.022), "LightCool", bevel=0.008, seg=3)
            for k in range(5):
                a.tube([(-0.056, -0.12 + k * 0.06, -0.026), (-0.056, -0.12 + k * 0.06, -0.052), (0.056, -0.12 + k * 0.06, -0.052), (0.056, -0.12 + k * 0.06, -0.026)], 0.002, "Chrome", seg=6, fillet=0.01)
    a.box((-0.24, 0, 0.606), (0.34, 0.54, 0.088), "Galvanized", bevel=0.003)                               # 风管口+法兰
    a.box((-0.24, 0, 0.566), (0.40, 0.60, 0.010), "Galvanized", bevel=0.002)
    for sx in (-1, 1):
        for k in range(4):
            a.cyl((-0.24 + sx * 0.185, -0.24 + k * 0.16, 0.571), (-0.24 + sx * 0.185, -0.24 + k * 0.16, 0.578), 0.008, "Steel", seg=8)
    a.box((0.4515 - 0.002, 0.62, 0.068), (0.006, 0.20, 0.060), "PlasticBlack", bevel=0.002)                # 开关面板
    for k in range(4):
        a.cyl((0.4515, 0.56 + k * 0.040, 0.068), (0.4565, 0.56 + k * 0.040, 0.068), 0.011, ("PlasticGreen", "PlasticRed", "PlasticGrey", "PlasticGrey")[k], seg=14)
    for s in (-0.6, 0.6):                                      # 斜面加强筋
        a.box((0.2165, s, 0.3475), (0.60, 0.022, 0.008), "Steel", bevel=0.002, rot=(0, ang, 0))
    a.hit(-0.45, 0.45, -0.90, 0.90, 0.0, 0.14)
    a.hit(-0.45, 0.12, -0.90, 0.90, 0.14, 0.56)


@asset("FridgeDouble", (0.75, 1.25, 1.95))
def fridge_double(a):
    """商用双门冷柜：不锈钢，上机仓带温控。"""
    casters(a, 0.28, 0.54, 0.105, 0.040)
    a.span(-0.375, 0.315, -0.625, 0.625, 0.10, 1.95, "Steel", bevel=0.005, grain="z")
    a.span(0.316, 0.324, -0.612, 0.612, 0.175, 1.665, "RubberGrey", bevel=0.002)
    for i in (0, 1):
        y0, y1 = (-0.618, -0.004) if i == 0 else (0.004, 0.618)
        a.span(0.325, 0.372, y0, y1, 0.170, 1.670, "Steel", bevel=0.010, seg=4, grain="z")
        a.span(0.371, 0.3735, y0 + 0.05, y1 - 0.05, 0.225, 1.615, "Steel", bevel=0.0012, grain="z")          # 门面压板
        yh = -0.050 if i == 0 else 0.050
        a.span(0.3735, 0.3765, yh - 0.026, yh + 0.026, 0.78, 1.18, "SteelDark", bevel=0.001)
        a.handle((0.376, yh, 0.98), 0.34, "Chrome", "z", out=0.036, r=0.010)
        yo = -0.600 if i == 0 else 0.600
        for z in (0.190, 1.645):
            a.box((0.345, yo, z - (0.030 if z < 1 else -0.030)), (0.055, 0.045, 0.016), "Chrome", bevel=0.004)
            a.cyl((0.360, yo, z - 0.036 if z < 1 else z + 0.018), (0.360, yo, z - 0.018 if z < 1 else z + 0.036), 0.010, "Chrome", seg=14)
        a.cyl((0.3735, (y0 + 0.032) if i else (y1 - 0.032), 1.24), (0.378, (y0 + 0.032) if i else (y1 - 0.032), 1.24), 0.011, "Chrome", seg=16)
    a.span(0.316, 0.345, -0.618, 0.618, 1.690, 1.940, "Steel", bevel=0.006, grain="y")                      # 机仓面板
    a.span(0.345, 0.349, 0.04, 0.585, 1.725, 1.905, "GrilleDark", bevel=0.001)
    for k in range(9):
        a.box((0.352, 0.3125, 1.735 + k * 0.020), (0.010, 0.545, 0.005), "Steel", bevel=0.0015, seg=1, rot=(0, 30, 0))
    a.box((0.348, -0.36, 1.815), (0.008, 0.30, 0.105), "PlasticBlack", bevel=0.003)
    a.picture("Screens/clock", (0.3524, -0.415, 1.815), 0.13, 0.070)
    for k in range(3):
        a.cyl((0.352, -0.315 + k * 0.032, 1.800), (0.356, -0.315 + k * 0.032, 1.800), 0.010, "PlasticGrey", seg=14)
    a.sphere((0.3525, -0.315, 1.840), 0.004, "LedGreen", seg=8)
    a.sphere((0.3525, -0.283, 1.840), 0.004, "LedRed", seg=8)
    a.picture("Signs/cold", (0.3745, -0.40, 1.48), 0.20, 0.1515, thick=0.0008)
    a.picture("Books/paper", (0.3746, 0.34, 1.42), 0.215, 0.16, thick=0.0005)                          # 贴的进货单+磁铁
    for y in (0.25, 0.43):
        a.cyl((0.375, y, 1.485), (0.381, y, 1.485), 0.011, "PlasticRed", seg=14)
    a.span(0.30, 0.322, -0.60, 0.60, 0.115, 0.162, "GrilleDark", bevel=0.002)
    a.hit(-0.375, 0.375, -0.625, 0.625, 0.0, 1.95)


@asset("DishSink", (0.70, 1.50, None))
def dish_sink(a):
    """双槽水池：高压花洒、沥水台盘架、下层搁板。"""
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.31, s * 0.70, 0.03), (sx * 0.31, s * 0.70, 0.80), 0.019, "Steel", seg=18)
            a.lathe([(0, 0), (0.024, 0), (0.025, 0.005), (0.016, 0.03), (0, 0.04)], "MetalBlack", seg=16, center=(sx * 0.31, s * 0.70, 0))
    bowls = [(-0.46, 0.44), (0.02, 0.44)]                        # 两个槽的中心y、宽
    hx0, hx1 = -0.24, 0.27
    ys = [-0.75] + [v for c, w in bowls for v in (c - w / 2, c + w / 2)] + [0.75]
    for y0, y1 in zip(ys[::2], ys[1::2]):
        a.span(hx0, hx1, y0, y1, 0.825, 0.850, "Steel", bevel=0.002, grain="y")
    a.span(-0.35, hx0, -0.75, 0.75, 0.825, 0.850, "Steel", bevel=0.002, grain="y")
    a.span(hx1, 0.35, -0.75, 0.75, 0.825, 0.850, "Steel", bevel=0.002, grain="y")
    a.span(0.336, 0.352, -0.7525, 0.7525, 0.774, 0.8535, "Steel", bevel=0.003, grain="y")
    for s in (-1, 1):
        a.span(-0.349, 0.345, s * 0.7445 - 0.0070, s * 0.7445 + 0.0070, 0.775, 0.852, "Steel", bevel=0.003, grain="x")
    a.span(-0.352, -0.335, -0.7535, 0.7535, 0.80, 1.00, "Steel", bevel=0.003, grain="y")
    cx = (hx0 + hx1) / 2
    for k, (c, w) in enumerate(bowls):
        def ring(g, z, r):
            return [Vector((cx + p, c + q, z)) for p, q in rounded_rect(hx1 - hx0 + g, w + g, r)]
        loft(a, [ring(0.010, 0.846, 0.030), ring(0.008, 0.56, 0.040), ring(-0.020, 0.535, 0.040), ring(-0.4, 0.530, 0.015)], "Steel", False, True, smooth=50)            # 外壳
        loft(a, [ring(0.004, 0.8488, 0.028), ring(-0.004, 0.846, 0.030), ring(-0.010, 0.57, 0.040), ring(-0.040, 0.545, 0.040), ring(-0.40, 0.540, 0.015)][::-1], "Steel", True, False, smooth=50)   # 内壁
        a.cyl((cx, c, 0.5405), (cx, c, 0.545), 0.042, "Chrome", seg=24)
        a.tube([(cx, c, 0.53), (cx, c, 0.42), (-0.20, c, 0.40), (-0.30, c, 0.40)], 0.022, "PlasticWhite", seg=14, fillet=0.05)
        a.cyl((cx, c, 0.45), (cx, c, 0.49), 0.030, "PlasticWhite", seg=18)
    c = bowls[0][0]                                             # 左槽：水+泡沫+脏盘子
    a.prism([(cx + p, c + q) for p, q in rounded_rect(0.492, 0.428, 0.035)], 0.004, "Water", plane="xy", offset=0.735, bevel=0)
    for i in range(46):
        t, d = i * 2.4, math.sqrt((i + 0.5) / 46)
        a.sphere((cx - 0.05 + 0.15 * d * math.cos(t), c + 0.14 * d * math.sin(t), 0.740), a.rnd.uniform(0.012, 0.026), "FlowerWhite", seg=8, scale=(1, 1, 0.7))
    with a.at((cx + 0.14, c + 0.05, 0.75), (0, 55, 20)):
        plate(a, 0, 0, 0, 0.11)
    # 高压花洒(靠后挡板)
    y = -0.22
    a.cyl((-0.275, y, 0.85), (-0.275, y, 0.875), 0.030, "Chrome", seg=24)
    a.cyl((-0.275, y, 0.875), (-0.275, y, 1.05), 0.013, "Chrome", seg=18)
    for s in (-1, 1):
        a.cyl((-0.275, y, 0.895), (-0.275, y + s * 0.065, 0.895), 0.012, "Chrome", seg=16)
        a.tube([(-0.275, y + s * 0.062, 0.895), (-0.262, y + s * 0.064, 0.915), (-0.215, y + s * 0.066, 0.925)], 0.006, "Chrome", seg=10, fillet=0.01)
        a.sphere((-0.275, y + s * 0.066, 0.895), 0.016, "PlasticBlue" if s > 0 else "PlasticRed", seg=14)
    pts = [(-0.275, y, 1.05), (-0.275, y, 1.30), (-0.17, y, 1.345), (-0.07, y, 1.30), (-0.06, y, 1.15)]
    a.tube(pts, 0.008, "RubberGrey", seg=10, fillet=0.10)
    dense = []                                                 # 弹簧：绕着软管转
    from flib import fillet_path
    path = fillet_path([Vector(p) for p in pts], 0.10, False, 12)
    L = [0.0]
    for p, q in zip(path, path[1:]):
        L.append(L[-1] + (q - p).length)
    turns, m = 34, 34 * 9
    for i in range(m + 1):
        d = L[-1] * i / m
        k = next(j for j in range(1, len(L)) if d <= L[j] + 1e-9)
        f = (d - L[k - 1]) / max(1e-9, L[k] - L[k - 1])
        p, t = path[k - 1].lerp(path[k], f), (path[k] - path[k - 1]).normalized()
        n1 = Vector((0, 1, 0))
        n2 = t.cross(n1).normalized()
        w = 2 * math.pi * turns * i / m
        dense.append(p + n1 * 0.0135 * math.cos(w) + n2 * 0.0135 * math.sin(w))
    a.tube(dense, 0.0022, "Chrome", seg=5)
    a.tube([(-0.335, y, 1.14), (-0.275, y, 1.14)], 0.006, "Chrome", seg=10)
    a.cyl((-0.06, y, 1.155), (-0.06, y, 1.085), 0.017, "PlasticBlack", seg=18, bevel=0.004)
    a.cyl((-0.06, y, 1.085), (-0.06, y, 1.055), 0.020, "Chrome", r2=0.032, seg=24)
    a.tube([(-0.075, y, 1.15), (-0.100, y, 1.12), (-0.098, y, 1.07)], 0.004, "Chrome", seg=8, fillet=0.015)
    a.tube([(-0.275, y, 1.00), (-0.18, y - 0.02, 1.00), (-0.10, y - 0.05, 0.975)], 0.010, "Chrome", seg=14, fillet=0.03)            # 下出水嘴
    # 右侧沥水台：盘架+盘子、杯子、刀叉筒
    z = 0.850
    for i in range(9):
        a.box((0.015, 0.315 + i * 0.048, z + 0.0015), (0.46, 0.012, 0.003), "Steel", bevel=0.001, seg=1)
    for zz, g in ((0.010, 0.0), (0.060, 0.010)):
        a.tube([(0.02 + p, 0.52 + q, z + zz) for p, q in rounded_rect(0.42 + g, 0.36 + g, 0.03)], 0.004, "Chrome", seg=8, closed=True)
    for p in ((-0.195, 0.335), (0.235, 0.335), (-0.195, 0.705), (0.235, 0.705)):
        a.rod((p[0], p[1], z), (p[0], p[1], z + 0.062), 0.004, "Chrome", seg=8)
    for i in range(9):
        y = 0.365 + i * 0.037
        a.tube([(-0.17, y - 0.018, z + 0.010), (-0.17, y - 0.018, z + 0.085), (0.06, y - 0.018, z + 0.085), (0.06, y - 0.018, z + 0.010)], 0.0022, "Chrome", seg=6, fillet=0.02)
        if i < 8:
            with a.at((-0.055, y - 0.004, z + 0.130), (90 + 9, 0, 0)):
                plate(a, 0, 0, 0, 0.118 if i < 5 else 0.095)
    for i in range(6):
        with a.at((0.115 + 0.075 * (i % 2), 0.39 + 0.09 * (i // 2), z + 0.085), (180, 0, 0)):
            glass(a, 0, 0, 0, "tumbler", 0.7)
    a.lathe([(0, 0), (0.038, 0), (0.042, 0.11), (0.039, 0.11), (0.035, 0.004), (0, 0.004)], "Steel", seg=22, center=(0.165, 0.665, z))
    for i in range(9):
        t = i * 2.4
        a.tube([(0.165 + 0.012 * math.cos(t), 0.665 + 0.012 * math.sin(t), z + 0.01), (0.165 + 0.028 * math.cos(t), 0.665 + 0.028 * math.sin(t), z + 0.175 + 0.01 * (i % 3))], None, "Steel", flat=(0.010, 0.002))
    bottle(a, -0.29, -0.66, z, "pump", "GlossGreen", "PlasticWhite", 0.034, 0.21)
    a.box((-0.29, -0.55, z + 0.018), (0.07, 0.11, 0.036), "FlowerYellow", bevel=0.006)
    a.box((-0.29, -0.55, z + 0.040), (0.07, 0.11, 0.010), "LeafDark", bevel=0.003)
    a.span(-0.325, 0.325, -0.72, 0.72, 0.200, 0.220, "Steel", bevel=0.003, grain="y")                       # 下层搁板
    a.box((0.04, -0.42, 0.315), (0.40, 0.52, 0.19), "PlasticGrey", bevel=0.015, seg=3)
    a.box((0.04, -0.42, 0.408), (0.42, 0.54, 0.018), "PlasticGrey", bevel=0.006)
    a.box((0.2435, -0.42, 0.355), (0.004, 0.12, 0.028), "Black", bevel=0.001)
    for i in range(3):
        bottle(a, 0.10, 0.12 + i * 0.115, 0.22, "round", ("GlossBlue", "GlossYellow", "GlossWhite")[i], ("PlasticWhite", "PlasticRed", "PlasticBlue")[i], 0.050, 0.29, "Goods/pack%d" % (3, 19, 23)[i])
    towel_stack(a, 0.05, 0.56, 0.22, 3, 0.22, 0.22, 0.03, ("CottonBlue", "CottonWhite"))
    a.hit(-0.35, 0.35, -0.75, 0.75, 0.52, 0.85)
    a.hit(-0.35, -0.32, -0.75, 0.75, 0.85, 1.00)
    a.hit(-0.325, 0.325, -0.72, 0.72, 0.10, 0.42)
    a.hit(-0.29, -0.04, -0.25, -0.19, 0.85, 1.35)
    a.hit(-0.19, 0.24, 0.34, 0.71, 0.85, 1.05)


@asset("ServingCart", (0.50, 0.85, None))
def serving_cart(a):
    """三层送餐车：菜盘、茶壶、收碗筐。"""
    casters(a, 0.185, 0.335, 0.115, 0.045, "Chrome")
    for sx in (-1, 1):                                         # 一侧一根弯成门形的钢管
        a.tube([(sx * 0.225, -0.365, 0.115), (sx * 0.225, -0.365, 0.83), (sx * 0.225, -0.385, 0.92)], 0.0125, "Chrome", seg=14, fillet=0.04)
        a.tube([(sx * 0.225, 0.365, 0.115), (sx * 0.225, 0.365, 0.90)], 0.0125, "Chrome", seg=14)
        a.sphere((sx * 0.225, 0.365, 0.902), 0.0145, "Chrome", seg=12)
        for s in (-1, 1):
            a.box((sx * 0.205, s * 0.350, 0.118), (0.065, 0.055, 0.010), "Chrome", bevel=0.003)
    a.tube([(-0.225, -0.385, 0.92), (-0.225, -0.405, 0.945), (0.225, -0.405, 0.945), (0.225, -0.385, 0.92)], 0.0125, "Chrome", seg=14, fillet=0.02)
    a.cyl((-0.13, -0.405, 0.945), (0.13, -0.405, 0.945), 0.0165, "Rubber", seg=16, bevel=0.004)
    for z in (0.19, 0.50, 0.81):                                # 三层托盘：卷边
        def ring(g, zz, r):
            return [Vector((p, q, zz)) for p, q in rounded_rect(0.43 + g, 0.73 + g, r)]
        loft(a, [ring(0, z, 0.02), ring(0.004, z + 0.004, 0.02), ring(0.010, z + 0.045, 0.022), ring(0.020, z + 0.047, 0.024), ring(0.020, z + 0.050, 0.024), ring(0.004, z + 0.050, 0.02), ring(-0.004, z + 0.008, 0.02), ring(-0.10, z + 0.0065, 0.01)], "Steel", smooth=40)
    z = 0.817
    for (x, y), kind in (((0.07, -0.19), "greens"), ((-0.08, 0.04), "meat"), ((0.08, 0.20), "dumpling")):
        plate(a, x, y, z, 0.105, "Ceramic", "GlossBlue")
        for i in range(22):
            t, d = i * 2.4, 0.058 * math.sqrt((i + 0.5) / 22)
            px, py, pz = x + d * math.cos(t), y + d * math.sin(t), z + 0.016 + 0.018 * (1 - d / 0.058)
            if kind == "greens":
                a.leaf((px, py, pz), (math.cos(t), math.sin(t), 0.6), 0.045, 0.024, a.rnd.choice(["Lettuce", "Leaf"]), droop=0.9, seg=3)
            elif kind == "meat":
                lump(a, px, py, pz, 0.013, ("Meat", "Meat", "Tomato", "LeafLight")[i % 4], (1.3, 1, 0.8))
            elif i < 9:
                lump(a, x + 0.055 * math.cos(i * 0.785) * (i < 8), y + 0.055 * math.sin(i * 0.785) * (i < 8), z + 0.024, 0.021, "Wax", (1.3, 0.85, 0.85), 12)
    a.lathe([(0, 0), (0.048, 0), (0.060, 0.02), (0.058, 0.09), (0.040, 0.120), (0.024, 0.126), (0, 0.128)], "Steel", seg=28, center=(-0.12, -0.20, z), smooth=60)         # 不锈钢水壶
    a.sphere((-0.12, -0.20, z + 0.134), 0.009, "PlasticBlack", seg=12)
    a.tube([(-0.065, -0.20, z + 0.05), (-0.030, -0.20, z + 0.085), (-0.020, -0.20, z + 0.115)], 0.007, "Steel", seg=10, fillet=0.015)
    a.tube([(-0.170, -0.20, z + 0.10), (-0.205, -0.20, z + 0.095), (-0.200, -0.20, z + 0.035), (-0.178, -0.20, z + 0.025)], 0.006, "PlasticBlack", seg=10, fillet=0.02)
    for i in range(4):
        cup(a, -0.14 + 0.07 * (i % 2), 0.23 + 0.07 * (i // 2), z, tea=False)
    z = 0.507
    for i in range(14):
        plate(a, -0.02, -0.22, z + i * 0.0068, 0.115)
    for c in range(2):
        for i in range(7):
            rice_bowl(a, -0.09 + 0.14 * c, 0.02, z + i * 0.019, 0.058, rim="GlossBlue" if i == 6 else None)
    towel_stack(a, 0.0, 0.23, z, 4, 0.20, 0.17, 0.022, ("CottonWhite", "CottonWhite"))
    z = 0.197                                                  # 收碗筐

    def ring(gx, gy, zz, r):
        return [Vector((p, q, z + zz)) for p, q in rounded_rect(0.34 + gx, 0.56 + gy, r)]
    loft(a, [ring(-0.03, -0.03, 0, 0.03), ring(0, 0, 0.15, 0.035), ring(0.022, 0.022, 0.152, 0.04), ring(0.022, 0.022, 0.160, 0.04), ring(-0.006, -0.006, 0.160, 0.034), ring(-0.036, -0.036, 0.008, 0.028)], "PlasticGrey", smooth=40)
    for i in range(6):
        with a.at((a.rnd.uniform(-0.06, 0.06), -0.18 + i * 0.065, z + 0.10), (a.rnd.uniform(35, 65), a.rnd.uniform(-15, 15), 0)):
            if i % 2:
                rice_bowl(a, 0, 0, 0, 0.058)
            else:
                plate(a, 0, 0, 0, 0.10)
    a.hit(-0.24, 0.24, -0.38, 0.38, 0.10, 0.36)
    a.hit(-0.24, 0.24, -0.38, 0.38, 0.49, 0.62)
    a.hit(-0.24, 0.24, -0.38, 0.38, 0.80, 0.88)
    for sx in (-1, 1):
        a.hit(sx * 0.225 - 0.013, sx * 0.225 + 0.013, -0.42, 0.38, 0.0, 0.94)


# ------------------------------------------------------------------ 路边摊
@asset("StallCounter", (0.80, 2.00, None))
def stall_counter(a):
    """小吃摊台：+X横幅、玻璃挡罩、一排食物盘、烤串；-X操作侧搁板。"""
    for s in (-1, 1):                                          # 角钢架+木板
        for x in (-0.36, 0.33):
            a.box((x, s * 0.965, 0.42), (0.040, 0.040, 0.84), "MetalBlack", bevel=0.003)
        a.span(-0.34, 0.31, s * 0.975 - 0.010, s * 0.975 + 0.010, 0.10, 0.80, "PlankDark", bevel=0.002, grain="x")
    for k in range(5):                                         # 正面横木板
        a.span(0.335, 0.357, -0.975, 0.975, 0.100 + k * 0.142, 0.238 + k * 0.142, "PlankDark", bevel=0.003, grain="y")
    for y in (-0.90, 0.0, 0.90):
        for k in range(5):
            for q in (0.035, 0.105):
                a.cyl((0.357, y, 0.100 + k * 0.142 + q), (0.3585, y, 0.100 + k * 0.142 + q), 0.005, "SteelDark", seg=8)
    a.box((0.362, 0, 0.475), (0.012, 1.86, 0.365), "LacRed", bevel=0.003)                                  # 横幅
    a.picture("Signs/stall", (0.3688, 0, 0.475), 1.80, 0.3315)
    for s in (-1, 1):
        a.box((0.364, 0, 0.475 + s * 0.178), (0.018, 1.866, 0.012), "Brass", bevel=0.003)
    a.span(-0.385, 0.385, -1.00, 1.00, 0.84, 0.875, "Steel", bevel=0.005, grain="y")
    a.box((0.372, 0, 0.828), (0.012, 1.92, 0.012), "LightPanel", bevel=0.003)
    a.span(0.385, 0.400, -1.00, 1.00, 0.825, 0.878, "LacRed", bevel=0.003)
    a.span(-0.36, 0.33, -0.95, 0.95, 0.28, 0.30, "Plywood", bevel=0.002)                                   # 下层搁板
    z = 0.875
    for s in (-1, 0, 1):                                        # 玻璃挡罩：立柱+前斜玻璃+顶玻璃
        y = s * 0.965
        a.tube([(0.335, y, z), (0.335, y, z + 0.20), (0.175, y, z + 0.365), (-0.03, y, z + 0.365)], None, "Alu", flat=(0.020, 0.012), fillet=0.02)
    a.span(0.332, 0.338, -0.955, 0.955, z + 0.015, z + 0.195, "Glass", bevel=0.001)
    ang = math.degrees(math.atan2(0.165, 0.16))
    a.box((0.256, 0, z + 0.283), (0.205, 1.91, 0.006), "Glass", bevel=0.001, rot=(0, ang, 0))
    a.span(-0.03, 0.172, -0.955, 0.955, z + 0.369, z + 0.375, "Glass", bevel=0.001)
    for s in (-1, 1):
        a.prism([(-0.02, z + 0.36), (0.172, z + 0.36), (0.328, z + 0.20), (0.328, z + 0.01), (-0.02, z + 0.01)], 0.005, "Glass", plane="xz", offset=s * 0.955, bevel=0.0005)
    a.box((0.165, 0, z + 0.358), (0.022, 1.88, 0.012), "LightPanel", bevel=0.003)
    kinds = ("fried", "dumpling", "noodle", "meat", "corn")     # 五个食物盆
    for i, kind in enumerate(kinds):
        y = -0.76 + i * 0.245
        gn_pan(a, 0.165, y, z + 0.062, 0.30, 0.232, 0.056)
        heap(a, 0.165 - 0.128, 0.165 + 0.128, y - 0.095, y + 0.095, z + 0.052, kind, 34)
        with a.at((0.318, y, z + 0.085)):                        # 插的价牌
            a.picture("Goods/price%d" % (i % 4), (0.0, 0, 0), 0.115, 0.028, thick=0.002)
            a.rod((-0.003, 0, -0.03), (-0.003, 0, -0.012), 0.002, "Steel", seg=6)
    a.prism(rounded_rect(0.30, 0.40, 0.02), 0.012, "Steel", plane="xy", offset=z + 0.006, bevel=0.003, loc=(0.165, 0.735, 0))            # 烤串托盘
    for i in range(13):
        skewer(a, (0.145 + 0.006 * (i % 2), 0.568 + i * 0.028, z + 0.024), (0, 0, a.rnd.uniform(-4, 4)), i // 4)
    for i in range(9):
        skewer(a, (0.150, 0.61 + i * 0.030, z + 0.042), (0, 0, a.rnd.uniform(-8, 8)), (i // 3 + 1) % 4)
    for i, (m, c) in enumerate((("Tomato", "PlasticRed"), ("Cheese", "PlasticYellow"), ("Black", "PlasticRed"))):              # 操作侧：酱料挤瓶、刷子罐
        x, y = -0.12, -0.84 + i * 0.075
        a.lathe([(0, 0), (0.028, 0), (0.030, 0.006), (0.030, 0.135), (0.022, 0.150), (0, 0.150)], m, seg=20, center=(x, y, z))
        a.lathe([(0.024, 0.148), (0.024, 0.158), (0.008, 0.170), (0.004, 0.205), (0, 0.205)], c, seg=16, center=(x, y, z), smooth=50)
    for i in range(4):
        a.lathe([(0, 0), (0.042, 0), (0.046, 0.05), (0.043, 0.05), (0.039, 0.004), (0, 0.004)], "Steel", seg=22, center=(-0.12, -0.52 + i * 0.10, z))
        a.lathe([(0.041, 0.036), (0, 0.043)], ("Tomato", "Leaf", "FlowerWhite", "Cheese")[i], seg=18, center=(-0.12, -0.52 + i * 0.10, z), smooth=80)
    for c in range(2):                                         # 一次性纸碗+饭盒
        for i in range(8):
            a.lathe([(0, 0), (0.042, 0), (0.062, 0.055), (0.064, 0.057), (0.060, 0.056), (0.040, 0.003), (0, 0.003)], "LinenWhite" if c else "Cardboard", seg=24, center=(-0.28, -0.80 + c * 0.14, z + i * 0.011), rings=False)
    for i in range(5):
        a.box((-0.26, 0.02, z + 0.020 + i * 0.037), (0.15, 0.19, 0.034), "Cardboard", bevel=0.005, rot=(0, 0, a.rnd.uniform(-3, 3)))
    a.box((-0.24, -0.28, z + 0.045), (0.20, 0.24, 0.09), "MetalGreen", bevel=0.006)                        # 钱盒
    a.cyl((-0.342, -0.28, z + 0.055), (-0.346, -0.28, z + 0.055), 0.010, "Brass", seg=14)
    a.tube([(-0.24, -0.33, z + 0.09), (-0.24, -0.33, z + 0.115), (-0.24, -0.23, z + 0.115), (-0.24, -0.23, z + 0.09)], 0.004, "Chrome", seg=8, fillet=0.01)
    a.cyl((-0.20, 0.62, z), (-0.20, 0.62, z + 0.012), 0.155, "MetalBlack", seg=36)                          # 电煮锅
    stockpot(a, -0.20, 0.62, z + 0.012, 0.140, 0.15, False, "FruitOrange", rot=90)
    bag(a, "Goods/pack12", 0.15, -0.70, 0.30, 0.30, 0.38, 0.14, 0)
    a.box((-0.05, -0.15, 0.42), (0.40, 0.50, 0.24), "Cardboard", bevel=0.004)
    a.box((-0.05, -0.15, 0.5403), (0.402, 0.050, 0.0012), "PlasticBeige", bevel=0)                        # 封箱带+唛头
    a.box((-0.2506, -0.15, 0.50), (0.0012, 0.050, 0.08), "PlasticBeige", bevel=0)
    a.picture("Goods/boxmark", (-0.2512, -0.28, 0.40), 0.17, 0.1126, face="-x")
    crate(a, -0.06, 0.50, 0.30, 0.44, 0.60, 0.24, "PlasticBlue", ("FruitApple", "LeafLight", "Cheese"))
    a.hit(-0.385, 0.40, -1.00, 1.00, 0.82, 0.94)
    a.hit(-0.36, 0.375, -0.985, 0.985, 0.0, 0.82)
    a.hit(0.20, 0.345, -0.97, 0.97, 0.94, 1.25)


@asset("GrillCart", (0.75, 1.20, None))
def grill_cart(a):
    """铁板小吃车：铁板+小炸锅、煤气罐、四柱条纹顶棚、菜单牌。"""
    for s in (-1, 1):                                          # 两大轮两小轮
        a.cyl((s * 0.30, 0.33, 0.135), (s * 0.345, 0.33, 0.135), 0.135, "Rubber", seg=36, bevel=0.010)
        a.cyl((s * 0.295, 0.33, 0.135), (s * 0.350, 0.33, 0.135), 0.085, "MetalRed", seg=28, bevel=0.004)
        a.cyl((s * 0.290, 0.33, 0.135), (s * 0.356, 0.33, 0.135), 0.022, "Chrome", seg=18)
        a.cyl((s * 0.28 - 0.014, -0.42, 0.052), (s * 0.28 + 0.014, -0.42, 0.052), 0.052, "Rubber", seg=24, bevel=0.006)
        a.box((s * 0.28, -0.42, 0.135), (0.042, 0.050, 0.085), "MetalGrey", bevel=0.003)
    a.rod((-0.30, 0.33, 0.135), (0.30, 0.33, 0.135), 0.014, "Steel")
    for sx in (-1, 1):                                         # 立柱一直到顶棚
        for s in (-1, 1):
            a.box((sx * 0.305, s * 0.505, 0.985), (0.030, 0.030, 1.63), "MetalRed", bevel=0.003)
    a.span(-0.326, 0.326, -0.526, 0.526, 0.175, 0.200, "Steel", bevel=0.003, grain="y")
    for k, z in enumerate((0.200, 0.63)):
        for sx in (-1, 1):
            a.box((sx * 0.305, 0, z - 0.010), (0.028, 0.98, 0.028), "MetalRed", bevel=0.002)
    a.span(0.306, 0.318, -0.4895, 0.4895, 0.50, 0.80, "LacYellow", bevel=0.002)                               # 正面板+招牌
    a.picture("Signs/stall", (0.3195, 0, 0.665), 0.94, 0.173)
    for s in (-1, 1):
        a.span(-0.29, 0.29, s * 0.505 - 0.006, s * 0.505 + 0.006, 0.50, 0.80, "LacYellow", bevel=0.002)
    a.span(-0.34, 0.34, -0.56, 0.56, 0.80, 0.83, "Steel", bevel=0.004, grain="y")
    with a.at((-0.02, 0.0, 0.200)):                              # 煤气罐+减压阀+管
        a.lathe([(0, 0.015), (0.120, 0.015), (0.150, 0.045), (0.155, 0.08), (0.155, 0.28), (0.140, 0.335), (0.080, 0.370), (0.030, 0.378), (0, 0.378)], "MetalGrey", seg=36, center=(0, -0.24, 0), smooth=60)
        a.lathe([(0.115, 0.0), (0.118, 0.0), (0.118, 0.03), (0.115, 0.03)], "MetalGrey", seg=32, center=(0, -0.24, 0))
        a.lathe([(0.1555, 0.14), (0.1562, 0.142), (0.1562, 0.205), (0.1555, 0.207)], "PlasticRed", seg=36, center=(0, -0.24, 0))
        a.cyl((0, -0.24, 0.375), (0, -0.24, 0.420), 0.014, "Brass", seg=14)
        a.cyl((0, -0.24, 0.415), (0, -0.24, 0.430), 0.026, "PlasticGreen", seg=16)
        for t in (0.6, 2.2, 3.8, 5.4):
            a.tube([(0.085 * math.cos(t), -0.24 + 0.085 * math.sin(t), 0.365), (0.085 * math.cos(t), -0.24 + 0.085 * math.sin(t), 0.425)], 0.006, "MetalGrey", seg=8)
        a.tube([(0.085 * math.cos(2 * math.pi * k / 24), -0.24 + 0.085 * math.sin(2 * math.pi * k / 24), 0.428) for k in range(24)], 0.007, "MetalGrey", seg=8, closed=True)
        a.tube([(0.012, -0.24, 0.395), (0.05, -0.20, 0.40), (0.06, -0.08, 0.36), (0.06, 0.02, 0.45), (0.06, 0.05, 0.60)], 0.007, "PlasticOrange", seg=10, fillet=0.06)
    a.box((0.0, 0.26, 0.320), (0.38, 0.36, 0.24), "PlasticBlue", bevel=0.010)                             # 食材箱
    a.box((0.0, 0.26, 0.447), (0.40, 0.38, 0.020), "PlasticWhite", bevel=0.006)
    a.box((0.202, 0.26, 0.447), (0.012, 0.10, 0.030), "PlasticBlue", bevel=0.003)
    z = 0.83
    a.span(-0.25, 0.25, -0.50, 0.10, z, z + 0.055, "Steel", bevel=0.004, grain="y")                        # 铁板炉体
    a.span(-0.240, 0.240, -0.49, 0.09, z + 0.055, z + 0.068, "CastIron", bevel=0.002)
    for p in ((-0.246, 0.0, 0.010, 0.60), (0.0, -0.496, 0.50, 0.010), (0.0, 0.096, 0.50, 0.010)):
        a.box((p[0], p[1] - (0.20 if p[2] < 0.02 else 0.0), z + 0.085), (p[2], p[3], 0.065), "Steel", bevel=0.002)
    for i in range(3):
        a.cyl((-0.25, -0.40 + i * 0.20, z + 0.028), (-0.278, -0.40 + i * 0.20, z + 0.028), 0.018, "PlasticBlack", seg=20, bevel=0.004)
    g = z + 0.068                                              # 煎的东西：鱿鱼须/饼/蛋/香肠
    for i in range(3):
        x, y = 0.13, -0.40 + i * 0.145
        a.lathe([(0, 0), (0.058, 0), (0.062, 0.005), (0.058, 0.011), (0, 0.013)], "Bread", seg=24, center=(x, y, g), smooth=60)
        for k in range(7):
            a.box((x + 0.035 * math.cos(k * 2.4) * (k / 7) ** 0.5, y + 0.035 * math.sin(k * 2.4) * (k / 7) ** 0.5, g + 0.0135), (0.010, 0.006, 0.003), "Leaf" if k % 2 else "Tomato", bevel=0, rot=(0, 0, k * 40))
    for i in range(7):
        with a.at((0.0 + 0.004 * (i % 2), -0.44 + i * 0.036, g + 0.013), (0, 0, a.rnd.uniform(-6, 6))):
            a.cyl((-0.055, 0, 0), (0.055, 0, 0), 0.0125, "Meat", seg=12, bevel=0.005)
            for k in range(3):
                a.box((-0.028 + k * 0.028, 0, 0.0118), (0.003, 0.016, 0.003), "Bread", bevel=0, rot=(0, 0, 35))
    for i in range(22):
        a.tube([(-0.15 + a.rnd.uniform(-0.05, 0.05), -0.25 + a.rnd.uniform(-0.14, 0.14), g + a.rnd.uniform(0.002, 0.012)) for _ in range(4)], 0.0026, "Cheese", seg=5, fillet=0.03)
    for i in range(9):
        lump(a, -0.15 + a.rnd.uniform(-0.06, 0.06), -0.25 + a.rnd.uniform(-0.13, 0.13), g + 0.014, 0.008, ("Leaf", "Tomato", "Meat")[i % 3])
    with a.at((-0.06, 0.03, g + 0.006), (0, -14, 20)):           # 铲子
        a.box((0.0, 0, 0), (0.09, 0.10, 0.0025), "Steel", bevel=0.001)
        a.tube([(-0.045, 0, 0.001), (-0.08, 0, 0.02), (-0.13, 0, 0.02)], 0.006, "Steel", seg=10, fillet=0.02)
        a.cyl((-0.12, 0, 0.020), (-0.23, 0, 0.022), 0.013, "Walnut", seg=12, bevel=0.005)
    with a.at((0.0, 0.27, z)):                                   # 小炸锅+篮子
        a.box((0, 0, 0.065), (0.36, 0.24, 0.13), "Steel", bevel=0.006)
        a.box((0, 0, 0.1302), (0.30, 0.19, 0.002), "FruitOrange", bevel=0.0)
        a.box((-0.183, 0, 0.065), (0.008, 0.10, 0.07), "PlasticBlack", bevel=0.002)
        a.tube([(p + 0.02, q, 0.150) for p, q in rounded_rect(0.20, 0.16, 0.02)], 0.004, "Chrome", seg=8, closed=True)
        for k in range(8):
            a.rod((-0.072 + k * 0.026, -0.078, 0.150), (-0.072 + k * 0.026, -0.070, 0.128), 0.0015, "Chrome", seg=5)
            a.rod((-0.072 + k * 0.026, 0.078, 0.150), (-0.072 + k * 0.026, 0.070, 0.128), 0.0015, "Chrome", seg=5)
        a.tube([(-0.08, 0, 0.150), (-0.16, 0, 0.185), (-0.27, 0, 0.200)], 0.006, "Chrome", seg=8, fillet=0.03)
        a.cyl((-0.19, 0, 0.190), (-0.28, 0, 0.201), 0.011, "PlasticBlack", seg=12)
        for i in range(26):
            a.box((0.02 + a.rnd.uniform(-0.075, 0.075), a.rnd.uniform(-0.055, 0.055), 0.142 + a.rnd.uniform(0, 0.018)), (0.055, 0.009, 0.009), "Cheese" if i % 3 else "Bread", bevel=0.002, seg=1, rot=(0, a.rnd.uniform(-20, 20), a.rnd.uniform(0, 180)))
    for i, m in enumerate(("Tomato", "Cheese", "Black")):          # 酱料瓶
        y = 0.42 + 0.0 * i
        a.lathe([(0, 0), (0.024, 0), (0.026, 0.006), (0.026, 0.115), (0.018, 0.128), (0, 0.128)], m, seg=18, center=(0.10 - i * 0.065, 0.440, z))
        a.lathe([(0.020, 0.126), (0.020, 0.134), (0.007, 0.145), (0.0035, 0.175), (0, 0.175)], "PlasticRed" if i != 1 else "PlasticYellow", seg=14, center=(0.10 - i * 0.065, 0.440, z), smooth=50)
    # 顶棚：双坡条纹布+垂边
    n = 10
    for i in range(n):
        y0, y1 = -0.60 + 1.20 * i / n, -0.60 + 1.20 * (i + 1) / n
        m = "CanvasRed" if i % 2 else "Canvas"
        sheet(a, lambda u, v: ((v - 0.5) * 0.74, y0 + (y1 - y0) * u, 1.805 + 0.120 * (1 - abs(2 * v - 1)) - 0.008 * math.sin(math.pi * abs(2 * v - 1))), 2, 14, m, 0.005)
        for sx in (-1, 1):                                     # 波浪垂边
            sheet(a, lambda u, v: (sx * (0.370 + 0.003 * v), y0 + (y1 - y0) * u, 1.806 - v * (0.085 + 0.022 * math.sin(math.pi * u))), 8, 3, m, 0.004)
    for s in (-1, 1):
        a.prism([(-0.365, 1.800), (0.365, 1.800), (0.0, 1.918)], 0.006, "CanvasRed", plane="xz", offset=s * 0.594, bevel=0)
        a.box((0, s * 0.505, 1.790), (0.66, 0.024, 0.024), "MetalRed", bevel=0.002)
        a.box((s * 0.305, 0, 1.790), (0.024, 1.04, 0.024), "MetalRed", bevel=0.002)
    for y in (-0.22, 0.22):                                     # 吊灯泡
        a.rod((0, y, 1.895), (0, y, 1.70), 0.003, "Rubber", seg=6)
        a.cyl((0, y, 1.70), (0, y, 1.665), 0.014, "PlasticBlack", seg=14)
        a.sphere((0, y, 1.640), 0.030, "LightPanel", seg=16, scale=(1, 1, 1.15))
    a.rod((0, -0.59, 1.895), (0, 0.59, 1.895), 0.008, "Steel")
    a.picture("Posters/menu", (0.328, 0.33, 1.56), 0.24, 0.329, thick=0.008, back="Walnut")              # 挂在柱间的菜单
    a.rod((0.315, 0.20, 1.735), (0.315, 0.505, 1.735), 0.005, "Steel")
    for y in (0.25, 0.41):
        a.rod((0.322, y, 1.72), (0.316, y, 1.738), 0.002, "Steel", seg=5)
    for s in (-1, 1):                                          # 推手
        a.tube([(s * 0.25, -0.52, 0.76), (s * 0.25, -0.585, 0.78)], 0.011, "Chrome", seg=12)
    a.rod((-0.27, -0.588, 0.782), (0.27, -0.588, 0.782), 0.0125, "Chrome", seg=14)
    a.hit(-0.34, 0.34, -0.56, 0.56, 0.17, 0.95)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.hit(sx * 0.305 - 0.016, sx * 0.305 + 0.016, s * 0.505 - 0.016, s * 0.505 + 0.016, 0.95, 1.80)
    a.hit(-0.36, 0.36, -0.59, 0.59, 1.79, 1.93)


@asset("FoldTableSmall", (0.70, 0.70, None))
def fold_table_small(a):
    """摊边小折叠桌：防火板面包铝边，交叉钢管腿，筷筒纸巾调料。"""
    a.prism(rounded_rect(0.68, 0.68, 0.035), 0.020, "LacBlue", plane="xy", offset=0.708, bevel=0.002, smooth=60)
    ring = [(p, q, 0.708) for p, q in rounded_rect(0.688, 0.688, 0.039, 6)]
    a.tube(ring, None, "Alu", closed=True, flat=(0.012, 0.026))
    for s in (-1, 1):                                          # 两组X形腿，脚踩在桌沿下
        y = s * 0.245
        for k in (-1, 1):
            yy = y + k * 0.012
            a.tube([(-k * 0.285, yy, 0.012), (k * 0.265, yy, 0.688)], 0.0115, "Chrome", seg=14)
            a.cyl((-k * 0.2890, yy, 0.0092), (-k * 0.277, yy, 0.026), 0.0150, "Rubber", seg=14)
        a.cyl((-0.010, y - 0.030, 0.350), (-0.010, y + 0.030, 0.350), 0.007, "Steel", seg=12)
    for k, z in ((-1, 0.105), (1, 0.105), (-1, 0.655), (1, 0.655)):
        x = (-k * 0.285) + (k * 0.55) * (z - 0.012) / 0.676
        a.rod((x, -0.257, z), (x, 0.257, z), 0.009, "Chrome", seg=12)
    for k in (-1, 1):
        a.box((k * 0.262, 0, 0.692), (0.030, 0.54, 0.012), "Steel", bevel=0.002)
    z = 0.718
    chopstick_cup(a, -0.04, 0.13, z)
    condiments(a, -0.06, -0.06, z, 12)
    with a.at((0.14, 0.17, z), (0, 0, 20)):                      # 卷纸筒
        a.cyl((0, 0, 0), (0, 0, 0.12), 0.055, "PlasticGreen", seg=30, bevel=0.006)
        a.cyl((0, 0, 0.119), (0, 0, 0.1205), 0.016, "Black", seg=18)
        sheet(a, lambda u, v: ((u - 0.5) * 0.03 + 0.008 * math.sin(v * 5), 0.010 * math.sin(u * 5), 0.115 + 0.055 * v), 5, 6, "LinenWhite", 0.001)
    rice_bowl(a, 0.16, -0.14, z, 0.070, "Ceramic", "Meat", "GlossRed")
    for i in range(16):                                        # 一碗面
        t = i * 2.4
        a.tube([(0.16 + 0.040 * math.cos(t + k * 0.9) * (0.5 + 0.5 * (k % 2)), -0.14 + 0.040 * math.sin(t + k * 0.9) * (0.5 + 0.5 * (k % 2)), z + 0.064 + 0.005 * (k % 2) + 0.003 * (i % 3)) for k in range(4)], 0.0020, "Cheese", seg=5, fillet=0.02)
    for i in range(5):
        a.leaf((0.16 + 0.02 * math.cos(i * 1.9), -0.14 + 0.02 * math.sin(i * 1.9), z + 0.070), (math.cos(i * 1.9), math.sin(i * 1.9), 0.4), 0.032, 0.018, "Lettuce", droop=0.8, seg=3)
    chopsticks(a, 0.16, -0.045, z, 8, "Oak")
    glass(a, 0.04, -0.23, z, "tumbler", 0.9, "FruitOrange")
    a.hit(-0.345, 0.345, -0.345, 0.345, 0.69, 0.72)
    for s in (-1, 1):
        a.hit(-0.29, 0.29, s * 0.245 - 0.025, s * 0.245 + 0.025, 0.0, 0.69)


@asset("PlasticStool", (0.32, 0.32, 0.45))
def plastic_stool(a):
    """摊边塑料方凳：一体注塑，四条L形腿外撇，凳面带提手孔和防滑纹。"""
    m = "PlasticRed"
    rows = [[Vector((p, q, z)) for p, q in rounded_rect(w, w, r, 6)] for w, r, z in ((0.262, 0.040, 0.405), (0.258, 0.040, 0.432), (0.250, 0.040, 0.444), (0.236, 0.038, 0.449), (0.228, 0.034, 0.450), (0.224, 0.033, 0.447), (0.06, 0.012, 0.446))]
    loft(a, [[Vector((p, q, 0.405)) for p, q in rounded_rect(0.250, 0.250, 0.036, 6)]] + rows, m, smooth=60)
    for i in range(7):                                         # 凳面防滑条
        for s in (-1, 1):
            a.box((-0.078 + i * 0.026, s * 0.066, 0.4475), (0.008, 0.072, 0.004), m, bevel=0.0015, seg=1)
    a.cyl((0, 0, 0.4455), (0, 0, 0.4478), 0.020, "Black", seg=24)
    a.lathe([(0.029, 0.4455), (0.025, 0.4505), (0.020, 0.4500), (0.019, 0.4455)], m, seg=28, smooth=60)
    for sx in (-1, 1):                                         # 四条腿：L形截面，从上到下外撇变窄
        for s in (-1, 1):
            rows = []
            for k in range(8):
                t = k / 7
                z = 0.415 * (1 - t)
                c = 0.129 + (0.159 - 0.129) * t                 # 外角位置
                w = 0.070 - 0.028 * t
                th, r = 0.011, 0.018
                pts = []
                for q in range(6):                              # 外圆角
                    ang = math.pi / 2 * q / 5
                    pts.append((c - r + r * math.cos(ang), c - r + r * math.sin(ang)))
                pts += [(c - w, c), (c - w, c - th), (c - r - 0.002, c - th), (c - th, c - r - 0.002), (c - th, c - w), (c, c - w)]
                rows.append([Vector((sx * p, s * q, z)) for p, q in pts])
            loft(a, rows, m, smooth=35)
            a.box((sx * 0.1475, s * 0.1475, 0.003), (0.012, 0.012, 0.006), "Rubber", bevel=0.002)
    for k in range(4):                                         # 腿间上下横带，带加强筋
        with a.at((0, 0, 0), (0, 0, 90 * k)):
            a.prism([(-0.075, 0.418), (0.075, 0.418), (0.072, 0.372), (0.040, 0.352), (-0.040, 0.352), (-0.072, 0.372)], 0.008, m, plane="yz", offset=0.1275, bevel=0.002)
            a.box((0.1415, 0, 0.180), (0.010, 0.222, 0.026), m, bevel=0.003, rot=(0, -4, 0))
            for q in (-0.045, 0.0, 0.045):
                a.box((0.1325, q, 0.392), (0.004, 0.005, 0.040), m, bevel=0.001, seg=1)
    a.hit(-0.13, 0.13, -0.13, 0.13, 0.35, 0.45)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.hit(sx * 0.135 - 0.022, sx * 0.135 + 0.022, s * 0.135 - 0.022, s * 0.135 + 0.022, 0.0, 0.35)


@asset("MenuBoard", (0.08, 1.80, 0.60))
def menu_board(a):
    """吊挂菜单灯箱：铝框三格，上面两根吊杆。"""
    a.ground = False
    W, H = 1.80, 0.515
    a.box((-0.006, 0, H / 2), (0.058, W - 0.02, H - 0.02), "Alu", bevel=0.003)
    for z in (0.012, H - 0.012):                                # 外框
        a.box((0.0, 0, z), (0.078, W, 0.024), "Alu", bevel=0.004)
    for y in (-W / 2 + 0.012, W / 2 - 0.012):
        a.box((0.0, y, H / 2), (0.078, 0.024, H - 0.046), "Alu", bevel=0.004)
    inner = H - 0.048
    pw = inner * 0.73                                          # 左右两张招牌菜单
    for s in (-1, 1):
        y = s * (W / 2 - 0.026 - pw / 2 - 0.004)
        a.picture("Posters/menu", (0.0265, y, H / 2), pw, inner - 0.006, thick=0.002)
        a.box((0.030, s * (W / 2 - 0.026 - pw - 0.016), H / 2), (0.014, 0.018, inner), "Alu", bevel=0.002)
    cw = W - 2 * (0.026 + pw + 0.026)
    a.box((0.025, 0, H / 2), (0.004, cw, inner - 0.004), "LacCream", bevel=0.001)
    a.picture("Signs/stall", (0.0285, 0, H - 0.024 - 0.012 - cw * 0.96 / 5.43 / 2), cw * 0.96, cw * 0.96 / 5.43, thick=0.001)
    zc = (0.024 + H - 0.024 - 0.024 - cw * 0.96 / 5.43) / 2
    hh = H - 0.048 - 0.036 - cw * 0.96 / 5.43
    for s in (-1, 1):                                          # 中间：招牌汉堡+菜价
        a.picture("Goods/burger", (0.0285, s * cw * 0.245, zc), min(cw * 0.46, hh * 1.51), min(cw * 0.46, hh * 1.51) / 1.51, thick=0.001)
    for z in (0.028, H - 0.028):                                # 上下灯条
        a.box((0.033, 0, z), (0.006, W - 0.06, 0.005), "LightPanel", bevel=0.001, seg=1)
    for s in (-1, 1):
        a.rod((0, s * 0.62, H - 0.005), (0, s * 0.62, 0.594), 0.006, "Steel", seg=12)
        a.cyl((0, s * 0.62, 0.592), (0, s * 0.62, 0.600), 0.028, "Steel", seg=24)
        a.cyl((0, s * 0.62, H), (0, s * 0.62, H + 0.016), 0.013, "Steel", seg=18)
    for k in range(5):                                         # 背面散热缝和检修盖
        a.box((-0.0355, 0, 0.16 + k * 0.045), (0.002, 0.50, 0.010), "Black", bevel=0)
    for s in (-1, 1):
        a.box((-0.0362, s * 0.55, H / 2), (0.003, 0.36, 0.30), "Alu", bevel=0.001)
        for y in (-0.16, 0.16):
            a.cyl((-0.0375, s * 0.55 + y, H / 2 + 0.13), (-0.0392, s * 0.55 + y, H / 2 + 0.13), 0.006, "Steel", seg=10)
    a.hit(-0.04, 0.04, -0.90, 0.90, 0.0, H)


@asset("CoolerChest", (0.65, 1.10, None))
def cooler_chest(a):
    """推拉玻璃盖饮料冰柜：里面真有一格格饮料，正面冰爽贴画。"""
    casters(a, 0.24, 0.45, 0.085, 0.034)
    W, D = 1.08, 0.62
    a.span(-D / 2, D / 2, -W / 2, W / 2, 0.085, 0.50, "GlossWhite", bevel=0.018, seg=4)                    # 下半实体
    z0, z1 = 0.49, 0.865
    for sx in (-1, 1):                                         # 上半是空腔：四面壁
        a.box((sx * (D / 2 - 0.0225), 0, (z0 + z1) / 2), (0.045, W, z1 - z0), "GlossWhite", bevel=0.006)
    for s in (-1, 1):
        a.box((0, s * (W / 2 - 0.0225), (z0 + z1) / 2), (D - 0.088, 0.045, z1 - z0), "GlossWhite", bevel=0.006)
    a.span(-D / 2 + 0.044, D / 2 - 0.044, -W / 2 + 0.044, W / 2 - 0.044, 0.498, 0.512, "Alu", bevel=0.002)
    for z, g in ((0.862, 0.030), (0.892, 0.018)):               # 口沿：灰胶边+铝轨
        for sx in (-1, 1):
            a.box((sx * (D / 2 - 0.022 + g * 0.2), 0, z), (0.054, W + g, 0.030), "PlasticGrey" if z < 0.88 else "Alu", bevel=0.005)
        for s in (-1, 1):
            a.box((0, s * (W / 2 - 0.022 + g * 0.2), z), (D - 0.09, 0.054, 0.030), "PlasticGrey" if z < 0.88 else "Alu", bevel=0.005)
    for i in (0, 1):                                           # 两片推拉玻璃，微微拱起
        y0, y1 = (-W / 2 + 0.03, 0.06) if i == 0 else (-0.06, W / 2 - 0.03)
        zz = 0.912 + i * 0.012
        sheet(a, lambda u, v: (-0.275 + 0.55 * u, y0 + (y1 - y0) * v, zz + 0.014 * math.sin(math.pi * u)), 10, 4, "Glass", 0.005)
        for y in (y0, y1):
            a.tube([(-0.275 + 0.055 * k, y, zz + 0.014 * math.sin(math.pi * k / 10)) for k in range(11)], None, "Alu", flat=(0.014, 0.012))
        yh = y1 - 0.02 if i == 0 else y0 + 0.02
        a.box((0.06, yh, zz + 0.020), (0.16, 0.022, 0.014), "PlasticBlue", bevel=0.004)
    for x in (-0.09, 0.09):                                     # 分格铁丝
        a.box((x, 0, 0.60), (0.004, W - 0.10, 0.17), "Grille", bevel=0.001)
    for y in (-0.165, 0.165):
        a.box((0, y, 0.60), (D - 0.10, 0.004, 0.17), "Grille", bevel=0.001)
    cells = [("tin", 16), ("pet", 10), ("tin", 0), ("pet", 6), ("tin", 9), ("pet", 1), ("slim", 13), ("tin", 7), ("pet", 0)]
    k = 0
    for ix in range(3):
        for iy in range(3):
            kind, t = cells[k]
            k += 1
            cx, cy = (ix - 1) * 0.178, (iy - 1) * 0.328
            w = 0.170 if ix == 1 else 0.160
            for p in range(2):
                for q in range(4):
                    x, y = cx + (p - 0.5) * 0.078, cy + (q - 1.5) * 0.076
                    if a.rnd.random() < 0.06:
                        continue
                    r, h = 0.034, 0.125 if kind == "tin" else 0.245
                    if kind == "tin":
                        tin(a, "Goods/pack%d" % t, x, y, 0.512, r, h)
                        tin(a, "Goods/pack%d" % t, x, y, 0.512 + h, r, h)
                    else:
                        bottle(a, x, y, 0.512, kind, {10: "GlassBlue", 6: "GlassBlue", 1: "GlossWhite", 13: "GlossGreen", 0: "FruitOrange"}[t], "PlasticBlue" if kind == "pet" else "PlasticRed", r, h + 0.04, "Goods/pack%d" % t)
    a.picture("Signs/cold", (D / 2 + 0.0015, -0.16, 0.42), 0.60, 0.4545, thick=0.0008)                     # 正面贴画
    a.span(D / 2, D / 2 + 0.004, 0.22, 0.48, 0.135, 0.33, "GrilleDark", bevel=0.001)                       # 压缩机散热
    for k in range(8):
        a.box((D / 2 + 0.006, 0.35, 0.150 + k * 0.024), (0.006, 0.26, 0.005), "PlasticGrey", bevel=0.0015, seg=1)
    a.box((D / 2 + 0.002, 0.35, 0.40), (0.005, 0.24, 0.075), "PlasticDark", bevel=0.002)
    a.picture("Screens/clock", (D / 2 + 0.005, 0.30, 0.40), 0.09, 0.048)
    a.cyl((D / 2 + 0.004, 0.42, 0.40), (D / 2 + 0.018, 0.42, 0.40), 0.018, "PlasticGrey", seg=20, bevel=0.003)
    for s in (-1, 1):
        a.box((0, s * (W / 2 + 0.003), 0.70), (0.20, 0.006, 0.05), "PlasticGrey", bevel=0.002)
    a.box((D / 2 + 0.001, 0.35, 0.60), (0.003, 0.22, 0.12), "GlossBlue", bevel=0.001)
    for i in range(4):                                         # 小价目
        a.picture("Goods/price%d" % i, (D / 2 + 0.0032, 0.35, 0.642 - i * 0.028), 0.10, 0.0244)
    a.hit(-0.325, 0.325, -0.55, 0.55, 0.0, 0.93)
