# 屋顶设备(空调外机、冷却塔、风管、水箱、太阳能、天线)和阳台/露台家具。
# 坐标约定见flib.py：+X正面，原点底面中心。风管/管架沿Y走，首尾相接拼长。
import math

import bmesh
from mathutils import Vector, noise

import flib
from flib import asset, rounded_rect
from fam_station import bolt, louvers, rim, slope


# ------------------------------------------------------------------ 设备公用件
class coarse:
    """临时把大面切分间距调大(成百上千片小翅片不需要再切)。"""

    def __init__(self, a, cut=3.0):
        self.a, self.cut = a, cut

    def __enter__(self):
        self.old, self.a.cut = self.a.cut, self.cut

    def __exit__(self, *_):
        self.a.cut = self.old


def coil(a, x, y0, y1, z0, z1, pitch=0.014, back="Black", fin="Alu", guard="MetalWhite"):
    """朝+X的换热翅片：黑底、密竖翅片、外面一层防护格。外沿约在x。"""
    a.span(x - 0.030, x - 0.024, y0, y1, z0, z1, back, bevel=0.0)
    n = max(4, int((y1 - y0) / pitch))
    with coarse(a):
        for i in range(n):
            a.box((x - 0.016, y0 + (y1 - y0) * (i + 0.5) / n, (z0 + z1) / 2), (0.018, 0.0022, z1 - z0), fin, bevel=0.0, grain="z")
        if guard:
            m = max(2, int((z1 - z0) / 0.09))
            for i in range(m + 1):
                a.box((x - 0.002, (y0 + y1) / 2, z0 + (z1 - z0) * i / m), (0.004, y1 - y0, 0.004), guard, bevel=0.0)
            k = max(2, int((y1 - y0) / 0.14))
            for i in range(k + 1):
                a.box((x - 0.002, y0 + (y1 - y0) * i / k, (z0 + z1) / 2), (0.005, 0.005, z1 - z0), guard, bevel=0.0)


def blades(a, c, r, n, mat, hub=0.18, pitch=24, chord=0.55, flip=1):
    """轴流风扇叶(绕Z)：带扭转的叶片+轮毂。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    nr, nc = 5, 4
    for b in range(n):
        t0 = 2 * math.pi * b / n + 0.2
        for side in (0, 1):
            g = []
            for i in range(nr + 1):
                q = r * (hub + (1 - hub) * i / nr)
                w = chord * r * (0.75 + 0.45 * i / nr)
                p = math.radians(pitch * (1.5 - 0.8 * i / nr))
                row = []
                for k in range(nc + 1):
                    s = (k / nc - 0.5) * w
                    t = t0 + flip * s * math.cos(p) / q * 0.75 + 0.22 * (i / nr) ** 2
                    row.append(bm.verts.new((q * math.cos(t), q * math.sin(t), s * math.sin(p) + 0.018 * r * (1 - (2 * k / nc - 1) ** 2) - side * 0.004)))
                g.append(row)
            for i in range(nr):
                for k in range(nc):
                    v = [g[i][k], g[i + 1][k], g[i + 1][k + 1], g[i][k + 1]]
                    f = bm.faces.new(v if (side == 0) == (flip > 0) else v[::-1])
                    for l in f.loops:
                        l[uv].uv = (l.vert.co.x, l.vert.co.y)
    bm.normal_update()
    a.merge(bm, mat, 60.0, flib.Matrix.Translation(c))
    h = r * 0.16
    a.lathe([(0, -h), (r * hub, -h), (r * (hub + 0.02), 0), (r * hub, h * 0.6), (r * hub * 0.6, h), (0, h * 1.1)], mat, seg=24, center=c, smooth=50)


def ring_guard(a, c, r, n=7, spokes=12, mat="MetalBlack", wire=0.003, dome=0.02):
    """风口护网：同心圈+辐条，中心略鼓。"""
    x, y, z = c
    with coarse(a):
        for i in range(1, n + 1):
            q = r * i / n
            zz = z + dome * (1 - (i / n) ** 2)
            m = 40 if i > n // 2 else 24
            a.tube([(x + q * math.cos(2 * math.pi * k / m), y + q * math.sin(2 * math.pi * k / m), zz) for k in range(m)], wire, mat, seg=5, closed=True)
        for k in range(spokes):
            t = 2 * math.pi * k / spokes
            a.tube([(x + q * r * math.cos(t), y + q * r * math.sin(t), z + dome * (1 - q * q) + wire) for q in (0.08, 0.4, 0.7, 1.0)], wire * 1.2, mat, seg=5)
    a.cyl((x, y, z + dome - 0.002), (x, y, z + dome + 0.008), r * 0.13, mat, seg=20)


def top_fan(a, x, y, z, r, h, case="MetalWhite", blade="PlasticGrey", n=5, guard="MetalDark"):
    """顶出风口：喇叭形风圈+黑井+风叶+护网。风圈从z到z+h。"""
    a.lathe([(r + 0.030, 0), (r + 0.016, 0.02), (r + 0.010, h * 0.8), (r + 0.020, h - 0.004), (r + 0.016, h), (r + 0.004, h - 0.004), (r, h * 0.7), (r, 0.004)], case, seg=48, center=(x, y, z), smooth=50)
    a.cyl((x, y, z + 0.001), (x, y, z + 0.006), r + 0.002, "Black", seg=40)
    blades(a, (x, y, z + h * 0.55), r * 0.95, n, blade)
    ring_guard(a, (x, y, z + h - 0.014), r + 0.002, mat=guard)


def latch(a, p, normal="+x", vertical=True):
    """检修门压把锁。"""
    n = flib.dirvec(normal)
    side = Vector((0, 0, 1)) if vertical else Vector((-n.y, n.x, 0))
    c = Vector(p)
    s = [0.0, 0.0, 0.0]
    for i in range(3):
        s[i] = 0.010 if abs(n[i]) > 0.5 else (0.075 if abs(side[i]) > 0.5 else 0.028)
    a.box(c + n * 0.004, s, "MetalBlack", bevel=0.004)
    for i in range(3):
        s[i] = 0.010 if abs(n[i]) > 0.5 else (0.045 if abs(side[i]) > 0.5 else 0.014)
    a.box(c + n * 0.010 + side * 0.008, s, "Steel", bevel=0.003)


def ladder(a, x, y, z0, z1, w=0.36, mat="Galvanized", out=0.0, step=0.28, normal=(1, 0)):
    """直爬梯：两根扁柱+横档，平面法线normal(±x或±y)。"""
    nx, ny = normal
    for s in (-1, 1):
        p = (x - ny * s * w / 2, y + nx * s * w / 2)
        a.box((p[0], p[1], (z0 + z1) / 2), (0.012 + 0.028 * abs(nx), 0.012 + 0.028 * abs(ny), z1 - z0), mat, bevel=0.002, grain="z")
    n = int((z1 - z0) / step)
    for i in range(n):
        z = z0 + step * (i + 0.7)
        a.rod((x + ny * w / 2, y - nx * w / 2, z), (x - ny * w / 2, y + nx * w / 2, z), 0.011, mat, seg=10)


# ------------------------------------------------------------------ 空调
@asset("VrfUnit_A", (0.78, 1.25, 1.72), w=1.25, fans=2)
@asset("VrfUnit_B", (0.78, 0.93, 1.72), w=0.93, fans=1)
def vrf(a, w, fans):
    """多联机外机：顶出风，三面翅片，正面检修板。"""
    d = 0.765
    hx, hy = d / 2, w / 2
    x0, x1 = -hx, hx - 0.012
    for y in (-hy + 0.16, hy - 0.16):                           # 减振垫+槽钢脚
        for x in (-0.29, 0.29):
            a.box((x, y, 0.015), (0.12, 0.12, 0.03), "Rubber", bevel=0.004)
        a.box((0, y, 0.055), (d, 0.075, 0.05), "Galvanized", bevel=0.004)
    a.span(x0, x1, -hy, hy, 0.08, 0.145, "MetalGrey", bevel=0.005)
    zt = 1.52
    post = 0.055
    for sx, sy in ((-1, -1), (-1, 1), (1, -1), (1, 1)):         # 四角立柱
        xx = x0 + post / 2 if sx < 0 else x1 - post / 2
        a.box((xx, sy * (hy - post / 2), (0.145 + zt - 0.052) / 2), (post, post, zt - 0.052 - 0.145), "MetalWhite", bevel=0.006, seg=3, grain="z")
    a.span(x0, x1, -hy, hy, zt - 0.05, zt + 0.02, "MetalWhite", bevel=0.008, seg=3, grain="y")
    a.span(x0 + 0.05, x1 - 0.05, -hy + 0.05, hy - 0.05, 0.145, zt - 0.05, "Black", bevel=0.0)
    zc = 0.15
    for yaw, half, span in ((180, -x0, hy - post), (90, hy, hx - post - 0.006), (-90, hy, hx - post - 0.006)):
        with a.at(rot=(0, 0, yaw)):
            coil(a, half - 0.006, -span, span, zc, zt - 0.052)
            for z in (0.58, 1.02):                              # 中横撑
                a.span(half - 0.008, half - 0.001, -span, span, z - 0.014, z + 0.014, "MetalWhite", bevel=0.002)
    # 正面：上翅片下两块检修板
    zp = 0.86
    coil(a, x1 - 0.006, -hy + post, hy - post, zp + 0.015, zt - 0.052)
    n = 2 if fans == 2 else 1
    for i in range(n):
        ya, yb = -hy + 0.012 + i * (w - 0.024) / n, -hy + 0.012 + (i + 1) * (w - 0.024) / n
        a.span(x1 - 0.02, x1 + 0.006, ya + 0.002, yb - 0.002, 0.152, zp, "MetalWhite", bevel=0.005, seg=3, grain="z")
        for z in (0.19, zp - 0.04):
            for y in (ya + 0.04, yb - 0.04):
                bolt(a, (x1 + 0.006, y, z), "+x", 0.007, "Steel")
        a.box((x1 + 0.007, (ya + yb) / 2, zp - 0.07), (0.004, 0.15, 0.035), "PlasticDark", bevel=0.0015)                       # 提手窝
    a.picture("Signs/shock", (x1 + 0.0075, -hy + 0.16, 0.64), 0.145, 0.07, thick=0.001)
    a.picture("Goods/label", (x1 + 0.0075, hy - 0.17, 0.62), 0.14, 0.093, thick=0.001)
    a.span(x1 + 0.005, x1 + 0.008, -hy + 0.02, hy - 0.02, 0.735, 0.747, "MetalBlue", bevel=0.001)
    # 冷媒管和电缆从正面右下出
    for i, (r, m) in enumerate(((0.024, "Rubber"), (0.015, "Rubber"), (0.011, "PlasticGrey"))):
        y = hy - 0.11 - i * 0.065
        a.cyl((x1 + 0.002, y, 0.28), (x1 + 0.010, y, 0.28), r + 0.010, "MetalDark", seg=20)
        a.tube([(x1 - 0.005, y, 0.28), (hx - 0.016, y, 0.275), (hx - 0.016, y, 0.20), (hx - 0.016, y, 0.0)], r * 0.62, m, seg=12, fillet=0.02)
    # 顶：风圈
    a.span(x0 + 0.01, x1 - 0.01, -hy + 0.01, hy - 0.01, zt + 0.018, zt + 0.032, "MetalGrey", bevel=0.004)
    r = 0.262 if fans == 2 else 0.325
    for i in range(fans):
        y = (i - (fans - 1) / 2) * (w / 2 - 0.01)
        top_fan(a, -0.006, y, zt + 0.03, r, 0.155)
    a.hit(-hx, hx, -hy, hy, 0.0, 1.56)
    for i in range(fans):
        y = (i - (fans - 1) / 2) * (w / 2 - 0.01)
        a.hit(-r, r, y - r, y + r, 1.56, 1.70)


@asset("ChillerBig", (2.20, 4.50, 2.30))
def chiller(a):
    """屋顶整体式机组：-Y端新风/过滤段，中段检修门，+Y段冷凝翅片+六台顶风机，正面电控箱。"""
    a.cut = 0.5
    X, Y = 1.04, 2.25
    for s in (-1, 1):                                           # 底座型钢+木垫
        a.span(*sorted((s * (X - 0.10), s * X)), -Y, Y, 0.06, 0.085, "MetalDark", bevel=0.002)
        a.span(*sorted((s * (X - 0.055), s * (X - 0.045))), -Y, Y, 0.085, 0.215, "MetalDark", bevel=0.001)
        a.span(*sorted((s * (X - 0.10), s * X)), -Y, Y, 0.215, 0.24, "MetalDark", bevel=0.002)
        for i in range(5):
            a.box((s * (X - 0.05), -2.0 + i, 0.03), (0.20, 0.16, 0.06), "Rubber", bevel=0.005)
    for i in range(6):
        a.box((0, -2.1 + i * 0.84, 0.15), (2 * X - 0.1, 0.06, 0.12), "MetalDark", bevel=0.003)
    z0, z1 = 0.24, 1.95
    yf = -0.35                                                  # 冷凝段从这往+Y
    a.span(-X + 0.03, X - 0.03, -Y + 0.02, yf, z0, z1 - 0.03, "MetalCream", bevel=0.008)
    a.span(-X + 0.06, X - 0.06, yf, Y - 0.06, z0, z1 - 0.06, "Black", bevel=0.0)
    with coarse(a, 0.11):                                       # 顶板切细，遮蔽才不会拉出大块黑斑
        a.span(-X, X, -Y, Y, z1 - 0.05, z1, "MetalCream", bevel=0.010, seg=1, grain="y")
    a.span(-X - 0.012, X + 0.012, -Y, Y, z1 - 0.058, z1 - 0.044, "MetalGrey", bevel=0.003)             # 滴水边
    for s in (-1, 1):
        with a.at(rot=(0, 0, 0 if s > 0 else 180)):
            f = X - 0.03
            # 冷凝段：立柱+翅片(朝向翻转后Y也翻，所以用s算范围)
            c0, c1 = sorted((s * yf, s * (Y - 0.01)))
            for k in range(4):
                y = c0 + 0.035 + (c1 - c0 - 0.07) * k / 3
                a.box((X - 0.035, y, (z0 + z1) / 2 - 0.02), (0.07, 0.07, z1 - z0 - 0.05), "MetalCream", bevel=0.006, grain="z")
            for k in range(3):
                ya, yb = c0 + 0.07 + (c1 - c0 - 0.07) * k / 3, c0 + (c1 - c0 - 0.07) * (k + 1) / 3
                if s > 0 and k == 2:                            # 正面最右一格装电控箱
                    continue
                coil(a, X - 0.02, ya, yb, z0 + 0.06, z1 - 0.07, pitch=0.020, guard="MetalGrey")
                a.span(X - 0.03, X - 0.010, ya, yb, 1.05, 1.09, "MetalCream", bevel=0.003)
            a.span(X - 0.06, X, c0, c1, z0, z0 + 0.06, "MetalCream", bevel=0.006)
            # 风机/过滤段检修门
            d0, d1 = sorted((s * (-Y + 0.03), s * yf))
            for k in range(3):
                ya, yb = d0 + (d1 - d0) * k / 3 + 0.008, d0 + (d1 - d0) * (k + 1) / 3 - 0.008
                filt = (k == 0) if s > 0 else (k == 2)
                a.span(f, f + 0.028, ya, yb, z0 + 0.02, z1 - 0.075, "MetalCream", bevel=0.007, seg=3, grain="z")
                if filt:                                        # 过滤段：抽插滤网
                    rim(a, f + 0.02, f + 0.036, ya + 0.04, yb - 0.04, z0 + 0.20, z1 - 0.25, 0.035, "Alu")
                    louvers(a, f + 0.038, ya + 0.075, yb - 0.075, z0 + 0.235, z1 - 0.285, 22, "MetalGrey", depth=0.018, ang=38, t=0.003)
                else:
                    rim(a, f + 0.0275, f + 0.0295, ya + 0.05, yb - 0.05, z0 + 0.08, z1 - 0.14, 0.006, "MetalGrey", bevel=0.0005)
                    latch(a, (f + 0.028, yb - 0.05, 0.75))
                    latch(a, (f + 0.028, yb - 0.05, 1.45))
                    a.handle((f + 0.028, yb - 0.10, 1.10), 0.20, "MetalBlack", "z", out=0.035, r=0.008)
                    for z in (0.50, 1.65):                      # 合页
                        a.cyl((f + 0.030, ya + 0.004, z - 0.05), (f + 0.030, ya + 0.004, z + 0.05), 0.010, "Steel", seg=12)
            if s < 0:
                a.picture("Goods/label", (f + 0.0295, (d0 + d1) / 2, 1.62), 0.20, 0.133, thick=0.001)
    # 电控箱
    e0, e1 = 1.46, 2.16
    a.span(X - 0.10, X + 0.045, e0, e1, z0 + 0.08, z1 - 0.10, "MetalGrey", bevel=0.008, seg=3, grain="z")
    a.span(X + 0.04, X + 0.058, e0 + 0.02, e1 - 0.02, z0 + 0.10, z1 - 0.12, "MetalGrey", bevel=0.005, grain="z")
    a.picture("Signs/shock", (X + 0.0595, 1.66, 1.55), 0.26, 0.125, thick=0.001)
    a.picture("Signs/panel", (X + 0.0595, 1.81, 1.24), 0.42, 0.222, thick=0.001)
    a.picture("Screens/hmi", (X + 0.0600, 1.96, 1.55), 0.20, 0.12, thick=0.002, back="PlasticBlack")
    a.box((X + 0.066, 2.02, 0.95), (0.016, 0.09, 0.09), "MetalYellow", bevel=0.003)                     # 隔离开关
    a.box((X + 0.078, 2.02, 0.95), (0.014, 0.022, 0.075), "PlasticRed", bevel=0.004)
    latch(a, (X + 0.058, 1.53, 0.70))
    for i in range(3):
        a.tube([(X + 0.01, 1.60 + i * 0.07, z0 + 0.09), (X + 0.01, 1.60 + i * 0.07, 0.05), (X + 0.01, 1.60 + i * 0.07, 0.0)], 0.016, "PlasticGrey", seg=12)
    # -Y端：斜顶新风罩+防虫网
    with a.at(rot=(0, 0, -90)):
        f = Y - 0.02
        louvers(a, f + 0.004, -0.75, 0.75, 0.62, 1.62, 14, "MetalCream", depth=0.018, ang=40, t=0.004)
        rim(a, f - 0.01, f + 0.020, -0.79, 0.79, 0.58, 1.66, 0.045, "MetalCream")
    with a.at(rot=(0, 0, 90)):
        for k in range(2):
            a.span(Y - 0.06, Y - 0.005, -X + 0.02 + k * X, X * k - 0.01 * (1 - 2 * k), z0 + 0.03, z1 - 0.08, "MetalCream", bevel=0.006, grain="z")
            latch(a, (Y - 0.005, (-0.09 if k == 0 else 0.09), 1.1))
    # 顶上六台风机、新风段盖板加强筋、吊耳
    for i in range(3):
        for s in (-1, 1):
            top_fan(a, s * 0.50, 0.12 + i * 0.83, z1 - 0.002, 0.355, 0.35, case="MetalGrey", blade="PlasticDark", n=6)
    for i in range(4):
        a.box((0, -2.02 + i * 0.44, z1 + 0.008), (2 * X - 0.12, 0.05, 0.018), "MetalCream", bevel=0.005)
    a.cyl((0.45, -1.35, z1), (0.45, -1.35, z1 + 0.20), 0.13, "Galvanized", seg=32)                        # 排风短管+帽
    a.lathe([(0.20, 0.17), (0.205, 0.20), (0.12, 0.27), (0, 0.29)], "Galvanized", seg=32, center=(0.45, -1.35, z1), smooth=40)
    a.lathe([(0, 0.18), (0.198, 0.172)], "Galvanized", seg=32, center=(0.45, -1.35, z1), smooth=40)
    for sx in (-1, 1):
        for y in (-2.15, 2.15):
            a.tube([(sx * 0.94, y - 0.05, z1 - 0.005), (sx * 0.94, y - 0.04, z1 + 0.06), (sx * 0.94, y + 0.04, z1 + 0.06), (sx * 0.94, y + 0.05, z1 - 0.005)], 0.010, "Galvanized", seg=10, fillet=0.03)
    # 水管接口(背面)
    for i, y in enumerate((-0.75, -1.15)):
        a.tube([(-X + 0.02, y, 0.55), (-X - 0.018, y, 0.55)], 0.055, "Alu", seg=20)
        a.cyl((-X - 0.020, y, 0.55), (-X - 0.035, y, 0.55), 0.085, "MetalDark", seg=28)
    a.hit(-1.06, 1.06, -2.25, 2.25, 0.0, 1.95)
    a.hit(-0.88, 0.88, -0.25, 2.15, 1.95, 2.28)


@asset("CoolingTower", (2.40, 2.40, 2.90))
def cooling_tower(a):
    """方形玻璃钢冷却塔：集水盘、四面进风百叶、筒体加劲肋、顶部风筒。"""
    a.cut = 0.4
    B = 1.12
    for sx in (-1, 1):                                          # 型钢支腿
        for sy in (-1, 1):
            a.box((sx * 0.98, sy * 0.98, 0.012), (0.24, 0.24, 0.024), "Galvanized", bevel=0.003)
            a.box((sx * 0.98, sy * 0.98, 0.15), (0.11, 0.11, 0.26), "Galvanized", bevel=0.004, grain="z")
            for k in (-1, 1):
                bolt(a, (sx * 0.98 + k * 0.09, sy * 0.98 + k * 0.09, 0.024), "+z", 0.012, "Steel", 0.010)
    for s in (-1, 1):
        a.box((0, s * 0.98, 0.25), (2.10, 0.10, 0.06), "Galvanized", bevel=0.004)
        a.box((s * 0.98, 0, 0.25), (0.10, 2.10, 0.06), "Galvanized", bevel=0.004)

    def frustum(h0, h1, r0, r1, mat, z0, z1, rr=0.10, r_1=None):   # 圆角方台(外壳)
        steps = 5
        A, C = rounded_rect(2 * h0, 2 * h0, rr, steps), rounded_rect(2 * h1, 2 * h1, r_1 or rr, steps)
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        n, m = len(A), max(1, int((z1 - z0) / 0.3))
        rows = [[bm.verts.new((A[i][0] + (C[i][0] - A[i][0]) * k / m, A[i][1] + (C[i][1] - A[i][1]) * k / m, z0 + (z1 - z0) * k / m)) for i in range(n)] for k in range(m + 1)]
        for k in range(m):
            for i in range(n):
                j = (i + 1) % n
                f = bm.faces.new([rows[k][i], rows[k][j], rows[k + 1][j], rows[k + 1][i]])
                for l in f.loops:
                    c = l.vert.co
                    l[uv].uv = ((c.y if abs(f.calc_center_median().x) > abs(f.calc_center_median().y) else c.x), c.z)
        bm.normal_update()
        a.merge(bm, mat, 40.0)
    frustum(B - 0.10, B, 0, 0, "MetalBlue", 0.28, 0.40)          # 集水盘
    frustum(B, B, 0, 0, "MetalBlue", 0.40, 0.64)
    a.prism(rounded_rect(2 * B + 0.06, 2 * B + 0.06, 0.12), 0.035, "MetalBlue", plane="xy", offset=0.645, bevel=0.010, seg=3, smooth=60)
    a.prism(rounded_rect(2 * B - 0.12, 2 * B - 0.12, 0.08), 0.70, "Black", plane="xy", offset=1.0, bevel=0.0)
    for yaw in (0, 90, 180, 270):                               # 进风百叶
        with a.at(rot=(0, 0, yaw)):
            for sy in (-1, 0, 1):
                a.box((B - 0.035, sy * (B - 0.05), 1.0), (0.07, 0.09, 0.70), "MetalWhite", bevel=0.006, grain="z")
            for half in (-1, 1):
                for i in range(8):
                    a.box((B - 0.045, half * (B - 0.05) / 2, 0.70 + i * 0.085), (0.095, B - 0.13, 0.006), "MetalBlue", bevel=0.002, rot=(0, 42, 0), grain="y")
            for half in (-1, 1):                                # 筒体竖向加劲肋+法兰螺栓
                for k in (0.22, 0.60):
                    with slope(a, (B + 0.004, 1.40), (B - 0.046, 2.26), half * k):
                        a.box((0, 0, 0), (0.030, 0.075, 0.84), "MetalWhite", bevel=0.010, seg=3, grain="z")
            for i in range(9):
                bolt(a, (B + 0.026, -0.96 + i * 0.24, 1.355), "+x", 0.009, "Steel", 0.006)
            for i in range(9):
                bolt(a, (B + 0.028, -0.96 + i * 0.24, 0.645), "+x", 0.009, "Steel", 0.006)
    a.prism(rounded_rect(2 * B + 0.055, 2 * B + 0.055, 0.12), 0.05, "MetalWhite", plane="xy", offset=1.355, bevel=0.010, seg=3, smooth=60)
    frustum(B + 0.005, B - 0.05, 0, 0, "MetalWhite", 1.37, 2.29)
    a.prism(rounded_rect(2 * B - 0.05, 2 * B - 0.05, 0.12), 0.045, "MetalWhite", plane="xy", offset=2.30, bevel=0.012, seg=3, smooth=60)
    frustum(B - 0.05, 0.80, 0, 0, "MetalWhite", 2.32, 2.50, 0.10, 0.795)
    a.lathe([(0.80, 2.48), (0.78, 2.56), (0.775, 2.70), (0.80, 2.86), (0.825, 2.88), (0.825, 2.90), (0.79, 2.895), (0.755, 2.70), (0.76, 2.50)], "MetalWhite", seg=64, smooth=40)
    a.lathe([(0.783, 2.655), (0.795, 2.665), (0.795, 2.685), (0.781, 2.695)], "MetalBlue", seg=64, smooth=40)
    a.cyl((0, 0, 2.48), (0, 0, 2.49), 0.765, "Black", seg=48)
    blades(a, (0, 0, 2.66), 0.73, 6, "Alu", hub=0.16, chord=0.42)
    a.cyl((0, 0, 2.70), (0, 0, 2.84), 0.12, "MetalBlue", seg=28, bevel=0.01)                             # 电机+支架
    for i in range(12):
        t = i * math.pi / 6
        a.box((0.125 * math.cos(t), 0.125 * math.sin(t), 2.77), (0.016, 0.005, 0.11), "MetalBlue", bevel=0.001, rot=(0, 0, math.degrees(t)))
    for y in (-0.10, 0.10):
        a.box((0, y, 2.715), (1.52, 0.05, 0.03), "Galvanized", bevel=0.003)
    ring_guard(a, (0, 0, 2.875), 0.79, n=9, spokes=12, mat="Galvanized", wire=0.004, dome=0.0)
    # 爬梯(+X面)、检修门、进出水管
    ladder(a, 1.185, 0.70, 0.02, 2.62, 0.38)
    for z in (0.64, 1.36, 2.26):
        for s in (-1, 1):
            a.box((1.153, 0.70 + s * 0.19, z), (0.07, 0.018, 0.04), "Galvanized", bevel=0.002)
    with slope(a, (B + 0.004, 1.40), (B - 0.046, 2.26), 0.0):
        a.box((0.006, 0.0, -0.10), (0.016, 0.34, 0.50), "MetalBlue", bevel=0.005)
        a.box((0.018, 0.12, -0.10), (0.012, 0.05, 0.08), "Steel", bevel=0.004)
        a.picture("Signs/shock", (0.0148, 0.0, 0.30), 0.22, 0.105, thick=0.001)
    for y, z, r in ((-0.62, 0.46, 0.085), (-0.30, 0.46, 0.085)):
        a.cyl((B - 0.02, y, z), (B + 0.05, y, z), r, "MetalBlue", seg=28)
        a.cyl((B + 0.05, y, z), (B + 0.066, y, z), r + 0.04, "MetalDark", seg=32)
        for k in range(8):
            t = k * math.pi / 4
            bolt(a, (B + 0.066, y + (r + 0.022) * math.cos(t), z + (r + 0.022) * math.sin(t)), "+x", 0.010, "Steel", 0.009)
    a.tube([(-B + 0.01, -0.4, 0.34), (-1.165, -0.4, 0.34), (-1.165, -0.4, 0.0)], 0.030, "Galvanized", seg=14, fillet=0.02)            # 溢流管
    a.tube([(-B + 0.02, 0.5, 2.05), (-1.15, 0.5, 2.03), (-1.15, 0.5, 0.0)], 0.05, "Galvanized", seg=18, fillet=0.04)
    for z in (0.7, 1.4):
        a.box((-1.135, 0.5, z), (0.07, 0.14, 0.03), "Galvanized", bevel=0.003)
    a.hit(-1.12, 1.12, -1.12, 1.12, 0.0, 2.32)
    a.hit(-0.80, 0.80, -0.80, 0.80, 2.32, 2.90)
    a.hit(1.12, 1.20, 0.50, 0.90, 0.0, 2.62)


# ------------------------------------------------------------------ 风管：截面0.60x0.50，中心高0.71
DW, DH, DZ = 0.60, 0.50, 0.71


def duct_flange(a, y, t=0.018, bolts=True, axis="y"):
    """矩形法兰(垂直于Y)，y是外侧面，t带符号往里长。"""
    w, h, f = DW / 2 + 0.030, DH / 2 + 0.030, 0.034
    lo, hi = sorted((y, y + t))
    for p in ((-w, -w + f, DZ - h, DZ + h), (w - f, w, DZ - h, DZ + h), (-w + f, w - f, DZ - h, DZ - h + f), (-w + f, w - f, DZ + h - f, DZ + h)):
        a.span(p[0], p[1], lo, hi, p[2], p[3], "Galvanized", bevel=0.002)
    if bolts:
        n = "+y" if t < 0 else "-y"
        yy = lo if t < 0 else hi
        for sx in (-1, 1):
            for sz in (-1, 1):
                bolt(a, (sx * (w - 0.015), yy, DZ + sz * (h - 0.015)), "-y" if t < 0 else "+y", 0.009, "Steel", 0.008)
            bolt(a, (sx * (w - 0.015), yy, DZ), "-y" if t < 0 else "+y", 0.007, "Steel", 0.007)
            bolt(a, (sx * 0.14, yy, DZ + h - 0.014), "-y" if t < 0 else "+y", 0.007, "Steel", 0.007)


def duct_stand(a, y, along="y"):
    """风管支架：两柱一横担+混凝土脚。"""
    for s in (-1, 1):
        a.box((s * 0.305, y, 0.035), (0.14, 0.20, 0.07), "Concrete", bevel=0.008)
        a.box((s * 0.335, y, 0.50), (0.041, 0.041, 0.90), "Galvanized", bevel=0.002, grain="z")
        a.box((s * 0.335, y, 0.074), (0.08, 0.10, 0.008), "Galvanized", bevel=0.002)
        for i in range(9):
            a.box((s * 0.356, y, 0.16 + i * 0.09), (0.002, 0.012, 0.035), "Black", bevel=0.0)
    a.box((0, y, DZ - DH / 2 - 0.022), (0.75, 0.037, 0.041), "Galvanized", bevel=0.002)
    a.box((0, y, DZ + DH / 2 + 0.012), (0.70, 0.035, 0.020), "Galvanized", bevel=0.002)


@asset("DuctStraight", (0.75, 2.00, 1.00))
def duct_straight(a):
    for s in (-1, 1):                                           # 两节，中间法兰
        y0, y1 = sorted((s * 0.018, s * 0.982))
        a.span(-DW / 2, DW / 2, y0, y1, DZ - DH / 2, DZ + DH / 2, "Galvanized", bevel=0.004, grain="y")
        duct_flange(a, s * 1.0, -s * 0.018)
        duct_flange(a, s * 0.0005, s * 0.018)
        for k in (0.26, 0.50, 0.74):                            # 压筋
            a.box((0, s * k, DZ), (DW + 0.014, 0.022, DH + 0.014), "Galvanized", bevel=0.006, seg=3)
        a.box((0, s * 0.991, DZ), (DW - 0.05, 0.004, DH - 0.05), "Black", bevel=0.0)
        duct_stand(a, s * 0.62)
    a.box((DW / 2 + 0.006, 0.37, DZ + 0.02), (0.012, 0.16, 0.22), "Alu", bevel=0.003)                    # 检修口
    for z in (-0.06, 0.10):
        latch(a, (DW / 2 + 0.011, 0.37, DZ + z), "+x", vertical=False)
    a.box((0, -0.38, 0.99), (0.10, 0.16, 0.018), "Galvanized", bevel=0.003)
    a.hit(-0.33, 0.33, -1.0, 1.0, 0.43, 1.0)
    for s in (-1, 1):
        a.hit(-0.375, 0.375, s * 0.62 - 0.08, s * 0.62 + 0.08, 0.0, 0.43)


@asset("DuctElbow", (1.40, 1.40, 1.00))
def duct_elbow(a):
    """开口一在-Y面(x=0)，一在+X面(y=0)，截面和高度同DuctStraight。转弯圆心(0.70,-0.70)。"""
    c = 0.70
    n = 20
    arc = [(c - c * math.cos(math.pi / 2 * i / n), -c + c * math.sin(math.pi / 2 * i / n), DZ) for i in range(n + 1)]
    path = [(0, -0.690, DZ), (0, -0.640, DZ)] + arc[2:-2] + [(0.640, 0, DZ), (0.690, 0, DZ)]
    a.tube(path, None, "Galvanized", flat=(DW, DH))
    for t in (22.5, 45, 67.5):                                  # 分节咬口
        q = math.radians(t)
        with a.at((c - c * math.cos(q), -c + c * math.sin(q), DZ), (0, 0, -t)):
            a.box((0, 0, 0), (DW + 0.016, 0.022, DH + 0.016), "Galvanized", bevel=0.006, seg=3)
    duct_flange(a, -0.70, 0.018)
    with a.at(rot=(0, 0, 90)):
        duct_flange(a, -0.70, 0.018)
    a.box((0, -0.694, DZ), (DW - 0.05, 0.004, DH - 0.05), "Black", bevel=0.0)
    a.box((0.694, 0, DZ), (0.004, DW - 0.05, DH - 0.05), "Black", bevel=0.0)
    # 落地支架(1.4见方)：两根纵梁+横担+立柱
    for s in (-1, 1):
        a.box((s * 0.60, 0, 0.115), (0.08, 1.40, 0.05), "Galvanized", bevel=0.003)
        a.box((0, s * 0.42, 0.165), (1.40, 0.06, 0.05), "Galvanized", bevel=0.003)
        for k in (-1, 1):
            a.box((s * 0.60, k * 0.60, 0.045), (0.20, 0.20, 0.09), "Concrete", bevel=0.010)
            bolt(a, (s * 0.60, k * 0.60, 0.14), "+z", 0.014, "Steel", 0.010)
    for x, y in ((-0.22, -0.42), (0.22, -0.42), (-0.10, 0.10), (0.42, 0.22), (0.42, -0.20)):
        if y == 0.10 or y == 0.22:                              # 不在横担上的柱子加一段短梁(x=0.42两根共用)
            a.box((x, 0, 0.165), (0.06, 0.80, 0.05), "Galvanized", bevel=0.003)
        a.box((x, y, 0.32), (0.041, 0.041, 0.28), "Galvanized", bevel=0.002, grain="z")
        a.box((x, y, 0.453), (0.12, 0.12, 0.010), "Galvanized", bevel=0.002)
    a.tube([(-0.60, 0.42, 0.18), (-0.60, 0.42, 0.62), (-0.60, 0.42, 0.74)], 0.014, "Galvanized", seg=12)      # 旁边的接线盒
    a.box((-0.60, 0.42, 0.80), (0.10, 0.18, 0.20), "MetalGrey", bevel=0.006)
    a.picture("Signs/shock", (-0.5485, 0.42, 0.82), 0.12, 0.057)
    a.tube([(-0.60, 0.36, 0.71), (-0.56, 0.30, 0.62), (-0.30, 0.10, 0.60), (-0.18, -0.02, 0.62)], 0.010, "PlasticGrey", seg=8, fillet=0.08)
    for t in (15, 45, 75):
        q = math.radians(t)
        with a.at((c - c * math.cos(q), -c + c * math.sin(q), 0), (0, 0, -t)):
            a.hit(-DW / 2 - 0.02, DW / 2 + 0.02, -0.22, 0.22, 0.44, 0.98)
    a.hit(-0.70, 0.70, -0.70, 0.70, 0.0, 0.19)


@asset("DuctOutlet", (0.95, 1.10, 1.60))
def duct_outlet(a):
    """接在风管末端(-Y面)的出口：弯头朝上，立管，防雨罩+防虫网。"""
    yv = 0.085
    n = 10                                                      # 弯头：圆心(-0.30, 1.085)
    cy, cz = -0.28, DZ + 0.365
    arc = [(0, cy + 0.365 * math.sin(math.pi / 2 * i / n), cz - 0.365 * math.cos(math.pi / 2 * i / n)) for i in range(n + 1)]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    path = [(-0.54, DZ, 0.0)] + [(p[1], p[2], math.pi / 2 * i / n) for i, p in enumerate(arc)] + [(yv, 1.225, math.pi / 2)]
    rows = []
    L = 0.0
    for i, (y, z, t) in enumerate(path):
        if i:
            L += math.hypot(y - path[i - 1][0], z - path[i - 1][1])
        ny, nz = -math.sin(t), math.cos(t)
        rows.append((L, [bm.verts.new((sx * DW / 2, y + ny * s * DH / 2, z + nz * s * DH / 2)) for sx, s in ((-1, -1), (1, -1), (1, 1), (-1, 1))]))
    for (l0, A), (l1, B) in zip(rows, rows[1:]):
        for k in range(4):
            j = (k + 1) % 4
            f = bm.faces.new([A[k], A[j], B[j], B[k]])
            w = DW if k % 2 == 0 else DH
            for l, c in zip(f.loops, ((0, l0), (w, l0), (w, l1), (0, l1))):
                l[uv].uv = (c[1], c[0])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, "Galvanized", 35.0)
    duct_flange(a, -0.55, 0.018)
    a.box((0, -0.543, DZ), (DW - 0.05, 0.004, DH - 0.05), "Black", bevel=0.0)
    for z in (1.08,):
        a.box((0, yv, z), (DW + 0.05, DH + 0.05, 0.030), "Galvanized", bevel=0.004)
        a.box((0, yv, z + 0.10), (DW + 0.014, DH + 0.014, 0.022), "Galvanized", bevel=0.006, seg=3)
    # 防虫网段+四坡雨罩
    a.box((0, yv, 1.315), (DW - 0.03, DH - 0.03, 0.20), "GrilleDark", bevel=0.002)
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.box((sx * (DW / 2 - 0.015), yv + sy * (DH / 2 - 0.015), 1.31), (0.03, 0.03, 0.24), "Galvanized", bevel=0.002, grain="z")
    hx, hy = 0.475, 0.465
    bm = bmesh.new()
    prof = [(1.0, 1.375), (1.0, 1.43), (0.45, 1.59), (0.0, 1.60)]
    rows = [[bm.verts.new((sx * hx * k, yv + sy * hy * k, z)) for sx, sy in ((-1, -1), (1, -1), (1, 1), (-1, 1))] if k else [bm.verts.new((0, yv, z))] for k, z in prof]
    for A, B in zip(rows, rows[1:]):
        for k in range(4):
            j = (k + 1) % 4
            bm.faces.new([A[k], A[j], B[j], B[k]] if len(B) > 1 else [A[k], A[j], B[0]])
    inner = [bm.verts.new((v.co.x * 0.985, yv + (v.co.y - yv) * 0.985, 1.375)) for v in rows[0]]
    top = [bm.verts.new((v.co.x * 0.4, yv + (v.co.y - yv) * 0.4, 1.56)) for v in rows[0]]
    for A, B in ((inner, rows[0]), (top, inner)):
        for k in range(4):
            j = (k + 1) % 4
            bm.faces.new([A[k], A[j], B[j], B[k]])
    bm.faces.new(top[::-1])
    bm.normal_update()
    a.box_uv(bm, "x")
    a.merge(bm, "Galvanized", 25.0)
    rim_pts = ((-hx, yv - hy), (hx, yv - hy), (hx, yv + hy), (-hx, yv + hy))
    for (p, q) in zip(rim_pts, rim_pts[1:] + rim_pts[:1]):
        a.tube([(p[0], p[1], 1.378), (q[0], q[1], 1.378)], 0.006, "Galvanized", seg=8)
    # 支架：竖管下一副
    for s in (-1, 1):
        a.box((s * 0.36, yv + 0.06, 0.035), (0.16, 0.22, 0.07), "Concrete", bevel=0.008)
        a.box((s * 0.345, yv + 0.06, 0.60), (0.041, 0.041, 1.06), "Galvanized", bevel=0.002, grain="z")
        a.box((s * 0.325, yv + 0.06, 1.05), (0.05, 0.06, 0.05), "Galvanized", bevel=0.002)
    a.box((0, yv - 0.02, 0.435), (0.71, 0.041, 0.041), "Galvanized", bevel=0.002)
    a.hit(-0.33, 0.33, -0.55, 0.36, 0.44, 1.0)
    a.hit(-0.33, 0.33, yv - 0.28, yv + 0.28, 1.0, 1.38)
    a.hit(-0.47, 0.47, yv - 0.46, yv + 0.46, 1.38, 1.56)
    for s in (-1, 1):
        a.hit(s * 0.36 - 0.08, s * 0.36 + 0.08, yv - 0.05, yv + 0.17, 0.0, 0.46)


@asset("ExhaustFan", (0.90, 0.90, 0.95))
def exhaust_fan(a):
    """蘑菇顶屋面排风机：泛水底座、旋压铝罩、护网、电机帽。"""
    a.box((0, 0, 0.006), (0.90, 0.90, 0.012), "Rubber", bevel=0.004)
    a.box((0, 0, 0.16), (0.60, 0.60, 0.30), "Galvanized", bevel=0.006)
    for s in (-1, 1):                                           # 泛水斜边
        for yaw in (0, 90):
            with a.at(rot=(0, 0, yaw)):
                a.prism([(s * 0.30, 0.012), (s * 0.38, 0.012), (s * 0.30, 0.09)], 0.60, "Rubber", plane="xz", bevel=0.0)
    a.box((0, 0, 0.325), (0.68, 0.68, 0.035), "Alu", bevel=0.006, seg=3)
    for sx in (-1, 1):
        for sy in (-1, 1):
            bolt(a, (sx * 0.30, sy * 0.30, 0.342), "+z", 0.010, "Steel", 0.008)
    a.lathe([(0.30, 0.34), (0.285, 0.37), (0.25, 0.42), (0.24, 0.47), (0.262, 0.52), (0.0, 0.53)], "Alu", seg=48, smooth=60)
    with coarse(a):                                             # 护网
        for k in range(28):
            t = 2 * math.pi * k / 28
            c, s = math.cos(t), math.sin(t)
            a.tube([(0.262 * c, 0.262 * s, 0.515), (0.34 * c, 0.34 * s, 0.505), (0.425 * c, 0.425 * s, 0.56)], 0.003, "Steel", seg=5)
        for r, z in ((0.30, 0.508), (0.34, 0.506), (0.385, 0.534)):
            a.tube([(r * math.cos(2 * math.pi * k / 40), r * math.sin(2 * math.pi * k / 40), z) for k in range(40)], 0.003, "Steel", seg=5, closed=True)
    a.lathe([(0, 0.60), (0.40, 0.58), (0.425, 0.545), (0.438, 0.54), (0.445, 0.55), (0.44, 0.60), (0.41, 0.69), (0.35, 0.76), (0.26, 0.805), (0.21, 0.815), (0.205, 0.83), (0.205, 0.89), (0.19, 0.925), (0.12, 0.945), (0, 0.95)], "Alu", seg=56, smooth=40)
    for k in range(10):                                         # 帽上散热孔、固定螺丝
        t = 2 * math.pi * k / 10
        a.box((0.2055 * math.cos(t), 0.2055 * math.sin(t), 0.862), (0.004, 0.045, 0.014), "Black", bevel=0.0, rot=(0, 0, math.degrees(t)))
        if k % 2:
            a.cyl((0.37 * math.cos(t), 0.37 * math.sin(t), 0.735), (0.376 * math.cos(t), 0.376 * math.sin(t), 0.748), 0.009, "Steel", seg=10)
    a.box((0.315, -0.16, 0.22), (0.05, 0.11, 0.14), "MetalGrey", bevel=0.005)                           # 开关盒
    a.box((0.343, -0.16, 0.22), (0.010, 0.03, 0.05), "PlasticRed", bevel=0.003)
    a.tube([(0.315, -0.16, 0.29), (0.315, -0.16, 0.40), (0.24, -0.12, 0.44)], 0.009, "PlasticGrey", seg=8, fillet=0.04)
    a.picture("Signs/shock", (0.3012, 0.12, 0.20), 0.17, 0.081)
    a.hit(-0.31, 0.31, -0.31, 0.31, 0.0, 0.50)
    a.hit(-0.40, 0.40, -0.40, 0.40, 0.50, 0.80)


@asset("TurbineVent", (0.55, 0.55, 0.80))
def turbine_vent(a):
    """无动力风球。"""
    a.box((0, 0, 0.008), (0.50, 0.50, 0.016), "Galvanized", bevel=0.004)
    a.lathe([(0.23, 0.014), (0.205, 0.04), (0.175, 0.10), (0.172, 0.13)], "Galvanized", seg=40, smooth=60)
    a.cyl((0, 0, 0.12), (0, 0, 0.34), 0.17, "Galvanized", seg=40)
    for z in (0.14, 0.27):
        a.lathe([(0.170, z), (0.178, z + 0.005), (0.178, z + 0.016), (0.170, z + 0.021)], "Galvanized", seg=40)
    for k in range(8):
        t = math.pi / 4 * k + 0.2
        bolt_c = (0.178 * math.cos(t), 0.178 * math.sin(t), 0.2755 + 0.005)
        a.sphere(bolt_c, 0.006, "Steel", seg=8)
    a.lathe([(0.17, 0.335), (0.185, 0.345), (0.185, 0.36), (0.165, 0.365), (0.0, 0.366)], "Alu", seg=40)
    R, zc = 0.272, 0.555
    n, m = 22, 10
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for b in range(n):                                          # 弧形叶片
        t0 = 2 * math.pi * b / n
        for side in (0, 1):
            g = []
            for i in range(m + 1):
                p = math.radians(-50 + 112 * i / m)
                row = []
                for k in range(4):
                    q = k / 3
                    r = R * (1 - 0.16 * q - 0.05 * q * q) - side * 0.0015
                    t = t0 + q * 2 * math.pi / n * 1.55 + 0.30 * math.sin(p) * 0.4
                    row.append(bm.verts.new((r * math.cos(p) * math.cos(t), r * math.cos(p) * math.sin(t), zc + R * 0.84 * math.sin(p))))
                g.append(row)
            for i in range(m):
                for k in range(3):
                    v = [(i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)]
                    f = bm.faces.new([g[x][y] for x, y in (v if side == 0 else v[::-1])])
                    for l, (x, y) in zip(f.loops, v if side == 0 else v[::-1]):
                        l[uv].uv = (x * 0.05 + b * 0.13, y * 0.03)
    bm.normal_update()
    a.merge(bm, "Alu", 70.0)
    a.sphere((0, 0, zc - 0.01), 0.175, "Black", seg=24, scale=(1, 1, 1.0))
    a.lathe([(0.135, 0.752), (0.138, 0.760), (0.12, 0.775), (0.05, 0.79), (0.02, 0.792), (0.016, 0.80), (0, 0.80)], "Alu", seg=36, smooth=50)
    a.hit(-0.17, 0.17, -0.17, 0.17, 0.0, 0.40)
    a.hit(-0.22, 0.22, -0.22, 0.22, 0.40, 0.78)


# ------------------------------------------------------------------ 太阳能
def uv_quad(a, center, w, h, mat, u, v, face="+x"):
    """朝face的矩形，UV给定(0..u, 0..v)，单位是材质里的米。"""
    m = flib.Matrix.Translation(center) @ flib.facing(face)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    f = bm.faces.new([bm.verts.new((0, y * w / 2, z * h / 2)) for y, z in ((-1, -1), (1, -1), (1, 1), (-1, 1))])
    for l, c in zip(f.loops, ((0, v), (u, v), (u, 0), (0, 0))):
        l[uv].uv = c
    bm.normal_update()
    a.merge(bm, mat, 30.0, m)


@asset("SolarPanel", (1.80, 2.10, 1.15))
def solar_panel(a):
    lo, hi = (0.855, 0.135), (-0.875, 1.125)
    L = math.hypot(lo[0] - hi[0], hi[1] - lo[1])
    with slope(a, lo, hi):
        for s in (-1, 1):
            y, w = s * 0.5275, 1.035
            a.box((-0.006, y, 0), (0.020, w - 0.02, L - 0.02), "PlasticWhite", bevel=0.0)
            for yy in (-1, 1):
                a.box((0.0, y + yy * (w / 2 - 0.006), 0), (0.038, 0.012, L), "Alu", bevel=0.002, grain="z")
            for zz in (-1, 1):
                a.box((0.0, y, zz * (L / 2 - 0.006)), (0.038, w - 0.024, 0.012), "Alu", bevel=0.002)
            uv_quad(a, (0.0135, y, 0), w - 0.03, L - 0.03, "Solar", 2.0, 4.0)                           # 6x12片电池
            a.box((-0.022, y, 0.70), (0.020, 0.13, 0.10), "PlasticBlack", bevel=0.004)                   # 接线盒
            a.tube([(-0.026, y + 0.04, 0.655), (-0.05, y + 0.06, 0.50), (-0.045, y * 0.35, 0.42), (-0.045, 0.02 * s, 0.40)], 0.004, "PlasticBlack", seg=6, fillet=0.06)
        for z in (-L * 0.28, L * 0.28):                         # 檩条+压块
            a.box((-0.040, 0, z), (0.041, 2.05, 0.041), "Alu", bevel=0.002)
            for y in (-1.044, 0, 1.044):
                a.box((0.019, y, z), (0.010, 0.030 if y else 0.035, 0.05), "Alu", bevel=0.002)
                bolt(a, (0.024, y, z), "+x", 0.006, "Steel", 0.006)
    ang = math.atan2(hi[1] - lo[1], lo[0] - hi[0])
    for y in (-0.62, 0.62):                                     # 三角支架+压块
        a.box((-0.005, y, 0.092), (1.76, 0.045, 0.045), "Alu", bevel=0.002)
        p0 = (lo[0] - 0.05, lo[1] - 0.025)
        a.tube([(0.80, y, 0.10), (-0.80, y, 0.10 + 1.60 * math.tan(ang) - 0.02)], None, "Alu", flat=(0.041, 0.041))
        a.box((-0.76, y, 0.53), (0.041, 0.041, 0.86), "Alu", bevel=0.002, grain="z")
        a.tube([(-0.74, y + 0.03, 0.14), (-0.22, y + 0.03, 0.64)], None, "Alu", flat=(0.008, 0.035))
        for x in (-0.64, 0.02, 0.62):
            a.box((x, y, 0.035), (0.40, 0.20, 0.07), "Concrete", bevel=0.008)
    with slope(a, lo, hi):
        a.hit(-0.06, 0.02, -1.05, 1.05, -L / 2, L / 2)
    for y in (-0.62, 0.62):
        a.hit(-0.84, 0.84, y - 0.10, y + 0.10, 0.0, 0.12)
        a.hit(-0.79, -0.73, y - 0.03, y + 0.03, 0.12, 0.95)


@asset("SolarHeater", (1.60, 2.00, 1.55))
def solar_heater(a):
    """真空管太阳能热水器：卧式保温水箱在后上方，管子斜向+X。"""
    tx, tz, r = -0.555, 1.31, 0.235
    W = 0.95
    with a.at((tx, 0, tz), (90, 0, 0)):                          # 水箱(沿Y)
        prof = [(0, -W), (r * 0.6, -W + 0.008), (r * 0.93, -W + 0.035), (r, -W + 0.07), (r, W - 0.07), (r * 0.93, W - 0.035), (r * 0.6, W - 0.008), (0, W)]
        a.lathe(prof, "Steel", seg=48, smooth=50)
        for z in (-W + 0.085, -0.32, 0.32, W - 0.085):
            a.lathe([(r, z - 0.012), (r + 0.005, z - 0.009), (r + 0.005, z + 0.009), (r, z + 0.012)], "SteelDark" if abs(z) > 0.5 else "Steel", seg=48)
    a.box((tx + r + 0.001, 0.0, tz + 0.03), (0.006, 0.62, 0.085), "MetalBlue", bevel=0.002)
    a.box((tx + r + 0.0045, 0.0, tz + 0.03), (0.002, 0.56, 0.012), "MetalWhite", bevel=0.0005)
    lo, hi = (0.745, 0.205), (tx + 0.16, tz - 0.17)
    n = 20
    L = math.hypot(lo[0] - hi[0], hi[1] - lo[1])
    with slope(a, lo, hi):
        a.box((-0.075, 0, 0.0), (0.004, 1.74, L - 0.06), "Alu", bevel=0.0)                              # 反光板
        for i in range(11):
            a.box((-0.071, -0.80 + i * 0.16, 0), (0.008, 0.02, L - 0.07), "Alu", bevel=0.003)
        for i in range(n):
            y = (i - (n - 1) / 2) * 0.087
            a.cyl((0, y, -L / 2 + 0.04), (0, y, L / 2), 0.029, "GlossBlack", seg=16)
            a.cyl((0, y, L / 2 - 0.045), (0, y, L / 2 - 0.015), 0.034, "Rubber", seg=16)
            a.cyl((0, y, -L / 2 + 0.075), (0, y, -L / 2 + 0.005), 0.030, "Chrome", seg=16, r2=0.026, bevel=0.004)      # 镀银尾+托碗
        a.box((-0.02, 0, -L / 2 + 0.005), (0.10, 1.80, 0.035), "Alu", bevel=0.004)
        for s in (-1, 1):
            a.box((-0.065, s * 0.89, 0), (0.045, 0.035, L + 0.02), "Alu", bevel=0.003, grain="z")
    for s in (-1, 1):                                           # 支架
        y = s * 0.89
        a.box((tx, y, 0.56), (0.04, 0.035, 1.10), "Alu", bevel=0.003, grain="z")
        a.tube([(tx - 0.16, y, 1.15), (tx - 0.10, y, 1.09), (tx + 0.10, y, 1.09), (tx + 0.16, y, 1.15)], None, "Alu", flat=(0.06, 0.012), fillet=0.05)
        a.box((0.05, y, 0.035), (1.50, 0.035, 0.035), "Alu", bevel=0.003)
        a.tube([(tx, y + s * 0.022, 0.10), (0.10, y + s * 0.022, 0.58)], None, "Alu", flat=(0.006, 0.030))
        for x in (tx, 0.72):
            a.box((x, y, 0.010), (0.13, 0.13, 0.020), "Concrete", bevel=0.004)
    a.tube([(tx - 0.02, -0.89, 0.15), (tx - 0.02, 0.89, 1.02)], None, "Alu", flat=(0.030, 0.006))
    a.tube([(tx - 0.03, 0.89, 0.15), (tx - 0.03, -0.89, 1.02)], None, "Alu", flat=(0.030, 0.006))
    # 水管、阀、排气
    for y, m in ((0.60, "Rubber"), (0.70, "Rubber")):
        a.tube([(tx - 0.10, y, tz - 0.20), (tx - 0.10, y, 0.10), (tx - 0.10, y, 0.0)], 0.022, m, seg=14)
        a.cyl((tx - 0.10, y, 0.42), (tx - 0.10, y, 0.50), 0.026, "Brass", seg=14)
        a.box((tx - 0.10 - 0.035, y, 0.46), (0.05, 0.014, 0.014), "PlasticRed" if y > 0.65 else "PlasticBlue", bevel=0.003)
    a.cyl((tx, -0.4, tz + r - 0.01), (tx, -0.4, 1.565), 0.014, "Steel", seg=14)
    a.cyl((tx, W - 0.02, tz), (tx, 1.0, tz), 0.022, "Brass", seg=14)
    a.cyl((tx, -W + 0.02, tz), (tx, -1.0, tz), 0.030, "PlasticBlack", seg=14)
    a.hit(tx - 0.235, tx + 0.235, -0.95, 0.95, 1.07, 1.55)
    with slope(a, lo, hi):
        a.hit(-0.09, 0.03, -0.92, 0.92, -L / 2, L / 2)
    for s in (-1, 1):
        a.hit(tx - 0.03, tx + 0.03, s * 0.89 - 0.03, s * 0.89 + 0.03, 0.0, 1.07)


# ------------------------------------------------------------------ 水箱
@asset("WaterTank_A", (1.60, 1.60, 2.00))
def water_tank_a(a):
    """立式不锈钢圆水箱。"""
    r = 0.755
    for k in range(6):                                          # 支腿+底圈
        t = math.pi / 3 * k + math.pi / 6
        c, s = math.cos(t), math.sin(t)
        a.cyl((0.62 * c, 0.62 * s, 0.0), (0.62 * c, 0.62 * s, 0.015), 0.07, "Steel", seg=20)
        a.cyl((0.62 * c, 0.62 * s, 0.01), (0.62 * c, 0.62 * s, 0.24), 0.032, "Steel", seg=18)
    a.tube([(0.62 * math.cos(2 * math.pi * i / 40), 0.62 * math.sin(2 * math.pi * i / 40), 0.13) for i in range(40)], 0.014, "Steel", seg=8, closed=True)
    prof = [(0, 0.20), (0.60, 0.21), (0.72, 0.235), (r, 0.28)]
    z = 0.28
    for i in range(6):                                          # 筒身波纹加强筋
        z1 = 0.28 + (i + 1) * 0.225
        prof += [(r, z1 - 0.055), (r + 0.016, z1 - 0.040), (r + 0.016, z1 - 0.018), (r, z1 - 0.003)]
    z = prof[-1][1]
    prof += [(r, z + 0.05), (r + 0.010, z + 0.055), (r + 0.010, z + 0.070), (r - 0.02, z + 0.085), (0.60, z + 0.155), (0.35, z + 0.215), (0.20, z + 0.235)]
    a.lathe(prof, "Steel", seg=72, smooth=35)
    zt = z + 0.23
    a.lathe([(0.25, zt - 0.02), (0.25, zt + 0.02), (0.262, zt + 0.025), (0.262, zt + 0.045), (0.20, zt + 0.06), (0, zt + 0.07)], "Steel", seg=40, smooth=40)      # 人孔
    for k in range(4):
        t = math.pi / 2 * k + 0.4
        a.cyl((0.275 * math.cos(t), 0.275 * math.sin(t), zt + 0.0), (0.275 * math.cos(t), 0.275 * math.sin(t), zt + 0.055), 0.012, "Brass", seg=10)
    a.tube([(-0.10, 0, zt + 0.065), (-0.10, 0, zt + 0.085), (0.10, 0, zt + 0.085), (0.10, 0, zt + 0.065)], 0.009, "Steel", seg=8, fillet=0.015)
    # 爬梯
    with a.at((0, 0, 0), (0, 0, 0)):
        for s in (-1, 1):
            a.tube([(0.79, s * 0.16, 0.06), (0.79, s * 0.16, 1.66), (0.70, s * 0.16, 1.74), (0.58, s * 0.16, 1.74)], 0.011, "Steel", seg=10, fillet=0.06)
            for zz in (0.35, 1.45):
                a.rod((0.745, s * 0.16, zz), (0.79, s * 0.16, zz), 0.009, "Steel")
        for i in range(6):
            a.rod((0.79, -0.16, 0.20 + i * 0.26), (0.79, 0.16, 0.20 + i * 0.26), 0.009, "Steel")
    # 进水管、溢流、液位管、出水阀
    t = 0.85
    c, s = math.cos(t), math.sin(t)
    a.tube([(0.785 * c, 0.785 * s, 0.0), (0.785 * c, 0.785 * s, 1.60), (0.70 * c, 0.70 * s, 1.60)], 0.013, "Galvanized", seg=10, fillet=0.03)
    with a.at(rot=(0, 0, -50)):
        a.cyl((0.70, 0, 0.35), (0.78, 0, 0.35), 0.030, "Brass", seg=18)
        a.cyl((0.765, 0, 0.35), (0.79, 0, 0.35), 0.052, "Steel", seg=24)
        a.cyl((0.765, 0, 0.36), (0.765, 0, 0.44), 0.010, "Steel", seg=10)
        a.lathe([(0.030, 0.435), (0.036, 0.440), (0.036, 0.448), (0.030, 0.453)], "PlasticRed", seg=20, center=(0.765, 0, 0))
        a.rod((0.735, 0, 0.444), (0.795, 0, 0.444), 0.004, "PlasticRed", seg=6)
        a.tube([(0.765, 0.10, 0.36), (0.79, 0.10, 0.36), (0.79, 0.10, 1.50), (0.765, 0.10, 1.50)], 0.009, "GlassBlue", seg=10, fillet=0.01)
    a.hit_capsule((0, 0, 0.75), (0, 0, 1.15), 0.75)
    a.hit(-0.53, 0.53, -0.53, 0.53, 0.0, 1.95)
    a.hit(-0.70, 0.70, -0.29, 0.29, 0.0, 1.70)
    a.hit(-0.29, 0.29, -0.70, 0.70, 0.0, 1.70)


@asset("WaterTank_B", (2.00, 2.00, 2.40))
def water_tank_b(a):
    """组合式方水箱：SMC压型板拼装，槽钢底座。"""
    a.cut = 0.4
    H = 0.955
    z0 = 0.46
    p = 2 * H / 3
    for s in (-1, 0, 1):
        for k in (-1, 0, 1):
            a.box((s * 0.80, k * 0.80, 0.09), (0.26, 0.26, 0.18), "Concrete", bevel=0.012)
    for s in (-1, 0, 1):                                        # 工字/槽钢底架
        a.box((s * 0.80, 0, 0.245), (0.09, 1.98, 0.13), "MetalRed", bevel=0.004)
    for i in range(5):
        a.box((0, -0.92 + i * 0.46, 0.385), (1.98, 0.07, 0.15), "MetalRed", bevel=0.004)
    a.span(-H + 0.02, H - 0.02, -H + 0.02, H - 0.02, z0 + 0.004, z0 + 3 * 0.61 - 0.006, "LacCream", bevel=0.0)
    ph = 0.61

    def panel(y, z, w, h):                                      # 一块压型板：凸台两级+十字筋
        a.box((0.012, y, z), (0.018, w - 0.10, h - 0.10), "LacCream", bevel=0.008, seg=3)
        a.box((0.026, y, z), (0.022, w - 0.24, h - 0.24), "LacCream", bevel=0.010, seg=3)
        a.cyl((0.030, y, z), (0.0405, y, z), 0.075, "LacCream", seg=32, bevel=0.005)
        for q in (45, -45):
            a.box((0.016, y, z), (0.016, math.hypot(w, h) - 0.20, 0.022), "LacCream", bevel=0.005, rot=(q, 0, 0))
    for yaw in (0, 90, 180, 270):
        with a.at(rot=(0, 0, yaw)):
            with a.at((H - 0.02, 0, 0)):
                for i in range(3):
                    for k in range(3):
                        panel((i - 1) * p, z0 + (k + 0.5) * ph, p, ph)
                for i in range(4):                              # 竖法兰(两片夹缝+螺栓)
                    y = -H + i * p
                    y = max(-H + 0.012, min(H - 0.012, y))
                    a.box((0.022, y, z0 + 1.5 * ph), (0.044, 0.020, 3 * ph), "LacCream", bevel=0.004, grain="z")
                    if 0 < i < 3:
                        for k in range(15):
                            a.cyl((0.030, y - 0.018, z0 + 0.06 + k * 0.122), (0.030, y + 0.018, z0 + 0.06 + k * 0.122), 0.0075, "Steel", seg=6, bevel=0.0, smooth=20)
                for k in range(4):
                    z = z0 + k * ph
                    a.box((0.022, 0, z + (0.011 if k == 0 else -0.011 if k == 3 else 0)), (0.044, 2 * H, 0.022), "LacCream", bevel=0.004)
                    if 0 < k < 3:
                        for i in range(15):
                            y = -0.86 + i * 0.1229
                            a.cyl((0.030, y, z - 0.018), (0.030, y, z + 0.018), 0.0075, "Steel", seg=6, bevel=0.0, smooth=20)
    zt = z0 + 3 * ph
    for i in range(3):                                          # 顶板+人孔
        for k in range(3):
            with a.at(((i - 1) * p, (k - 1) * p, zt), (0, -90, 0)):
                a.box((0.004, 0, 0), (0.018, p - 0.04, p - 0.04), "LacCream", bevel=0.006, seg=3)
                if (i, k) != (2, 1):
                    a.box((0.014, 0, 0), (0.018, p - 0.22, p - 0.22), "LacCream", bevel=0.008, seg=3)
    a.cyl((p, 0, zt + 0.010), (p, 0, zt + 0.060), 0.24, "LacCream", seg=40)
    a.lathe([(0.265, 0.045), (0.268, 0.065), (0.25, 0.080), (0, 0.095)], "GlossBlue", seg=40, center=(p, 0, zt), smooth=40)
    a.handle((p, 0, zt + 0.088), 0.14, "Steel", "y", out=0.022, r=0.006, normal="+z")
    a.tube([(-0.5, 0.5, zt), (-0.5, 0.5, zt + 0.085), (-0.42, 0.5, zt + 0.095), (-0.40, 0.5, zt + 0.05)], 0.028, "PlasticWhite", seg=14, fillet=0.03)             # 通气弯
    # 爬梯、液位、进出水管
    ladder(a, 0.986, 0.0, 0.0, 2.36, 0.34, "Galvanized")
    for z in (0.48, 1.07, 1.68, 2.28):
        for s in (-1, 1):
            a.box((0.972, s * 0.17, z), (0.03, 0.02, 0.04), "Galvanized", bevel=0.002)
    for y, z in ((-0.64, z0 + 0.30), (0.64, z0 + 0.30)):
        a.cyl((0.94, y, z), (0.985, y, z), 0.045, "Galvanized", seg=20)
        a.cyl((0.982, y, z), (0.998, y, z), 0.085, "MetalDark", seg=28)
        for k in range(6):
            t = k * math.pi / 3
            a.cyl((0.992, y + 0.066 * math.cos(t), z + 0.066 * math.sin(t)), (1.0, y + 0.066 * math.cos(t), z + 0.066 * math.sin(t)), 0.009, "Steel", seg=6, bevel=0.0, smooth=20)
    a.tube([(0.985, 0.40, 0.55), (0.985, 0.40, 2.22)], 0.009, "GlassBlue", seg=10)
    a.hit(-0.99, 0.99, -0.99, 0.99, 0.18, 2.31)
    for s in (-1, 1):
        a.hit(-0.93, 0.93, s * 0.80 - 0.13, s * 0.80 + 0.13, 0.0, 0.18)


# ------------------------------------------------------------------ 天线/管架
@asset("Antenna", (0.80, 0.80, 3.60))
def antenna(a):
    """通信抱杆：配重底座、三片板状天线、RRU、馈线。"""
    a.box((0, 0, 0.010), (0.80, 0.80, 0.020), "Galvanized", bevel=0.003)
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.box((sx * 0.25, sy * 0.25, 0.085), (0.28, 0.28, 0.13), "Concrete", bevel=0.010)
            a.tube([(sx * 0.36, sy * 0.36, 0.02), (sx * 0.03, sy * 0.03, 1.05)], 0.016, "Galvanized", seg=10)
    a.cyl((0, 0, 0.02), (0, 0, 3.30), 0.040, "Galvanized", seg=28)
    a.cyl((0, 0, 0.02), (0, 0, 0.045), 0.085, "Galvanized", seg=28)
    a.cyl((0, 0, 1.0), (0, 0, 1.08), 0.052, "Galvanized", seg=24)
    a.cyl((0, 0, 3.30), (0, 0, 3.325), 0.044, "PlasticBlack", seg=24)
    a.rod((0.0, 0.0, 3.32), (0.0, 0.0, 3.60), 0.006, "Steel", seg=10)                                   # 避雷针
    for k in range(3):
        yaw = 30 + k * 120
        with a.at(rot=(0, 0, yaw)):
            for z in (2.42, 3.10):                              # 抱箍+俯仰臂
                a.box((0.055, 0, z), (0.07, 0.11, 0.05), "Galvanized", bevel=0.004)
                a.box((0.12 if z < 3 else 0.135, 0, z), (0.13 if z < 3 else 0.16, 0.035, 0.022), "Galvanized", bevel=0.003)
                for s in (-1, 1):
                    a.rod((0.02, s * 0.048, z), (0.10, s * 0.048, z), 0.005, "Steel", seg=8)
            with a.at((0.235, 0, 2.76), (0, 2.5, 0)):
                a.prism(rounded_rect(0.095, 0.24, 0.035), 0.96, "PlasticWhite", plane="xy", bevel=0.010, seg=3, smooth=60, grain="z")
                a.box((0, 0, -0.482), (0.075, 0.21, 0.012), "PlasticGrey", bevel=0.003)
                for y in (-0.06, 0, 0.06):
                    a.cyl((0, y, -0.515), (0, y, -0.48), 0.012, "Chrome", seg=12)
            # RRU
            z = 1.85
            a.box((0.085, 0, z), (0.05, 0.10, 0.20), "Galvanized", bevel=0.003)
            a.box((0.155, 0, z), (0.095, 0.25, 0.36), "PlasticWhite", bevel=0.010, seg=3)
            for i in range(9):
                a.box((0.211, -0.10 + i * 0.025, z), (0.022, 0.006, 0.33), "PlasticGrey", bevel=0.001)
            for i, y in enumerate((-0.06, 0, 0.06)):            # 跳线
                a.cyl((0.155, y, z - 0.20), (0.155, y, z - 0.178), 0.011, "Chrome", seg=10)
                a.tube([(0.235, y, 2.25), (0.235, y, 2.18), (0.10 + 0.01 * i, y * 0.5, 2.10), (0.052, y * 0.4, 1.95), (0.052, y * 0.4, 1.56), (0.12, y, 1.52), (0.155, y, 1.57), (0.155, y, 1.66)], 0.0065, "PlasticBlack", seg=7, fillet=0.05)
    for i in range(6):                                          # 主馈线下杆
        t = math.pi / 3 * i
        a.tube([(0.048 * math.cos(t), 0.048 * math.sin(t), 1.60), (0.048 * math.cos(t), 0.048 * math.sin(t), 0.55), (0.06 * math.cos(t), 0.06 * math.sin(t), 0.17)], 0.0075, "PlasticBlack", seg=7)
    for z in (0.5, 0.8, 1.25, 1.5):
        a.lathe([(0.052, z), (0.059, z + 0.003), (0.059, z + 0.017), (0.052, z + 0.020)], "Steel", seg=24)
    a.box((0.075, 0, 0.78), (0.07, 0.20, 0.28), "MetalGrey", bevel=0.006)
    a.picture("Signs/shock", (0.1112, 0, 0.82), 0.15, 0.072)
    a.cyl((0, 0.06, 3.22), (0, 0.06, 3.25), 0.022, "PlasticBlack", seg=16)
    a.cyl((0, 0.06, 3.25), (0, 0.06, 3.31), 0.020, "LedRed", seg=16, bevel=0.006)
    a.box((0, 0.05, 3.21), (0.03, 0.06, 0.02), "Galvanized", bevel=0.002)
    a.hit(-0.40, 0.40, -0.40, 0.40, 0.0, 0.15)
    a.hit_capsule((0, 0, 0.2), (0, 0, 3.3), 0.06)
    a.hit(-0.27, 0.27, -0.27, 0.27, 1.62, 3.28)


@asset("SatDish", (0.90, 0.95, 1.10))
def sat_dish(a):
    a.prism(rounded_rect(0.42, 0.42, 0.03), 0.012, "Galvanized", plane="xy", offset=0.006, bevel=0.003)
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.box((sx * 0.14 - 0.02, sy * 0.14, 0.045), (0.22, 0.22, 0.07), "Concrete", bevel=0.010)
    a.cyl((-0.02, 0, 0.01), (-0.02, 0, 0.60), 0.030, "Galvanized", seg=24)
    for k in range(3):
        t = 2 * math.pi * k / 3
        a.tube([(-0.02 + 0.17 * math.cos(t), 0.17 * math.sin(t), 0.08), (-0.02, 0, 0.36)], 0.010, "Galvanized", seg=8)
    el = 38                                                     # 仰角
    with a.at((0.0, 0, 0.635), (0, 90 - el, 0)):                # 局部+Z=波束方向
        R, D = 0.475, 0.115
        prof = [(R * i / 12, D * (i / 12) ** 2) for i in range(13)]
        with a.at(scale=(1.06, 1, 1)):
            a.lathe([(r, z - 0.006) for r, z in prof] + [(R + 0.008, D - 0.004), (R + 0.010, D + 0.004), (R, D + 0.006)] + [(r, z + 0.001) for r, z in prof[::-1]], "MetalWhite", seg=64, smooth=50)
        a.box((0, 0, -0.035), (0.20, 0.20, 0.06), "Galvanized", bevel=0.006)
        for s in (-1, 1):
            a.box((0.0, s * 0.055, -0.085), (0.14, 0.008, 0.13), "Galvanized", bevel=0.002)
            bolt(a, (0.03, s * 0.059, -0.10), "+y" if s > 0 else "-y", 0.011, "Steel", 0.008)
        a.tube([(0.50, 0, D - 0.005), (0.515, 0, D + 0.03), (0.20, 0, 0.50)], None, "Galvanized", flat=(0.020, 0.030), fillet=0.03)      # LNB臂(从下沿伸出)
        for s in (-1, 1):
            a.tube([(-0.02, s * 0.465, D), (0.16, s * 0.03, 0.49)], 0.005, "Galvanized", seg=8)
        with a.at((0.17, 0, 0.52), (0, 160, 0)):
            a.cyl((0, 0, -0.03), (0, 0, 0.05), 0.022, "PlasticGrey", seg=18)
            a.cyl((0, 0, 0.05), (0, 0, 0.085), 0.026, "PlasticWhite", r2=0.034, seg=24)
            a.box((0, 0, -0.06), (0.05, 0.045, 0.08), "PlasticWhite", bevel=0.010, seg=3)
    a.tube([(-0.10, 0.03, 0.62), (-0.11, 0.03, 0.50), (0.008, 0.034, 0.44), (0.010, 0.034, 0.20), (0.03, 0.06, 0.084), (0.10, 0.16, 0.084)], 0.004, "PlasticBlack", seg=6, fillet=0.04)
    a.hit(-0.25, 0.24, -0.25, 0.25, 0.0, 0.09)
    a.hit_capsule((-0.02, 0, 0.1), (-0.02, 0, 0.55), 0.04)
    with a.at((0.0, 0, 0.635), (0, 90 - el, 0)):
        a.hit(-0.42, 0.42, -0.42, 0.42, -0.02, 0.10)


@asset("PipeRack", (0.50, 2.00, 0.40))
def pipe_rack(a):
    """沿Y的保温管排，两端齐平好首尾相接。"""
    top = 0.192
    pipes = [(-0.135, 0.095, "Alu", "MetalBlue"), (0.055, 0.070, "Alu", "MetalGreen"), (0.185, 0.034, "MetalRed", None)]
    for x, r, m, band in pipes:
        z = top + r + 0.012
        a.cyl((x, -1.0, z), (x, 1.0, z), r, m, seg=36, bevel=0.0)
        if band:
            for y in (-0.80, -0.30, 0.20, 0.70):                # 铝皮接缝箍
                a.lathe([(r, -0.012), (r + 0.004, -0.009), (r + 0.004, 0.009), (r, 0.012)], "Steel", seg=36, matrix=flib.Matrix.Translation((x, y, z)) @ flib.euler((90, 0, 0)))
                a.box((x + (r + 0.004) * 0.7, y, z + (r + 0.004) * 0.7), (0.014, 0.018, 0.010), "Steel", bevel=0.002, rot=(0, 45, 0))
            for y in (-0.55, -0.50):                            # 色环
                a.lathe([(r + 0.0006, -0.014), (r + 0.0012, -0.013), (r + 0.0012, 0.013), (r + 0.0006, 0.014)], band, seg=36, matrix=flib.Matrix.Translation((x, y, z)) @ flib.euler((90, 0, 0)))
            a.prism([(-0.20, -0.016), (-0.07, -0.016), (-0.07, -0.034), (0.0, 0.0), (-0.07, 0.034), (-0.07, 0.016), (-0.20, 0.016)], 0.002, band, plane="yz", offset=0.0, bevel=0.0, loc=(x + r + 0.001, 0.05, z)) if r < 0.09 else None
        for y in (-0.62, 0.62):                                 # U形管卡
            a.tube([(x - r - 0.006, y, top), (x - r - 0.006, y, z), (x, y, z + r + 0.020), (x + r + 0.006, y, z), (x + r + 0.006, y, top)], 0.005, "Galvanized", seg=8, fillet=r * 0.95)
            a.box((x, y, top + 0.006), (r * 1.2, 0.06, 0.012), "Rubber", bevel=0.002)
    z = top + 0.034 + 0.012                                     # 消防管上的阀
    a.cyl((0.185, 0.18, z), (0.185, 0.30, z), 0.042, "MetalRed", seg=24)
    for y in (0.175, 0.305):
        a.cyl((0.185, y - 0.007, z), (0.185, y + 0.007, z), 0.058, "MetalRed", seg=28)
    a.cyl((0.185, 0.24, z + 0.03), (0.185, 0.24, z + 0.11), 0.012, "Steel", seg=14)
    a.tube([(0.185 + 0.052 * math.cos(2 * math.pi * i / 24), 0.24 + 0.052 * math.sin(2 * math.pi * i / 24), z + 0.105) for i in range(24)], 0.006, "MetalBlack", seg=8, closed=True)
    for t in (0, 60, 120):
        c, s = 0.05 * math.cos(math.radians(t)), 0.05 * math.sin(math.radians(t))
        a.rod((0.185 - c, 0.24 - s, z + 0.105), (0.185 + c, 0.24 + s, z + 0.105), 0.004, "MetalBlack", seg=6)
    for y in (-0.62, 0.62):                                     # 支架
        a.box((0, y, top - 0.0205), (0.50, 0.041, 0.041), "Galvanized", bevel=0.002)
        for s in (-1, 1):
            a.box((s * 0.195, y, 0.097), (0.041, 0.041, 0.115), "Galvanized", bevel=0.002, grain="z")
            a.box((s * 0.195, y, 0.022), (0.11, 0.24, 0.044), "Rubber", bevel=0.008)
    a.hit(-0.235, 0.225, -1.0, 1.0, 0.18, 0.40)
    for y in (-0.62, 0.62):
        a.hit(-0.25, 0.25, y - 0.12, y + 0.12, 0.0, 0.18)


# ------------------------------------------------------------------ 植物(成片的小叶子一次合并，比逐片leaf快得多)
def leaf_cloud(a, items, mat, fold=0.22, droop=0.5):
    """items=[(根点, 方向, 长, 宽)]。每片4段、中脉折起、双面。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    prof = ((0.0, 0.10), (0.30, 0.95), (0.65, 0.85), (1.0, 0.04))
    for base, direction, length, width in items:
        d = Vector(direction).normalized()
        side = d.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 1e-3 else Vector((1, 0, 0))
        p, rows, prev = Vector(base), [], 0.0
        for t, w in prof:
            p = p + d * (length * (t - prev))
            prev = t
            rows.append((p.copy(), side.cross(d).normalized(), w * width / 2))
            d = (d + Vector((0, 0, -droop * 0.4))).normalized()
        for flip in (0, 1):
            g = [[bm.verts.new(c + side * w * k + u * (abs(k) * w * 2 * fold) - u * flip * 0.0008) for k in (-1, 0, 1)] for c, u, w in rows]
            for i in range(3):
                for k in range(2):
                    q = [(i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)]
                    q = q[::-1] if flip else q
                    f = bm.faces.new([g[x][y] for x, y in q])
                    for l, (x, y) in zip(f.loops, q):
                        l[uv].uv = (prof[x][0] * 0.25, 0.25 * y / 2)
    bm.normal_update()
    a.merge(bm, mat, 180.0)


def blooms(a, items, mat, petals=5, center="FlowerYellow"):
    """items=[(位置, 朝向, 半径)]：一朵朵平展的小花。"""
    cloud = []
    for p, n, r in items:
        n = Vector(n).normalized()
        u = n.orthogonal().normalized()
        w = n.cross(u)
        off = a.rnd.uniform(0, 6)
        for k in range(petals):
            t = off + 2 * math.pi * k / petals
            cloud.append((Vector(p), u * math.cos(t) + w * math.sin(t) + n * 0.35, r, r * 0.95))
        if center:
            a.sphere(Vector(p) + n * r * 0.10, r * 0.20, center, seg=6)
    leaf_cloud(a, cloud, mat, fold=0.10, droop=0.35)


def pot(a, x, y, z, r, h, mat, soil=True):
    """小花盆，返回土面高。"""
    a.lathe([(0, 0), (r * 0.68, 0), (r * 0.72, 0.006), (r * 0.92, h * 0.82), (r * 0.92, h * 0.83), (r, h * 0.84), (r, h), (r * 0.90, h), (r * 0.86, h * 0.86), (0, h * 0.86)], mat, seg=28, center=(x, y, z), smooth=40)
    a.lathe([(r * 0.87, h * 0.86), (r * 0.5, h * 0.90), (0, h * 0.91)], "Soil", seg=20, center=(x, y, z), smooth=80)
    return z + h * 0.88


def plant_bush(a, x, y, z, r, h, n, mat="Leaf", leaf=0.06, w=0.6):
    """圆蓬的小叶植物。"""
    items = []
    for i in range(n):
        t, e = i * 2.399, math.acos(1 - 1.15 * (i + 0.5) / n)
        k = a.rnd.uniform(0.45, 0.95)
        p = Vector((x + r * k * math.sin(e) * math.cos(t), y + r * k * math.sin(e) * math.sin(t), z + h * k * max(0.05, math.cos(e) * 0.9 + 0.1)))
        l = leaf * a.rnd.uniform(0.75, 1.2)
        items.append((p, (math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e) + a.rnd.uniform(0.0, 0.5)), l, l * w))
    leaf_cloud(a, items, mat)
    for i in range(6):
        t = i * 1.05
        a.tube([(x, y, z - 0.01), (x + r * 0.25 * math.cos(t), y + r * 0.25 * math.sin(t), z + h * 0.4), (x + r * 0.6 * math.cos(t), y + r * 0.6 * math.sin(t), z + h * 0.65)], 0.0025, "LeafDark", seg=5, fillet=0.03, caps=False)


def plant_fern(a, x, y, z, n=14, l=0.22, mat="Leaf"):
    items = []
    for i in range(n):
        t = i * 2.399
        e = 0.45 + 0.55 * (i / n)
        L = l * a.rnd.uniform(0.8, 1.1)
        pts = []
        for k in range(8):
            q = k / 7
            pts.append(Vector((x + L * q * math.sin(e) * math.cos(t), y + L * q * math.sin(e) * math.sin(t), z + L * (q * math.cos(e) * 1.25 - 0.55 * q * q * e))))
        a.tube(pts, 0.0016, "LeafDark", seg=4, caps=False)
        for k in range(1, 8):
            d = (pts[k] - pts[k - 1]).normalized()
            s = d.cross(Vector((0, 0, 1))).normalized()
            for o in (-1, 1):
                items.append((pts[k], s * o + d * 0.45, L * 0.26 * (1.15 - k / 8), L * 0.075))
    leaf_cloud(a, items, mat, droop=0.6)


def plant_sword(a, x, y, z, n=9, h=0.30):
    """虎尾兰。"""
    for i in range(n):
        t = i * 2.399
        q = 0.012 + 0.018 * (i / n)
        a.leaf((x + q * math.cos(t), y + q * math.sin(t), z - 0.005), (0.16 * math.cos(t), 0.16 * math.sin(t), 1), h * a.rnd.uniform(0.65, 1.0), 0.038, "LeafDark" if i % 3 else "LeafLight", droop=-0.02, fold=0.35, seg=5, tip=3.0)


def plant_rosette(a, x, y, z, r=0.06, mat="LeafLight"):
    """多肉莲座。"""
    for ring, (n, k, e) in enumerate(((9, 1.0, 0.35), (7, 0.75, 0.75), (5, 0.48, 1.4), (3, 0.25, 3.0))):
        for i in range(n):
            t = 2 * math.pi * i / n + ring * 0.4
            d = Vector((math.cos(t), math.sin(t), e)).normalized()
            with a.at((x, y, z + 0.006 + ring * 0.006)):
                a.lathe([(0, 0), (r * k * 0.13, r * k * 0.15), (r * k * 0.27, r * k * 0.62), (r * k * 0.16, r * k * 0.9), (0, r * k)], mat, seg=8, matrix=flib.frame((0, 0, 0), d) @ flib.Matrix.Diagonal((1, 0.45, 1, 1)), smooth=80, rings=False)


def plant_trail(a, x, y, z, r, n=7, drop=0.30, mat="LeafLight"):
    """垂藤。"""
    items = []
    for i in range(n):
        t = 2 * math.pi * i / n + a.rnd.uniform(-0.3, 0.3)
        c, s = math.cos(t), math.sin(t)
        L = drop * a.rnd.uniform(0.45, 1.0)
        pts = [Vector((x, y, z)), Vector((x + r * 0.7 * c, y + r * 0.7 * s, z + 0.045)), Vector((x + r * 1.15 * c, y + r * 1.15 * s, z + 0.01)), Vector((x + r * 1.28 * c, y + r * 1.28 * s, z - L))]
        a.tube(pts, 0.002, "LeafDark", seg=5, fillet=0.04, caps=False)
        m = max(3, int(L / 0.032))
        for k in range(m):
            p = pts[2].lerp(pts[3], (k + 0.3) / m)
            q = t + (0.9 if k % 2 else -0.9)
            items.append((p, (math.cos(q), math.sin(q), 0.25), 0.050, 0.042))
        for k in range(3):
            q = t + k - 1
            items.append((pts[1], (math.cos(q), math.sin(q), 0.8), 0.055, 0.045))
    leaf_cloud(a, items, mat, droop=0.9)


# ------------------------------------------------------------------ 阳台
def hung(a, x, y, z, w, h, mat, axis="y", folds=4, amp=0.018, thick=0.006, seed=0.0, taper=0.0):
    """从上沿z垂下来的一片布：越往下褶越深。axis=布的宽度方向。"""
    nu, nv = 26, 16
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    g = {}
    for side in (0, 1):
        for j in range(nv + 1):
            for i in range(nu + 1):
                u, v = i / nu, j / nv
                q = (0.25 + 0.75 * v)
                off = amp * q * (math.sin(u * folds * 2 * math.pi + seed) + 0.5 * math.sin(u * folds * 3.7 + seed * 2 + v * 1.5)) + 0.010 * noise.noise(Vector((u * 4 + seed, v * 4, 0)))
                off += (side - 0.5) * thick * (1 if 0 < i < nu and 0 < j < nv else 0.6)
                s = (u - 0.5) * w * (1 - taper * v) + 0.006 * math.sin(v * 5 + seed)
                zz = z - v * h - 0.008 * math.sin(u * folds * 2 * math.pi + seed) * v
                g[side, j, i] = bm.verts.new((x + off, y + s, zz) if axis == "y" else (x + s, y + off, zz))
    fl = axis == "y"

    def face(q, uvs):
        f = bm.faces.new(q)
        for l, c in zip(f.loops, uvs):
            l[uv].uv = c
    for side in (0, 1):
        for j in range(nv):
            for i in range(nu):
                q = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
                if (side == 1) == fl:
                    q = q[::-1]
                face([g[side, p, o] for p, o in q], [(o / nu * w, p / nv * h) for p, o in q])
    rim_ = [(0, i) for i in range(nu)] + [(j, nu) for j in range(nv)] + [(nv, i) for i in range(nu, 0, -1)] + [(j, 0) for j in range(nv, 0, -1)]
    for (p, q) in zip(rim_, rim_[1:] + rim_[:1]):
        face([g[0, p[0], p[1]], g[0, q[0], q[1]], g[1, q[0], q[1]], g[1, p[0], p[1]]], [(0, 0), (0.02, 0), (0.02, 0.006), (0, 0.006)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, 100.0)


def hanger(a, x, y, z, mat="Oak", w=0.40):
    """衣架(宽度沿X)，z=挂杆中心高。"""
    a.tube([(x, y, z - 0.075), (x, y, z - 0.03), (x + 0.018, y, z - 0.012), (x + 0.020, y, z + 0.012), (x, y, z + 0.022), (x - 0.018, y, z + 0.010)], 0.0020, "Chrome", seg=6, fillet=0.012)
    a.tube([(x - w / 2, y, z - 0.135), (x - 0.03, y, z - 0.080), (x + 0.03, y, z - 0.080), (x + w / 2, y, z - 0.135)], None, mat, flat=(0.012, 0.022), fillet=0.05)
    a.rod((x - w / 2 + 0.02, y, z - 0.132), (x + w / 2 - 0.02, y, z - 0.132), 0.004, mat, seg=8)


def shirt(a, x, y, z, mat, w=0.42, h=0.62, sleeve=0.24, seed=0.0, collar=True):
    """挂在衣架上的上衣：宽度沿X，薄身体+袖子+领口。z=挂杆中心高。"""
    top = z - 0.070
    n, m = 40, 14
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rows = []
    for j in range(m + 1):
        v = j / m
        zz = top - h * v
        hw = w / 2 * (1.0 if v > 0.12 else 0.28 + 0.72 * (v / 0.12) ** 0.6) * (1 + 0.05 * max(0, v - 0.6))
        th = 0.026 + 0.016 * v
        row = []
        for i in range(n):
            t = 2 * math.pi * i / n
            fold = 0.010 * v * math.sin(i / n * 2 * math.pi * 7 + seed) + 0.006 * v * math.sin(i / n * 2 * math.pi * 11 + seed * 3) + 0.007 * noise.noise(Vector((i * 0.35 + seed, v * 5, seed)))
            c, s = math.cos(t), math.sin(t)
            px = hw * math.copysign(abs(c) ** 0.75, c)
            py = (th + fold) * s + fold * 0.8
            sh = 0.055 * max(0, (abs(px) / (w / 2))) ** 1.3 * (1 - v) if v < 0.5 else 0      # 溜肩
            row.append(bm.verts.new((x + px, y + py, zz - sh + 0.006 * v * math.sin(i * 1.3 + seed))))
        rows.append(row)
    for j in range(m):
        for i in range(n):
            k = (i + 1) % n
            f = bm.faces.new([rows[j][i], rows[j + 1][i], rows[j + 1][k], rows[j][k]])
            for l, (p, q) in zip(f.loops, ((i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j))):
                l[uv].uv = (p / n * w * 2, q / m * h)
    f = bm.faces.new(rows[0])
    for l in f.loops:
        l[uv].uv = (l.vert.co.x, l.vert.co.y)
    g = bm.faces.new(rows[m][::-1])
    for l in g.loops:
        l[uv].uv = (l.vert.co.x, l.vert.co.y)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, 60.0)
    for s in (-1, 1):                                           # 袖
        with a.at((x + s * (w / 2 - 0.035), y, top - 0.10), (0, 0, 0), (1, 0.42, 1)):
            a.tube([(-s * 0.02, 0, 0.03), (s * 0.035, 0, -0.04), (s * 0.055, 0.02, -sleeve * 0.6), (s * 0.052, 0.01, -sleeve)], 0.062 if sleeve < 0.3 else 0.052, mat, seg=14, fillet=0.06)
    if collar:
        with a.at((x, y, top + 0.004), (0, 0, 0), (1, 0.55, 1)):
            a.tube([(0.058 * math.cos(2 * math.pi * i / 20), 0.058 * math.sin(2 * math.pi * i / 20), 0.006 * math.cos(4 * math.pi * i / 20)) for i in range(20)], 0.009, mat, seg=8, closed=True)


@asset("ClothesRack", (0.60, 1.80, 1.70))
def clothes_rack(a):
    """落地晾衣架：两头A字腿、上横杆挂衣服、下横杆搭毛巾、底层袜子夹。"""
    zt = 1.64
    for s in (-1, 1):
        y = s * 0.865
        for k in (-1, 1):
            a.tube([(k * 0.275, y, 0.03), (k * 0.018, y, zt - 0.04)], 0.0125, "Alu", seg=14)
            a.sphere((k * 0.277, y, 0.018), 0.018, "PlasticBlack", seg=12)
        a.rod((-0.185, y, 0.60), (0.185, y, 0.60), 0.010, "Alu", seg=12)
        a.rod((-0.253, y, 0.17), (0.253, y, 0.17), 0.010, "Alu", seg=12)
        a.box((0, y, zt - 0.01), (0.085, 0.045, 0.085), "PlasticBlack", bevel=0.014, seg=3)
        a.cyl((0, y + s * 0.02, zt), (0, y + s * 0.034, zt), 0.022, "PlasticGrey", seg=18)
    a.rod((0, -0.87, zt), (0, 0.87, zt), 0.0145, "Steel", seg=18)
    for k in (-1, 1):
        a.rod((k * 0.185, -0.865, 0.60), (k * 0.185, 0.865, 0.60), 0.009, "Steel", seg=12)
        a.rod((k * 0.253, -0.865, 0.17), (k * 0.253, 0.865, 0.17), 0.009, "Steel", seg=12)
    # 上衣一排
    tops = [(-0.74, "CottonWhite", 0.60, 0.48), (-0.60, "CottonBlue", 0.62, 0.22), (-0.465, "LinenRust", 0.58, 0.22), (-0.33, "CottonNavy", 0.64, 0.50), (-0.185, "CottonCream", 0.60, 0.22)]
    for i, (y, m, h, sl) in enumerate(tops):
        hanger(a, 0.0, y, zt - 0.0055, "Oak" if i % 2 else "PlasticWhite")
        shirt(a, 0.0, y, zt, m, w=0.44, h=h, sleeve=sl, seed=i * 1.7)
    # 长裤：对折搭在衣架横杆上
    for y, m, seed in ((-0.04, "CottonDenim", 0.3), (0.09, "CottonKhaki", 2.1)):
        hanger(a, 0.0, y, zt - 0.0055, "PlasticBlack")
        for s in (-1, 1):
            hung(a, 0.0, y + s * 0.012, zt - 0.128, 0.30, 0.62 if s > 0 else 0.55, m, axis="x", folds=1.4, amp=0.007, thick=0.014, seed=seed + s)
        a.tube([(-0.15, y, zt - 0.128), (0.15, y, zt - 0.128)], 0.016, m, seg=12)
    # 浴巾：骑在上横杆上，两面垂
    for k, h in ((1, 0.78), (-1, 0.60)):
        hung(a, k * 0.021, 0.46, zt + 0.010, 0.56, h, "CottonTeal", folds=3.2, amp=0.008, thick=0.009, seed=k * 1.1 + 2)
    a.tube([(0, 0.18, zt + 0.010), (0, 0.74, zt + 0.010)], 0.0235, "CottonTeal", seg=14)
    # 下层：小毛巾
    for i, (y, w, m) in enumerate(((-0.60, 0.34, "CottonPink"), (-0.18, 0.34, "CottonYellow"), (0.25, 0.36, "CottonGrey"))):
        for k, h in ((1, 0.30), (-1, 0.24)):
            hung(a, 0.185 + k * 0.014, y, 0.606, w, h, m, folds=2.2, amp=0.006, thick=0.007, seed=i + k)
        a.tube([(0.185, y - w / 2, 0.606), (0.185, y + w / 2, 0.606)], 0.0165, m, seg=12)
    for i in range(6):                                          # 袜子+夹子
        y = -0.55 + i * 0.12 + (0.04 if i % 2 else 0)
        m = ("CottonWhite", "CottonWhite", "CottonBlack", "CottonBlack", "KnitRust", "KnitRust")[i]
        with a.at((-0.185, y, 0.60), (0, 0, a.rnd.uniform(-8, 8)), (0.45, 1, 1)):
            a.tube([(0, 0, -0.012), (0, 0.002, -0.14), (0, 0.006, -0.185), (0, 0.075, -0.205)], 0.030, m, seg=12, fillet=0.035)
        a.box((-0.185, y, 0.595), (0.024, 0.012, 0.055), "PlasticBlue" if i % 2 else "PlasticYellow", bevel=0.003)
    for s in (-1, 1):
        a.hit(-0.27, 0.27, s * 0.865 - 0.02, s * 0.865 + 0.02, 0.0, 0.65)
        a.hit(-0.14, 0.14, s * 0.865 - 0.02, s * 0.865 + 0.02, 0.65, 1.68)
    a.hit(-0.22, 0.22, -0.80, 0.16, 0.92, 1.66)
    a.hit(-0.04, 0.04, 0.16, 0.76, 0.85, 1.66)
    a.hit(-0.20, 0.22, -0.84, 0.84, 0.32, 0.62)


@asset("WickerChair", (0.72, 0.70, 0.88))
def wicker_chair(a):
    """藤编圈椅：靠背和扶手一圈连着，坐垫+腰枕。"""
    def rail(t):                                                # t=-1..1 沿圈：两头是扶手前端，0是靠背正中。返回(x,y,顶高)
        s = abs(t)
        sg = 1 if t >= 0 else -1
        if s < 0.62:
            q = s / 0.62 * math.pi / 2
            x, y = -0.02 - 0.30 * math.cos(q), 0.305 * math.sin(q)
        else:
            x, y = -0.02 + (s - 0.62) / 0.38 * 0.30, 0.305
        top = 0.63 + 0.25 * (1 - (lambda k: k * k * (3 - 2 * k))(min(1, max(0, (s - 0.14) / 0.50)))) - 0.02 * max(0, s - 0.6) / 0.4
        return x, sg * y, top
    n, m = 60, 10
    for side, off in ((0, 0.0), (1, -0.022)):
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        g = []
        L = 0.0
        prev = None
        for i in range(n + 1):
            x, y, top = rail(i / n * 2 - 1)
            if prev:
                L += math.hypot(x - prev[0], y - prev[1])
            prev = (x, y)
            col = []
            for k in range(m + 1):
                v = k / m
                z = 0.27 + (top - 0.27) * v
                fl = 1 + 0.12 * max(0, (z - 0.40)) / 0.48 + off / 0.31
                col.append((bm.verts.new(((x + 0.02) * fl - 0.02 - 0.035 * max(0, z - 0.42) * (1 if x < -0.1 else 0), y * fl, z)), L, z))
            g.append(col)
        for i in range(n):
            for k in range(m):
                q = [g[i][k], g[i + 1][k], g[i + 1][k + 1], g[i][k + 1]]
                q = q if side == 1 else q[::-1]
                f = bm.faces.new([p[0] for p in q])
                for l, p in zip(f.loops, q):
                    l[uv].uv = (p[1], p[2])
        # 外圈法线朝外：t从-1(−Y)经靠背到+1(+Y)是顺时针
        bm.normal_update()
        c = sum((f.normal.dot(Vector((f.calc_center_median().x, f.calc_center_median().y, 0))) for f in bm.faces), 0.0)
        if (c > 0) != (side == 0):
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        a.merge(bm, "Wicker", 70.0)
    edge, low = [], []
    for i in range(n + 1):
        x, y, top = rail(i / n * 2 - 1)
        fl = 1 + 0.12 * (top - 0.40) / 0.48 - 0.035
        edge.append(((x + 0.02) * fl - 0.02 - 0.035 * max(0, top - 0.42) * (1 if x < -0.1 else 0), y * fl, top + 0.004))
        low.append(((x + 0.02) * 0.968 - 0.02, y * 0.968, 0.268))
    front = [(e[0] + 0.012, e[1], 0.29 + (0.60 - 0.29) * k) for e in (edge[-1],) for k in (0.9, 0.5, 0.0)]
    a.tube([(p[0], -p[1], p[2]) for p in front[::-1]] + edge + front, 0.019, "Wicker", seg=12, fillet=0.02)
    a.tube(low, 0.014, "WickerDark", seg=10)
    a.prism([(0.29, -0.31), (0.29, 0.31), (-0.10, 0.31), (-0.25, 0.20), (-0.31, 0.0), (-0.25, -0.20), (-0.10, -0.31)], 0.05, "Wicker", plane="xy", offset=0.335, bevel=0.010, seg=3)
    a.box((0.287, 0, 0.315), (0.022, 0.60, 0.10), "Wicker", bevel=0.008, seg=3)
    for sx, sy in ((1, 1), (1, -1), (-1, 1), (-1, -1)):         # 缠藤的腿+撑
        x, y = (0.275, sy * 0.275) if sx > 0 else (-0.235, sy * 0.195)
        a.tube([(x, y, 0.0), (x * 0.93, y * 0.96, 0.31)], 0.019, "WickerDark", seg=12)
        a.cyl((x, y, 0.0), (x, y, 0.012), 0.021, "Rubber", seg=12)
    for s in (-1, 1):
        a.tube([(0.268, s * 0.270, 0.13), (-0.230, s * 0.192, 0.13)], 0.010, "WickerDark", seg=8)
    a.rod((0.02, -0.232, 0.13), (0.02, 0.232, 0.13), 0.010, "WickerDark")
    a.cushion((0.060, 0, 0.415), (0.44, 0.50, 0.115), "LinenWhite", puff=0.026, round_=0.05, piping="LinenBeige", dent=0.012, wrinkle=0.006)
    with a.at((-0.165, 0, 0.610), (0, 0, 0)):
        a.pillow((0, 0, 0), (0.30, 0.38, 0.14), "LinenTeal", rot=(0, 78, 3))
    a.hit(-0.30, 0.32, -0.30, 0.30, 0.0, 0.45)
    a.hit(-0.36, -0.27, -0.28, 0.28, 0.45, 0.87)
    for s in (-1, 1):
        a.hit(-0.27, 0.29, s * 0.315 - 0.025, s * 0.315 + 0.025, 0.45, 0.65)


@asset("WickerTable", (0.55, 0.55, None))
def wicker_table(a):
    a.lathe([(0.0, 0.02), (0.195, 0.02), (0.200, 0.03), (0.180, 0.16), (0.172, 0.24), (0.185, 0.34), (0.225, 0.445), (0.215, 0.450), (0.0, 0.452)], "Wicker", seg=44, smooth=50)
    for z, r, m in ((0.035, 0.205, "WickerDark"), (0.24, 0.176, "WickerDark"), (0.452, 0.228, "WickerDark")):
        a.tube([(r * math.cos(2 * math.pi * i / 40), r * math.sin(2 * math.pi * i / 40), z) for i in range(40)], 0.013, m, seg=10, closed=True)
    for k in range(4):
        t = math.pi / 4 + k * math.pi / 2
        a.cyl((0.17 * math.cos(t), 0.17 * math.sin(t), 0.0), (0.17 * math.cos(t), 0.17 * math.sin(t), 0.025), 0.016, "Rubber", seg=14)
        a.cyl((0.20 * math.cos(t), 0.20 * math.sin(t), 0.462), (0.20 * math.cos(t), 0.20 * math.sin(t), 0.472), 0.012, "Rubber", seg=14)
    a.cyl((0, 0, 0.472), (0, 0, 0.482), 0.270, "GlassBlue", seg=64, bevel=0.003)
    a.tube([(0.2705 * math.cos(2 * math.pi * i / 64), 0.2705 * math.sin(2 * math.pi * i / 64), 0.477) for i in range(64)], 0.0045, "GlassFrost", seg=8, closed=True)
    from fam_home import book_stack, mug
    with a.at((0, 0, 0)):
        mug(a, 0.10, -0.09, 0.482, "GlossMint", r=0.034, h=0.075)
    book_stack(a, -0.06, 0.07, 0.482, 1, 30)
    a.hit(-0.19, 0.19, -0.19, 0.19, 0.0, 0.45)
    a.hit(-0.27, 0.27, -0.27, 0.27, 0.45, 0.485)


@asset("PlantStand", (0.40, 0.90, 1.10))
def plant_stand(a):
    """三层阶梯花架：前低后高。"""
    tiers = [(0.095, 0.185, 0.14), (0.0, 0.175, 0.43), (-0.10, 0.17, 0.72)]      # (中心x, 深, 高)
    for s in (-1, 1):
        y = s * 0.425
        a.tube([(0.188, y, 0.0), (0.188, y, 0.15), (-0.188, y, 0.735)], 0.0085, "MetalBlack", seg=10, fillet=0.03)
        a.rod((-0.188, y, 0.0), (-0.188, y, 0.735), 0.0085, "MetalBlack")
        for x, d, z in tiers:
            a.rod((-0.188, y, z - 0.012), (min(0.185, x + d / 2), y, z - 0.012), 0.0065, "MetalBlack")
        for x in (0.188, -0.188):
            a.cyl((x, y, 0), (x, y, 0.012), 0.012, "Rubber", seg=12)
    a.rod((-0.188, -0.425, 0.05), (-0.188, 0.425, 0.60), 0.005, "MetalBlack")
    a.rod((-0.188, 0.425, 0.05), (-0.188, -0.425, 0.60), 0.005, "MetalBlack")
    for x, d, z in tiers:
        for i in range(4):
            a.box((x + (i - 1.5) * d / 4, 0, z), (d / 4 - 0.008, 0.88, 0.016), "Oak", bevel=0.003, grain="y")
    z = 0.148
    q = pot(a, 0.085, -0.33, z, 0.070, 0.115, "Terracotta")
    plant_bush(a, 0.085, -0.33, q, 0.075, 0.13, 46, "LeafLight", 0.050)
    blooms(a, [((0.085 + 0.055 * math.cos(i * 2.4), -0.33 + 0.065 * math.sin(i * 2.4), q + 0.085 + 0.03 * (i % 3)), (math.cos(i * 2.4) * 0.6, math.sin(i * 2.4) * 0.6, 1), 0.019) for i in range(9)], "FlowerPink")
    q = pot(a, 0.095, -0.12, z, 0.062, 0.085, "Ceramic")
    plant_rosette(a, 0.095, -0.12, q, 0.072, "LeafLight")
    q = pot(a, 0.095, 0.07, z, 0.058, 0.080, "GlossMint")
    plant_rosette(a, 0.095, 0.07, q, 0.064, "Leaf")
    q = pot(a, 0.085, 0.30, z, 0.085, 0.125, "Wicker")
    plant_fern(a, 0.075, 0.30, q, 12, 0.112, "Leaf")
    z = 0.438
    q = pot(a, 0.0, -0.28, z, 0.085, 0.13, "Ceramic")
    plant_fern(a, 0.0, -0.28, q, 15, 0.165, "LeafLight")
    q = pot(a, 0.0, 0.02, z, 0.072, 0.12, "GlossCream")
    plant_bush(a, 0.0, 0.02, q, 0.10, 0.135, 60, "LeafDark", 0.060, 0.7)
    q = pot(a, 0.0, 0.29, z, 0.075, 0.12, "Terracotta")
    plant_trail(a, 0.0, 0.29, q + 0.01, 0.070, 9, 0.22, "LeafLight")
    plant_bush(a, 0.0, 0.29, q, 0.07, 0.07, 26, "Leaf", 0.05, 0.8)
    z = 0.728
    q = pot(a, -0.10, -0.31, z, 0.074, 0.12, "GlossBlue")
    plant_trail(a, -0.09, -0.31, q + 0.01, 0.062, 8, 0.24, "Leaf")
    plant_bush(a, -0.10, -0.31, q, 0.06, 0.085, 30, "Leaf", 0.055, 0.8)
    q = pot(a, -0.10, -0.04, z, 0.072, 0.115, "Concrete")
    plant_sword(a, -0.10, -0.04, q, 10, 0.27)
    q = pot(a, -0.10, 0.28, z, 0.080, 0.125, "Ceramic")
    plant_bush(a, -0.10, 0.28, q, 0.080, 0.18, 60, "Leaf", 0.052, 0.5)
    blooms(a, [((-0.10 + 0.075 * math.cos(i * 2.4), 0.28 + 0.08 * math.sin(i * 2.4), q + 0.12 + 0.028 * (i % 3)), (math.cos(i * 2.4) * 0.6, math.sin(i * 2.4) * 0.6, 1), 0.023) for i in range(10)], "FlowerRed")
    for x, d, z in tiers:
        a.hit(x - d / 2, x + d / 2, -0.44, 0.44, z - 0.01, z + 0.13)
    for s in (-1, 1):
        a.hit(-0.195, 0.10, s * 0.425 - 0.012, s * 0.425 + 0.012, 0.0, 0.45)


# ------------------------------------------------------------------ 露台
@asset("ParasolTable", (2.40, 2.40, 2.45), c1="CanvasGreen", c2="Canvas")
def parasol_table(a, c1, c2):
    """圆桌+八角遮阳伞(双色伞面、帽顶、垂边、伞骨)。"""
    n, R = 8, 1.20
    ze, za = 1.98, 2.36

    def surf(t, q):                                             # t=伞骨间角位置(0..n)，q=0中心..1边。两骨之间布往下兜
        k = t % 1.0
        ang = 2 * math.pi * t / n
        c0, c1_ = math.floor(t) * 2 * math.pi / n, (math.floor(t) + 1) * 2 * math.pi / n
        x = R * q * (math.cos(c0) * (1 - k) + math.cos(c1_) * k)
        y = R * q * (math.sin(c0) * (1 - k) + math.sin(c1_) * k)
        sag = 4 * k * (1 - k)
        inn = 1 - 0.05 * sag * q
        return Vector((x * inn, y * inn, za - (za - ze) * (q ** 1.12) - 0.030 * sag * q * (1.25 - q)))
    for seg in range(n):
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        nu, nq = 10, 9
        for side in (0, 1):
            g = [[bm.verts.new(surf(min(seg + i / nu, seg + 0.9999), 0.06 + 0.94 * j / nq) - Vector((0, 0, 0.003 * side))) for i in range(nu + 1)] for j in range(nq + 1)]
            drop = []
            for i in range(nu + 1):                             # 垂边：波浪下沿
                p = g[nq][i].co
                d = 0.135 + 0.028 * abs(math.sin(i / nu * 2 * math.pi))
                drop.append([bm.verts.new((p.x * (1 + 0.004 * k), p.y * (1 + 0.004 * k), p.z - d * k / 2)) for k in (1, 2)])
            def quad(v, c):
                f = bm.faces.new(v if side == 0 else v[::-1])
                for l, u in zip(f.loops, c if side == 0 else c[::-1]):
                    l[uv].uv = u
            for j in range(nq):
                for i in range(nu):
                    quad([g[j][i], g[j + 1][i], g[j + 1][i + 1], g[j][i + 1]], [(i * 0.09, j * 0.13), (i * 0.09, j * 0.13 + 0.13), (i * 0.09 + 0.09, j * 0.13 + 0.13), (i * 0.09 + 0.09, j * 0.13)])
            for i in range(nu):
                quad([g[nq][i], drop[i][0], drop[i + 1][0], g[nq][i + 1]], [(i * 0.09, 0), (i * 0.09, 0.07), (i * 0.09 + 0.09, 0.07), (i * 0.09 + 0.09, 0)])
                quad([drop[i][0], drop[i][1], drop[i + 1][1], drop[i + 1][0]], [(i * 0.09, 0.07), (i * 0.09, 0.14), (i * 0.09 + 0.09, 0.14), (i * 0.09 + 0.09, 0.07)])
        bm.normal_update()
        a.merge(bm, c1 if seg % 2 else c2, 60.0)
        # 伞骨、撑杆、骨上的包边
        p0, p1 = surf(seg, 0.05), surf(seg, 1.0)
        a.tube([p0 - Vector((0, 0, 0.016)), surf(seg, 0.5) - Vector((0, 0, 0.016)), p1 - Vector((0, 0, 0.014))], None, "Oak", flat=(0.016, 0.022))
        a.tube([surf(seg, 0.06) + Vector((0, 0, 0.002)), surf(seg, 0.35) + Vector((0, 0, 0.002)), surf(seg, 0.7) + Vector((0, 0, 0.002)), p1 + Vector((0, 0, 0.002))], None, c1, flat=(0.022, 0.003))
        mid = surf(seg, 0.52) - Vector((0, 0, 0.026))
        t = 2 * math.pi * seg / n
        a.tube([(0.045 * math.cos(t), 0.045 * math.sin(t), 1.86), mid], None, "Oak", flat=(0.014, 0.018))
        a.sphere(p1 + Vector((0, 0, -0.008)), 0.012, "PlasticWhite", seg=8)
    a.lathe([(0.27, 2.335), (0.16, 2.385), (0.03, 2.425), (0.0, 2.43)], c1, seg=8, smooth=20)                # 透气帽
    a.lathe([(0.0, 2.42), (0.028, 2.335), (0.26, 2.328)][::-1], c1, seg=8, smooth=20)
    a.lathe([(0, 2.40), (0.020, 2.41), (0.026, 2.43), (0.016, 2.445), (0, 2.45)], "Oak", seg=16, smooth=60)
    a.cyl((0, 0, 0.05), (0, 0, 2.42), 0.021, "Oak", seg=20)
    a.cyl((0, 0, 1.83), (0, 0, 1.89), 0.042, "MetalWhite", seg=24)
    a.cyl((0, 0, 2.27), (0, 0, 2.32), 0.038, "MetalWhite", seg=24)
    a.cyl((0, 0, 1.38), (0, 0, 1.42), 0.027, "Brass", seg=20)
    a.tube([(0.02, 0, 1.40), (0.06, 0, 1.40), (0.075, 0, 1.36)], 0.005, "Brass", seg=8, fillet=0.01)
    # 桌：条板圆桌面+十字腿；伞座
    r = 0.55
    m = 11
    for i in range(m):
        y = (i - (m - 1) / 2) * 2 * r / m
        w = 2 * r / m - 0.008
        hx = math.sqrt(max(0.0, (r - 0.045) ** 2 - y * y))
        if abs(y) < 0.03:
            for s in (-1, 1):
                a.box((s * (hx + 0.035) / 2, y, 0.727), (hx - 0.035, w, 0.022), "Oak", bevel=0.003, grain="x")
        elif hx > 0.06:
            a.box((0, y, 0.727), (2 * hx, w, 0.022), "Oak", bevel=0.003, grain="x")
    a.lathe([(r - 0.055, 0.712), (r, 0.712), (r, 0.742), (r - 0.055, 0.742), (r - 0.055, 0.712)], "Oak", seg=56, smooth=30)
    a.tube([((r - 0.07) * math.cos(2 * math.pi * i / 40), (r - 0.07) * math.sin(2 * math.pi * i / 40), 0.695) for i in range(40)], None, "Oak", closed=True, flat=(0.020, 0.035))
    for k in range(2):
        a.box((0, 0, 0.696), (0.96 if k == 0 else 0.045, 0.045 if k == 0 else 0.96, 0.034), "Oak", bevel=0.003)
    for k in range(4):
        t = math.pi / 4 + k * math.pi / 2
        a.tube([(0.44 * math.cos(t), 0.44 * math.sin(t), 0.0), (0.40 * math.cos(t), 0.40 * math.sin(t), 0.70)], None, "Oak", flat=(0.045, 0.045))
        a.tube([(0.42 * math.cos(t), 0.42 * math.sin(t), 0.24), (0.06 * math.cos(t), 0.06 * math.sin(t), 0.24)], None, "Oak", flat=(0.022, 0.035))
    a.cyl((0, 0, 0), (0, 0, 0.055), 0.235, "CastIron", seg=48, bevel=0.012)
    a.cyl((0, 0, 0.05), (0, 0, 0.30), 0.030, "CastIron", seg=20)
    a.cyl((0.03, 0, 0.22), (0.065, 0, 0.22), 0.006, "Steel", seg=8)
    # 桌上：果汁、杯子、盘子、小花
    from fam_home import bowl
    z = 0.742
    for x, y, m_ in ((0.26, -0.20, "FruitOrange"), (-0.24, 0.26, "GlossMint")):
        a.lathe([(0, 0.008), (0.026, 0.008), (0.031, 0.085), (0, 0.085)], m_, seg=20, center=(x, y, z))
        a.lathe([(0, 0), (0.029, 0), (0.034, 0.125), (0.031, 0.125), (0.027, 0.008)], "Glass", seg=24, center=(x, y, z))
        a.rod((x + 0.01, y, z + 0.01), (x - 0.022, y + 0.01, z + 0.18), 0.003, "PlasticRed", seg=6)
    for x, y in ((0.33, 0.12), (-0.33, -0.10)):
        a.lathe([(0, 0), (0.05, 0), (0.095, 0.012), (0.098, 0.014), (0.095, 0.016), (0.05, 0.005), (0, 0.005)], "Ceramic", seg=36, center=(x, y, z), smooth=60)
        a.box((x + 0.0, y, z + 0.016), (0.09, 0.05, 0.022), "Bread", bevel=0.009, seg=3, rot=(0, 0, 25))
    bowl(a, 0.04, 0.24, z, "Ceramic", r=0.10, h=0.055)
    a.hit_capsule((0, 0, 0.1), (0, 0, 2.35), 0.035)
    a.hit(-0.50, 0.50, -0.50, 0.50, 0.68, 0.745)
    a.hit(-0.20, 0.20, -0.20, 0.20, 0.0, 0.06)
    for k in range(2):
        with a.at(rot=(0, 0, 45 + 90 * k)):
            a.hit(-0.45, 0.45, -0.03, 0.03, 0.0, 0.68)


@asset("PatioChair", (0.62, 0.60, 0.85))
def patio_chair(a):
    """铝管框特斯林网布椅，柚木扶手。"""
    prof = [(0.295, 0.405), (0.26, 0.425), (0.05, 0.400), (-0.12, 0.385), (-0.175, 0.43), (-0.245, 0.65), (-0.295, 0.845)]
    for s in (-1, 1):
        y = s * 0.235
        a.tube([(x, y, z) for x, z in prof], 0.0125, "MetalDark", seg=12, fillet=0.07)
        a.tube([(0.285, s * 0.285, 0.0), (0.245, s * 0.283, 0.615), (-0.215, s * 0.283, 0.610), (-0.235, s * 0.283, 0.60)], 0.0125, "MetalDark", seg=12, fillet=0.05)
        a.tube([(-0.295, s * 0.285, 0.0), (-0.14, s * 0.283, 0.605)], 0.0125, "MetalDark", seg=12, fillet=0.05)
        a.tube([(0.255, s * 0.283, 0.632), (-0.05, s * 0.283, 0.636), (-0.245, s * 0.283, 0.622)], None, "Oak", flat=(0.050, 0.020), fillet=0.06)
        for x, z in ((0.262, 0.41), (-0.188, 0.42)):
            a.rod((x, s * 0.225, z), (x, s * 0.285, z), 0.009, "MetalDark")
        a.rod((-0.235, s * 0.225, 0.615), (-0.235, s * 0.285, 0.615), 0.008, "MetalDark")
        for x in (0.285, -0.295):
            a.cyl((x, s * 0.285, 0.0), (x, s * 0.285, 0.014), 0.0165, "Rubber", seg=14)
    a.tube([(x * 0.985, 0, z + 0.004) for x, z in prof], None, "LinenCharcoal", flat=(0.465, 0.004), fillet=0.07)
    for s in (-1, 1):                                           # 网布卷边
        a.tube([(x * 0.985, s * 0.212, z + 0.0085) for x, z in prof], None, "LinenGrey", flat=(0.008, 0.003), fillet=0.07)
    for x, z in (prof[0], prof[-1]):
        a.rod((x, -0.235, z), (x, 0.235, z), 0.0125, "MetalDark", seg=12)
    a.rod((0.05, -0.235, 0.385), (0.05, 0.235, 0.385), 0.009, "MetalDark")
    a.hit(-0.18, 0.30, -0.25, 0.25, 0.36, 0.44)
    with slope(a, (-0.165, 0.42), (-0.295, 0.85)):
        a.hit(-0.02, 0.02, -0.25, 0.25, -0.225, 0.225)
    for s in (-1, 1):
        a.hit(-0.25, 0.27, s * 0.283 - 0.025, s * 0.283 + 0.025, 0.0, 0.645)


@asset("Sunlounger", (1.95, 0.70, 0.95))
def sunlounger(a):
    """柚木躺椅：头在-X，靠背支起，软垫、头枕、搭着的浴巾。"""
    zf = 0.30
    px = -0.13                                                  # 靠背转轴
    for s in (-1, 1):
        a.box((0.0, s * 0.325, zf), (1.92, 0.032, 0.070), "Oak", bevel=0.005)
    for x in (-0.945, 0.958):
        a.box((x, 0, zf), (0.032, 0.62, 0.070), "Oak", bevel=0.005)
    for x in (-0.50, 0.70):
        for s in (-1, 1):
            z0 = 0.0 if x > 0 else 0.04                         # 头端有轮子，腿不落地
            a.span(x - 0.03, x + 0.03, s * 0.295 - 0.017, s * 0.295 + 0.017, z0, 0.30, "Oak", bevel=0.005, grain="z")
        a.box((x, 0, 0.14), (0.034, 0.56, 0.045), "Oak", bevel=0.004)
    for s in (-1, 1):                                           # 头端轮子
        a.cyl((-0.50, s * 0.318, 0.085), (-0.50, s * 0.345, 0.085), 0.085, "Rubber", seg=32, bevel=0.006)
        a.cyl((-0.50, s * 0.316, 0.085), (-0.50, s * 0.348, 0.085), 0.058, "Oak", seg=28)
        a.cyl((-0.50, s * 0.346, 0.085), (-0.50, s * 0.350, 0.085), 0.012, "Brass", seg=14)
    a.rod((-0.50, -0.33, 0.085), (-0.50, 0.33, 0.085), 0.009, "Steel")
    n = 13
    for i in range(n):                                          # 座面条板
        a.box((px + 0.05 + (i + 0.5) * (0.93 - px - 0.05) / n, 0, zf + 0.026), (0.062, 0.612, 0.016), "Oak", bevel=0.003, grain="y")
    p0, p1 = (px - 0.01, zf + 0.030), (-0.715, 0.855)
    L = math.hypot(p0[0] - p1[0], p1[1] - p0[1])
    with slope(a, p0, p1):
        for s in (-1, 1):
            a.box((-0.022, s * 0.270, 0), (0.030, 0.034, L), "Oak", bevel=0.004, grain="z")
        for i in range(9):
            a.box((0.0, 0, -L / 2 + (i + 0.5) * L / 9), (0.016, 0.585, 0.062), "Oak", bevel=0.003, grain="y")
        for i, (z0, z1) in enumerate(((-L / 2 + 0.02, 0.0), (0.005, L / 2 + 0.01))):    # 靠背两段垫
            a.cushion((0.052, 0, (z0 + z1) / 2), (z1 - z0, 0.585, 0.095), "CanvasBlue", puff=0.018, round_=0.04, rot=(0, 90, 0), piping="Canvas", wrinkle=0.004)
        a.cushion((0.118, 0, L / 2 - 0.105), (0.17, 0.44, 0.085), "Canvas", puff=0.022, round_=0.035, rot=(0, 90, 0), piping="CanvasBlue", wrinkle=0.005)
        for s in (-1, 1):
            a.tube([(0.06, s * 0.15, L / 2 + 0.02), (0.02, s * 0.15, L / 2 + 0.045), (-0.02, s * 0.15, L / 2 + 0.01), (-0.04, s * 0.15, L / 2 - 0.12)], None, "Canvas", flat=(0.03, 0.003), fillet=0.02)
    for s in (-1, 1):                                           # 靠背撑杆
        a.tube([(-0.50, s * 0.235, 0.64), (-0.72, s * 0.235, zf + 0.01)], None, "Oak", flat=(0.024, 0.030))
    a.box((-0.72, 0, zf), (0.030, 0.62, 0.030), "Oak", bevel=0.003)
    c0, c1 = px + 0.045, 0.955
    for i in range(3):
        w = (c1 - c0) / 3
        a.cushion((c0 + (i + 0.5) * w, 0, zf + 0.082), (w - 0.004, 0.585, 0.095), "CanvasBlue", puff=0.018, round_=0.04, piping="Canvas", wrinkle=0.004)
    top = zf + 0.130                                            # 浴巾：搭过脚端一侧
    a.cloth((0.42, 0.86), (0.66, 0.0, top + 0.012), [(c0, c1, -0.295, 0.295, 0.30, top), (-0.95, 0.96, -0.325, 0.325, zf - 0.035, zf + 0.036)], "CottonWhite", res=0.03, frames=50, thick=0.008, stiff=0.6, crumple=0.016,
            pin=lambda x, y: abs(y) < 0.12 and abs(x) < 0.10)
    a.box((0.28, -0.10, top + 0.012), (0.15, 0.21, 0.022), "LacRed", bevel=0.002, rot=(0, 0, 14))        # 倒扣的书
    with a.at((0.28, -0.10, top + 0.0235), (0, 0, 14)):
        a.picture("Books/cover6", (0, 0, 0), 0.20, 0.145, face="+z")
    a.hit(px, 0.97, -0.34, 0.34, 0.20, 0.43)
    with slope(a, p0, p1):
        a.hit(-0.04, 0.10, -0.30, 0.30, -L / 2, L / 2)
    a.hit(-0.96, px, -0.34, 0.34, 0.26, 0.34)
    for x in (-0.50, 0.70):
        a.hit(x - 0.04, x + 0.04, -0.33, 0.33, 0.0, 0.26)


@asset("TeaTable", (0.70, 1.20, None))
def tea_table(a):
    """矮茶桌：厚板桌面、板腿、干泡茶盘、壶、盖碗、公道杯、品茗杯、茶罐。"""
    for i in range(4):
        a.box((-0.2625 + i * 0.175, 0, 0.428), (0.1742, 1.20, 0.044), "Walnut", bevel=0.005, seg=3, grain="y")
    for s in (-1, 1):
        a.box((0, s * 0.50, 0.205), (0.56, 0.045, 0.41), "Walnut", bevel=0.005, grain="z")
        a.box((0, s * 0.50, 0.022), (0.62, 0.070, 0.044), "Walnut", bevel=0.006)
        a.box((0, s * 0.50, 0.395), (0.60, 0.065, 0.030), "Walnut", bevel=0.004)
    a.box((0, 0, 0.16), (0.10, 1.06, 0.030), "Walnut", bevel=0.005)
    for s in (-1, 1):                                           # 穿榫头
        a.box((0, s * 0.540, 0.16), (0.07, 0.035, 0.022), "Walnut", bevel=0.003)
    z = 0.450
    a.box((0.0, 0.0, z + 0.0012), (0.26, 1.195, 0.0022), "LinenBeige", bevel=0.0008)
    # 茶盘(竹制带排水缝)
    a.prism(rounded_rect(0.30, 0.50, 0.02), 0.030, "Ebony", plane="xy", offset=z + 0.018, bevel=0.005, loc=(0.02, -0.05, 0), grain="y")
    for i in range(9):
        a.box((0.02 + (i - 4) * 0.028, -0.05, z + 0.0345), (0.020, 0.45, 0.006), "OakDark", bevel=0.002, grain="y")
    zt = z + 0.0375

    def teapot(x, y, mat="Terracotta", k=1.0, rot=0):
        with a.at((x, y, zt), (0, 0, rot), k):
            a.lathe([(0, 0), (0.030, 0), (0.033, 0.004), (0.050, 0.020), (0.056, 0.040), (0.048, 0.062), (0.032, 0.072), (0, 0.073)], mat, seg=36, smooth=60)
            a.lathe([(0.033, 0.070), (0.034, 0.074), (0.022, 0.082), (0.006, 0.085), (0.005, 0.089), (0.010, 0.095), (0.007, 0.102), (0, 0.103)], mat, seg=28, smooth=60)
            a.tube([(0, 0.048, 0.028), (0, 0.072, 0.040), (0, 0.088, 0.066)], 0.0085, mat, seg=12, fillet=0.02)
            a.tube([(0, -0.045, 0.060), (0, -0.082, 0.064), (0, -0.086, 0.030), (0, -0.050, 0.020)], 0.0055, mat, seg=10, fillet=0.018)

    def cup(x, y, zz, mat="Ceramic", r=0.030, h=0.036, tea=True):
        a.lathe([(0, 0), (r * 0.48, 0), (r * 0.50, 0.005), (r * 0.85, h * 0.5), (r, h), (r - 0.0022, h), (r * 0.80, h * 0.5), (r * 0.4, 0.007), (0, 0.006)], mat, seg=24, center=(x, y, zz), smooth=60)
        if tea:
            a.lathe([(r * 0.93, h * 0.76), (0, h * 0.765)], "Bread", seg=20, center=(x, y, zz))
    teapot(0.0, -0.17, rot=12)
    a.lathe([(0, 0), (0.046, 0), (0.060, 0.006), (0.062, 0.009), (0.030, 0.006), (0, 0.006)], "Ceramic", seg=32, center=(0.055, 0.02, zt), smooth=60)            # 盖碗+托
    cup(0.055, 0.02, zt + 0.006, r=0.044, h=0.050, tea=False)
    a.lathe([(0.041, 0.052), (0.030, 0.062), (0.012, 0.068), (0.013, 0.076), (0.016, 0.080), (0, 0.081)], "Ceramic", seg=28, center=(0.055, 0.02, zt), smooth=60)
    a.lathe([(0, 0), (0.030, 0), (0.036, 0.04), (0.033, 0.075), (0.036, 0.082), (0.033, 0.082), (0.030, 0.073), (0.032, 0.04), (0.027, 0.004), (0, 0.004)], "Glass", seg=28, center=(-0.06, 0.04, zt), smooth=60)      # 公道杯
    a.lathe([(0, 0.005), (0.027, 0.005), (0.0315, 0.04), (0, 0.041)], "Bread", seg=24, center=(-0.06, 0.04, zt))
    a.tube([(-0.06, 0.075, zt + 0.065), (-0.06, 0.098, zt + 0.062), (-0.06, 0.098, zt + 0.025), (-0.06, 0.073, zt + 0.022)], 0.0035, "Glass", seg=8, fillet=0.012)
    for x, y in ((0.12, -0.16), (0.12, -0.085), (0.115, 0.13)):
        cup(x, y, zt)
    for x, y in ((0.24, -0.30), (0.245, 0.12), (-0.24, -0.12), (-0.235, 0.20)):     # 桌上的客杯+杯托
        a.cyl((x, y, z), (x, y, z + 0.006), 0.044, "Ebony", seg=28)
        cup(x, y, z + 0.006, "GlossMint" if y > 0 else "Ceramic")
    with a.at((-0.02, 0.36, 0)):                                # 电陶炉+铁壶
        a.cyl((0, 0, z), (0, 0, z + 0.050), 0.095, "PlasticBlack", seg=40, bevel=0.008)
        a.cyl((0, 0, z + 0.049), (0, 0, z + 0.054), 0.080, "GlossBlack", seg=40)
        a.cyl((0.092, 0, z + 0.025), (0.104, 0, z + 0.025), 0.012, "Steel", seg=16)
        zz = z + 0.054
        a.lathe([(0, 0), (0.060, 0), (0.075, 0.012), (0.085, 0.045), (0.074, 0.080), (0.042, 0.098), (0, 0.100)], "CastIron", seg=40, center=(0, 0, zz), smooth=60)
        a.lathe([(0.044, 0.096), (0.045, 0.101), (0.012, 0.110), (0.008, 0.116), (0.012, 0.124), (0, 0.128)], "CastIron", seg=28, center=(0, 0, zz), smooth=60)
        a.tube([(0.066, 0, zz + 0.040), (0.098, 0, zz + 0.060), (0.112, 0, zz + 0.088)], 0.011, "CastIron", seg=12, fillet=0.02)
        a.tube([(0.0, -0.066, zz + 0.082), (0.0, -0.070, zz + 0.15), (0.0, 0.0, zz + 0.185), (0.0, 0.070, zz + 0.15), (0.0, 0.066, zz + 0.082)], 0.0055, "CastIron", seg=10, fillet=0.05)
    for y, m, h in ((-0.42, "GlossBlue", 0.095), (-0.50, "Ceramic", 0.075)):          # 茶叶罐
        a.lathe([(0, 0), (0.033, 0), (0.037, 0.006), (0.037, h * 0.75), (0.031, h * 0.80), (0, h * 0.80)], m, seg=28, center=(-0.10, y, z), smooth=50)
        a.lathe([(0.036, h * 0.78), (0.037, h * 0.82), (0.036, h * 0.98), (0.030, h), (0, h)], "Oak", seg=28, center=(-0.10, y, z), smooth=50)
    a.lathe([(0, 0), (0.020, 0), (0.022, 0.07), (0.019, 0.07), (0.018, 0.004), (0, 0.004)], "Oak", seg=18, center=(-0.02, -0.40, z))                              # 茶则筒
    for i in range(4):
        a.rod((-0.02, -0.40 + 0.002 * i, z + 0.005), (-0.02 + 0.016 * math.cos(i * 1.6), -0.40 + 0.016 * math.sin(i * 1.6), z + 0.14), 0.0026, "OakDark", seg=6)
    a.hit(-0.35, 0.35, -0.60, 0.60, 0.40, 0.46)
    for s in (-1, 1):
        a.hit(-0.31, 0.31, s * 0.50 - 0.035, s * 0.50 + 0.035, 0.0, 0.40)


@asset("FlowerBox", (0.40, 1.20, 0.80))
def flower_box(a):
    """防腐木花箱，满满一箱矮牵牛/天竺葵，前沿垂下来。"""
    H = 0.42
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.box((sx * 0.149, sy * 0.538, 0.21), (0.052, 0.052, 0.42), "PlankDark", bevel=0.004, grain="z")
    for k in range(4):
        z = 0.095 + k * 0.094
        for s in (-1, 1):
            a.box((s * 0.160, 0, z), (0.020, 1.10, 0.088), "Plank", bevel=0.004, grain="y")
            a.box((0, s * 0.548, z), (0.30, 0.020, 0.088), "Plank", bevel=0.004, grain="x")
            for y in (-0.535, 0.535):
                bolt(a, (s * 0.175, y, z), "+x" if s > 0 else "-x", 0.005, "Steel", 0.002)
    for s in (-1, 1):
        a.box((s * 0.155, 0, H + 0.016), (0.065, 1.17, 0.022), "PlankDark", bevel=0.004, grain="y")
        a.box((0, s * 0.555, H + 0.016), (0.245, 0.060, 0.022), "PlankDark", bevel=0.004, grain="x")
    a.box((0, 0, 0.36), (0.29, 1.07, 0.05), "Soil", bevel=0.012, seg=3)
    R = a.rnd
    greens = {"Leaf": [], "LeafLight": [], "LeafDark": []}
    flowers = {"FlowerPink": [], "FlowerRed": [], "FlowerWhite": [], "FlowerYellow": []}
    order = ["FlowerPink", "FlowerWhite", "FlowerRed", "FlowerPink", "FlowerYellow", "FlowerRed", "FlowerWhite"]
    for c in range(7):                                          # 七簇
        y = -0.46 + c * 0.153
        h = 0.29 + 0.06 * (c % 2) + R.uniform(-0.02, 0.02)
        m = "Leaf" if c % 3 == 0 else "LeafLight" if c % 3 == 1 else "LeafDark"
        for i in range(70):
            t, e = R.uniform(0, 6.283), math.acos(R.uniform(-0.05, 1))
            k = R.uniform(0.35, 1.0)
            d = Vector((math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)))
            p = Vector((d.x * 0.13 * k, y + d.y * 0.105 * k, 0.39 + h * k * (0.15 + 0.85 * d.z)))
            l = R.uniform(0.045, 0.07)
            greens[m].append((p, d + Vector((0, 0, 0.35)), l, l * 0.72))
        for i in range(15):
            t, e = R.uniform(0, 6.283), math.acos(R.uniform(0.15, 1))
            d = Vector((math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)))
            p = Vector((d.x * 0.155, y + d.y * 0.115, 0.41 + h * (0.15 + 0.90 * d.z) + 0.03))
            flowers[order[c]].append((p, d + Vector((0.15, 0, 0.4)), R.uniform(0.021, 0.029)))
            a.tube([(p.x * 0.35, y + (p.y - y) * 0.35, 0.40), (p.x * 0.85, y + (p.y - y) * 0.85, p.z - 0.05), p], 0.0017, "Leaf", seg=4, fillet=0.03, caps=False)
        for i in range(4):
            t = R.uniform(0, 6.283)
            a.tube([(0, y, 0.38), (0.05 * math.cos(t), y + 0.05 * math.sin(t), 0.38 + h * 0.5), (0.09 * math.cos(t), y + 0.08 * math.sin(t), 0.38 + h * 0.8)], 0.003, "LeafDark", seg=5, fillet=0.05, caps=False)
    for i in range(9):                                          # 前后沿垂蔓
        s = 1 if i % 3 else -1
        y = -0.50 + i * 0.125
        L = R.uniform(0.10, 0.24)
        pts = [Vector((s * 0.08, y, 0.42)), Vector((s * 0.165, y + 0.01, 0.475)), Vector((s * 0.186, y + 0.015, 0.42)), Vector((s * 0.181, y + R.uniform(-0.03, 0.03), 0.42 - L))]
        a.tube(pts, 0.0022, "Leaf", seg=5, fillet=0.03, caps=False)
        for k in range(int(L / 0.022)):
            p = pts[2].lerp(pts[3], (k + 0.3) / (L / 0.022))
            greens["LeafLight"].append((p, (s * 0.25, 1 if k % 2 else -1, 0.2), 0.040, 0.032))
            if k % 3 == 1:
                flowers["FlowerPink"].append((p - Vector((s * 0.016, 0, 0)), (s, R.uniform(-0.4, 0.4), 0.3), 0.018))
    for m, items in greens.items():
        leaf_cloud(a, items, m, droop=0.6)
    for m, items in flowers.items():
        blooms(a, items, m, center="FlowerYellow" if m != "FlowerYellow" else "LeatherBrown")
    a.hit(-0.18, 0.18, -0.58, 0.58, 0.0, 0.45)


@asset("TerracePlanter", (0.60, 0.60, 1.60))
def terrace_planter(a):
    """方形纤维水泥花盆+橄榄树，树脚铺草花。"""
    H = 0.50
    prof = [(0.170, 0.0), (0.170, 0.025), (0.185, 0.025), (0.225, H - 0.06), (0.236, H - 0.055), (0.238, H), (0.205, H), (0.200, H - 0.06)]
    bm = bmesh.new()
    rows = []
    for r, z in prof:
        rows.append([bm.verts.new((x, y, z)) for x, y in rounded_rect(2 * r, 2 * r, 0.028, 4)])
    for A, B in zip(rows, rows[1:]):
        for i in range(len(A)):
            j = (i + 1) % len(A)
            bm.faces.new([A[i], A[j], B[j], B[i]])
    bm.faces.new(rows[0][::-1])
    bm.normal_update()
    a.box_uv(bm, "z")
    a.merge(bm, "Concrete", 30.0)
    a.box((0, 0, H - 0.055), (0.405, 0.405, 0.03), "Soil", bevel=0.008)
    R = a.rnd
    for i in range(46):                                         # 面上的卵石
        x, y = R.uniform(-0.185, 0.185), R.uniform(-0.185, 0.185)
        a.sphere((x, y, H - 0.037), R.uniform(0.011, 0.019), R.choice(["QuartzGrey", "Quartz", "Concrete"]), seg=8, scale=(1, R.uniform(0.7, 1), 0.6))
    z0 = H - 0.05
    # 主干(扭两下)、三级分枝
    trunk = [Vector((0.0, 0.0, z0)), Vector((0.018, 0.012, z0 + 0.16)), Vector((-0.012, 0.022, z0 + 0.32)), Vector((0.008, 0.0, z0 + 0.46))]
    a.tube([trunk[0], trunk[0] + Vector((0.004, 0.003, 0.05))], 0.034, "PlankGrey", seg=12)
    a.tube(trunk, 0.023, "PlankGrey", seg=12, fillet=0.10)
    a.tube([trunk[0] + Vector((0.02, -0.01, 0)), trunk[1] + Vector((0.012, -0.010, 0)), trunk[2] + Vector((0.012, -0.004, 0))], 0.014, "PlankGrey", seg=10, fillet=0.10)
    leaves = {"Leaf": [], "LeafLight": [], "LeafDark": []}
    cz, rx, rz = 1.225, 0.300, 0.375                            # 树冠椭球
    tips = []
    for b in range(9):
        t = b * 2.399
        e = 0.35 + 0.85 * ((b % 3) / 2.0)
        base = trunk[3].lerp(trunk[2], 0.12 * (b % 4))
        d = Vector((math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)))
        mid = base + d * 0.17
        a.tube([base, mid], 0.0095, "PlankGrey", seg=8)
        for k in range(4):
            q = t + (k - 1.5) * 0.8
            h = R.uniform(-0.62, 0.86)
            q, o = q + R.uniform(-0.6, 0.6), math.sqrt(1 - h * h) * math.sqrt(R.uniform(0.03, 0.85))
            tip = Vector((rx * o * math.cos(q), rx * o * math.sin(q), cz + rz * h))
            a.tube([mid, mid.lerp(tip, 0.5) + Vector((0, 0, 0.03)), tip], 0.0042, "PlankGrey", seg=6, fillet=0.05, caps=False)
            tips.append((mid, tip))
    for mid, tip in tips:                                       # 细枝两侧对生窄叶
        for s in range(4):
            off = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-0.5, 1))).normalized()
            p0 = mid.lerp(tip, R.uniform(0.45, 1.0))
            p1 = p0 + off * R.uniform(0.07, 0.13)
            v = Vector((p1.x / rx, p1.y / rx, (p1.z - cz) / rz))
            if v.length > 0.95:
                v = v.normalized() * 0.95
                p1 = Vector((v.x * rx, v.y * rx, cz + v.z * rz))
            a.tube([p0, p1], 0.0018, "PlankDark", seg=4, caps=False)
            d = (p1 - p0).normalized()
            side = d.cross(Vector((0, 0, 1)))
            side = side.normalized() if side.length > 0.01 else Vector((1, 0, 0))
            m = R.choice(["Leaf", "LeafLight", "Leaf", "LeafDark"])
            for k in range(6):
                p = p0.lerp(p1, (k + 0.5) / 6)
                for o in (-1, 1):
                    l = R.uniform(0.036, 0.052)
                    leaves[m].append((p, side * o + d * 0.7 + Vector((0, 0, R.uniform(-0.1, 0.5))), l, l * 0.27))
            leaves[m].append((p1, d, 0.045, 0.012))
    for m, items in leaves.items():
        leaf_cloud(a, items, m, droop=0.3)
    for i in range(16):                                         # 橄榄果
        mid, tip = tips[(i * 5) % len(tips)]
        p = mid.lerp(tip, 0.9)
        a.sphere(p + Vector((0.01, 0.008, -0.014)), 0.0085, "FruitPurple" if i % 3 == 0 else "FruitGreen", seg=8, scale=(1, 1, 1.3))
    for x, y in ((0.14, 0.13), (-0.13, 0.14), (0.13, -0.14), (-0.14, -0.12)):       # 盆角地被
        plant_bush(a, x, y, H - 0.05, 0.065, 0.085, 26, "LeafLight", 0.036, 0.6)
        blooms(a, [((x + 0.03 * math.cos(i * 2.1), y + 0.03 * math.sin(i * 2.1), H + 0.035), (math.cos(i * 2.1) * 0.5, math.sin(i * 2.1) * 0.5, 1), 0.013) for i in range(4)], "FlowerWhite")
    a.hit(-0.235, 0.235, -0.235, 0.235, 0.0, H)
    a.hit_capsule((0, 0, H), (0, 0, 0.95), 0.04)
    a.hit_capsule((0, 0, 1.15), (0, 0, 1.30), 0.20)
