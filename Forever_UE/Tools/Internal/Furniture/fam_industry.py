# 农场和汉堡厂：农具、饲料、奶桶、草垛；传送带、搅拌机、成型机、隧道炉、包装机、电柜等。
# 坐标约定见flib.py：+X正面、原点底面中心。生产线沿Y走，带面统一高0.95(传送带、炉子、包装机能首尾相接)。
import math

from flib import asset, euler
from mathutils import Matrix, Vector, noise

from fam_home import ellipse_loft, mug, rounded
from fam_storage import arc, bolt, caster, crop, pallet, plain, rect_loft, sack, surf, wire

import bmesh

BELT = 0.95
crop("Goods/flourname", "Goods/pack20", 0.0, 0.05, 1.0, 0.36)
crop("Signs/kitchen", "Signs/sign11", 0.30, 0.04, 0.99, 0.96)


# ------------------------------------------------------------------ 汉堡和食材
def bun(a, x, y, z, r=0.055, h=0.040, seeds=0, seg=16, mat="Bread"):
    """圆面包(半球顶)。"""
    a.lathe([(0, 0), (r * 0.90, 0), (r, h * 0.22), (r * 0.97, h * 0.48), (r * 0.80, h * 0.78), (r * 0.45, h * 0.96), (0, h)], mat, seg=seg, center=(x, y, z), smooth=80, rings=False)
    for i in range(seeds):                                     # 芝麻
        t, q = i * 2.399, r * 0.72 * math.sqrt((i + 0.4) / seeds)
        zz = h * (1 - 0.62 * (q / r) ** 2.6)
        a.box((x + q * math.cos(t), y + q * math.sin(t), z + zz), (0.0055, 0.0032, 0.0022), "Wax", bevel=0, rot=(0, math.degrees(0.9 * (q / r) ** 2), math.degrees(t)))


def patty(a, x, y, z, r=0.055, h=0.014, mat="Meat"):
    a.lathe([(0, 0), (r * 0.92, 0), (r, h * 0.5), (r * 0.93, h), (r * 0.5, h * 0.94), (0, h)], mat, seg=18, center=(x, y, z), smooth=60, rings=False)


def burger(a, x, y, z, rot=0.0, s=1.0):
    """小汉堡：底包、生菜、肉饼、芝士、番茄、芝麻顶包，约800面。"""
    r = 0.054
    with a.at((x, y, z), (0, 0, rot), s):
        a.lathe([(0, 0), (r * 0.93, 0), (r, 0.006), (r * 0.98, 0.016), (0, 0.017)], "Bread", seg=18, smooth=60, rings=False)

        def lettuce(flip):
            def fn(u, v):
                t = -2 * math.pi * u
                w = math.sin(t * 7) * 0.0045 + math.sin(t * 4 + 1) * 0.002
                q = r * (0.75 + 0.42 * v + 0.03 * math.sin(t * 5))
                return (q * math.cos(t), q * math.sin(t), 0.0185 + w * v - 0.004 * v * v - (0.0006 if flip else 0))
            return fn
        surf(a, lettuce(False), 42, 1, "Lettuce", size=(0.36, 0.03), flip=True)
        surf(a, lettuce(True), 42, 1, "Lettuce", size=(0.36, 0.03))
        patty(a, 0, 0, 0.021, r * 1.03, 0.016)

        def cheese(flip):
            def fn(u, v):
                px, py = (u - 0.5) * 0.104, (v - 0.5) * 0.104
                over = max(0.0, math.hypot(px, py) - r * 0.95)
                return (px * (1 - over * 4), py * (1 - over * 4), 0.0382 - over * 0.85 + (0.0 if flip else 0.0022))
            return fn
        with a.at((0, 0, 0), (0, 0, 20)):
            surf(a, cheese(False), 6, 6, "Cheese", size=(0.1, 0.1))
            surf(a, cheese(True), 6, 6, "Cheese", size=(0.1, 0.1), flip=True)
        for k in range(2):
            a.lathe([(0, 0), (0.030, 0), (0.0315, 0.003), (0.030, 0.006), (0, 0.006)], "Tomato", seg=16, center=(0.020 * (1 - 2 * k), 0.012 * (1 - 2 * k), 0.0395 + 0.0012 * k), rings=False)
        bun(a, 0, 0, 0.046, r * 1.02, 0.040, seeds=11, seg=20)


def mince(a, fn, sx, sy, corner=0.07, curls=300):
    """一摊肉糜：起伏面(四角按corner倒圆)+绞出来的肉条。fn(x,y)->高度。"""
    def top(x, y):
        return fn(x, y) + noise.noise(Vector((x * 16, y * 16, 3.1))) * 0.012 + noise.noise(Vector((x * 38, y * 38, 1.7))) * 0.005

    def inside(x, y):
        ex, ey = abs(x) - (sx / 2 - corner), abs(y) - (sy / 2 - corner)
        if ex > 0 and ey > 0:                                  # 角上的点收到圆角以内
            k = corner * max(ex, ey) / corner / math.hypot(ex, ey)
            x, y = math.copysign(sx / 2 - corner + ex * k, x), math.copysign(sy / 2 - corner + ey * k, y)
        return x, y

    def sheet(u, v):
        x, y = inside((u - .5) * sx, (v - .5) * sy)
        return (x, y, top(x, y))
    surf(a, sheet, int(sx / 0.020), int(sy / 0.020), "Meat", size=(sx, sy))
    for i in range(curls):
        x, y = inside(a.rnd.uniform(-.45, .45) * sx, a.rnd.uniform(-.45, .45) * sy)
        x, y = x * 0.94, y * 0.94
        t, b = a.rnd.uniform(0, 6.28), a.rnd.uniform(-0.6, 0.6)
        pts = []
        for k in range(5):
            x, y = inside(x + 0.013 * math.cos(t + b * k), y + 0.013 * math.sin(t + b * k))
            pts.append((x, y, top(x, y) + 0.004 + 0.004 * math.sin(k * 1.4)))
        a.tube(pts, 0.0046, "Meat" if i % 5 < 3 else "LeatherRed" if i % 5 == 3 else "Skin" if i % 20 == 4 else "FlowerRed" if i % 20 == 9 else "Meat", seg=6, smooth=180)


# ------------------------------------------------------------------ 机器常用件
def foot(a, x, y, z1, r=0.022, mat="Steel", square=False):
    """不锈钢管腿+可调脚杯。"""
    if square:
        a.box((x, y, 0.06 + (z1 - 0.06) / 2), (r * 2, r * 2, z1 - 0.06), mat, bevel=0.003, grain="z")
    else:
        a.rod((x, y, 0.06), (x, y, z1), r, mat, seg=18)
    a.rod((x, y, 0.015), (x, y, 0.065), r * 0.42, "Galvanized", seg=10)
    a.cyl((x, y, 0.028), (x, y, 0.040), r * 0.75, "Galvanized", seg=6, smooth=20)
    a.lathe([(0, 0), (r * 1.25, 0), (r * 1.25, 0.006), (r * 0.55, 0.018), (0, 0.018)], "PlasticBlack", seg=16, center=(x, y, 0))


def estop(a, pos, face="+x", r=0.018):
    """急停按钮(黄底红蘑菇头)。"""
    n = Vector({"+x": (1, 0, 0), "-x": (-1, 0, 0), "+y": (0, 1, 0), "-y": (0, -1, 0), "+z": (0, 0, 1)}[face])
    p = Vector(pos)
    a.cyl(p, p + n * 0.004, r * 1.45, "PlasticYellow", seg=24, bevel=0.001)
    a.cyl(p + n * 0.004, p + n * 0.016, r * 0.6, "PlasticBlack", seg=14)
    a.cyl(p + n * 0.016, p + n * 0.030, r, "PlasticRed", seg=20, bevel=0.005)


def button(a, pos, mat, face="+x", r=0.011):
    n = Vector({"+x": (1, 0, 0), "-x": (-1, 0, 0), "+y": (0, 1, 0), "-y": (0, -1, 0), "+z": (0, 0, 1)}[face])
    p = Vector(pos)
    a.cyl(p, p + n * 0.004, r * 1.35, "Chrome", seg=18, bevel=0.001)
    a.cyl(p + n * 0.003, p + n * 0.011, r, mat, seg=16, bevel=0.002)


def tower_lamp(a, x, y, z, h=0.34):
    """三色警示灯柱。"""
    a.cyl((x, y, z), (x, y, z + 0.012), 0.030, "PlasticBlack", seg=20)
    a.rod((x, y, z), (x, y, z + h * 0.42), 0.009, "Alu", seg=12)
    d = h * 0.17
    for i, m in enumerate(("LedGreen", "GlossYellow", "PlasticRed")):
        z0 = z + h * 0.42 + i * d
        a.cyl((x, y, z0), (x, y, z0 + d * 0.16), 0.0245, "PlasticBlack", seg=20)
        a.cyl((x, y, z0 + d * 0.14), (x, y, z0 + d), 0.022, m, seg=20)
    a.cyl((x, y, z + h * 0.42 + 3 * d), (x, y, z + h), 0.0245, "PlasticBlack", seg=20, bevel=0.005)


def hmi(a, pos, rot=(0, 0, 0), w=0.34):
    """带边框的触摸屏操作盒，屏朝+X。"""
    h = w * 0.80
    with a.at(pos, rot):
        a.box((-0.030, 0, 0), (0.070, w, h), "Steel", bevel=0.006)
        a.box((0.006, 0, h * 0.10), (0.006, w * 0.90, h * 0.66), "PlasticBlack", bevel=0.003)
        a.picture("Screens/hmi", (0.0096, 0, h * 0.10), w * 0.82, w * 0.82 * 0.60)
        estop(a, (0.005, w * 0.34, -h * 0.37), r=0.015)
        for i, m in enumerate(("PlasticGreen", "PlasticRed", "PlasticBlue", "PlasticYellow")):
            button(a, (0.005, -w * 0.36 + i * 0.045, -h * 0.37), m, r=0.010)


def slats(a, y0, y1, hw, z=BELT, mat="PlasticBlue", t=0.012, pitch=0.050):
    """塑料链板带面，顶面高z，正好从y0铺到y1。"""
    n = max(1, round((y1 - y0) / pitch))
    p = (y1 - y0) / n
    for i in range(n):
        a.box((0, y0 + p * (i + 0.5), z - t / 2), (2 * hw, p - 0.0014, t), mat, bevel=0.0018, seg=1, grain="x")


def geared_motor(a, x, y, z, along="-y", mat="MetalBlue"):
    """减速电机：箱体+带散热筋的电机筒。"""
    s = -1 if along[0] == "-" else 1
    with a.at((x, y, z), (0, 0, 0 if along[1] == "y" else -90)):
        a.box((0, 0, 0), (0.12, 0.11, 0.13), mat, bevel=0.015, seg=3)
        a.cyl((0, s * 0.05, 0), (0, s * 0.075, 0), 0.062, mat, seg=24)
        a.cyl((0, s * 0.075, 0), (0, s * 0.235, 0), 0.050, mat, seg=24)
        for i in range(16):
            t = i * math.pi / 8
            a.box((0.054 * math.cos(t), s * 0.155, 0.054 * math.sin(t)), (0.012, 0.15, 0.004), mat, bevel=0.0, rot=(0, -math.degrees(t), 0))
        a.cyl((0, s * 0.235, 0), (0, s * 0.275, 0), 0.058, "PlasticBlack", seg=24, bevel=0.008)
        a.box((0.0, s * 0.14, 0.068), (0.06, 0.07, 0.035), mat, bevel=0.006)
        a.rod((0.030, s * 0.14, 0.070), (0.055, s * 0.14, 0.070), 0.008, "PlasticBlack", seg=10)


# ------------------------------------------------------------------ 农场
def straw_hat(a, x, y, z, r=0.18, rot=(0, 0, 0), band="LinenRed"):
    with a.at((x, y, z), rot):
        sd = Vector((a.rnd.uniform(0, 9), a.rnd.uniform(0, 9), 0))
        prof = [(1.0, 0.012), (0.92, 0.004), (0.75, 0.0), (0.56, 0.004), (0.515, 0.02), (0.50, 0.06), (0.46, 0.092), (0.36, 0.110), (0.20, 0.106), (0.0, 0.098)]

        def fn(u, v, o=0.0):
            t = 2 * math.pi * u
            k = v * (len(prof) - 1)
            i = min(int(k), len(prof) - 2)
            q, zz = [prof[i][c] + (prof[i + 1][c] - prof[i][c]) * (k - i) for c in (0, 1)]
            brim = max(0.0, (q - 0.55) / 0.45)
            zz = zz * r / 0.18 + brim * (0.014 * math.cos(2 * t) + 0.012 * noise.noise(Vector((math.cos(t) * 2, math.sin(t) * 2, 0)) + sd))
            return (q * r * 1.0 * math.cos(t), q * r * 0.94 * math.sin(t), zz - o)
        surf(a, fn, 40, 27, "Wicker", size=(0.9, 0.35), smooth=70)
        surf(a, lambda u, v: fn(u, v, 0.003), 40, 27, "Wicker", size=(0.9, 0.35), smooth=70, flip=True)
        ellipse_loft(a, [(0, r * 0.512, r * 0.48, 0.020), (0, r * 0.515, r * 0.485, 0.022), (0, r * 0.508, r * 0.478, 0.044), (0, r * 0.498, r * 0.47, 0.046)], band, seg=36)


def enamel_mug(a, x, y, z, r=0.040, h=0.082, rot=0.0):
    with a.at((x, y, z), (0, 0, rot)):
        mug(a, 0, 0, 0, "GlossWhite", r, h)
        a.lathe([(r + 0.0006, h - 0.005), (r + 0.0022, h - 0.001), (r, h + 0.0022), (r - 0.0055, h), (r - 0.005, h - 0.005)], "GlossBlue", seg=24)


def thermos(a, x, y, z, mat="MetalGreen"):
    a.lathe([(0, 0), (0.052, 0), (0.055, 0.006), (0.055, 0.02), (0.052, 0.024), (0.052, 0.235), (0.055, 0.239), (0.055, 0.250), (0.040, 0.272), (0.034, 0.28), (0.034, 0.285)], mat, seg=32, center=(x, y, z))
    for zz in (0.012, 0.244):
        a.lathe([(0.055, zz - 0.007), (0.0565, zz - 0.005), (0.0565, zz + 0.005), (0.055, zz + 0.007)], "Steel", seg=32, center=(x, y, z))
    a.lathe([(0.043, 0.280), (0.044, 0.284), (0.038, 0.345), (0.034, 0.350), (0, 0.350)], "Steel", seg=32, center=(x, y, z))
    a.tube([(x, y + 0.052, z + 0.215), (x, y + 0.092, z + 0.205), (x, y + 0.092, z + 0.085), (x, y + 0.052, z + 0.075)], None, "PlasticBlack", flat=(0.020, 0.008), fillet=0.02)


def glove(a, x, y, z, rot, mat="CottonKhaki", s=1.0):
    """平放的劳保手套，指尖朝局部+Y。"""
    with a.at((x, y, z), (0, 0, rot), s):
        a.cushion((0, 0, 0.014), (0.085, 0.11, 0.026), mat, puff=0.006, round_=0.012, res=0.012)
        a.cushion((0, -0.085, 0.015), (0.092, 0.07, 0.028), "LinenBlue", puff=0.005, round_=0.012, res=0.014)
        for i in range(4):
            px = -0.032 + i * 0.0215
            a.tube([(px, 0.045, 0.014), (px * 1.08, 0.085, 0.019), (px * 1.12, 0.115 + 0.012 * (i in (1, 2)), 0.013)], 0.0105, mat, seg=9, smooth=180)
            a.sphere((px * 1.12, 0.115 + 0.012 * (i in (1, 2)), 0.013), 0.0105, mat, seg=9)
        a.tube([(0.035, -0.02, 0.014), (0.062, 0.012, 0.016), (0.070, 0.042, 0.013)], 0.0115, mat, seg=9, smooth=180)
        a.sphere((0.070, 0.042, 0.013), 0.0115, mat, seg=9)


@asset("FarmTable", (0.80, 1.60, None))
def farm_table(a):
    """厚木板农家桌：拼板、端头压条、八字腿、横枨；暖壶、搪瓷缸、草帽、手套。"""
    top, frame_ = "Plank", "PlankDark"
    n = 5
    for i in range(n):
        x = -0.40 + 0.80 * (i + 0.5) / n
        a.box((x, 0, 0.757 + a.rnd.uniform(-0.0015, 0.0015)), (0.80 / n - 0.003, 1.60 - 0.16 - a.rnd.uniform(0, 0.004), 0.040), top, bevel=0.005, grain="y", rot=(0, a.rnd.uniform(-0.3, 0.3), 0))
    for s in (-1, 1):
        a.box((0, s * 0.758, 0.757), (0.80, 0.082, 0.042), top, bevel=0.006, grain="x")
        for x in (-0.32, -0.16, 0, 0.16, 0.32):                # 木销
            a.cyl((x, s * 0.758, 0.7775), (x, s * 0.758, 0.7795), 0.008, frame_, seg=10)
        a.box((s * 0.315, 0, 0.690), (0.030, 1.28, 0.095), frame_, bevel=0.004, grain="y")
        a.box((0, s * 0.62, 0.690), (0.60, 0.032, 0.095), frame_, bevel=0.004, grain="x")
        for sx in (-1, 1):
            a.prism([(-0.042, 0.737), (0.042, 0.737), (0.030, 0.0), (-0.030, 0.0)], 0.075, frame_, plane="yz", bevel=0.007, grain="z", loc=(sx * 0.315, s * 0.62, 0))
            a.cyl((sx * 0.353, s * 0.62, 0.69), (sx * 0.358, s * 0.62, 0.69), 0.011, "CastIron", seg=8)
        a.box((0, s * 0.62, 0.17), (0.60, 0.035, 0.060), frame_, bevel=0.005, grain="x")
    a.box((0, 0, 0.17), (0.060, 1.27, 0.035), frame_, bevel=0.005, grain="y")
    z = 0.7785
    thermos(a, -0.22, 0.34, z)
    enamel_mug(a, -0.04, 0.22, z, rot=40)
    enamel_mug(a, 0.16, 0.44, z, rot=-120)
    for x, y in ((-0.04, 0.22), (0.16, 0.44)):
        a.cyl((x, y, z + 0.064), (x, y, z + 0.066), 0.0345, "LeatherBrown", seg=20)
    straw_hat(a, -0.05, -0.42, z + 0.004, 0.185, (0, 0, 25))
    glove(a, 0.25, -0.10, z, 65)
    glove(a, 0.20, -0.02, z + 0.004, 100)
    with a.at((-0.26, 0.04, z)):                                # 一篮鸡蛋
        ellipse_loft(a, [(0, 0.0, 0.0, 0.0), (0, 0.075, 0.095, 0.0), (0, 0.10, 0.125, 0.07), (0, 0.105, 0.13, 0.085), (0, 0.095, 0.12, 0.085), (0, 0.07, 0.09, 0.010), (0, 0, 0, 0.010)], "Wicker", seg=32)
        a.tube([(0.10 * math.cos(t * math.pi / 5), 0, 0.08 + 0.13 * math.sin(t * math.pi / 5)) for t in range(6)], 0.006, "Wicker", seg=8, fillet=0.03)
        for i in range(13):
            t, q = i * 2.399, 0.075 * math.sqrt(i / 13)
            a.sphere((q * math.cos(t), q * 1.2 * math.sin(t), 0.062 + 0.02 * (1 - i / 13)), 0.024, "Skin" if i % 3 else "LacTaupe", seg=12, scale=(0.85, 1.12, 0.85))
    a.hit(-0.40, 0.40, -0.80, 0.80, 0.70, 0.78)
    for s in (-1, 1):
        a.hit(-0.36, 0.36, s * 0.62 - 0.045, s * 0.62 + 0.045, 0.0, 0.70)


@asset("FarmChair", (0.42, 0.42, 0.92))
def farm_chair(a):
    """梯背椅，草编座面。"""
    w = "PlankDark"
    for s in (-1, 1):
        a.lathe([(0, 0), (0.014, 0), (0.017, 0.02), (0.020, 0.12), (0.016, 0.16), (0.021, 0.20), (0.020, 0.42), (0.016, 0.468), (0, 0.470)], w, seg=16, center=(0.185, s * 0.185, 0), smooth=50)
        a.tube([(-0.178, s * 0.165, 0), (-0.165, s * 0.165, 0.44), (-0.188, s * 0.175, 0.90)], 0.0175, w, seg=14, fillet=0.15)
        a.sphere((-0.188, s * 0.175, 0.899), 0.021, w, seg=14)
        for z in (0.15, 0.27):
            a.rod((-0.172, s * 0.167, z), (0.185, s * 0.184, z), 0.0105, w, seg=10)
    for x, z, h in ((0.185, 0.19, 0.182), (0.185, 0.31, 0.182), (-0.170, 0.21, 0.165)):
        a.rod((x, -h, z), (x, h, z), 0.0105, w, seg=10)
    for z in (0.58, 0.69, 0.81):                               # 弧形横板
        x = -0.170 - (z - 0.44) * 0.05
        a.tube([(x, -0.163, z), (x - 0.018, -0.08, z), (x - 0.023, 0, z), (x - 0.018, 0.08, z), (x, 0.163, z)], None, w, flat=(0.013, 0.055 if z < 0.8 else 0.07), fillet=0.1)
    quad = [(0.185, -0.185), (0.185, 0.185), (-0.165, 0.165), (-0.165, -0.165)]
    for i in range(4):                                         # 座框
        p, q = quad[i], quad[(i + 1) % 4]
        a.rod((p[0], p[1], 0.435), (q[0], q[1], 0.435), 0.013, w, seg=10)
    n = 13                                                     # 草绳从四边绕向中心
    for i in range(n):
        f = 1 - i / n
        c = (0.01, 0.0)
        P = [(c[0] + (x - c[0]) * f * 1.03, c[1] + (y - c[1]) * f * 1.03) for x, y in quad]
        a.tube([(x, y, 0.448 + 0.006 * (1 - f) - 0.010 * (1 - f) ** 2) for x, y in P], 0.0082, "Wicker" if i % 3 else "WickerGrey", seg=7, closed=True, fillet=0.008)
    a.box((0.01, 0, 0.436), (0.32, 0.32, 0.014), "Wicker", bevel=0.004)
    for sx, sy in quad:
        a.tube([(0.01, 0, 0.449), (sx, sy, 0.455)], 0.004, "WickerDark", seg=6)
    a.hit(-0.21, -0.155, -0.19, 0.19, 0.46, 0.92)
    a.hit(-0.20, 0.205, -0.20, 0.20, 0.0, 0.46)


def handle_stick(a, h, r=0.0155, mat="OakPale"):
    a.lathe([(0, 0), (r * 0.8, 0.002), (r, 0.012), (r * 0.92, h * 0.5), (r, h * 0.85), (r * 0.85, h), (0, h)], mat, seg=12, smooth=60)


def tool(a, kind, h=1.40):
    """长柄农具，柄在下、头在上，沿局部Z。头朝+X。"""
    handle_stick(a, h, mat={"shovel": "Plank", "hoe": "OakPale", "rake": "Oak", "fork": "Plank", "spade": "Oak", "broom": "OakPale"}[kind])
    m = "CastIron"
    if kind in ("shovel", "spade"):
        a.lathe([(0.018, h - 0.16), (0.022, h - 0.10), (0.024, h + 0.02), (0.012, h + 0.05)], "SteelDark", seg=12, smooth=60)
        L, W = (0.30, 0.115) if kind == "shovel" else (0.28, 0.092)

        def blade(u, v, o=0.0):
            p = u * 2 - 1
            if kind == "shovel":
                w = W * min(1, 0.80 + 0.5 * v) * max(0.0, 1 - max(0, (v - 0.45) / 0.55) ** 2.2) ** 0.5
            else:
                w = W * (1 - 0.06 * v)
            x = 0.012 - 0.030 * (1 - p * p) * (1 - 0.6 * v) + 0.030 * (v - 0.4) ** 2 - o
            return (x + 0.015, p * w, h + 0.01 + L * v)
        paint = "MetalBlue" if kind == "shovel" else "Galvanized"
        surf(a, blade, 12, 16, paint, size=(0.2, 0.3), smooth=60)
        surf(a, lambda u, v: blade(u, v, 0.003), 12, 16, paint, size=(0.2, 0.3), smooth=60, flip=True)
    elif kind == "hoe":
        a.lathe([(0.018, h - 0.10), (0.022, h - 0.04), (0.020, h + 0.015), (0, h + 0.02)], m, seg=12, smooth=50)
        a.tube([(0, 0, h - 0.01), (0.05, 0, h + 0.025), (0.085, 0, h + 0.015)], 0.010, m, seg=10, fillet=0.02)
        a.prism([(-0.055, -0.005), (0.055, -0.005), (0.085, -0.16), (-0.085, -0.16)], 0.005, "MetalRed", plane="yz", bevel=0.001, loc=(0.085, 0, h + 0.02), rot=(0, 10, 0))
    elif kind == "rake":
        a.lathe([(0.018, h - 0.10), (0.022, h - 0.04), (0.020, h + 0.015), (0, h + 0.02)], m, seg=12, smooth=50)
        for s in (-1, 1):
            a.tube([(0, 0, h - 0.05), (0.0, s * 0.10, h + 0.01), (0.0, s * 0.135, h + 0.06)], 0.006, m, seg=8, fillet=0.05)
        a.box((0, 0, h + 0.06), (0.018, 0.31, 0.016), m, bevel=0.003)
        for i in range(13):
            y = -0.147 + i * 0.0245
            a.tube([(0.004, y, h + 0.062), (0.05, y, h + 0.066), (0.085, y, h + 0.050)], 0.0038, m, seg=6, fillet=0.015)
    elif kind == "fork":
        a.lathe([(0.018, h - 0.14), (0.022, h - 0.06), (0.018, h + 0.03), (0, h + 0.04)], m, seg=12, smooth=50)
        for i in range(4):
            y = -0.075 + i * 0.05
            a.tube([(0, y * 0.15, h + 0.02), (-0.012, y, h + 0.07), (-0.016, y, h + 0.16), (0.010, y * 1.04, h + 0.33)], 0.0055, "SteelDark", seg=8, fillet=0.05)
    else:
        a.cyl((0, 0, h - 0.05), (0, 0, h + 0.03), 0.028, "CanvasRed", seg=14)
        for i in range(90):                                    # 竹枝扫帚
            t, q = i * 2.399, math.sqrt(i / 90)
            c, s = math.cos(t), math.sin(t)
            wire(a, [(0.022 * q * c, 0.022 * q * s, h), (0.035 * q * c, 0.07 * q * s, h + 0.16), (0.045 * q * c + a.rnd.uniform(-.01, .01), 0.13 * q * s, h + 0.34 + a.rnd.uniform(-0.03, 0.02))], 0.0024, a.rnd.choice(["LeafDry", "OakPale", "Wicker"]), seg=4)


def bucket(a, x, y, z, r=0.145, h=0.26, mat="Galvanized", fill=None, level=0.75, bail=1.0):
    """铁皮桶。bail=提梁立起程度(1立 -1倒)。"""
    with a.at((x, y, z), (0, 0, a.rnd.uniform(0, 360))):
        a.lathe([(0, 0.012), (r * 0.70, 0.012), (r * 0.72, 0), (r * 0.745, 0), (r * 0.80, h * 0.30), (r * 0.815, h * 0.31), (r * 0.82, h * 0.34), (r * 0.82, h * 0.36), (r * 0.99, h * 0.985), (r * 1.02, h), (r * 0.985, h + 0.004), (r * 0.965, h * 0.985), (r * 0.72, 0.018), (0, 0.018)], mat, seg=36)
        if fill:
            q = r * (0.72 + 0.25 * level) * 0.995
            a.lathe([(q, h * level), (q * 0.6, h * level + (0.0 if fill == "GlossCream" else 0.02)), (0, h * level + (0.0005 if fill == "GlossCream" else 0.03))], fill, seg=32, smooth=90)
        for s in (-1, 1):
            a.box((0, s * r * 1.0, h * 0.90), (0.035, 0.008, 0.05), mat, bevel=0.002)
        R = r * 1.04
        P = []
        for k in range(13):
            t = math.pi * k / 12
            up = R * math.sin(t)
            P.append((up * (1 - bail * bail) ** 0.5 if abs(bail) < 1 else 0.0, R * math.cos(t), h * 0.90 + up * bail * 0.95))
        a.tube(P, 0.0032, "SteelDark", seg=6)
        if bail > 0.5:
            a.cyl((0, -0.045, h * 0.90 + R * bail * 0.95), (0, 0.045, h * 0.90 + R * bail * 0.95), 0.010, "OakPale", seg=12)


def watering_can(a, x, y, z, rot):
    """洒水壶，嘴朝局部+Y。"""
    m = "Galvanized"
    with a.at((x, y, z), (0, 0, rot)):
        a.lathe([(0, 0.006), (0.098, 0.006), (0.100, 0), (0.104, 0), (0.104, 0.03), (0.106, 0.034), (0.104, 0.038), (0.104, 0.20), (0.107, 0.205), (0.104, 0.21), (0.085, 0.235), (0.055, 0.245), (0.052, 0.246)], m, seg=36, smooth=45)
        a.lathe([(0.055, 0.243), (0.058, 0.262), (0.054, 0.262), (0.050, 0.10), (0, 0.10)], "SteelDark", seg=28)
        a.tube([(0, 0.095, 0.05), (0, 0.16, 0.10), (0, 0.27, 0.27)], 0.015, m, seg=14, fillet=0.04)
        a.cyl((0, 0.262, 0.258), (0, 0.300, 0.315), 0.016, m, r2=0.045, seg=24)
        a.cyl((0, 0.300, 0.315), (0, 0.306, 0.324), 0.045, "Grille", r2=0.038, seg=24)
        a.tube([(0, 0.10, 0.215), (0, 0.20, 0.185)], 0.005, m, seg=8)
        a.tube([(0, 0.05, 0.245), (0, 0.04, 0.31), (0, -0.06, 0.33), (0, -0.17, 0.24), (0, -0.16, 0.10), (0, -0.10, 0.06)], None, m, flat=(0.024, 0.006), fillet=0.06)


def rope_coil(a, x, y, z, r=0.13, n=8, mat="Canvas"):
    """挂着的一盘麻绳，平面垂直X。"""
    with a.at((x, y, z)):
        pts = []
        for k in range(n * 18):
            t = 2 * math.pi * k / 18
            q = k / 18
            rr = r + 0.010 * math.sin(q * 2.3) + 0.004 * math.sin(t * 3 + q)
            pts.append((0.012 + 0.026 * (0.5 + 0.5 * math.sin(q * 2.1)), rr * 0.82 * math.sin(t), -r * 0.95 + rr * 1.12 * math.cos(t)))
        a.tube(pts, 0.0075, mat, seg=7, smooth=180)
        for k in range(6):
            t = k / 6
            a.tube([(0.004, 0.028, -0.02 - t * 0.08), (0.054, 0.0, -0.028 - t * 0.08), (0.004, -0.028, -0.034 - t * 0.08)], 0.0075, mat, seg=7, fillet=0.03) if k % 2 == 0 and t < 0.4 else None
        a.tube([(0.03, 0.03, -r * 1.9), (0.035, 0.05, -r * 2.3), (0.025, 0.035, -r * 2.75)], 0.0075, mat, seg=7, fillet=0.05, smooth=180)


@asset("ToolRack", (0.45, 1.60, 1.90))
def tool_rack(a):
    """靠墙农具架：底槽+上横挡，插着铲、锄、耙、叉、扫帚，挂麻绳，放洒水壶。"""
    a.wall = True
    b = -0.225
    for s in (-1, 1):
        a.box((b + 0.022, s * 0.74, 0.86), (0.044, 0.085, 1.72), "PlankDark", bevel=0.005, grain="z")
        a.prism([(b + 0.044, 0.0), (b + 0.435, 0.0), (b + 0.435, 0.20), (b + 0.25, 0.25), (b + 0.044, 0.60)], 0.030, "Plank", plane="xz", offset=s * 0.768, bevel=0.004, grain="x")
    for z, h in ((1.30, 0.12), (1.64, 0.12), (0.72, 0.10)):
        a.box((b + 0.058, 0, z), (0.028, 1.60, h), "Plank", bevel=0.005, grain="y")
        for s in (-1, 1):
            for t in (-0.028, 0.028):
                a.cyl((b + 0.072, s * 0.74, z + t), (b + 0.076, s * 0.74, z + t), 0.0085, "CastIron", seg=10)
    a.box((b + 0.24, 0, 0.045), (0.40, 1.506, 0.030), "Plank", bevel=0.003, grain="y")                                        # 底槽
    a.box((b + 0.438, 0, 0.115), (0.024, 1.60, 0.17), "Plank", bevel=0.005, grain="y")
    a.box((b + 0.205, 0, 0.145), (0.022, 1.506, 0.12), "PlankDark", bevel=0.004, grain="y")
    kinds = (("rake", -0.585, 1.60, 0), ("shovel", -0.315, 1.42, 4), ("hoe", -0.155, 1.60, 12), ("fork", 0.0, 1.40, 0), ("broom", 0.195, 1.38, 0), ("spade", 0.385, 1.40, -6))
    for kind, y, h, yaw in kinds:
        x0, x1 = b + 0.135, b + 0.105                          # 柄脚/到横挡处
        with a.at((x0 + 0.035, y, 0.062), (0, -math.degrees(math.atan2(0.045, 1.5)), yaw)):
            tool(a, kind, h)
        for t in (-0.034, 0.034):                              # 卡柄的木钉
            a.cyl((b + 0.07, y + t, 1.30), (b + 0.165, y + t, 1.315), 0.0095, "OakPale", seg=10)
    a.cyl((b + 0.07, 0.615, 1.32), (b + 0.16, 0.615, 1.335), 0.010, "CastIron", seg=10)
    rope_coil(a, b + 0.08, 0.615, 1.325, 0.135)
    a.cyl((b + 0.07, 0.60, 0.74), (b + 0.15, 0.60, 0.752), 0.008, "CastIron", seg=10)                                          # 挂镰刀
    a.tube([(b + 0.105, 0.60, 0.745), (b + 0.105, 0.60, 0.60)], 0.013, "OakPale", seg=12)
    sick = arc(0.60, 0.50, 0.115, 80, -110, 14)
    back = [(1 - i / 15, 0.115 - 0.030 * (i / 15) ** 0.6) for i in range(1, 16)]                                              # 刀背厚的一头接着柄
    poly = sick + [(0.60 + q * math.cos(math.radians(80 - 190 * t)), 0.50 + q * math.sin(math.radians(80 - 190 * t))) for t, q in back]
    a.prism(poly, 0.004, "SteelDark", plane="yz", offset=b + 0.105, bevel=0.0)
    watering_can(a, b + 0.325, 0.42, 0.061, 160)
    bucket(a, b + 0.325, -0.50, 0.061, 0.098, 0.21, fill="Bread", level=0.8, bail=-0.35)
    glove(a, b + 0.320, -0.14, 0.061, 8)
    a.hit(b, b + 0.45, -0.80, 0.80, 0.0, 0.22)
    a.hit(b, b + 0.19, -0.80, 0.80, 0.22, 1.72)


@asset("FeedStack", (0.80, 1.20, 0.95))
def feed_stack(a):
    """托盘上错缝码的饲料袋，顶上缺一袋放着铁桶。"""
    pallet(a, "Plank", dx=0.78, dy=1.18)
    z, h = 0.146, 0.150
    for k in range(5):
        for i in range(2):
            for j in range(2):
                if k == 4 and i == 1 and j == 1:
                    continue
                ox = (0.006 if k % 2 else -0.006)
                sack(a, -0.195 + i * 0.39 + ox + a.rnd.uniform(-0.006, 0.006), -0.295 + j * 0.59 + a.rnd.uniform(-0.008, 0.008), z + k * h, 0.395, 0.60, h * 1.14, "Canvas" if (i + j + k) % 3 else "LinenWhite", rot=a.rnd.uniform(-2.5, 2.5) + (180 if i == 0 else 0), side="Goods/feed", top="Goods/feed" if k >= 3 else None)
    zt = z + 4 * h + 0.018
    bucket(a, 0.20, 0.28, zt, 0.120, 0.19, fill="LeafDry", level=0.8, bail=-0.45)
    with a.at((0.205, 0.285, zt + 0.185), (0, 22, 60)):          # 料铲
        surf(a, lambda u, v: (0.14 * v - 0.02, 0.045 * math.sin((u - .5) * math.pi), 0.030 * (1 - math.cos((u - .5) * math.pi))), 10, 4, "Alu", smooth=80, size=(0.1, 0.14))
        surf(a, lambda u, v: (0.14 * v - 0.02, 0.0465 * math.sin((u - .5) * math.pi), 0.030 * (1 - math.cos((u - .5) * math.pi)) - 0.002), 10, 4, "Alu", smooth=80, size=(0.1, 0.14), flip=True)
        a.cyl((-0.02, 0, 0.015), (-0.11, 0, 0.022), 0.011, "OakPale", seg=12)
    a.hit(-0.39, 0.39, -0.59, 0.59, 0.0, 0.90)


def churn(a, x, y, z=0.0, s=1.0, mat="Alu", rot=0.0):
    """铝奶桶：桶身、肩、颈、蘑菇盖、两只提耳。"""
    with a.at((x, y, z), (0, 0, rot), s):
        a.lathe([(0, 0.006), (0.150, 0.006), (0.152, 0), (0.168, 0), (0.172, 0.010), (0.168, 0.022), (0.166, 0.03), (0.168, 0.40), (0.171, 0.405), (0.171, 0.418), (0.165, 0.424), (0.150, 0.462), (0.115, 0.510), (0.094, 0.535), (0.089, 0.56), (0.092, 0.600), (0.104, 0.622), (0.108, 0.630), (0.100, 0.634)], mat, seg=40, smooth=45)
        a.lathe([(0.100, 0.618), (0.104, 0.634), (0.118, 0.637), (0.120, 0.645), (0.112, 0.655), (0.070, 0.664), (0.066, 0.676), (0.030, 0.688), (0, 0.690)], mat, seg=40, smooth=45)
        a.tube([(0, -0.045, 0.682), (0, -0.040, 0.712), (0, 0.040, 0.712), (0, 0.045, 0.682)], 0.0075, mat, seg=10, fillet=0.015)
        for t in (-1, 1):
            a.tube([(0.035, t * 0.112, 0.515), (0.045, t * 0.165, 0.545), (-0.045, t * 0.165, 0.545), (-0.035, t * 0.112, 0.515)], 0.0085, mat, seg=10, fillet=0.02)
        a.tube([(0.10, 0, 0.648), (0.125, 0, 0.640), (0.125, 0, 0.590), (0.095, 0, 0.57)], 0.004, "SteelDark", seg=6, fillet=0.01)


@asset("MilkCans", (0.85, 1.10, 0.80))
def milk_cans(a):
    """一组铝奶桶、牛奶提桶、漏斗，后排一只垫在木条台上。"""
    for i in range(4):                                         # 矮木台
        a.box((-0.36 + i * 0.112, -0.18, 0.075), (0.104, 0.72, 0.022), "Plank", bevel=0.003, grain="y")
    for y in (-0.48, 0.12):
        a.box((-0.192, y, 0.032), (0.44, 0.07, 0.064), "PlankDark", bevel=0.004, grain="x")
    churn(a, -0.225, -0.355, 0.086, 1.0, "Alu", 15)
    churn(a, -0.235, 0.005, 0.086, 1.0, "Alu", -35)
    churn(a, -0.245, 0.365, 0.0, 1.0, "Galvanized", 60)
    churn(a, 0.14, -0.21, 0.0, 0.95, "Alu", 80)
    churn(a, 0.13, 0.185, 0.0, 0.86, "Galvanized", 10)
    bucket(a, 0.30, 0.43, 0.0, 0.118, 0.23, "Alu", fill="GlossCream", level=0.80, bail=-0.45)
    bucket(a, 0.305, -0.43, 0.0, 0.118, 0.22, "Galvanized", bail=-0.3)
    with a.at((0.355, 0.04, 0.0), (0, 0, 0)):                   # 滤奶漏斗(倒扣)
        a.lathe([(0.066, 0), (0.069, 0.004), (0.064, 0.012), (0.022, 0.075), (0.018, 0.115), (0.015, 0.115), (0.019, 0.072), (0.060, 0.010)], "Alu", seg=28)
    a.hit(-0.42, 0.04, -0.54, 0.54, 0.0, 0.76)
    a.hit(-0.04, 0.31, -0.39, 0.34, 0.0, 0.66)
    for s in (-1, 1):
        a.hit(0.19, 0.42, s * 0.43 - 0.115, s * 0.43 + 0.115, 0.0, 0.23)


STRAW = ("LinenBeige", "CottonYellow", "OakPale", "LinenBeige", "LeafDry", "CottonYellow")


def straw_blade(bm, uv, p, d, n, length, w):
    """一根草：两段折片，正反两面。"""
    s = d.cross(n).normalized() * w / 2
    q = [p, p + d * length * 0.5 + n * length * 0.06, p + d * length]
    for flip in (0, 1):
        v = [bm.verts.new(c + s * k - n * 0.0006 * flip) for c in q for k in (-1, 1)]
        for i in (0, 2):
            f = bm.faces.new([v[i], v[i + 1], v[i + 3], v[i + 2]][::-1 if flip else 1])
            for l in f.loops:
                l[uv].uv = (l.vert.co.x + l.vert.co.z, l.vert.co.y)


def straws(a, pick, count):
    """撒草：pick()->(点, 方向, 法向, 长)，按几种颜色分批。"""
    for m in STRAW:
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        for _ in range(count // len(STRAW)):
            p, d, n, length = pick()
            straw_blade(bm, uv, p, d, n, length, a.rnd.uniform(0.0040, 0.0095))
        bm.normal_update()
        a.merge(bm, m, 180.0)


def bale(a, x, y, z, sx, sy, sz, rot=0.0, n=1100):
    """草捆：凹凸的块体+外面一层乱草+两道捆绳。沿Y长。"""
    sd = Vector((a.rnd.uniform(0, 99), a.rnd.uniform(0, 99), 0))
    ties = (-sy * 0.22, sy * 0.22)

    def squeeze(y_):
        return 1 - 0.055 * sum(math.exp(-((y_ - t) / 0.030) ** 2) for t in ties)
    with a.at((x, y, z), (0, 0, rot)):
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=(sx - 0.03, sy - 0.03, sz - 0.03), verts=bm.verts)
        bmesh.ops.bevel(bm, geom=bm.edges[:], offset=0.022, segments=2, profile=0.5, affect="EDGES")
        a.slices(bm, 0.052)
        for v in bm.verts:
            c = v.co
            k = squeeze(c.y)
            o = noise.noise(c * 14 + sd) * 0.012 + noise.noise(Vector((c.x * 60, c.y * 9, c.z * 60)) + sd) * 0.008
            v.co = Vector((c.x * k, c.y, c.z * k)) + c.normalized() * o
        bm.normal_update()
        a.box_uv(bm, "y")
        for v in bm.verts:
            v.co.z = max(v.co.z + sz / 2, 0.001)
        a.merge(bm, "CottonKhaki", 60.0)
        R = a.rnd

        def pick():
            f = R.choice(((1, 0, 0), (-1, 0, 0), (0, 0, 1), (0, 1, 0), (0, -1, 0), (0, 0, 1), (1, 0, 0)))
            nrm = Vector(f)
            p = Vector((R.uniform(-.48, .48) * sx, R.uniform(-.48, .48) * sy, R.uniform(-.46, .48) * sz))
            for i in range(3):
                if f[i]:
                    p[i] = f[i] * ((sx, sy, sz)[i] / 2 - 0.013)
            k = squeeze(p.y) if not f[1] else 1
            p = Vector((p.x * k, p.y, p.z * k))
            if f[1]:                                           # 断面上草头朝外
                d = Vector((R.uniform(-.8, .8), f[1] * R.uniform(0.1, 0.5), R.uniform(-.8, .8)))
            else:
                d = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-1, 1)))
                d -= nrm * d.dot(nrm)
                d = d.normalized() + nrm * R.uniform(-0.05, 0.16)
            d.normalize()
            n_ = (nrm - d * nrm.dot(d)).normalized()
            length = R.uniform(0.05, 0.14)
            p.z += sz / 2
            if (p + d * length).z < 0.004:
                d.z = abs(d.z)
                p.z = max(p.z, 0.004)
            return p, d, n_, length
        straws(a, pick, n)
        for t in ties:
            kx, kz = (sx / 2 - 0.004) * squeeze(t), (sz / 2 - 0.004) * squeeze(t)
            a.tube([(-kx, t, sz / 2 - kz), (kx, t, sz / 2 - kz), (kx, t, sz / 2 + kz), (-kx, t, sz / 2 + kz)], 0.0042, "CanvasRed", seg=6, closed=True, fillet=0.02)


@asset("HayBales", (0.95, 1.30, 1.10))
def hay_bales(a):
    """码三层的方草捆，地上散草。"""
    sx, sy, sz = 0.425, 0.60, 0.36
    for i in range(2):
        for j in range(2):
            bale(a, -0.215 + i * 0.43, -0.305 + j * 0.61, 0.0, sx, sy + 0.005, sz, rot=a.rnd.uniform(-1.5, 1.5), n=960)
    bale(a, -0.01, -0.285, sz - 0.004, 0.47, 0.84, sz, rot=90 + 2, n=1150)
    bale(a, -0.015, 0.195, sz - 0.004, 0.46, 0.84, sz, rot=90 - 3, n=1150)
    bale(a, -0.07, -0.03, 2 * sz - 0.008, 0.45, 0.86, sz, rot=9, n=1250)
    R = a.rnd

    def pick():                                                # 地面散草
        t, q = R.uniform(0, 6.283), R.uniform(0.75, 1.0)
        p = Vector((0.43 * q * (1 if math.cos(t) > 0 else -1) if R.random() < 0.5 else R.uniform(-.43, .43), R.uniform(-.60, .60), R.uniform(0.001, 0.010)))
        if abs(p.x) < 0.42:
            p.y = R.choice((-1, 1)) * R.uniform(0.585, 0.625)
        d = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(0.0, 0.12))).normalized()
        L = R.uniform(0.03, 0.08)
        e = p + d * L
        if abs(e.x) > 0.47 or abs(e.y) > 0.645:
            d.x, d.y = -d.x, -d.y
        return p, d, Vector((0, 0, 1)), L
    straws(a, pick, 260)
    for v in a.bm.verts:                                       # 支出来的草尖收进占地范围
        v.co.x, v.co.y, v.co.z = max(-0.475, min(0.475, v.co.x)), max(-0.65, min(0.65, v.co.y)), min(1.10, v.co.z)
    a.hit(-0.44, 0.44, -0.62, 0.62, 0.0, 0.72)
    a.hit(-0.31, 0.17, -0.46, 0.40, 0.72, 1.08)


def garment(a, rings, mat, folds=9, depth=0.010, seg=44, close=True, seed=0.0):
    """挂着的衣筒：rings=[(中心x,中心y,半厚x,半宽y,z)]从上到下，越往下褶越深。"""
    n = len(rings) - 1

    def fn(u, v, o=0.0):
        k = v * n
        i = min(int(k), n - 1)
        f = k - i
        cx, cy, rx, ry, z = [rings[i][c] * (1 - f) + rings[i + 1][c] * f for c in range(5)]
        t = 2 * math.pi * u
        w = depth * (0.25 + v) * (math.sin(t * folds + 2.2 * math.sin(v * 2.5 + seed)) * 0.7 + noise.noise(Vector((math.cos(t) * 2.5, math.sin(t) * 2.5, v * 4 + seed))) * 1.1)
        return (cx + (rx + w - o) * math.cos(t), cy + (ry + w * 0.6 - o) * math.sin(t), z)
    surf(a, lambda u, v: fn(1 - u, v), seg, 18, mat, size=(rings[-1][2] * 2 + rings[-1][3] * 4, rings[0][4] - rings[-1][4]), flip=True)
    surf(a, lambda u, v: fn(1 - u, v, 0.004), seg, 18, mat, size=(rings[-1][2] * 2 + rings[-1][3] * 4, rings[0][4] - rings[-1][4]))


def boot(a, x, y, z, mat="GlossGreen", rot=0.0, sole="RubberGrey"):
    """雨靴，脚尖朝局部+X。"""
    with a.at((x, y, z), (0, 0, rot)):
        ellipse_loft(a, [(0.045, 0.0, 0.0, 0.0), (0.045, 0.135, 0.046, 0.0), (0.045, 0.140, 0.050, 0.006), (0.045, 0.140, 0.050, 0.022), (0.045, 0.134, 0.046, 0.024)], sole, seg=28)
        ellipse_loft(a, [(0.045, 0.132, 0.045, 0.020), (0.045, 0.134, 0.047, 0.045), (0.038, 0.124, 0.047, 0.072), (0.016, 0.098, 0.046, 0.098), (-0.012, 0.071, 0.045, 0.125), (-0.026, 0.058, 0.044, 0.160), (-0.028, 0.060, 0.047, 0.220), (-0.028, 0.067, 0.054, 0.300), (-0.028, 0.069, 0.056, 0.330),
                         (-0.028, 0.066, 0.053, 0.330), (-0.028, 0.063, 0.050, 0.250), (-0.028, 0.054, 0.041, 0.150), (-0.028, 0.0, 0.0, 0.145)], mat, seg=28)
        ellipse_loft(a, [(-0.028, 0.0685, 0.0555, 0.306), (-0.028, 0.0725, 0.0590, 0.310), (-0.028, 0.0730, 0.0595, 0.326), (-0.028, 0.0700, 0.0565, 0.332)], sole, seg=28)
        for k in range(4):
            a.box((0.06 + k * 0.026, 0, 0.0855 - k * 0.0075), (0.008, 0.052, 0.006), mat, bevel=0.002, seg=1, rot=(0, 20 + k * 5, 0))


def work_shoe(a, x, y, z, rot=0.0, mat="LeatherBrown"):
    """低帮工作鞋，鞋尖朝局部+X。"""
    with a.at((x, y, z), (0, 0, rot)):
        ellipse_loft(a, [(0.04, 0.0, 0.0, 0.0), (0.04, 0.130, 0.044, 0.0), (0.04, 0.134, 0.047, 0.005), (0.04, 0.134, 0.047, 0.022), (0.04, 0.129, 0.044, 0.024)], "Rubber", seg=28)
        ellipse_loft(a, [(0.04, 0.127, 0.043, 0.020), (0.04, 0.128, 0.045, 0.040), (0.026, 0.112, 0.044, 0.060), (-0.006, 0.080, 0.041, 0.078), (-0.026, 0.060, 0.038, 0.100), (-0.028, 0.058, 0.038, 0.112),
                         (-0.028, 0.053, 0.033, 0.112), (-0.026, 0.050, 0.030, 0.06), (-0.026, 0.0, 0.0, 0.055)], mat, seg=28)
        for k in range(4):                                     # 鞋带
            a.tube([(0.030 + k * 0.016, -0.022, 0.084 - k * 0.006), (0.026 + k * 0.016, 0.0, 0.092 - k * 0.0065), (0.030 + k * 0.016, 0.022, 0.084 - k * 0.006)], 0.0024, "Canvas", seg=6, fillet=0.02)


@asset("CoatBoots", (0.35, 1.10, 1.80))
def coat_boots(a):
    """门口挂衣架：帽板+挂钩，背带裤、工作外套、草帽，底下鞋架摆雨靴。"""
    a.wall = True
    b = -0.175
    for s in (-1, 1):
        a.box((b + 0.015, s * 0.50, 0.89), (0.030, 0.075, 1.78), "PlankDark", bevel=0.004, grain="z")
        a.prism([(b + 0.03, 1.50), (b + 0.03, 1.665), (b + 0.27, 1.665), (b + 0.27, 1.645)], 0.022, "PlankDark", plane="xz", offset=s * 0.50, bevel=0.003)
        a.box((b + 0.165, s * 0.50, 0.085), (0.29, 0.035, 0.17), "PlankDark", bevel=0.004, grain="x")
    a.box((b + 0.042, 0, 1.53), (0.024, 1.10, 0.13), "Plank", bevel=0.005, grain="y")
    for i in range(3):
        a.box((b + 0.075 + i * 0.088, 0, 1.675), (0.082, 1.10, 0.020), "Plank", bevel=0.003, grain="y")                          # 帽板
        a.box((b + 0.075 + i * 0.095, 0, 0.180), (0.080, 1.08, 0.018), "Plank", bevel=0.003, grain="y")                          # 鞋板
    for i in range(5):                                         # 双头铁钩
        y = -0.42 + i * 0.21
        a.box((b + 0.056, y, 1.535), (0.006, 0.028, 0.10), "CastIron", bevel=0.002)
        a.tube([(b + 0.058, y, 1.555), (b + 0.115, y, 1.545), (b + 0.125, y, 1.595)], 0.0055, "CastIron", seg=8, fillet=0.02)
        a.sphere((b + 0.125, y, 1.597), 0.009, "CastIron", seg=10)
        a.tube([(b + 0.058, y, 1.515), (b + 0.088, y, 1.485), (b + 0.100, y, 1.515)], 0.0050, "CastIron", seg=8, fillet=0.012)
    straw_hat(a, b + 0.155, -0.30, 1.687, 0.165, (0, 0, 10), "LinenNavy")
    # 背带裤
    d, y0, x0 = "CottonDenim", -0.26, b + 0.120
    garment(a, [(x0, y0, 0.045, 0.165, 1.13), (x0, y0, 0.050, 0.172, 1.05), (x0, y0, 0.060, 0.185, 0.90), (x0, y0, 0.062, 0.188, 0.80)], d, 8, 0.006, seed=1.0)
    for s in (-1, 1):
        garment(a, [(x0, y0 + s * 0.094, 0.060, 0.092, 0.83), (x0, y0 + s * 0.098, 0.052, 0.086, 0.60), (x0, y0 + s * 0.105, 0.048, 0.083, 0.42), (x0, y0 + s * 0.108, 0.050, 0.084, 0.31)], d, 5, 0.008, seg=28, seed=s * 2.0)
        ellipse_loft(a, [(0, 0.053, 0.087, 0.0), (0, 0.057, 0.091, 0.004), (0, 0.057, 0.091, 0.040), (0, 0.052, 0.086, 0.044)], "CottonBlue", seg=28, matrix=Matrix.Translation((x0, y0 + s * 0.108, 0.295)))
        a.tube([(x0 + 0.048, y0 + s * 0.085, 1.365), (x0 + 0.030, y0 + s * 0.075, 1.48), (x0 + 0.004, y0 + s * 0.02, 1.565), (x0 - 0.03, y0 + s * 0.05, 1.45), (x0 - 0.042, y0 + s * 0.085, 1.12)], None, d, flat=(0.034, 0.005), fillet=0.05)
        a.box((x0 + 0.052, y0 + s * 0.085, 1.355), (0.005, 0.040, 0.034), "Brass", bevel=0.002)

    def bib(u, v, o=0.0):
        p = u * 2 - 1
        return (x0 + 0.046 - 0.006 * p * p + 0.004 * math.sin(p * 5 + v * 4) - o, y0 + p * (0.155 - 0.045 * v), 1.10 + 0.275 * v)
    surf(a, bib, 14, 8, d, size=(0.28, 0.28))
    surf(a, lambda u, v: bib(u, v, 0.005), 14, 8, d, size=(0.28, 0.28), flip=True)
    a.box((x0 + 0.051, y0, 1.25), (0.005, 0.135, 0.115), d, bevel=0.002)
    a.box((x0 + 0.0535, y0, 1.302), (0.003, 0.137, 0.012), "CottonBlue", bevel=0.001, seg=1)
    a.tube([(x0 + 0.050 * math.cos(t * math.pi / 12), y0 + 0.170 * math.sin(t * math.pi / 12), 1.118) for t in range(24)], None, d, flat=(0.007, 0.034), closed=True)     # 裤腰
    # 工作外套
    y1, m = 0.20, "CanvasRed"
    garment(a, [(x0, y1, 0.030, 0.060, 1.50), (x0, y1, 0.042, 0.125, 1.465), (x0, y1, 0.055, 0.180, 1.40), (x0, y1, 0.060, 0.182, 1.20), (x0, y1, 0.064, 0.195, 0.98), (x0, y1, 0.068, 0.205, 0.80)], m, 9, 0.009, seed=3.0)
    for s in (-1, 1):
        garment(a, [(x0, y1 + s * 0.150, 0.045, 0.040, 1.445), (x0 + 0.004, y1 + s * 0.200, 0.050, 0.046, 1.34), (x0 + 0.010, y1 + s * 0.225, 0.046, 0.044, 1.12), (x0 + 0.018, y1 + s * 0.230, 0.040, 0.040, 0.90)], m, 3, 0.006, seg=20, seed=s + 5.0)
        a.box((x0 + 0.072, y1 + s * 0.105, 0.97), (0.006, 0.115, 0.125), m, bevel=0.002)
        a.box((x0 + 0.075, y1 + s * 0.105, 1.030), (0.006, 0.120, 0.035), m, bevel=0.002)
        a.prism([(y1 + s * 0.005, 1.395), (y1 + s * 0.028, 1.505), (y1 + s * 0.085, 1.485), (y1 + s * 0.075, 1.405)], 0.007, "CottonCream", plane="yz", offset=x0 + 0.054, bevel=0.002, rot=(0, 0, 0))
    a.box((x0 + 0.0655, y1, 1.10), (0.006, 0.034, 0.60), m, bevel=0.002)
    for k in range(5):
        a.cyl((x0 + 0.067, y1, 0.86 + k * 0.125), (x0 + 0.073, y1, 0.86 + k * 0.125), 0.0085, "Brass", seg=14)
    straw_hat(a, b + 0.115, 0.445, 1.45, 0.125, (0, 82, 0), "LinenGreen")
    for (y, g, r_) in ((0.02, "GlossGreen", 3), (0.145, "GlossGreen", -4), (0.33, "GlossYellow", 6), (0.45, "GlossYellow", -2)):
        boot(a, b + 0.125, y, 0.1895, g, r_, "RubberGrey" if g != "GlossYellow" else "PlasticBeige")
    work_shoe(a, b + 0.135, -0.40, 0.1895, 5)
    work_shoe(a, b + 0.130, -0.27, 0.1895, -7)
    a.hit(b, 0.145, -0.55, 0.55, 0.0, 0.50)
    a.hit(b, 0.03, -0.52, 0.52, 0.50, 1.50)
    a.hit(b, b + 0.31, -0.55, 0.55, 1.48, 1.78)


# ------------------------------------------------------------------ 传送带
def belt_legs(a, y, hx=0.33):
    for s in (-1, 1):
        foot(a, s * hx, y, 0.81, 0.025, "Steel", square=True)
    a.box((0, y, 0.22), (2 * hx - 0.05, 0.040, 0.040), "Steel", bevel=0.003)
    a.box((0, y, 0.775), (2 * hx - 0.05, 0.040, 0.040), "Steel", bevel=0.003)


@asset("Conveyor", (0.80, 2.00, 1.05))
def conveyor(a):
    """食品链板传送带，带面0.95，沿Y贯通到两端，首尾能接。"""
    hy = 1.0
    slats(a, -hy, hy, 0.305)
    slats(a, -hy, hy, 0.290, z=0.850, t=0.008, pitch=0.10)      # 回程
    for s in (-1, 1):
        a.box((s * 0.343, 0, 0.885), (0.048, 2 * hy, 0.150), "Steel", bevel=0.004, grain="y")
        a.box((s * 0.318, 0, 0.955), (0.022, 2 * hy, 0.012), "PlasticWhite", bevel=0.003, seg=1, grain="y")                    # 耐磨条
        a.box((s * 0.3685, 0, 0.885), (0.004, 2 * hy, 0.040), "Galvanized", bevel=0.001, seg=1, grain="y")                      # T槽
        for y in (-0.80, -0.27, 0.27, 0.80):                   # 护栏支架
            a.tube([(s * 0.371, y, 0.905), (s * 0.390, y, 0.935), (s * 0.390, y, 1.030), (s * 0.345, y, 1.030)], 0.0065, "Steel", seg=8, fillet=0.015)
            a.cyl((s * 0.366, y, 0.90), (s * 0.385, y, 0.90), 0.016, "PlasticBlack", seg=14)
            bolt(a, (s * 0.368, y + 0.10, 0.925), "+x" if s > 0 else "-x", 0.008)
            bolt(a, (s * 0.368, y + 0.10, 0.845), "+x" if s > 0 else "-x", 0.008)
        a.tube([(s * 0.338, -hy, 1.030), (s * 0.338, hy, 1.030)], None, "Steel", flat=(0.012, 0.038))
        a.tube([(s * 0.330, -hy, 1.030), (s * 0.330, hy, 1.030)], None, "PlasticWhite", flat=(0.006, 0.022))
    for i in range(8):                                         # 托辊
        y = -0.875 + i * 0.25
        a.cyl((-0.32, y, 0.832), (0.32, y, 0.832), 0.014, "Galvanized", seg=12)
    for y in (-0.62, 0.62):
        belt_legs(a, y)
    a.box((0, 0, 0.22), (0.040, 1.20, 0.040), "Steel", bevel=0.003, grain="y")
    geared_motor(a, 0.12, 0.10, 0.72, "-y")                     # 驱动
    a.rod((0.18, 0.10, 0.72), (0.30, 0.10, 0.72), 0.016, "SteelDark", seg=14)
    a.box((0.325, 0.10, 0.785), (0.030, 0.11, 0.22), "PlasticYellow", bevel=0.010, seg=3)
    a.box((0.385, -0.45, 0.80), (0.030, 0.16, 0.13), "PlasticGrey", bevel=0.008)                                               # 按钮盒
    a.box((0.355, -0.45, 0.80), (0.04, 0.05, 0.05), "Steel", bevel=0.003)
    button(a, (0.4, -0.49, 0.825), "PlasticGreen", r=0.009)
    button(a, (0.4, -0.49, 0.780), "PlasticRed", r=0.009)
    a.picture("Signs/hazard", (0.4006, -0.42, 0.80), 0.045, 0.08)
    for i, y in enumerate((-0.83, -0.50, -0.17, 0.17, 0.50, 0.83)):
        for k, x in enumerate((-0.17, 0.0, 0.17)):
            burger(a, x + a.rnd.uniform(-0.012, 0.012), y + a.rnd.uniform(-0.02, 0.02) + (0.0 if k != 1 else 0.02), BELT, a.rnd.uniform(0, 360), 1.02)
    a.hit(-0.40, 0.40, -1.0, 1.0, 0.76, 1.03)
    for y in (-0.62, 0.62):
        a.hit(-0.36, 0.36, y - 0.03, y + 0.03, 0.0, 0.76)


@asset("ConveyorCorner", (1.20, 1.20, 1.05))
def conveyor_corner(a):
    """90度弯道，圆心在(+0.6,+0.6)角上：一个口在+Y边、一个口在+X边，外圈贴着-X和-Y边。"""
    C = (0.60, 0.60)
    r0, r1 = 0.40, 1.20
    rb0, rb1 = 0.495, 1.105

    def pt(r, t):
        return (C[0] + r * math.cos(math.radians(t)), C[1] + r * math.sin(math.radians(t)))

    def band(q0, q1, z0, z1, mat, n=18, bevel=0.003):
        poly = [pt(q1, 180 + 90 * i / n) for i in range(n + 1)] + [pt(q0, 270 - 90 * i / n) for i in range(n + 1)]
        a.prism(poly, z1 - z0, mat, plane="xy", offset=(z0 + z1) / 2, bevel=bevel, seg=1, smooth=40)
    n = 25                                                     # 扇形链板
    for i in range(n):
        t0, t1 = 180 + 90 * i / n + 0.05, 180 + 90 * (i + 1) / n - 0.05
        a.prism([pt(rb0, t0), pt(rb1, t0), pt(rb1, t1), pt(rb0, t1)], 0.012, "PlasticBlue", plane="xy", offset=BELT - 0.006, bevel=0.0018, seg=1)
    band(rb0 + 0.02, rb1 - 0.02, 0.842, 0.850, "PlasticBlue", bevel=0.001)
    for q in (r0 + 0.056, r1 - 0.056):                         # 侧梁、耐磨条、护栏
        band(q - 0.024, q + 0.024, 0.810, 0.960, "Steel")
    for q, s in ((rb0 - 0.013, 1), (rb1 + 0.013, -1)):
        band(q - 0.011, q + 0.011, 0.949, 0.961, "PlasticWhite", bevel=0.002)
    for q, s in ((0.462, -1), (1.138, 1)):
        P = [pt(q, 180 + 90 * i / 16) for i in range(17)]
        a.tube([(x, y, 1.030) for x, y in P], None, "Steel", flat=(0.012, 0.038))
        P = [pt(q - s * 0.008, 180 + 90 * i / 16) for i in range(17)]
        a.tube([(x, y, 1.030) for x, y in P], None, "PlasticWhite", flat=(0.006, 0.022))
        for t in ((8, 45, 82) if s > 0 else (15, 75)):
            edge = q + s * 0.034
            u, v, w = pt(edge, 180 + t), pt(q + s * 0.052, 180 + t), pt(q + s * 0.005, 180 + t)
            a.tube([(u[0], u[1], 0.905), (v[0], v[1], 0.935), (v[0], v[1], 1.030), (w[0], w[1], 1.030)], 0.0065, "Steel", seg=8, fillet=0.015)
            a.cyl((u[0], u[1], 0.895), (v[0], v[1], 0.905), 0.016, "PlasticBlack", seg=14)
    for i in range(6):                                         # 径向托辊
        t = 180 + 90 * (i + 0.5) / 6
        p, q = pt(0.48, t), pt(1.12, t)
        a.cyl((*p, 0.828), (*q, 0.828), 0.013, "Galvanized", seg=12)
    legs = [pt(1.125, 188), pt(1.125, 225), pt(1.125, 262), pt(0.475, 198), pt(0.475, 252)]
    for x, y in legs:
        foot(a, x, y, 0.812, 0.023, "Steel")
    for i, j in ((0, 1), (1, 2), (0, 3), (2, 4), (3, 4)):
        a.rod((*legs[i], 0.24), (*legs[j], 0.24), 0.015, "Steel", seg=12)
    m = pt(0.80, 225)
    a.box((m[0], m[1], 0.79), (0.34, 0.34, 0.012), "Steel", bevel=0.003, rot=(0, 0, 45))
    geared_motor(a, m[0], m[1], 0.71, "-x")
    for q, ts in ((0.64, (14, 42, 70)), (0.80, (4, 27, 53, 80)), (0.96, (12, 36, 62, 86))):
        for t in ts:
            x, y = pt(q, 180 + t)
            burger(a, x, y, BELT, a.rnd.uniform(0, 360), 1.02)
    for t in (15, 45, 75):                                     # 碰撞：三段转着摆的带体+腿
        x, y = pt(0.80, 180 + t)
        a.hit(x - 0.39, x + 0.39, y - 0.21, y + 0.21, 0.79, 1.03, rot=(0, 0, t))
    for x, y in (legs[1], legs[0], legs[2]):
        a.hit(x - 0.03, x + 0.03, y - 0.03, y + 0.03, 0.0, 0.79)


# ------------------------------------------------------------------ 汉堡厂机器
def back_panel(a, x, y0, y1, z0, z1, mat="Steel", vent=True, handle=None):
    """机器背面(-X)的一块检修盖板：薄板、四角螺钉、百叶，可带扣手。"""
    a.span(x - 0.006, x + 0.004, y0 + 0.004, y1 - 0.004, z0 + 0.004, z1 - 0.004, mat, bevel=0.003, grain="y" if y1 - y0 > z1 - z0 else "z")
    for y in (y0 + 0.03, y1 - 0.03):
        for z in (z0 + 0.03, z1 - 0.03):
            bolt(a, (x - 0.006, y, z), "-x", 0.008, "Chrome")
    if vent:
        w, h = (y1 - y0) * 0.55, min(0.16, (z1 - z0) * 0.35)
        a.box((x - 0.0075, (y0 + y1) / 2, z0 + h * 0.5 + 0.06), (0.004, w, h), "Grille", bevel=0.001, seg=1)
    if handle:
        a.box((x - 0.010, handle, (z0 + z1) / 2), (0.010, 0.030, 0.09), "PlasticBlack", bevel=0.003)


@asset("Mixer", (1.30, 1.30, 2.00))
def mixer(a):
    """大型螺旋和面/拌肉机：立柱机身、悬臂机头、可推走的大缸。"""
    b = -0.65
    s_ = "Steel"
    a.span(b, 0.62, -0.44, -0.30, 0.02, 0.16, s_, bevel=0.012, seg=3)                                                           # U形底座
    a.span(b, 0.62, 0.30, 0.44, 0.02, 0.16, s_, bevel=0.012, seg=3)
    a.span(b + 0.004, -0.22, -0.434, 0.434, 0.024, 0.20, s_, bevel=0.012, seg=3)
    for x in (-0.58, 0.55):
        for s in (-1, 1):
            a.cyl((x, s * 0.37, 0), (x, s * 0.37, 0.025), 0.045, "Rubber", seg=20)
    rect_loft(a, [(-0.43, 0, 0.44, 0.84, 0.05, 0.19), (-0.43, 0, 0.44, 0.84, 0.05, 1.18), (-0.40, 0, 0.50, 0.84, 0.06, 1.30)], "MetalWhite", steps=5)      # 立柱
    head = [(b, 1.30), (0.24, 1.22), (0.40, 1.30), (0.43, 1.48), (0.36, 1.66), (0.10, 1.80), (-0.40, 1.86), (-0.60, 1.82), (b, 1.70)]                   # 机头
    a.prism(head, 0.78, "MetalWhite", plane="xz", bevel=0.045, seg=5, smooth=50)
    a.prism([(x * 0.94 - 0.016, 1.54 + (z - 1.54) * 0.80) for x, z in head], 0.792, s_, plane="xz", bevel=0.004, smooth=30)                             # 侧盖板
    for s, f in ((1, "+y"), (-1, "-y")):
        for x, z in ((-0.57, 1.40), (-0.57, 1.72), (0.30, 1.40), (0.10, 1.69)):
            bolt(a, (x, s * 0.396, z), f, 0.010, "Chrome")
        a.box((-0.43, s * 0.4215, 0.62), (0.28, 0.005, 0.36), "Grille", bevel=0.001, seg=1)
        a.picture("Signs/shock", (-0.43, s * 0.4222, 0.98), 0.20, 0.092, face=f)
    # 缸：车斗式底圈、脚轮、把手
    cx, R = 0.18, 0.425
    a.lathe([(0, 0.36), (0.20, 0.36), (0.33, 0.40), (0.405, 0.50), (R, 0.62), (R, 0.915), (R + 0.022, 0.925), (R + 0.022, 0.945), (R - 0.004, 0.948), (R - 0.012, 0.93), (R - 0.012, 0.64), (0.385, 0.52), (0.30, 0.43), (0, 0.40)], s_, seg=64, center=(cx, 0, 0), smooth=45)
    a.lathe([(0.20, 0.365), (0.22, 0.36), (0.225, 0.22), (0.30, 0.205), (0.30, 0.185), (0, 0.185)], "SteelDark", seg=48, center=(cx, 0, 0))
    for zz in (0.70, 0.86):
        a.lathe([(R, zz - 0.012), (R + 0.007, zz), (R, zz + 0.012)], s_, seg=64, center=(cx, 0, 0), smooth=80)
    for t in (50, 130, 230, 310):
        x, y = cx + 0.235 * math.cos(math.radians(t)), 0.235 * math.sin(math.radians(t))
        caster(a, x, y, 0.188, "PlasticGrey", "Galvanized", rot=t, w=0.040)
    for s in (-1, 1):                                          # 缸两侧推把
        a.tube([(cx - 0.12, s * 0.415, 0.80), (cx - 0.12, s * 0.632, 0.80), (cx + 0.12, s * 0.632, 0.80), (cx + 0.12, s * 0.415, 0.80)], 0.016, s_, seg=16, fillet=0.05)
        a.cyl((cx - 0.055, s * 0.632, 0.80), (cx + 0.055, s * 0.632, 0.80), 0.020, "PlasticBlack", seg=16, bevel=0.004)
    with a.at((cx, 0, 0)):                                     # 面团
        def dough(u, v):
            t, q = 2 * math.pi * u, v * 0.408
            k = 1 - v * v
            return (q * math.cos(t), q * math.sin(t), 0.735 + 0.07 * k + 0.028 * k * math.sin(2 * t + v * 9) + 0.022 * noise.noise(Vector((q * math.cos(t) * 7, q * math.sin(t) * 7, 1))))
        surf(a, dough, 56, 12, "Wax", size=(1.2, 0.4))
        pts = []                                               # 螺旋钩
        for k in range(40):
            q = k / 39
            rr = 0.19 * min(1, q * 2.2)
            t = q * 3.4 * math.pi
            pts.append((0.05 + rr * math.cos(t), rr * math.sin(t), 1.02 - 0.40 * q))
        a.tube([(0.05, 0, 1.24), (0.05, 0, 1.06)] + pts, 0.022, "Chrome", seg=14, smooth=180)
        a.cyl((0.05, 0, 1.10), (0.05, 0, 1.26), 0.070, s_, seg=32, bevel=0.008)
        a.rod((-0.17, 0.0, 0.66), (-0.17, 0.0, 1.25), 0.020, "Chrome", seg=16)
    for q, z in ((0.440, 0.970), (0.395, 1.055), (0.340, 1.130)):                                                              # 防护网罩
        a.tube([(cx + q * math.cos(math.radians(t)), q * math.sin(math.radians(t)), z) for t in range(-120, 121, 8)], 0.007, "Chrome", seg=8)
    for t in range(-120, 121, 12):
        c, s = math.cos(math.radians(t)), math.sin(math.radians(t))
        wire(a, [(cx + 0.440 * c, 0.440 * s, 0.965), (cx + 0.395 * c, 0.395 * s, 1.055), (cx + 0.330 * c, 0.330 * s, 1.145), (cx + 0.30 * c, 0.30 * s, 1.26)], 0.0042, "Chrome", seg=6)
    hmi(a, (0.408, -0.14, 1.515), (0, -20, 0), 0.30)             # 机头正面操作屏
    for i, y in enumerate((0.12, 0.21)):
        a.cyl((0.405, y, 1.485), (0.436, y, 1.476), 0.032, "MetalBlack", seg=24, bevel=0.004)
        a.box((0.440, y, 1.478), (0.006, 0.008, 0.046), "LacWhite", bevel=0.001, seg=1, rot=(0, 0, 0))
    tower_lamp(a, -0.42, 0.26, 1.80, 0.20)
    back_panel(a, b, -0.36, 0.36, 0.26, 1.16)
    back_panel(a, b, -0.34, 0.34, 1.34, 1.66, vent=False)
    a.picture("Signs/shock", (b - 0.0068, 0, 0.86), 0.24, 0.11, face="-x")
    a.cyl((b + 0.01, 0.40, 0.10), (b - 0.004, 0.40, 0.10), 0.022, "PlasticBlack", seg=16)
    a.hit(b, -0.18, -0.44, 0.44, 0.0, 1.30)
    a.hit(b, 0.43, -0.40, 0.40, 1.26, 1.85)
    a.hit(cx - 0.36, cx + 0.40, -0.40, 0.40, 0.0, 0.95)


@asset("Former", (1.10, 1.50, 1.80))
def former(a):
    """肉饼成型机：顶上大料斗、模板机构、+Y方向小出料带。"""
    s_ = "Steel"
    for x in (-0.42, 0.42):
        for y in (-0.62, 0.22):
            foot(a, x, y, 0.17, 0.028)
    a.span(-0.50, 0.50, -0.73, 0.32, 0.16, 0.80, s_, bevel=0.008)
    for i in range(2):                                         # 正面检修门
        y0 = -0.715 + i * 0.515
        a.span(0.50, 0.512, y0, y0 + 0.505, 0.19, 0.77, s_, bevel=0.004, grain="z")
        hy = y0 + (0.46 if i == 0 else 0.045)
        a.box((0.516, hy, 0.48), (0.008, 0.035, 0.10), "PlasticBlack", bevel=0.003)
        a.tube([(0.518, hy, 0.515), (0.538, hy, 0.505), (0.538, hy, 0.45), (0.52, hy, 0.44)], 0.006, "Chrome", seg=8, fillet=0.01)
        for z in (0.27, 0.69):
            a.cyl((0.517, y0 + (0.012 if i == 0 else 0.493), z - 0.03), (0.517, y0 + (0.012 if i == 0 else 0.493), z + 0.03), 0.008, "Chrome", seg=10)
        a.box((0.5135, y0 + 0.2525, 0.27), (0.004, 0.30, 0.09), "Grille", bevel=0.001, seg=1)
    a.picture("Signs/shock", (0.5128, -0.46, 0.64), 0.19, 0.087)
    a.picture("Goods/burger", (0.5128, 0.05, 0.62), 0.21, 0.14)
    a.span(-0.44, 0.44, -0.60, 0.22, 0.80, 1.06, "MetalWhite", bevel=0.018, seg=4)                                              # 机头
    a.span(0.20, 0.47, -0.50, 0.12, 0.84, 1.00, s_, bevel=0.010, seg=3)
    for y in (-0.42, -0.26, -0.10, 0.04):                      # 锁紧手轮
        a.cyl((0.47, y, 0.92), (0.495, y, 0.92), 0.012, "Chrome", seg=12)
        a.lathe([(0.0, 0), (0.030, 0), (0.033, 0.006), (0.033, 0.016), (0.024, 0.022), (0, 0.022)], "PlasticBlack", seg=10, matrix=Matrix.Translation((0.492, y, 0.92)) @ euler((0, 90, 0)), smooth=25)
    # 料斗
    cy = -0.19
    rect_loft(a, [(0, cy, 0.42, 0.40, 0.03, 1.05), (0, cy, 0.44, 0.42, 0.03, 1.16), (0, cy, 0.92, 0.96, 0.05, 1.50), (0, cy, 0.92, 0.96, 0.05, 1.655), (0, cy, 0.955, 0.995, 0.06, 1.660), (0, cy, 0.955, 0.995, 0.06, 1.675), (0, cy, 0.905, 0.945, 0.045, 1.675), (0, cy, 0.905, 0.945, 0.045, 1.50), (0, cy, 0.42, 0.40, 0.03, 1.17)], s_, steps=4)
    a.lathe([(0.25, 1.052), (0.27, 1.056), (0.27, 1.072), (0.25, 1.076)], s_, seg=40, center=(0, cy, 0), matrix=None)
    with a.at((0, cy, 0)):
        mince(a, lambda x, y: 1.555 + 0.085 * math.cos(x * 3.2) * math.cos(y * 3.0) - 0.02, 0.895, 0.935, corner=0.05, curls=420)
    for s in (-1, 1):                                          # 料斗支撑
        a.tube([(s * 0.40, 0.16, 1.04), (s * 0.40, 0.16, 1.38), (s * 0.37, 0.10, 1.44)], 0.016, s_, seg=12, fillet=0.05)
        a.tube([(s * 0.40, -0.54, 1.04), (s * 0.40, -0.54, 1.38), (s * 0.37, -0.48, 1.44)], 0.016, s_, seg=12, fillet=0.05)
    a.tube([(0.478, cy - 0.40, 1.62), (0.535, cy - 0.40, 1.62), (0.535, cy + 0.40, 1.62), (0.478, cy + 0.40, 1.62)], 0.012, "Chrome", seg=12, fillet=0.04)      # 料斗扶手
    # 出料：模板和小带
    a.span(-0.36, 0.36, 0.22, 0.34, 0.955, 1.035, s_, bevel=0.008)
    a.span(-0.31, 0.31, 0.20, 0.47, 0.985, 1.002, "Alu", bevel=0.003)
    for k in range(3):
        a.cyl((-0.19 + k * 0.19, 0.40, 1.002), (-0.19 + k * 0.19, 0.40, 1.0035), 0.060, "Black", seg=28, bevel=0)
    with a.at((0, 0, 0)):
        slats(a, 0.33, 0.75, 0.30)
        slats(a, 0.33, 0.75, 0.29, z=0.862, t=0.008, pitch=0.10)
        for s in (-1, 1):
            a.box((s * 0.330, 0.53, 0.90), (0.030, 0.44, 0.125), s_, bevel=0.004, grain="y")
            a.prism([(0.32, 0.60), (0.32, 0.84), (0.70, 0.84), (0.70, 0.81)], 0.010, s_, plane="yz", offset=s * 0.318, bevel=0.002)
        for y in (0.42, 0.57, 0.69):
            for x in (-0.19, 0.0, 0.19):
                if y > 0.45:
                    patty(a, x + a.rnd.uniform(-.006, .006), y, BELT, 0.058, 0.015)
        for x in (-0.19, 0, 0.19):
            patty(a, x, 0.40, BELT + 0.003, 0.058, 0.015)
    # 操作屏吊臂
    a.rod((0.40, -0.685, 0.80), (0.40, -0.685, 1.20), 0.019, s_, seg=16)
    hmi(a, (0.46, -0.58, 1.265), (0, -10, 8), 0.28)
    tower_lamp(a, -0.44, -0.66, 1.33, 0.47)
    a.rod((-0.44, -0.66, 0.80), (-0.44, -0.66, 1.335), 0.020, s_, seg=14)
    a.hit(-0.50, 0.52, -0.73, 0.33, 0.0, 1.06)
    a.hit(-0.46, 0.46, cy - 0.48, cy + 0.48, 1.20, 1.67)
    a.hit(-0.35, 0.35, 0.33, 0.75, 0.80, 0.99)


def line_table(a, y0, y1, hw=0.305, legs=()):
    """机器进出口露出来的一截带子。"""
    slats(a, y0, y1, hw)
    slats(a, y0, y1, hw - 0.015, z=0.855, t=0.008, pitch=0.10)
    for s in (-1, 1):
        a.box((s * (hw + 0.030), (y0 + y1) / 2, 0.892), (0.046, y1 - y0, 0.136), "Steel", bevel=0.004, grain="y")
        a.box((s * (hw + 0.012), (y0 + y1) / 2, 0.9555), (0.020, y1 - y0, 0.012), "PlasticWhite", bevel=0.003, seg=1, grain="y")
    for y in legs:
        for s in (-1, 1):
            foot(a, s * (hw + 0.030), y, 0.826, 0.020)
        a.rod((-hw - 0.03, y, 0.25), (hw + 0.03, y, 0.25), 0.013, "Steel", seg=12)


@asset("OvenTunnel", (1.50, 4.00, 1.95))
def oven_tunnel(a):
    """隧道烤炉：保温箱体分三节，观察窗、检修门、排烟罩、操作屏，带子从两端穿过。"""
    s_ = "Steel"
    x0, x1, L = -0.74, 0.625, 1.62
    for y in (-1.45, -0.50, 0.50, 1.45):
        for x in (x0 + 0.08, x1 - 0.08):
            foot(a, x, y, 0.36, 0.034, square=True)
    a.span(x0 + 0.04, x1 - 0.04, -L + 0.03, L - 0.03, 0.33, 0.42, "MetalDark", bevel=0.006)
    zb, zt = 0.858, 1.10                                        # 带口高度范围
    a.span(x0, x1, -L, L, 0.42, zb, s_, bevel=0.010, grain="y")
    a.span(x0, x1, -L, L, zt, 1.46, s_, bevel=0.010, grain="y")
    for s in (-1, 1):
        a.span(min(s * 0.40, x0 if s < 0 else x1), max(s * 0.40, x0 if s < 0 else x1), -L, L, zb - 0.004, zt + 0.004, s_, bevel=0.003, grain="y")
    a.span(-0.40, 0.40, -0.70, 0.70, zb, zt, "Black", bevel=0.001, seg=1)                                                     # 炉膛深处
    for s in (-1, 1):
        a.box((0, s * 1.35, zt - 0.006), (0.70, 0.30, 0.010), "LedRed", bevel=0.003, seg=1)                                     # 口内发红的加热管
        for k in range(16):                                    # 门帘片
            a.box((-0.37 + k * 0.0495, s * (L - 0.01), zt - 0.055), (0.046, 0.003, 0.115), "RubberGrey", bevel=0.001, seg=1, rot=(a.rnd.uniform(-5, 5), 0, 0))
        a.box((0, s * (L + 0.006), zt + 0.03), (0.92, 0.020, 0.06), s_, bevel=0.004)                                           # 口部法兰
        for t in (-1, 1):
            a.box((t * 0.43, s * (L + 0.006), (zb + zt) / 2), (0.06, 0.020, zt - zb + 0.06), s_, bevel=0.004)
        # 端部小集烟罩
        a.prism([(s * L, 1.20), (s * (L + 0.20), 1.16), (s * (L + 0.20), 1.20), (s * L, 1.42)], 1.00, s_, plane="yz", bevel=0.006, offset=-0.02)
    for i in range(3):                                         # 三节炉体的正面
        yc = (i - 1) * 1.08
        w = 1.06
        a.span(x1, x1 + 0.016, yc - w / 2, yc + w / 2, 0.445, 0.865, s_, bevel=0.005, grain="y")
        a.span(x1, x1 + 0.016, yc - w / 2, yc + w / 2, 1.135, 1.445, s_, bevel=0.005, grain="y")
        a.span(x1 - 0.002, x1 + 0.040, yc - 0.40, yc + 0.40, 0.885, 1.120, s_, bevel=0.010, seg=3, grain="y")                   # 观察门
        a.span(x1 + 0.038, x1 + 0.044, yc - 0.30, yc + 0.30, 0.925, 1.080, "GlossBlack", bevel=0.002)
        a.span(x1 + 0.0442, x1 + 0.0455, yc - 0.285, yc + 0.285, 0.935, 1.070, "GlassDark", bevel=0.0005, seg=1)
        for k in range(3):                                     # 窗里透出的加热管红光
            a.span(x1 + 0.0440, x1 + 0.0448, yc - 0.27, yc + 0.27, 0.962 + k * 0.035, 0.969 + k * 0.035, "LedRed", bevel=0.0002, seg=1)
        a.handle((x1 + 0.040, yc, 0.903), 0.34, "Chrome", "y", out=0.040, r=0.009)
        for s in (-1, 1):
            a.cyl((x1 + 0.026, yc + s * 0.33 - 0.03, 1.122), (x1 + 0.026, yc + s * 0.33 + 0.03, 1.122), 0.011, "Chrome", seg=12)
            for z in (0.47, 0.84, 1.16, 1.42):
                bolt(a, (x1 + 0.015, yc + s * (w / 2 - 0.03), z), "+x", 0.009, "Chrome")
        a.box((x1 + 0.018, yc - 0.28, 0.60), (0.006, 0.30, 0.20), "Grille", bevel=0.002, seg=1)
        a.cyl((x1 + 0.014, yc + 0.22, 1.34), (x1 + 0.032, yc + 0.22, 1.34), 0.050, "Chrome", seg=32, bevel=0.004)                # 温度表
        a.picture("Signs/clock", (x1 + 0.0328, yc + 0.22, 1.34), 0.082, 0.082)
        a.span(x1 + 0.014, x1 + 0.10, yc + 0.02, yc + 0.40, 0.49, 0.80, "MetalBlue" if i != 1 else "MetalGrey", bevel=0.010, seg=3)   # 燃烧器箱
        a.cyl((x1 + 0.10, yc + 0.13, 0.66), (x1 + 0.135, yc + 0.13, 0.66), 0.065, "GrilleDark", seg=28)
        button(a, (x1 + 0.10, yc + 0.28, 0.72), "LedGreen", r=0.010)
        button(a, (x1 + 0.10, yc + 0.33, 0.72), "PlasticRed", r=0.010)
        a.picture("Signs/nosmoke" if i == 1 else "Signs/shock", (x1 + 0.1006, yc + 0.30, 0.58), 0.15, 0.069)
    a.tube([(x1 + 0.055, -1.50, 0.46), (x1 + 0.055, 1.50, 0.46)], 0.020, "MetalYellow", seg=14)                                 # 燃气管
    for i in range(3):
        y = (i - 1) * 1.08 + 0.21
        a.rod((x1 + 0.055, y, 0.46), (x1 + 0.055, y, 0.50), 0.015, "MetalYellow", seg=12)
        a.box((x1 + 0.083, y + 0.04, 0.462), (0.012, 0.09, 0.016), "PlasticRed", bevel=0.003)
    for i in range(3):                                         # 背面盖板
        yc = (i - 1) * 1.08
        back_panel(a, x0, yc - 0.53, yc + 0.53, 0.445, 0.850, s_)
        back_panel(a, x0, yc - 0.53, yc + 0.53, 1.130, 1.450, s_, vent=False)
        back_panel(a, x0, yc - 0.40, yc + 0.40, 0.870, 1.110, "MetalBlue" if i == 1 else s_, vent=False, handle=yc)
    a.picture("Signs/shock", (x0 - 0.0068, 1.08, 1.29), 0.26, 0.12, face="-x")
    # 顶部：盖板、循环风机、排烟
    for i in range(3):
        yc = (i - 1) * 1.08
        a.span(-0.64, 0.52, yc - 0.48, yc + 0.48, 1.458, 1.485, s_, bevel=0.005, grain="y")
        for s in (-1, 1):
            a.handle((0.42, yc + s * 0.30, 1.485), 0.12, "Chrome", "y", out=0.028, r=0.005, normal="+z")
        if i != 1:
            a.cyl((0.10, yc, 1.485), (0.10, yc, 1.53), 0.17, s_, seg=36, bevel=0.006)
            a.cyl((0.10, yc, 1.53), (0.10, yc, 1.68), 0.085, "MetalBlue", seg=28, bevel=0.006)
            a.cyl((0.10, yc, 1.68), (0.10, yc, 1.71), 0.092, "PlasticBlack", seg=28, bevel=0.010)
            for k in range(14):
                t = k * 2 * math.pi / 14
                a.box((0.10 + 0.088 * math.cos(t), yc + 0.088 * math.sin(t), 1.605), (0.014, 0.004, 0.13), "MetalBlue", bevel=0, rot=(0, 0, math.degrees(t)))
    rect_loft(a, [(-0.10, 0, 0.60, 0.70, 0.02, 1.48), (-0.10, 0, 0.60, 0.70, 0.02, 1.56), (-0.10, 0, 0.30, 0.30, 0.02, 1.72)], s_, steps=2)
    a.cyl((-0.10, 0, 1.70), (-0.10, 0, 1.945), 0.135, "Galvanized", seg=40, bevel=0.002)
    for z in (1.735, 1.93):
        a.lathe([(0.135, z - 0.012), (0.150, z - 0.010), (0.150, z + 0.010), (0.135, z + 0.012)], "Galvanized", seg=40, center=(-0.10, 0, 0))
    for s in (-1, 1):                                          # 端罩风管并到主烟道
        a.tube([(-0.35, s * 1.50, 1.44), (-0.35, s * 1.50, 1.62), (-0.35, s * 0.30, 1.62), (-0.18, 0.0, 1.62)], 0.060, "Galvanized", seg=20, fillet=0.10)
        for y in (0.45, 0.80, 1.15):
            a.cyl((-0.35, s * y - 0.012, 1.62), (-0.35, s * y + 0.012, 1.62), 0.066, "Galvanized", seg=20)
    a.rod((x1 - 0.05, -1.52, 1.46), (x1 - 0.05, -1.52, 1.56), 0.020, s_, seg=14)                                                # 操作屏
    hmi(a, (x1 + 0.015, -1.42, 1.685), (0, -8, 0), 0.38)
    a.box((x1 - 0.05, -1.47, 1.565), (0.07, 0.20, 0.03), s_, bevel=0.005)
    tower_lamp(a, x1 - 0.08, 1.50, 1.46, 0.46)
    # 两端带子和面包
    line_table(a, -2.0, -0.70, legs=(-1.88,))
    line_table(a, 0.70, 2.0, legs=(1.88,))
    geared_motor(a, 0.47, 1.86, 0.80, "-y")
    for s in (-1, 1):
        for j in range(4):
            for i in range(4):
                y = s * (1.50 + j * 0.135)
                if s < 0:
                    bun(a, -0.21 + i * 0.14, y, BELT, 0.050, 0.032, 0, 16, "Skin")                                              # 进口：生面坯
                else:
                    bun(a, -0.21 + i * 0.14, y, BELT, 0.056, 0.044, 9, 18)                                                      # 出口：烤好的
    a.hit(x0, x1 + 0.04, -L, L, 0.0, 1.48)
    a.hit(-0.42, 0.22, -1.5, 1.5, 1.48, 1.70)
    for s in (-1, 1):
        a.hit(-0.36, 0.36, min(s * L, s * 2.0), max(s * L, s * 2.0), 0.82, 0.98)


def wrapped(a, x, y, z, rot=0.0):
    """包好的汉堡：枕式袋，两头压边，袋面印商标。"""
    with a.at((x, y, z), (0, 0, rot)):
        def fn(u, v):
            w = v * 2 - 1
            t = -2 * math.pi * u
            k = max(0.0, 1 - abs(w) ** 6) ** 0.5
            c, s = math.cos(t), math.sin(t)
            e = 0.7
            rx = 0.060 * (0.94 + 0.06 * k)
            h = 0.072 * k + 0.002
            return (rx * math.copysign(abs(c) ** e, c) + 0.0015 * math.sin(v * 40) * k, w * 0.088, max(0.0005, 0.030 * k + 0.004 + h / 2 * math.copysign(abs(s) ** e, s)))
        surf(a, fn, 22, 14, "GlossWhite", size=(0.36, 0.18), flip=True)
        for s in (-1, 1):
            surf(a, lambda u, v, s=s: (0.056 * (2 * u - 1), s * (0.086 + 0.016 * v), 0.0045 + 0.0012 * math.sin(u * 60)), 24, 1, "GlossRed", size=(0.12, 0.02), flip=s < 0)
            surf(a, lambda u, v, s=s: (0.056 * (2 * u - 1), s * (0.086 + 0.016 * v), 0.0037 + 0.0012 * math.sin(u * 60)), 24, 1, "GlossRed", size=(0.12, 0.02), flip=s > 0)
        a.picture("Goods/burger", (0, 0, 0.0715), 0.085, 0.056, face="+z")


@asset("Packer", (1.30, 2.20, 2.00))
def packer(a):
    """枕式包装机：-Y进汉堡，玻璃护罩里成型封切，+Y出小包；顶上膜卷，吊臂屏。"""
    s_ = "Steel"
    for y in (-0.62, 0.62):
        for x in (-0.50, 0.42):
            foot(a, x, y, 0.16, 0.030, square=True)
    a.span(-0.56, 0.46, -0.72, 0.72, 0.14, 0.84, "MetalWhite", bevel=0.008)
    for i in range(3):                                         # 正面柜门
        y0 = -0.71 + i * 0.4745
        a.span(0.46, 0.474, y0, y0 + 0.470, 0.17, 0.80, s_ if i != 1 else "MetalBlue", bevel=0.004, grain="z")
        a.box((0.478, y0 + (0.43 if i < 2 else 0.04), 0.50), (0.010, 0.030, 0.09), "PlasticBlack", bevel=0.003)
        if i != 1:
            a.box((0.4755, y0 + 0.235, 0.26), (0.004, 0.30, 0.10), "Grille", bevel=0.001, seg=1)
    a.picture("Goods/burger", (0.4748, 0.0, 0.60), 0.30, 0.20)
    a.picture("Signs/shock", (0.4748, 0.475, 0.64), 0.20, 0.092)
    a.span(-0.60, 0.48, -0.74, 0.74, 0.835, 0.868, s_, bevel=0.005, grain="y")
    a.span(-0.60, -0.42, -0.74, 0.74, 0.868, 1.62, "MetalWhite", bevel=0.010)                                                  # 背墙电箱
    a.span(-0.425, -0.415, -0.70, 0.70, 0.90, 1.58, s_, bevel=0.002, grain="y")
    line_table(a, -1.10, 1.10, legs=(-1.02, 1.02))
    for i in range(3):                                         # 背面检修门
        y0 = -0.70 + i * 0.467
        back_panel(a, -0.56, y0, y0 + 0.466, 0.17, 0.80, "Steel", vent=i != 1, handle=y0 + (0.40 if i < 2 else 0.066))
    for i in range(2):
        back_panel(a, -0.60, -0.71 + i * 0.71, i * 0.71, 0.90, 1.58, "MetalBlue" if i == 0 else "Steel", vent=True, handle=-0.05 if i == 0 else 0.05)
    a.picture("Signs/shock", (-0.6068, -0.35, 1.36), 0.26, 0.12, face="-x")
    # 护罩：铝型材框+弧面玻璃
    gy, gz = 0.70, 1.56
    for s in (-1, 1):
        a.box((0.40, s * gy, 1.14), (0.030, 0.030, 0.55), "Alu", bevel=0.004, grain="z")
        a.tube([(0.40, s * gy, 1.40), (0.36, s * gy, 1.52), (0.24, s * gy, 1.58), (-0.42, s * gy, 1.58)], None, "Alu", flat=(0.030, 0.030), fillet=0.08)
        a.span(-0.40, 0.385, s * gy - 0.003, s * gy + 0.003, 1.12, 1.56, "Glass", bevel=0.001, seg=1)
    a.box((0.40, 0, 0.885), (0.033, 1.40, 0.033), "Alu", bevel=0.004, grain="y")
    a.box((0.40, 0, 1.14), (0.030, 0.030, 0.55), "Alu", bevel=0.004, grain="z")

    def hood(u, v, i, o=0.0):
        prof = [(0.418, 0.905), (0.418, 1.39), (0.405, 1.45), (0.37, 1.51), (0.31, 1.555), (0.24, 1.588), (-0.10, 1.598)]
        k = v * (len(prof) - 1)
        j = min(int(k), len(prof) - 2)
        x, z = [prof[j][c] + (prof[j + 1][c] - prof[j][c]) * (k - j) for c in (0, 1)]
        return (x - o, i * 0.705 - 0.70 + 0.695 * u, z - o * 0.4)
    for i in range(2):
        surf(a, lambda u, v: hood(u, v, i), 4, 24, "Glass", size=(0.7, 0.9), smooth=60)
        surf(a, lambda u, v: hood(u, v, i, 0.006), 4, 24, "Glass", size=(0.7, 0.9), smooth=60, flip=True)
        a.handle((0.418, -0.35 + i * 0.705, 0.985), 0.30, "PlasticBlack", "y", out=0.036, r=0.009)
        for y in (-0.60 + i * 0.705, -0.09 + i * 0.705):
            a.cyl((-0.10, y - 0.03, 1.604), (-0.10, y + 0.03, 1.604), 0.012, "Alu", seg=12)
    a.span(-0.42, -0.08, -0.70, 0.70, 1.585, 1.60, s_, bevel=0.003)
    # 里面：成型器、拉膜轮、横封刀
    a.prism([(-0.32, 0.975), (-0.02, 1.16), (0.01, 1.16), (-0.02, 0.975)], 0.006, "Chrome", plane="yz", offset=0.17, bevel=0.001)
    a.prism([(-0.32, 0.975), (-0.02, 1.16), (0.01, 1.16), (-0.02, 0.975)], 0.006, "Chrome", plane="yz", offset=-0.17, bevel=0.001)
    surf(a, lambda u, v: ((u - .5) * 0.34, -0.32 + 0.31 * v, 0.977 + 0.185 * v), 4, 4, "GlossRed", size=(0.34, 0.36))             # 斜下来的膜
    surf(a, lambda u, v: ((u - .5) * 0.34, -0.32 + 0.31 * v, 0.975 + 0.185 * v), 4, 4, "GlossWhite", size=(0.34, 0.36), flip=True)
    for y in (0.10, 0.22):
        for s in (-1, 1):
            a.cyl((s * 0.075, y, 0.962), (s * 0.075, y, 0.985), 0.045, "SteelDark", seg=28)
            a.rod((s * 0.075, y, 0.985), (s * 0.075, y, 1.08), 0.010, "Chrome", seg=10)
    a.box((-0.05, 0.16, 1.10), (0.36, 0.24, 0.05), "MetalBlue", bevel=0.008)
    for z, r in ((1.075, 0.055), (0.885, 0.0)):                # 横封旋转刀
        if r:
            a.cyl((-0.20, 0.46, z), (0.20, 0.46, z), 0.020, "Chrome", seg=16)
            for t in (0, 90, 180, 270):
                a.box((0, 0.46 + 0.038 * math.cos(math.radians(t)), z + 0.038 * math.sin(math.radians(t))), (0.32, 0.030, 0.018), "Brass", bevel=0.003, rot=(t, 0, 0))
    for s in (-1, 1):
        a.box((s * 0.235, 0.46, 1.05), (0.050, 0.15, 0.24), s_, bevel=0.008)
        a.box((s * 0.21, 0.16, 1.01), (0.03, 0.22, 0.12), s_, bevel=0.005)
    a.tube([(0.22, 0.40, 1.15), (0.22, 0.30, 1.30), (-0.10, 0.28, 1.35), (-0.42, 0.28, 1.35)], 0.010, "PlasticBlack", seg=8, fillet=0.06)
    # 膜卷架
    for s in (-1, 1):
        a.box((s * 0.265 - 0.06, -0.30, 1.72), (0.016, 0.07, 0.26), "Alu", bevel=0.003, grain="z")
    a.rod((-0.35, -0.30, 1.80), (0.24, -0.30, 1.80), 0.016, "Chrome", seg=14)
    with a.at((-0.06, -0.30, 1.80), (0, 90, 0)):
        a.lathe([(0.038, -0.18), (0.155, -0.18), (0.157, -0.176), (0.157, 0.176), (0.155, 0.18), (0.038, 0.18), (0.038, -0.18)], "GlossRed", seg=56)
        for k in range(4):
            a.lathe([(0.1575, -0.155 + k * 0.09), (0.1580, -0.15 + k * 0.09), (0.1580, -0.115 + k * 0.09), (0.1575, -0.11 + k * 0.09)], "GlossWhite", seg=56)
        for s in (-1, 1):
            a.cyl((0, 0, s * 0.18), (0, 0, s * 0.195), 0.060, "PlasticBlack", seg=28)
    for y, z in ((-0.06, 1.70), (0.10, 1.64)):
        a.cyl((-0.25, y, z), (0.13, y, z), 0.018, "Chrome", seg=16)
        for s in (-1, 1):
            a.box((s * 0.20 - 0.06, y, z - 0.035), (0.010, 0.030, 0.10), "Alu", bevel=0.002)
    surf(a, lambda u, v: (-0.06 + (u - .5) * 0.34, -0.232 + 0.180 * v, 1.942 - 0.222 * v), 3, 4, "GlossRed", size=(0.34, 0.3), flip=False)
    surf(a, lambda u, v: (-0.06 + (u - .5) * 0.34, -0.232 + 0.180 * v, 1.940 - 0.222 * v), 3, 4, "GlossRed", size=(0.34, 0.3), flip=True)
    # 操作屏吊臂、灯柱
    a.tube([(-0.36, 0.60, 1.60), (-0.36, 0.60, 1.78), (0.36, 0.60, 1.78), (0.50, 0.60, 1.78), (0.50, 0.60, 1.66)], 0.020, s_, seg=14, fillet=0.05)
    hmi(a, (0.575, 0.60, 1.52), (0, -6, 0), 0.34)
    a.box((0.515, 0.60, 1.65), (0.05, 0.06, 0.05), s_, bevel=0.005)
    tower_lamp(a, -0.50, 0.45, 1.62, 0.38)
    for y in (-1.03, -0.87, -0.71, -0.55, -0.39):
        burger(a, 0, y, BELT, a.rnd.uniform(0, 360))
    for y in (0.60, 0.81, 1.00):
        wrapped(a, 0, y - 0.0, BELT, 0)
    a.hit(-0.60, 0.48, -0.74, 0.74, 0.0, 0.88)
    a.hit(-0.60, 0.43, -0.74, 0.74, 0.88, 1.62)
    a.hit(-0.34, 0.24, -0.46, 0.12, 1.62, 1.96)
    for s in (-1, 1):
        a.hit(-0.36, 0.36, min(s * 0.74, s * 1.10), max(s * 0.74, s * 1.10), 0.82, 1.02)


@asset("ControlCabinet", (0.50, 1.20, 2.00))
def control_cabinet(a):
    """双门电控柜：仪表盘、触摸屏、指示灯、百叶、进线管。"""
    b, hw = -0.25, 0.60
    a.span(b + 0.03, 0.20, -hw + 0.02, hw - 0.02, 0.0, 0.10, "MetalBlack", bevel=0.003)
    a.span(b, 0.215, -hw, hw, 0.10, 1.965, "MetalGrey", bevel=0.006)
    a.span(b, 0.235, -hw, hw, 1.965, 2.0, "MetalGrey", bevel=0.008)
    for s in (-1, 1):
        y0, y1 = sorted((s * (hw - 0.006), s * 0.002))
        a.span(0.215, 0.219, y0 + 0.01, y1 - 0.01, 0.12, 1.95, "Rubber", bevel=0.001, seg=1)
        a.span(0.219, 0.238, y0, y1, 0.112, 1.955, "MetalCream", bevel=0.005, seg=3, grain="z")
        for z in (0.30, 1.03, 1.76):
            a.cyl((0.232, s * (hw - 0.004), z - 0.035), (0.232, s * (hw - 0.004), z + 0.035), 0.009, "SteelDark", seg=12)
        for k in range(9):                                     # 冲压百叶
            a.prism([(0.2375, 0.0), (0.2475, 0.002), (0.2375, 0.018)], 0.34, "MetalCream", plane="xz", offset=s * 0.30, bevel=0.0, loc=(0, 0, 0.20 + k * 0.028))
    a.box((0.242, -0.048, 1.02), (0.008, 0.036, 0.19), "PlasticBlack", bevel=0.003)                                            # 摇把锁
    a.box((0.254, -0.048, 1.035), (0.016, 0.022, 0.13), "Chrome", bevel=0.005, seg=3)
    a.cyl((0.245, -0.048, 0.95), (0.2495, -0.048, 0.95), 0.008, "Brass", seg=12)
    a.box((0.239, -0.32, 1.54), (0.006, 0.44, 0.26), "MetalDark", bevel=0.002)                                                # 仪表盘
    a.picture("Signs/panel", (0.2428, -0.32, 1.54), 0.42, 0.215)
    for i, m in enumerate(("LedGreen", "LedRed", "GlossYellow", "GlossBlue", "LedGreen")):                                    # 指示灯/旋钮
        button(a, (0.238, -0.48 + i * 0.08, 1.80), m, r=0.013)
    for i in range(4):
        y = -0.47 + i * 0.10
        a.cyl((0.238, y, 1.34), (0.243, y, 1.34), 0.022, "Chrome", seg=20)
        a.cyl((0.243, y, 1.34), (0.256, y, 1.34), 0.016, "PlasticBlack", seg=18)
        a.box((0.2585, y, 1.34), (0.008, 0.007, 0.030), "PlasticBlack", bevel=0.002, rot=(-35 + 30 * (i % 3), 0, 0)) if i < 4 else None
        a.box((0.2385, y, 1.378), (0.002, 0.055, 0.014), "PlasticWhite", bevel=0.0005, seg=1)
    a.box((0.242, 0.30, 1.52), (0.010, 0.40, 0.27), "PlasticBlack", bevel=0.005)
    a.picture("Screens/hmi", (0.2475, 0.30, 1.525), 0.36, 0.22)
    estop(a, (0.238, 0.16, 1.24), r=0.022)
    for i, m in enumerate(("PlasticGreen", "PlasticRed", "PlasticBlue")):
        button(a, (0.238, 0.30 + i * 0.07, 1.24), m, r=0.013)
    a.picture("Signs/shock", (0.2392, 0.30, 0.86), 0.30, 0.138)
    a.picture("Signs/hazard", (0.2392, -0.32, 0.84), 0.13, 0.13)
    a.box((0.2385, 0.30, 1.80), (0.002, 0.24, 0.04), "PlasticWhite", bevel=0.0005, seg=1)
    for y in (-0.42, -0.30, -0.18, 0.28):                      # 顶部进线
        a.cyl((-0.12, y, 1.985), (-0.12, y, 2.0), 0.030, "PlasticBlack", seg=18)
    for s, f in ((1, "+y"), (-1, "-y")):                       # 侧面散热风扇
        a.box((-0.02, s * 0.604, 1.55), (0.22, 0.010, 0.22), "PlasticGrey", bevel=0.004)
        a.box((-0.02, s * 0.6095, 1.55), (0.18, 0.004, 0.18), "GrilleDark", bevel=0.001, seg=1)
        for x in (-0.19, 0.15):
            for z in (0.20, 1.86):
                bolt(a, (x, s * 0.600, z), f, 0.009)
    a.hit(b, 0.24, -hw, hw, 0.0, 2.0)


@asset("HandWash", (0.55, 1.50, 1.35))
def hand_wash(a):
    """三位膝碰式洗手槽：不锈钢槽、鹅颈龙头、皂液器、背板标牌。"""
    b, hw, s_ = -0.275, 0.75, "Steel"
    for s in (-1, 1):
        for x in (-0.21, 0.19):
            foot(a, x, s * (hw - 0.10), 0.68, 0.019)
        a.rod((-0.21, s * (hw - 0.10), 0.20), (0.19, s * (hw - 0.10), 0.20), 0.012, s_, seg=12)
    a.rod((-0.21, -hw + 0.10, 0.20), (-0.21, hw - 0.10, 0.20), 0.012, s_, seg=12)
    rect_loft(a, [(0.02, 0, 0.40, 1.36, 0.05, 0.62), (0.015, 0, 0.47, 1.46, 0.05, 0.80), (0.015, 0, 0.47, 1.46, 0.05, 0.868), (0.0, 0, 0.55, 1.50, 0.035, 0.872), (0.0, 0, 0.55, 1.50, 0.035, 0.895), (0.015, 0, 0.455, 1.44, 0.05, 0.895), (0.015, 0, 0.445, 1.43, 0.05, 0.80), (0.02, 0, 0.37, 1.32, 0.05, 0.655)], s_, steps=5)
    a.cyl((0.02, 0, 0.656), (0.02, 0, 0.661), 0.045, "SteelDark", seg=28)
    a.tube([(0.02, 0, 0.64), (0.02, 0, 0.42), (-0.10, 0, 0.36), (-0.22, 0, 0.42), (-0.26, 0, 0.42)], 0.022, "PlasticWhite", seg=14, fillet=0.06)      # 存水弯
    a.span(b, b + 0.018, -hw, hw, 0.885, 1.35, s_, bevel=0.005, grain="y")                                                       # 背板
    a.span(b - 0.0015, b + 0.035, -hw, hw, 1.335, 1.3515, s_, bevel=0.004, grain="y")
    for i in range(3):
        y = (i - 1) * 0.48
        a.cyl((b + 0.018, y, 1.02), (b + 0.028, y, 1.02), 0.028, "Chrome", seg=24)                                               # 龙头
        a.tube([(b + 0.02, y, 1.02), (b + 0.09, y, 1.02), (b + 0.09, y, 1.17), (b + 0.19, y, 1.20), (b + 0.25, y, 1.15), (b + 0.25, y, 1.075)], 0.010, "Chrome", seg=14, fillet=0.045)
        a.cyl((b + 0.25, y, 1.062), (b + 0.25, y, 1.085), 0.0125, "Chrome", seg=16)
        a.box((0.245, y, 0.52), (0.016, 0.26, 0.19), s_, bevel=0.006)                                                            # 膝碰板
        a.tube([(0.238, y, 0.52), (0.10, y, 0.50), (0.02, y, 0.58), (0.02, y, 0.63)], 0.010, "Galvanized", seg=10, fillet=0.04)
        a.box((0.2535, y, 0.52), (0.003, 0.15, 0.05), "PlasticBlue", bevel=0.001, seg=1)
        yd = y + 0.17                                          # 皂液器
        a.box((b + 0.055, yd, 1.165), (0.075, 0.095, 0.19), "PlasticWhite", bevel=0.014, seg=4)
        a.box((b + 0.0945, yd, 1.205), (0.004, 0.045, 0.07), "GlassBlue" if i % 2 == 0 else "GlossMint", bevel=0.001, seg=1)
        a.box((b + 0.080, yd, 1.060), (0.050, 0.060, 0.022), "PlasticGrey", bevel=0.006)
    a.picture("Posters/notice", (b + 0.0225, 0.0, 1.268), 0.18, 0.115, thick=0.003)
    a.picture("Signs/kitchen", (b + 0.0225, -0.48, 1.285), 0.20, 0.070, thick=0.003)
    a.box((b + 0.065, -0.685, 1.16), (0.095, 0.11, 0.24), "PlasticWhite", bevel=0.012, seg=3)                                     # 擦手纸
    a.box((b + 0.075, -0.685, 1.02), (0.002, 0.085, 0.075), "Wax", bevel=0.0005, seg=1, rot=(0, 6, 0))
    a.hit(b, 0.275, -hw, hw, 0.62, 0.90)
    a.hit(b, b + 0.11, -hw, hw, 0.90, 1.35)
    for s in (-1, 1):
        a.hit(-0.23, 0.21, s * (hw - 0.10) - 0.025, s * (hw - 0.10) + 0.025, 0.0, 0.62)


def pan(a, x, y, z, sx, sy, h, rot=0.0, mat="Steel"):
    """份数盆(GN盆)。"""
    with a.at((x, y, z), (0, 0, rot)):
        rect_loft(a, [(0, 0, sx - 0.045, sy - 0.045, 0.02, 0), (0, 0, sx - 0.025, sy - 0.025, 0.025, h - 0.004), (0, 0, sx, sy, 0.03, h - 0.004), (0, 0, sx, sy, 0.03, h), (0, 0, sx - 0.028, sy - 0.028, 0.025, h), (0, 0, sx - 0.048, sy - 0.048, 0.02, 0.003)], mat, steps=3)


@asset("SteelTable", (0.80, 1.80, None))
def steel_table(a):
    """不锈钢操作台：下层搁板，台上配料盆、砧板、刀、肉饼盘。"""
    s_, hw = "Steel", 0.90
    a.span(-0.40, 0.40, -hw, hw, 0.885, 0.92, s_, bevel=0.006, seg=3, grain="y")
    a.span(-0.36, 0.36, -hw + 0.04, hw - 0.04, 0.845, 0.886, "Galvanized", bevel=0.003)
    for s in (-1, 1):
        for x in (-0.345, 0.345):
            foot(a, x, s * (hw - 0.055), 0.87, 0.020)
            a.cyl((x, s * (hw - 0.055), 0.825), (x, s * (hw - 0.055), 0.848), 0.032, "Galvanized", seg=20)
    a.span(-0.36, 0.36, -hw + 0.04, hw - 0.04, 0.235, 0.262, s_, bevel=0.005, grain="y")
    z = 0.9205
    for i, m in enumerate(("Lettuce", "Tomato", "Cheese")):    # 一排配料盆
        y = 0.28 + i * 0.205
        pan(a, -0.20, y, z, 0.32, 0.195, 0.085)
        if m == "Lettuce":
            for k in range(26):
                t = a.rnd.uniform(0, 6.28)
                a.leaf((-0.20 + a.rnd.uniform(-.10, .10), y + a.rnd.uniform(-.05, .05), z + 0.05), (math.cos(t), math.sin(t), 0.7), 0.065, 0.06, "Lettuce" if k % 3 else "LeafLight", droop=1.4, seg=4, tip=3)
            plain(a, -0.33, -0.07, y - 0.075, y + 0.075, z + 0.045, z + 0.05, "Lettuce")
        elif m == "Tomato":
            for k in range(15):
                with a.at((-0.315 + k * 0.0165, y, z + 0.052), (0, 62, 0)):
                    a.cyl((0, -0.0, 0), (0, 0.0, 0.007), 0.034, "Tomato", seg=20, bevel=0.0015)
                    a.cyl((0, 0.0, 0.007), (0, 0, 0.0074), 0.026, "FlowerRed", seg=16, bevel=0)
        else:
            for k in range(10):
                a.box((-0.20 + a.rnd.uniform(-.004, .004) + (0.06 if k % 2 else -0.06), y, z + 0.012 + (k // 2) * 0.0125), (0.10, 0.10, 0.010), "Cheese", bevel=0.002, seg=1, rot=(0, 0, a.rnd.uniform(-6, 6)))
    a.prism(rounded(0.34, 0.50, 0.03), 0.020, "PlasticWhite", plane="xy", offset=z + 0.010, bevel=0.004, loc=(0.16, 0.44, 0), rot=(0, 0, 3))      # 砧板+刀+番茄
    with a.at((0.22, 0.34, z + 0.0215), (0, 0, 24)):
        a.prism([(0.0, -0.022), (0.0, 0.020), (0.15, 0.020), (0.20, -0.004), (0.205, -0.022)], 0.0022, "Chrome", plane="xy", offset=0.0012, bevel=0.0)
        a.box((-0.055, 0.004, 0.007), (0.115, 0.026, 0.014), "PlasticBlack", bevel=0.005, seg=3)
    a.sphere((0.12, 0.58, z + 0.050), 0.036, "Tomato", seg=18, scale=(1, 1, 0.85))
    for k in range(4):
        a.cyl((0.10 + k * 0.018, 0.44 + 0.01 * k, z + 0.0205 + k * 0.003), (0.102 + k * 0.018, 0.44 + 0.01 * k, z + 0.0265 + k * 0.003), 0.033, "Tomato", seg=20, bevel=0.0015)
    with a.at((0.02, -0.18, z)):                                # 组装中的汉堡
        pan(a, 0, 0, 0, 0.46, 0.34, 0.022, mat="Alu")
        for i in range(3):
            for j in range(2):
                burger(a, -0.145 + i * 0.145, -0.075 + j * 0.15, 0.004, a.rnd.uniform(0, 360))
    with a.at((-0.14, -0.62, z)):                               # 生肉饼盘，油纸隔着摞
        pan(a, 0, 0, 0, 0.42, 0.40, 0.022, mat="Alu")
        for i in range(3):
            for j in range(3):
                for k in range(3):
                    x, y = -0.125 + i * 0.125, -0.12 + j * 0.12
                    if k < 2 or (i + j) % 2:
                        patty(a, x + a.rnd.uniform(-.003, .003), y, 0.005 + k * 0.0165, 0.055, 0.014)
                        a.box((x, y, 0.0197 + k * 0.0165), (0.10, 0.10, 0.0008), "Wax", bevel=0, rot=(0, 0, a.rnd.uniform(-9, 9))) if k < 2 else None
    a.lathe([(0, 0), (0.032, 0), (0.034, 0.008), (0.034, 0.13), (0.028, 0.145), (0.006, 0.185), (0.003, 0.19), (0, 0.19)], "GlossRed", seg=20, center=(0.28, -0.50, z))     # 酱瓶
    a.lathe([(0, 0), (0.032, 0), (0.034, 0.008), (0.034, 0.13), (0.028, 0.145), (0.006, 0.185), (0.003, 0.19), (0, 0.19)], "GlossYellow", seg=20, center=(0.28, -0.59, z))
    with a.at((0.20, -0.74, z + 0.006), (0, 0, -60)):           # 铲子
        a.box((0.10, 0, 0), (0.12, 0.085, 0.0025), "Steel", bevel=0.001)
        a.tube([(0.04, 0, 0.0), (0.0, 0, 0.018), (-0.06, 0, 0.018)], 0.005, "Steel", seg=8, fillet=0.02)
        a.cyl((-0.05, 0, 0.018), (-0.17, 0, 0.018), 0.012, "PlasticBlack", seg=14)
    zl = 0.2625                                                # 下层：大盆、箱子
    for k in range(4):
        a.lathe([(0, 0.0), (0.11, 0.0), (0.19, 0.06), (0.215, 0.125), (0.222, 0.128), (0.212, 0.130), (0.186, 0.062), (0.108, 0.004), (0, 0.004)], s_, seg=44, center=(0.02, 0.54, zl + k * 0.022), smooth=45)
    for k in range(3):
        pan(a, -0.02, -0.02, zl + k * 0.052, 0.53, 0.325, 0.15)
    rect_loft(a, [(0, -0.56, 0.48, 0.34, 0.03, zl), (0, -0.56, 0.53, 0.38, 0.03, zl + 0.28), (0, -0.56, 0.56, 0.41, 0.04, zl + 0.285), (0, -0.56, 0.56, 0.41, 0.04, zl + 0.30), (0, -0.56, 0.52, 0.37, 0.03, zl + 0.30), (0, -0.56, 0.47, 0.33, 0.03, zl + 0.01)], "PlasticGreen", steps=3)
    for k in range(9):
        t = k * 2.4
        a.sphere((0.12 * math.cos(t) * (k / 9) ** .5 * 1.5, -0.56 + 0.10 * math.sin(t), zl + 0.235), 0.055, "Skin" if k % 2 else "LacPink", seg=14, scale=(1, 1, 0.85))
    a.hit(-0.40, 0.40, -hw, hw, 0.84, 0.95)
    a.hit(-0.36, 0.36, -hw + 0.04, hw - 0.04, 0.22, 0.45)
    for s in (-1, 1):
        a.hit(-0.365, 0.365, s * (hw - 0.055) - 0.03, s * (hw - 0.055) + 0.03, 0.0, 0.84)


@asset("CoolingRack", (0.65, 0.55, 1.80))
def cooling_rack(a):
    """面包冷却架车，一层层烤盘。"""
    s_, hx, hy = "Alu", 0.300, 0.255
    for sx in (-1, 1):
        for s in (-1, 1):
            caster(a, sx * (hx - 0.03), s * (hy - 0.03), 0.14, "RubberGrey", "Galvanized", rot=a.rnd.uniform(-50, 50), w=0.030)
            a.box((sx * hx, s * hy, 0.955), (0.025, 0.025, 1.65), s_, bevel=0.003, grain="z")
            a.box((sx * hx, s * hy, 1.785), (0.030, 0.030, 0.012), "PlasticBlack", bevel=0.003)
            a.cyl((sx * (hx + 0.004), s * (hy + 0.004), 0.17), (sx * (hx + 0.004), s * (hy + 0.004), 0.195), 0.024, "Rubber", seg=16)      # 防撞圈
    for z in (0.145, 1.765):
        for s in (-1, 1):
            a.box((0, s * hy, z), (2 * hx - 0.025, 0.025, 0.025), s_, bevel=0.003)
            a.box((s * hx, 0, z), (0.025, 2 * hy - 0.025, 0.025), s_, bevel=0.003)
    n, z0, pitch = 12, 0.225, 0.126
    for k in range(n):
        z = z0 + k * pitch
        for s in (-1, 1):                                      # L形滑道
            a.box((0, s * (hy - 0.020), z - 0.002), (2 * hx - 0.02, 0.028, 0.003), s_, bevel=0.0, grain="x")
            a.box((0, s * (hy - 0.011), z + 0.010), (2 * hx - 0.02, 0.003, 0.024), s_, bevel=0.0, grain="x")
        if k in (6,):                                          # 空一层
            continue
        out = 0.012 + a.rnd.uniform(-0.008, 0.012)
        pan(a, out, 0, z, 0.585, 0.455, 0.018, mat="SteelDark" if k % 3 else "Alu")
        kind = k % 3
        if k == 9:
            continue
        for i in range(4):
            for j in range(3):
                x, y = out - 0.205 + i * 0.137, -0.142 + j * 0.142
                if a.rnd.random() < 0.05:
                    continue
                bun(a, x + a.rnd.uniform(-.003, .003), y, z + 0.0035, 0.056 + a.rnd.uniform(-.002, .002), 0.046, 7 if kind == 0 else 0, 14, "Bread" if kind != 1 else "LeatherTan")
    a.hit(-0.32, 0.32, -0.27, 0.27, 0.12, 1.80)


@asset("FlourSilo", (1.60, 1.60, 4.00))
def flour_silo(a):
    """不锈钢面粉筒仓：锥底、四腿、爬梯护笼、进料管、旋转阀、顶部除尘。"""
    a.cut = 0.20
    s_, R = "Steel", 0.66
    a.lathe([(0.085, 0.86), (0.095, 0.90), (R - 0.02, 1.62), (R, 1.66), (R, 3.36), (R - 0.02, 3.40), (0.30, 3.56), (0.20, 3.58), (0, 3.58)], s_, seg=72, smooth=30)
    for z in (1.68, 2.22, 2.78, 3.34):                         # 箍/焊缝
        a.lathe([(R, z - 0.022), (R + 0.012, z - 0.018), (R + 0.012, z + 0.018), (R, z + 0.022)], "Galvanized" if z in (1.68, 3.34) else s_, seg=72)
        if z in (1.68, 3.34):
            for i in range(24):
                t = i * math.pi / 12
                a.box(((R + 0.013) * math.cos(t), (R + 0.013) * math.sin(t), z), (0.010, 0.016, 0.016), "Galvanized", bevel=0.002, seg=1, rot=(0, 0, math.degrees(t)))
    q = 0.565                                                  # 四腿+圈梁+斜撑
    for sx in (-1, 1):
        for s in (-1, 1):
            a.box((sx * q, s * q, 0.98), (0.10, 0.10, 1.92), "MetalGrey", bevel=0.005, grain="z")
            a.box((sx * q, s * q, 0.010), (0.22, 0.22, 0.020), "MetalGrey", bevel=0.003)
            for t in (-1, 1):
                for u in (-1, 1):
                    bolt(a, (sx * q + t * 0.08, s * q + u * 0.08, 0.02), "+z", 0.013)
            a.prism([(0.05, 0.02), (0.10, 0.02), (0.05, 0.14)], 0.008, "MetalGrey", plane="xz", bevel=0.0, loc=(sx * q, s * q, 0), rot=(0, 0, 0 if sx > 0 else 180))
            c = Vector((sx, s, 0)).normalized()
            a.box((c.x * (R + 0.045), c.y * (R + 0.045), 1.82), (0.13, 0.085, 0.20), "MetalGrey", bevel=0.005, rot=(0, 0, math.degrees(math.atan2(s, sx))))
    for z in (0.40, 1.56):
        for s in (-1, 1):
            a.box((0, s * q, z), (2 * q - 0.10, 0.06, 0.08), "MetalGrey", bevel=0.004)
            a.box((s * q, 0, z), (0.06, 2 * q - 0.10, 0.08), "MetalGrey", bevel=0.004)
    for s in (-1, 1):
        a.tube([(-q + 0.05, s * q, 0.46), (q - 0.05, s * q, 1.50)], None, "MetalGrey", flat=(0.012, 0.05))
        a.tube([(-q + s * 0.007, -q + 0.05 if s > 0 else q - 0.05, 0.46), (-q + s * 0.007, q - 0.05 if s > 0 else -q + 0.05, 1.50)], None, "MetalGrey", flat=(0.012, 0.05))
    # 出料：旋转阀+电机+软管
    a.cyl((0, 0, 0.83), (0, 0, 0.862), 0.15, "Galvanized", seg=32)
    a.cyl((-0.12, 0, 0.72), (0.12, 0, 0.72), 0.115, "CastIron", seg=32, bevel=0.008)
    geared_motor(a, 0.20, 0, 0.72, "-y")
    a.cyl((0, 0, 0.58), (0, 0, 0.62), 0.13, "Galvanized", seg=32)
    a.tube([(0, 0, 0.60), (0, 0, 0.30), (-0.20, 0, 0.20), (-0.56, 0, 0.20), (-0.74, 0, 0.20)], 0.055, "PlasticGrey", seg=18, fillet=0.12)
    for i in range(9):
        a.cyl((-0.22 - i * 0.055, 0, 0.20), (-0.235 - i * 0.055, 0, 0.20), 0.060, "PlasticDark", seg=18)
    a.cyl((-0.74, 0, 0.20), (-0.76, 0, 0.20), 0.085, "Galvanized", seg=24)
    # 爬梯(+Y侧)和护笼
    yl = R + 0.135
    for s in (-1, 1):
        a.box((s * 0.19, yl - 0.02, 1.91), (0.030, 0.045, 3.78), "MetalYellow", bevel=0.004, grain="z")
        for z in (1.70, 2.50, 3.30):
            a.box((s * 0.19, R + 0.05, z), (0.030, 0.12, 0.030), "MetalYellow", bevel=0.003)
    for k in range(13):
        a.rod((-0.19, yl - 0.02, 0.28 + k * 0.28), (0.19, yl - 0.02, 0.28 + k * 0.28), 0.012, "Galvanized", seg=10)
    for s in (-1, 1):                                          # 顶部护栏
        a.tube([(s * 0.19, yl - 0.02, 3.78), (s * 0.19, yl - 0.02, 3.97), (s * 0.19, 0.30, 3.97), (s * 0.19, 0.30, 3.56)], 0.016, "MetalYellow", seg=12, fillet=0.06)
        a.rod((s * 0.19, yl - 0.02, 3.78), (s * 0.19, 0.30, 3.78), 0.012, "MetalYellow", seg=10)
    # 进料管(-Y侧)绕到顶
    a.tube([(0.12, -0.745, 0.70), (0.12, -0.745, 3.70), (0.12, -0.30, 3.80), (0.05, -0.18, 3.58)], 0.045, "Galvanized", seg=20, fillet=0.22)
    for z in (1.30, 2.10, 2.90):
        a.cyl((0.12, -0.745, z - 0.015), (0.12, -0.745, z + 0.015), 0.055, "SteelDark", seg=20)
        a.box((0.12, -0.695, z), (0.04, 0.09, 0.026), "SteelDark", bevel=0.003) if z > 1.6 else a.box((0.12, -0.66, z), (0.04, 0.15, 0.026), "SteelDark", bevel=0.003)
    a.cyl((0.12, -0.745, 0.66), (0.12, -0.745, 0.71), 0.070, "Brass", seg=24)
    # 顶部除尘罐、人孔
    a.cyl((-0.22, -0.02, 3.52), (-0.22, -0.02, 3.86), 0.15, s_, seg=36, bevel=0.010)
    a.lathe([(0.155, 3.80), (0.165, 3.82), (0.15, 3.86), (0.06, 3.91), (0, 3.92)], s_, seg=36, center=(-0.22, -0.02, 0), smooth=60)
    a.cyl((0.28, 0.10, 3.50), (0.28, 0.10, 3.58), 0.13, "Galvanized", seg=32)
    # 正面：品名牌、料位视窗、检修口、控制盒
    surf(a, lambda u, v: ((R + 0.004) * math.cos((u - .5) * 0.95), (R + 0.004) * math.sin((u - .5) * 0.95), 2.50 + 0.28 * v), 14, 2, None, tile="Goods/flourname")
    for z in (2.10, 2.95):
        with a.at((0, 0, 0), (0, 0, -22)):
            a.cyl((R - 0.01, 0, z), (R + 0.025, 0, z), 0.055, "Chrome", seg=28, bevel=0.004)
            a.cyl((R + 0.020, 0, z), (R + 0.027, 0, z), 0.040, "GlassDark", seg=28)
    with a.at((0, 0, 0), (0, 0, 0)):
        a.cyl((R - 0.03, 0, 2.02), (R + 0.030, 0, 2.02), 0.165, s_, seg=40, bevel=0.006)
        a.cyl((R + 0.030, 0, 2.02), (R + 0.045, 0, 2.02), 0.180, s_, seg=40, bevel=0.005)
        for i in range(8):
            t = i * math.pi / 4
            bolt(a, (R + 0.044, 0.155 * math.cos(t), 2.02 + 0.155 * math.sin(t)), "+x", 0.010, "Chrome")
        a.handle((R + 0.045, 0, 2.02), 0.14, "Chrome", "y", out=0.035, r=0.007)
    a.box((q + 0.085, q - 0.02, 1.25), (0.070, 0.20, 0.28), "MetalGrey", bevel=0.006)
    button(a, (q + 0.12, q - 0.07, 1.32), "PlasticGreen")
    button(a, (q + 0.12, q - 0.02, 1.32), "PlasticRed")
    estop(a, (q + 0.12, q + 0.035, 1.32), r=0.014)
    a.picture("Signs/shock", (q + 0.1206, q - 0.02, 1.20), 0.16, 0.074)
    a.picture("Signs/hazard", (q + 0.0506, -q, 0.55), 0.09, 0.09)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.hit(sx * q - 0.06, sx * q + 0.06, s * q - 0.06, s * q + 0.06, 0.0, 1.60)
    a.hit(-0.62, 0.62, -0.62, 0.62, 1.50, 3.50)
    a.hit_capsule((0, 0, 0.66), (0, 0, 1.35), 0.20)


@asset("MeatCart", (0.80, 0.70, 0.85))
def meat_cart(a):
    """200升料斗车：不锈钢斗、两侧翻斗耳、两大轮加万向轮，装满肉糜。"""
    s_ = "Steel"
    t = 0.006
    top = 0.80
    rect_loft(a, [(0, 0, 0.52, 0.48, 0.07, 0.205), (0, 0, 0.56, 0.52, 0.08, 0.23), (0, 0, 0.665, 0.620, 0.09, top - 0.03), (0, 0, 0.670, 0.625, 0.09, top - 0.012), (0, 0, 0.740, 0.695, 0.10, top - 0.010), (0, 0, 0.745, 0.700, 0.10, top), (0, 0, 0.735, 0.690, 0.10, top + 0.006), (0, 0, 0.655, 0.610, 0.085, top + 0.004), (0, 0, 0.650, 0.605, 0.085, top - 0.03), (0, 0, 0.545, 0.505, 0.07, 0.24), (0, 0, 0.50, 0.46, 0.06, 0.22)], s_, steps=7, smooth=45)
    rect_loft(a, [(0, 0, 0.615, 0.570, 0.08, 0.50), (0, 0, 0.630, 0.585, 0.08, 0.508), (0, 0, 0.630, 0.585, 0.08, 0.532), (0, 0, 0.618, 0.573, 0.08, 0.540)], s_, steps=7, caps=(False, False), smooth=45)
    a.box((0, 0, 0.190), (0.48, 0.44, 0.035), "SteelDark", bevel=0.006)
    for s in (-1, 1):                                          # 后两大轮
        a.cyl((-0.14, s * 0.245, 0.105), (-0.14, s * 0.290, 0.105), 0.105, "PlasticWhite", seg=36, bevel=0.010)
        a.cyl((-0.14, s * 0.286, 0.105), (-0.14, s * 0.296, 0.105), 0.055, "Galvanized", seg=28)
        a.cyl((-0.14, s * 0.294, 0.105), (-0.14, s * 0.304, 0.105), 0.018, "Galvanized", seg=6, smooth=20)
        a.prism([(-0.20, 0.205), (-0.08, 0.205), (-0.115, 0.085), (-0.165, 0.085)], 0.008, s_, plane="xz", offset=s * 0.236, bevel=0.002)
        a.box((0.0, s * 0.322, 0.66), (0.20, 0.030, 0.07), s_, bevel=0.005)                                                      # 翻斗耳
    a.rod((-0.14, -0.25, 0.105), (-0.14, 0.25, 0.105), 0.012, "Galvanized", seg=12)
    caster(a, 0.19, 0, 0.180, "PlasticWhite", "Galvanized", rot=18, w=0.040)
    a.tube([(-0.355, -0.20, 0.79), (-0.425, -0.20, 0.825), (-0.425, 0.20, 0.825), (-0.355, 0.20, 0.79)], 0.014, s_, seg=14, fillet=0.05)          # 推把
    mince(a, lambda x, y: 0.740 + 0.085 * max(0, 1 - (x / 0.34) ** 2) * max(0, 1 - (y / 0.32) ** 2) ** 0.8, 0.635, 0.590, corner=0.085, curls=420)
    a.picture("Goods/label", (0.331, 0.0, 0.655), 0.15, 0.10, tilt=-5)
    with a.at((0.10, 0.10, 0.83), (18, -35, 40)):               # 插着的料铲
        surf(a, lambda u, v: (0.17 * v - 0.12, 0.060 * math.sin((u - .5) * math.pi), 0.040 * (1 - math.cos((u - .5) * math.pi))), 12, 4, "Chrome", smooth=80, size=(0.15, 0.17))
        surf(a, lambda u, v: (0.17 * v - 0.12, 0.062 * math.sin((u - .5) * math.pi), 0.040 * (1 - math.cos((u - .5) * math.pi)) - 0.002), 12, 4, "Chrome", smooth=80, size=(0.15, 0.17), flip=True)
    a.hit(-0.37, 0.37, -0.345, 0.345, 0.20, 0.82)
    a.hit(-0.25, 0.23, -0.29, 0.29, 0.0, 0.20)


@asset("GarageLight", (0.40, 1.60, 0.08))
def garage_light(a):
    """地下车库吸顶灯盘(常亮，灯罩自发光，不放真光源)：白色金属灯壳 + 冷白灯罩，吊在天花板上，不挡人。
    灯罩和四周边框同厚并排镶在灯壳下面，没有叠在一起的面(叠层缩放后会闪)。"""
    a.no_hit()
    a.ground = False
    a.span(-0.20, 0.20, -0.80, 0.80, 0.03, 0.08, "MetalWhite", bevel=0.008)        # 灯壳(顶面贴天花板)
    a.span(-0.16, 0.16, -0.76, 0.76, 0.0, 0.03, "LightCool", bevel=0.004)          # 灯罩
    for (x0, x1, y0, y1) in ((-0.20, -0.16, -0.80, 0.80), (0.16, 0.20, -0.80, 0.80), (-0.16, 0.16, -0.80, -0.76), (-0.16, 0.16, 0.76, 0.80)):
        a.span(x0, x1, y0, y1, 0.0, 0.03, "MetalGrey", bevel=0.004)              # 边框
