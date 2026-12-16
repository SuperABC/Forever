# 车站/机场/港口设备：候车椅、自助机、大屏、安检、柜台、行李。占地尺寸是布局代码写死过的，用dims锁住。
# 坐标约定见flib.py：+X正面(旅客一侧)、-X背面，原点底面中心。安检机/安检门/闸机人沿X走。
import math

import bmesh
from mathutils import Vector

import flib
from flib import asset, rounded_rect


# ------------------------------------------------------------------ 公用小件(屋顶家族也用)
def crop(a, tile, part, center, width, height, **kw):
    """只贴图块的一部分，part=(左,上,右,下)占图块的比例。"""
    atlas, u0, v0, u1, v1 = flib.PRINTS[tile]
    flib.PRINTS["_crop"] = [atlas, u0 + (u1 - u0) * part[0], v0 + (v1 - v0) * part[1], u0 + (u1 - u0) * part[2], v0 + (v1 - v0) * part[3]]
    a.picture("_crop", center, width, height, **kw)


def bolt(a, p, normal="+x", r=0.006, mat="Chrome", h=0.004):
    """六角螺栓头。"""
    n = flib.dirvec(normal)
    a.cyl(Vector(p) - n * 0.001, Vector(p) + n * h, r, mat, seg=6, bevel=0.0008, smooth=20)


def rim(a, x0, x1, y0, y1, z0, z1, t, mat, bevel=0.002):
    """yz平面里的矩形边框：外沿y0..y1、z0..z1，边宽t，厚x0..x1。"""
    for p in ((y0, y0 + t, z0, z1), (y1 - t, y1, z0, z1), (y0 + t, y1 - t, z0, z0 + t), (y0 + t, y1 - t, z1 - t, z1)):
        a.span(x0, x1, *p, mat, bevel=bevel)


def slope(a, p0, p1, y=0.0):
    """xz平面里从p0(下)到p1(上)的斜面：局部原点在中点，+X=法线，+Z沿坡向上。"""
    dx, dz = p1[0] - p0[0], p1[1] - p0[1]
    return a.at(((p0[0] + p1[0]) / 2, y, (p0[1] + p1[1]) / 2), (0, math.degrees(math.atan2(dx, dz)), 0))


def louvers(a, x, y0, y1, z0, z1, n, mat, depth=0.025, ang=35, back="Black", t=0.002):
    """朝+X的一片百叶：黑底+斜片，外沿在x。"""
    if back:
        a.span(x - depth - 0.004, x - depth, y0, y1, z0, z1, back, bevel=0.0)
    for i in range(n):
        z = z0 + (z1 - z0) * (i + 0.5) / n
        a.box((x - depth * 0.5, (y0 + y1) / 2, z), (depth / math.cos(math.radians(ang)) * 0.98, y1 - y0, t), mat, bevel=0.0005, seg=1, rot=(0, ang, 0), grain="y")


def caster(a, x, y, r=0.04, mat="Rubber", fork="Galvanized", z=0.0, turn=0.0):
    """万向轮：轮、叉、转盘。"""
    with a.at((x, y, z), (0, 0, turn)):
        a.cyl((-0.02, -0.013, r), (-0.02, 0.013, r), r, mat, seg=20, bevel=0.004)
        a.cyl((-0.02, -0.0145, r), (-0.02, 0.0145, r), r * 0.45, "PlasticGrey", seg=14)
        for s in (-1, 1):
            a.prism([(-0.032, r - 0.012), (-0.008, r - 0.012), (0.018, r * 2 + 0.012), (-0.018, r * 2 + 0.012)], 0.003, fork, plane="xz", offset=s * 0.019, bevel=0.0005)
        a.box((0, 0, r * 2 + 0.012), (0.045, 0.045, 0.004), fork, bevel=0.001)


def level_feet(a, dx, dy, h, r=0.022):
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.cyl((sx * dx, sy * dy, 0), (sx * dx, sy * dy, 0.012), r, "Rubber", seg=16)
            a.cyl((sx * dx, sy * dy, 0.011), (sx * dx, sy * dy, h), r * 0.35, "Galvanized", seg=10)


def monitor(a, x, y, z, rot=0.0, tile="Screens/desk2", w=0.50, body="PlasticBlack", tilt=6):
    """台式显示器，朝+X(rot=180朝-X)。"""
    h = w * 0.6
    with a.at((x, y, z), (0, 0, rot)):
        a.prism(rounded_rect(0.17, 0.22, 0.03), 0.010, body, plane="xy", offset=0.005, bevel=0.003)
        a.box((-0.035, 0, 0.10), (0.018, 0.05, 0.19), body, bevel=0.005, rot=(0, -6, 0))
        with a.at((0, 0, 0.11 + h / 2), (0, -tilt, 0)):
            a.box((-0.008, 0, 0), (0.018, w, h), body, bevel=0.005)
            a.box((-0.026, 0, -0.01), (0.026, w * 0.55, h * 0.55), body, bevel=0.010)
            a.picture(tile, (0.0018, 0, 0.004), w - 0.018, h - 0.028)


def keyboard(a, x, y, z, rot=0.0, mouse=True):
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.009), (0.135, 0.40, 0.016), "PlasticBlack", bevel=0.004)
        a.picture("Signs/keyboard", (0, 0, 0.0176), 0.385, 0.125, face="+z")
        if mouse:
            a.sphere((0.0, 0.27, 0.012), 0.032, "PlasticBlack", seg=16, scale=(1.5, 0.95, 0.62))


def papers(a, x, y, z, rot=0.0, n=5, tile="Books/paper"):
    for i in range(n):
        with a.at((x, y, z + i * 0.0012), (0, 0, rot + a.rnd.uniform(-5, 5))):
            a.box((0, 0, 0.0006), (0.285, 0.20, 0.0010), "Wax", bevel=0.0)
            if i == n - 1:
                a.picture(tile, (0, 0, 0.0016), 0.20, 0.285, face="+z")


def suitcase(a, loc, rot=(0, 0, 0), size=(0.25, 0.42, 0.60), mat="LacNavy", ribs=6, handle=0.0, trim="PlasticBlack", tag=True):
    """硬壳拉杆箱，立着，底面中心在loc。size=(厚,宽,壳高)，轮子另加0.045。handle=拉杆伸出多长。"""
    d, w, h = size
    with a.at(loc, rot):
        zc = 0.045 + h / 2
        a.box((0, 0, zc), (d, w, h), mat, bevel=min(0.045, d * 0.2), seg=5, grain="z")
        for s in (-1, 1):                                      # 壳上的竖棱
            for i in range(ribs):
                y = (i - (ribs - 1) / 2) * (w - 0.11) / (ribs - 1)
                a.box((s * (d / 2 - 0.001), y, zc), (0.010, (w - 0.11) / (ribs - 1) * 0.55, h - 0.11), mat, bevel=0.0045, seg=2, grain="z")
        ring = [(0, y, zc + z) for y, z in rounded_rect(w + 0.004, h + 0.004, 0.047, 4)]
        a.tube(ring, None, trim, closed=True, flat=(0.005, 0.026))                                  # 拉链带(首段竖直，flat的宽落在环面内，故宽厚对调)
        a.tube([(p[0], p[1] * 1.010, zc + (p[2] - zc) * 1.007) for p in ring], 0.0025, "Steel", seg=6, closed=True)
        for sx in (-1, 1):
            for sy in (-1, 1):                                 # 万向双轮
                x, y = sx * (d / 2 - 0.045), sy * (w / 2 - 0.05)
                a.cyl((x, y, 0.036), (x, y, 0.062), 0.024, trim, seg=14)
                for k in (-1, 1):
                    a.cyl((x, y + k * 0.006, 0.022), (x, y + k * 0.019, 0.022), 0.022, "Rubber", seg=16, bevel=0.004)
        top = 0.045 + h
        a.tube([(0.03, -0.07, top - 0.004), (0.03, -0.065, top + 0.024), (0.03, 0.065, top + 0.024), (0.03, 0.07, top - 0.004)], None, trim, flat=(0.010, 0.026), fillet=0.02)
        a.tube([(0.0, w / 2 - 0.003, zc - 0.07), (0.0, w / 2 + 0.022, zc - 0.065), (0.0, w / 2 + 0.022, zc + 0.065), (0.0, w / 2 - 0.003, zc + 0.07)], None, trim, flat=(0.026, 0.009), fillet=0.02)
        a.box((-d / 2 + 0.035, 0, top), (0.045, 0.24, 0.012), trim, bevel=0.004)
        if handle:
            for s in (-1, 1):
                a.rod((-d / 2 + 0.035, s * 0.095, top - 0.01), (-d / 2 + 0.035, s * 0.095, top + handle), 0.008, "Alu", seg=10)
            a.box((-d / 2 + 0.035, 0, top + handle), (0.034, 0.225, 0.026), trim, bevel=0.010, seg=3)
        else:
            a.box((-d / 2 + 0.035, 0, top + 0.010), (0.030, 0.20, 0.014), trim, bevel=0.005)
        a.box((0.012, w / 2 - 0.10, top + 0.002), (0.03, 0.05, 0.010), "Chrome", bevel=0.002)       # 密码锁
        if tag:                                                # 托运条
            a.tube([(0.03, -0.055, top + 0.034), (0.034, -0.060, top - 0.03), (d / 2 + 0.010, -0.060, top - 0.06), (d / 2 + 0.013, -0.062, top - 0.20)], None, "Wax", flat=(0.035, 0.0012), fillet=0.02)
            a.picture("Goods/label", (d / 2 + 0.0145, -0.062, top - 0.16), 0.034, 0.024)


def backpack(a, loc, rot, mat="CottonNavy", trim="LeatherBrown", h=0.44):
    with a.at(loc, rot):
        a.cushion((0, 0, h / 2), (h, 0.30, 0.17), mat, puff=0.028, round_=0.07, rot=(0, 90, 0), wrinkle=0.007)
        a.cushion((0.085, 0, h * 0.32), (h * 0.48, 0.235, 0.085), mat, puff=0.018, round_=0.04, rot=(0, 90, 0), wrinkle=0.005, piping=trim)
        pts = [(0.055, -0.135, h * 0.5), (0.050, -0.13, h * 0.80), (0.035, -0.06, h * 0.965), (0.035, 0.06, h * 0.965), (0.050, 0.13, h * 0.80), (0.055, 0.135, h * 0.5)]
        a.tube(pts, 0.004, "Steel", seg=6, fillet=0.06)                                             # 主拉链
        a.tube([(0.145, 0.06, h * 0.50), (0.147, 0.058, h * 0.43)], 0.003, trim, seg=6)
        a.tube([(-0.02, -0.04, h - 0.02), (-0.02, -0.035, h + 0.035), (-0.02, 0.035, h + 0.035), (-0.02, 0.04, h - 0.02)], None, trim, flat=(0.005, 0.022), fillet=0.02)
        for s in (-1, 1):
            a.tube([(-0.06, s * 0.06, h * 0.93), (-0.12, s * 0.075, h * 0.80), (-0.135, s * 0.10, h * 0.45), (-0.07, s * 0.13, h * 0.12)], None, mat, flat=(0.055, 0.014), fillet=0.10)
        a.picture("Signs/sign6", (0.1335, 0, h * 0.30), 0.10, 0.023)


def coffee_cup(a, x, y, z):
    a.lathe([(0, 0), (0.027, 0), (0.037, 0.095), (0, 0.095)], "Wax", seg=18, center=(x, y, z))
    a.lathe([(0.030, 0.030), (0.036, 0.072)], "Cardboard", seg=18, center=(x, y, z), matrix=None)
    a.lathe([(0.039, 0.093), (0.039, 0.099), (0.034, 0.107), (0, 0.105)], "PlasticBlack", seg=18, center=(x, y, z))


# ------------------------------------------------------------------ 机场排椅
SEAT = [(0.325, 0.385), (0.322, 0.425), (0.285, 0.442), (0.12, 0.428), (-0.07, 0.405), (-0.135, 0.425), (-0.175, 0.50), (-0.265, 0.74), (-0.315, 0.875)]


def seat_row(a, seats, w, pad, shell, table=-1):
    pitch = w / seats
    z_beam = 0.345
    a.box((-0.02, 0, z_beam), (0.085, w - 0.06, 0.052), "MetalDark", bevel=0.008, seg=3)              # 横梁
    for s in (-1, 1):
        a.box((-0.02, s * (w / 2 - 0.028), z_beam), (0.092, 0.010, 0.060), "PlasticBlack", bevel=0.004)
    for s in (-1, 1):                                          # 立柱+弧形底脚
        y = s * (w / 2 - pitch * 0.5 - 0.02)
        a.tube([(-0.02, y, z_beam - 0.01), (-0.02, y, 0.07)], None, "Alu", flat=(0.05, 0.085))
        a.prism([(-0.315, 0.012), (-0.315, 0.030), (-0.09, 0.066), (-0.055, 0.12), (0.015, 0.12), (0.05, 0.066), (0.275, 0.030), (0.275, 0.012)], 0.058, "Alu", plane="xz", offset=y, bevel=0.006, grain="x")
        for x in (-0.285, 0.245):
            a.cyl((x, y, 0), (x, y, 0.014), 0.026, "Rubber", seg=18)
        a.box((-0.02, y, z_beam - 0.034), (0.12, 0.085, 0.012), "Alu", bevel=0.003)
        for sx in (-1, 1):
            bolt(a, (-0.02 + sx * 0.045, y + 0.028, z_beam - 0.040), "-z", 0.006)
    for i in range(seats):
        y = (i - (seats - 1) / 2) * pitch
        sw = pitch - 0.085
        a.tube([(x, y, z) for x, z in SEAT], None, shell, flat=(sw, 0.0035), fillet=0.07)               # 冲孔钢板壳
        for s in (-1, 1):                                      # 包边钢管
            a.tube([(x, y + s * sw / 2, z) for x, z in SEAT], 0.008, "Chrome", seg=8, fillet=0.07)
        for x, z in (SEAT[0], SEAT[-1]):
            a.rod((x, y - sw / 2, z), (x, y + sw / 2, z), 0.008, "Chrome", seg=8)
        for s in (-1, 1):                                      # 椅壳托架
            a.prism([(-0.085, 0.365), (-0.12, 0.408), (-0.06, 0.400), (0.10, 0.421), (0.20, 0.430), (0.045, 0.365)], 0.012, "MetalDark", plane="xz", offset=y + s * sw * 0.28, bevel=0.002)
        if pad:
            with a.at((0.105, y, 0.463), (0, -4.8, 0)):
                a.cushion((0, 0, 0), (0.42, sw - 0.03, 0.062), pad, puff=0.012, round_=0.028, piping=pad, dent=0.006, res=0.05, wrinkle=0.002)
            with slope(a, (-0.165, 0.505), (-0.295, 0.860), y):
                a.cushion((0.022, 0, 0.0), (0.365, sw - 0.03, 0.055), pad, puff=0.012, round_=0.026, rot=(0, 90, 0), piping=pad, res=0.05, wrinkle=0.002)
    for i in range(seats + 1):                                 # 扶手：铸铝弓形+PU垫
        y = (i - seats / 2) * pitch
        y = max(-w / 2 + 0.0225, min(w / 2 - 0.0225, y))
        a.tube([(-0.05, y, z_beam + 0.015), (-0.10, y, 0.46), (-0.115, y, 0.585), (-0.06, y, 0.628), (0.16, y, 0.628), (0.205, y, 0.595), (0.175, y, 0.48), (0.03, y, z_beam + 0.015)], None, "Alu", flat=(0.026, 0.012), fillet=0.05)
        if i == table:                                         # 中间的小桌板：杯子+USB
            a.prism(rounded_rect(0.30, 0.20, 0.035), 0.014, "PlasticBlack", plane="xy", offset=0.645, bevel=0.004, loc=(0.045, y, 0))
            a.prism(rounded_rect(0.27, 0.17, 0.028), 0.003, "Alu", plane="xy", offset=0.6525, bevel=0.001, loc=(0.045, y, 0))
            coffee_cup(a, 0.12, y + 0.02, 0.654)
            a.box((-0.06, y, 0.657), (0.05, 0.09, 0.008), "PlasticBlack", bevel=0.002)
            for k in (-1, 1):
                a.box((-0.06, y + k * 0.018, 0.6615), (0.008, 0.016, 0.001), "PlasticGrey", bevel=0.0)
        else:
            a.cushion((0.05, y, 0.643), (0.25, 0.045, 0.026), "LeatherBlack", puff=0.002, round_=0.012, wrinkle=0.0, res=0.05)


def seat_hits(a, w):
    a.hit(-0.13, 0.32, -w / 2, w / 2, 0.30, 0.47)
    with slope(a, (-0.14, 0.45), (-0.315, 0.88)):
        a.hit(-0.03, 0.04, -w / 2 + 0.02, w / 2 - 0.02, -0.23, 0.23)
    for s in (-1, 1):
        y = s * (w / 2 - 0.32)
        a.hit(-0.30, 0.27, y - 0.04, y + 0.04, 0.0, 0.30)


@asset("WaitSeat3", (0.68, 1.80, 0.88), seats=3, w=1.80, pad=None, shell="Grille", table=2)
@asset("WaitSeat4", (0.68, 2.40, 0.88), seats=4, w=2.40, pad="LeatherBlack", shell="Alu", table=2)
def wait_seat(a, seats, w, pad, shell, table):
    seat_row(a, seats, w, pad, shell, table)
    seat_hits(a, w)


@asset("WaitSeatDouble", (1.28, 2.40, 0.88))
def wait_seat_double(a):
    """背靠背两排。"""
    for s in (0, 180):
        with a.at((0.322 * (1 if s == 0 else -1), 0, 0), (0, 0, s), (0.97, 1, 1)):
            seat_row(a, 4, 2.40, "LeatherGrey" if s == 0 else "LeatherGrey", "Alu", -1)
            a.hit(-0.13, 0.32, -1.2, 1.2, 0.30, 0.47)
    a.hit(-0.14, 0.14, -1.18, 1.18, 0.40, 0.88)
    for s in (-1, 1):
        a.hit(-0.60, 0.60, s * 0.88 - 0.04, s * 0.88 + 0.04, 0.0, 0.30)


# ------------------------------------------------------------------ 自动售货机
def snack_bag(a, tile, center, w, h, d, rot=(0, 0, 0)):
    """充气包装袋：上下压边，前后整幅图。center=袋子正中。"""
    atlas, u0, v0, u1, v1 = flib.PRINTS[tile]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    nx, nz = 8, 12
    k = a.rnd.uniform(0, 9)
    front = None
    for s in (1, -1):
        g = []
        for j in range(nz + 1):
            t = j / nz * 2 - 1
            row = []
            for i in range(nx + 1):
                q = i / nx * 2 - 1
                if s < 0 and i in (0, nx):
                    row.append(front[j][i])
                    continue
                seal = max(0.0, 1 - (abs(t) / 0.90) ** 4) if abs(t) < 0.90 else 0.0
                b = (seal * (1 - abs(q) ** 3)) ** 0.5
                x = s * (0.0008 + d / 2 * b) + 0.0012 * math.sin(q * 22 + k) * (1 if abs(t) >= 0.9 else 0.4)
                row.append(bm.verts.new((x, q * w / 2 * (1 - 0.07 * seal), t * h / 2)))
            g.append(row)
        front = front or g
        for j in range(nz):
            for i in range(nx):
                q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                f = bm.faces.new([g[y][x] for x, y in (q if s > 0 else q[::-1])])
                for l, (x, y) in zip(f.loops, q if s > 0 else q[::-1]):
                    l[uv].uv = (u0 + (u1 - u0) * (x / nx if s > 0 else 1 - x / nx), v1 + (v0 - v1) * y / nz)
    bm.normal_update()
    a.merge(bm, "PrintGoods", 60.0, flib.Matrix.Translation(center) @ flib.euler(rot))


def bottle(a, tile, x, y, z, h=0.215, r=0.031, mat="GlassBlue", cap="PlasticWhite"):
    a.lathe([(0, 0), (r * 0.85, 0), (r, 0.006), (r, h * 0.60), (r * 0.93, h * 0.68), (r * 0.42, h * 0.87), (r * 0.40, h * 0.91), (0, h * 0.91)], mat, seg=14, center=(x, y, z), smooth=70, rings=False)
    a.can(tile, (x, y, z + h * 0.22), r + 0.0007, h * 0.36)
    a.cyl((x, y, z + h * 0.90), (x, y, z + h), r * 0.47, cap, seg=12, bevel=0.001)


def soda(a, tile, x, y, z, h=0.122, r=0.031):
    a.can(tile, (x, y, z + 0.006), r, h - 0.014)
    a.lathe([(0, 0.001), (r * 0.8, 0), (r, 0.006)], "Steel", seg=14, center=(x, y, z), rings=False)
    a.lathe([(r, h - 0.008), (r * 0.86, h), (r * 0.82, h), (r * 0.80, h - 0.004), (0, h - 0.004)], "Steel", seg=14, center=(x, y, z), rings=False)
    a.box((x + 0.008, y, z + h - 0.0025), (0.020, 0.011, 0.0015), "Chrome", bevel=0.0004, seg=1)


def carton(a, tile, x, y, z, w=0.055, h=0.115, d=0.042):
    a.package(tile, (x, y, z + h / 2), (d, w, h))
    a.tube([(x, y - w * 0.2, z + h), (x + 0.004, y - w * 0.2, z + h + 0.012)], 0.0022, "PlasticWhite", seg=6)


def coil(a, y, z, x0, x1, r=0.036, turns=6):
    """弹簧出货圈，沿X。"""
    n = turns * 10
    a.tube([(x0 + (x1 - x0) * i / n, y + r * math.sin(i * 2 * math.pi / 10), z - r * math.cos(i * 2 * math.pi / 10)) for i in range(n + 1)], 0.0017, "Chrome", seg=5)


@asset("VendingDrink", (0.85, 1.00, 1.90), body="GlossBlue", door="GlossBlack", snack=False)
@asset("VendingSnack", (0.85, 1.00, 1.90), body="GlossRed", door="MetalBlack", snack=True)
def vending(a, body, door, snack):
    X0, XS, XD = -0.405, 0.352, 0.405                           # 柜背、柜体前沿、门面
    y0, y1, z0, z1 = -0.445, 0.205, 0.505, 1.695                # 玻璃窗
    # 柜体：壳+内胆(里面真空心)
    level_feet(a, 0.33, 0.43, 0.08)
    a.span(X0 + 0.03, XS - 0.03, -0.47, 0.47, 0.035, 0.10, "MetalBlack", bevel=0.003)
    for s in (-1, 1):
        a.box(((X0 + XS) / 2, s * 0.486, 0.985), (XS - X0, 0.028, 1.79), body, bevel=0.006, seg=3, grain="z")
    a.span(X0, XS, -0.474, 0.474, 1.858, 1.888, body, bevel=0.004)
    a.span(X0, X0 + 0.02, -0.474, 0.474, 0.10, 1.858, "Galvanized", bevel=0.002)
    a.span(X0 + 0.02, XS - 0.01, -0.472, 0.472, 0.10, 0.47, "PlasticDark", bevel=0.002)               # 压缩机仓/出货仓
    a.span(X0 + 0.02, XS - 0.002, y1 + 0.012, 0.472, 0.47, 1.858, "PlasticWhite", bevel=0.002)        # 右侧机电仓
    a.span(X0 + 0.02, XS - 0.002, -0.472, y1 + 0.012, 1.72, 1.858, "PlasticWhite", bevel=0.002)
    a.span(-0.05, -0.04, -0.472, y1 + 0.012, 0.47, 1.72, "PlasticWhite", bevel=0.0)                   # 内胆背板
    a.span(-0.04, XS, -0.472, -0.462, 0.47, 1.72, "PlasticWhite", bevel=0.0)
    with a.at((0, 0, 0), (0, 0, 180)):                          # 背面散热栅+条码铭牌
        a.picture("Signs/shock", (-X0 + 0.0012, -0.28, 1.45), 0.16, 0.077)
        for i in range(9):
            a.box((-X0 + 0.006, 0, 0.16 + i * 0.032), (0.012, 0.80, 0.006), "MetalBlack", bevel=0.002, rot=(0, 30, 0))
    # 门：四边框+窗+底部取货口
    def panel(p0, p1, q0, q1, mat=door, **kw):
        a.span(XS + 0.004, XD, p0, p1, q0, q1, mat, bevel=kw.pop("bevel", 0.004), **kw)
    panel(-0.498, y0, 0.105, 1.885)                             # 左竖框
    panel(y1, 0.498, 0.47, 1.70)                                # 右控制柱
    panel(y0, 0.498, 1.70, 1.885, body)                         # 灯箱头
    fy0, fy1, fz0, fz1 = -0.36, 0.12, 0.215, 0.405              # 取货口
    panel(y0, fy0, 0.105, z0)
    panel(fy1, 0.498, 0.105, 0.468)
    panel(fy0, fy1, 0.105, fz0)
    panel(fy0, fy1, fz1, z0)
    a.span(XS - 0.005, XS + 0.004, fy0 - 0.01, fy1 + 0.01, fz0 - 0.01, fz1 + 0.01, "Black", bevel=0.0)
    rim(a, XD - 0.004, XD + 0.007, fy0 - 0.009, fy1 + 0.009, fz0 - 0.009, fz1 + 0.009, 0.018, "Alu")
    with slope(a, (XD - 0.004, fz0 + 0.010), (XD - 0.020, fz1 - 0.008), (fy0 + fy1) / 2):           # 推板
        a.box((0, 0, 0), (0.006, fy1 - fy0 - 0.022, fz1 - fz0 - 0.022), "GlassDark", bevel=0.002)
        a.box((0.006, 0, -0.072), (0.010, fy1 - fy0 - 0.06, 0.016), "Alu", bevel=0.004)
    # 窗：铝边+玻璃+两侧灯条
    rim(a, XD - 0.004, XD + 0.008, y0 - 0.007, y1 + 0.007, z0 - 0.007, z1 + 0.007, 0.014, "Alu")
    for q, w in ((-0.30, 0.10), (-0.16, 0.035)):                # 整片抖动玻璃会把商品糊掉，只留两道斜的反光
        a.prism([(q, z0 + 0.35), (q + w, z0 + 0.35), (q + w + 0.28, z1 - 0.01), (q + 0.28, z1 - 0.01)], 0.003, "Glass", plane="yz", offset=XD - 0.009, bevel=0.0)
    for y in (y0 + 0.004, y1 - 0.004):
        a.box((XS - 0.008, y, (z0 + z1) / 2), (0.016, 0.012, z1 - z0 - 0.02), "LightCool", bevel=0.003)
    a.box((XS - 0.03, (y0 + y1) / 2, 1.712), (0.04, y1 - y0 - 0.03, 0.014), "LightCool", bevel=0.003)
    # 头部灯箱
    if snack:
        a.picture("Signs/stall", (XD + 0.0035, 0, 1.792), 0.86, 0.158, thick=0.003, back="Alu")
    else:
        crop(a, "Signs/cold", (0.0, 0.30, 1.0, 0.70), (XD + 0.0035, -0.16, 1.792), 0.52, 0.158, thick=0.003, back="Alu")
        for i, t in enumerate((16, 0, 6, 10)):
            a.picture("Goods/pack%d" % t, (XD + 0.0035, 0.155 + i * 0.085, 1.792), 0.079, 0.158, thick=0.003, back="Alu")
    # 货架
    inner0, inner1 = y0 + 0.012, y1 - 0.012
    rows = 5
    pitch = (z1 - z0 - 0.02) / rows
    drinks = [16, 0, 6, 10, 7, 9, 1]
    for r in range(rows):
        z = z0 + 0.012 + r * pitch
        a.span(-0.04, 0.325, inner0 - 0.01, inner1 + 0.01, z, z + 0.006, "MetalWhite", bevel=0.001, grain="y")
        a.span(0.322, 0.332, inner0 - 0.01, inner1 + 0.01, z - 0.012, z + 0.026, "Alu", bevel=0.002)
        for k in range(4):                                      # 价签条
            a.picture("Goods/price%d" % ((k + r) % 4), (0.3328, inner0 + (k + 0.5) * (inner1 - inner0) / 4, z + 0.007), (inner1 - inner0) / 4 - 0.004, 0.030)
        a.box((0.308, (y0 + y1) / 2, z - 0.005), (0.022, inner1 - inner0, 0.008), "LightCool", bevel=0.002)      # 层板下灯带
        z += 0.0065
        if snack:
            n = 5 if r in (0, 3) else 6
            for c in range(n):
                y = inner0 + (c + 0.5) * (inner1 - inner0) / n
                w = (inner1 - inner0) / n
                if c:
                    a.box((0.14, y - w / 2, z + 0.03), (0.33, 0.002, 0.06), "Alu", bevel=0.0)
                coil(a, y, z + w * 0.40, -0.02, 0.305, r=w * 0.36, turns=7)
                t = [5, 22, 4, 14, 8, 15, 2][(r * 3 + c) % 7]
                full = 3 if a.rnd.random() > 0.12 else 1        # 有的道快卖空了
                for k in range(full):
                    x = 0.272 - k * 0.093 - (0.093 if full == 1 else 0)
                    if r == 1:                                  # 盒装/杯装
                        a.package("Goods/pack%d" % [4, 14, 2, 22, 8, 15][c], (x, y, z + 0.075), (0.034, w * 0.74, 0.145), rot=a.rnd.uniform(-5, 5))
                    else:
                        snack_bag(a, "Goods/pack%d" % t, (x, y, z + 0.088), w * 0.86, 0.172, 0.052, (a.rnd.uniform(-3, 3), a.rnd.uniform(-7, 2), a.rnd.uniform(-6, 6)))
        else:
            n = [7, 8, 9, 8, 8][r]
            for c in range(n):
                y = inner0 + (c + 0.5) * (inner1 - inner0) / n
                t = drinks[(c // 2 + r * 2) % 7]
                tile = "Goods/pack%d" % t
                if c:
                    a.box((0.14, y - (inner1 - inner0) / n / 2, z + 0.012), (0.33, 0.002, 0.024), "Alu", bevel=0.0)
                for k in range(2):
                    x = 0.275 - k * 0.085
                    if r in (1, 3, 4):
                        mat = {16: "LeatherBrown", 0: "FruitOrange", 6: "GlossYellow", 10: "GlassBlue", 7: "LeatherBrown", 9: "GlossWhite", 1: "GlossWhite"}[t]
                        bottle(a, tile, x, y, z, 0.205 if r != 1 else 0.19, 0.0315, mat if mat != "LeatherBrown" else "GlossBlack", {16: "PlasticRed", 0: "PlasticOrange", 6: "PlasticGreen", 10: "PlasticBlue"}.get(t, "PlasticWhite"))
                    elif r == 2:
                        soda(a, tile, x, y, z, 0.168, 0.0285)
                    else:
                        if c % 3 == 2:
                            carton(a, tile, x, y, z, 0.066, 0.15, 0.05)
                        else:
                            soda(a, tile, x, y, z, 0.122, 0.033)
        for c in range(n):                                      # 选货号码钮
            a.box((0.3335, inner0 + (c + 0.5) * (inner1 - inner0) / n, z - 0.0145), (0.003, 0.014, 0.008), "LedGreen" if (c + r) % 5 else "LedRed", bevel=0.001, seg=1)
    # 右侧控制柱
    yc = (y1 + 0.498) / 2
    a.box((XD + 0.002, yc, 1.43), (0.008, 0.225, 0.33), "GlossBlack", bevel=0.003)
    a.picture("Screens/vending", (XD + 0.0068, yc, 1.43), 0.198, 0.284)
    a.box((XD + 0.002, yc, 1.155), (0.010, 0.18, 0.165), "Steel", bevel=0.003)                       # 键盘
    a.box((XD + 0.0075, yc, 1.215), (0.002, 0.15, 0.032), "GlossBlack", bevel=0.0005)
    crop(a, "Screens/clock", (0.2, 0.28, 0.8, 0.72), (XD + 0.0092, yc, 1.215), 0.07, 0.026)
    for r in range(3):
        for c in range(4):
            a.box((XD + 0.009, yc - 0.057 + c * 0.038, 1.18 - r * 0.036), (0.008, 0.028, 0.026), "PlasticGrey" if c < 3 else ("PlasticGreen" if r == 2 else "PlasticYellow" if r == 1 else "PlasticRed"), bevel=0.003)
    a.box((XD + 0.004, yc - 0.045, 1.005), (0.016, 0.10, 0.085), "PlasticBlack", bevel=0.005)          # 刷卡/扫码窗
    a.box((XD + 0.0122, yc - 0.045, 1.015), (0.002, 0.07, 0.045), "GlassDark", bevel=0.0005)
    a.box((XD + 0.0125, yc - 0.045, 0.975), (0.002, 0.05, 0.004), "LedGreen", bevel=0.0005)
    a.box((XD + 0.004, yc + 0.065, 1.005), (0.012, 0.075, 0.085), "Steel", bevel=0.003)                # 投币口
    a.box((XD + 0.0105, yc + 0.065, 1.015), (0.003, 0.005, 0.034), "Black", bevel=0.0)
    a.cyl((XD + 0.009, yc + 0.088, 0.98), (XD + 0.015, yc + 0.088, 0.98), 0.007, "PlasticRed", seg=12)
    a.box((XD + 0.004, yc, 0.865), (0.018, 0.20, 0.075), "PlasticDark", bevel=0.006)                   # 纸币口
    a.box((XD + 0.0135, yc, 0.865), (0.004, 0.10, 0.007), "Black", bevel=0.0)
    for s in (-1, 1):
        a.box((XD + 0.0135, yc + s * 0.065, 0.865), (0.002, 0.010, 0.026), "LedGreen", bevel=0.0005)
    a.picture("Goods/label", (XD + 0.0012, yc, 0.765), 0.105, 0.07)
    a.cyl((XD, 0.472, 1.10), (XD + 0.010, 0.472, 1.10), 0.012, "Chrome", seg=20)                       # 门锁
    a.box((XD + 0.0105, 0.472, 1.10), (0.001, 0.002, 0.010), "Black", bevel=0.0)
    a.box((XD + 0.004, yc + 0.03, 0.60), (0.012, 0.13, 0.095), "Steel", bevel=0.004)                   # 退币杯
    a.box((XD + 0.0095, yc + 0.03, 0.605), (0.004, 0.10, 0.06), "Black", bevel=0.001)
    a.tube([(XD + 0.009, yc - 0.018, 0.578), (XD + 0.016, yc + 0.03, 0.574), (XD + 0.009, yc + 0.078, 0.578)], 0.005, "Steel", seg=8, fillet=0.03)
    louvers(a, XD + 0.0015, 0.20, 0.44, 0.17, 0.39, 8, "MetalDark", depth=0.012, back="Black")
    for z in (0.30, 1.0, 1.70):                                 # 左侧合页
        a.cyl((XS + 0.002, -0.496, z - 0.04), (XS + 0.002, -0.496, z + 0.04), 0.006, "Steel", seg=10)
    # 侧面贴画+波浪色带
    for f, s in (("+y", 1), ("-y", -1)):
        a.picture("Signs/cold", (-0.026, s * 0.5012, 1.30), 0.66, 0.50, face=f)
        for k, m in enumerate(("GlossWhite", "GlossYellow" if snack else "GlossMint", "GlossCream" if snack else "GlossWhite")):
            lo, hi = [], []
            for i in range(17):
                x = X0 + 0.012 + (XS - X0 - 0.024) * i / 16
                w = 0.75 - k * 0.12 + 0.07 * math.sin(i / 16 * 5.2 + k * 0.5)
                lo.append((x, w - 0.02 - 0.014 * k)); hi.append((x, w + 0.02 + 0.010 * k))
            a.prism(lo + hi[::-1], 0.0015, m, plane="xz", offset=s * 0.5004, bevel=0.0)


# ------------------------------------------------------------------ 自助机
@asset("TicketMachine", (0.60, 0.70, 1.75))
def ticket_machine(a):
    w = 0.70
    a.span(-0.27, 0.20, -0.32, 0.32, 0.0, 0.08, "MetalBlack", bevel=0.003)
    prof = [(-0.30, 0.08), (0.215, 0.08), (0.215, 0.76), (0.285, 0.83), (0.270, 0.875), (0.125, 1.465), (0.150, 1.50), (0.150, 1.75), (-0.30, 1.75)]
    a.prism(prof, w - 0.05, "MetalWhite", plane="xz", bevel=0.006, grain="z")
    side = [(x + (0.012 if x > 0 else -0.0), z) for x, z in prof]
    for s in (-1, 1):                                           # 两侧蓝色包板
        a.prism(side, 0.025, "MetalBlue", plane="xz", offset=s * (w / 2 - 0.0125), bevel=0.006, grain="z")
        for i in range(8):
            a.box((-0.10, s * (w / 2 + 0.0005), 0.22 + i * 0.022), (0.22, 0.002, 0.008), "Black", bevel=0.0)
    # 斜面：触摸屏
    with slope(a, (0.270, 0.875), (0.125, 1.465)):
        a.box((0.004, 0, 0.005), (0.012, 0.50, 0.575), "GlossBlack", bevel=0.004)
        a.picture("Screens/ticket", (0.0112, 0, 0.005), 0.375, 0.535)
        for s in (-1, 1):
            a.box((0.0105, s * 0.222, 0.0), (0.003, 0.012, 0.46), "LightCool", bevel=0.001)
    # 头部：灯箱+摄像头
    a.picture("Signs/sign1", (0.1545, 0, 1.638), 0.615, 0.1435, thick=0.004, back="Alu")
    a.cyl((0.149, 0, 1.532), (0.158, 0, 1.532), 0.014, "PlasticBlack", seg=20)
    a.sphere((0.157, 0, 1.532), 0.008, "GlossBlack", seg=12)
    for s in (-1, 1):
        a.box((0.152, s * 0.17, 1.532), (0.004, 0.10, 0.018), "GrilleDark", bevel=0.001)
    # 台沿：键盘、读卡、二维码窗
    with slope(a, (0.215, 0.76), (0.285, 0.83)):
        pass
    a.box((0.250, 0, 0.862), (0.10, 0.60, 0.012), "Steel", bevel=0.004, rot=(0, 12, 0), grain="y")
    with a.at((0.255, -0.17, 0.869), (0, 12, 0)):
        a.box((0, 0, 0.003), (0.078, 0.115, 0.006), "SteelDark", bevel=0.002)
        for r in range(3):
            for c in range(4):
                a.box((0.026 - r * 0.025, -0.039 + c * 0.026, 0.008), (0.018, 0.019, 0.006), "Steel" if c < 3 else ("PlasticGreen" if r == 0 else "PlasticYellow" if r == 1 else "PlasticRed"), bevel=0.002)
    with a.at((0.255, 0.12, 0.869), (0, 12, 0)):
        a.box((0, 0, 0.006), (0.078, 0.15, 0.012), "PlasticBlack", bevel=0.004)
        a.box((0, 0, 0.0125), (0.054, 0.10, 0.002), "GlassDark", bevel=0.0005)
        a.box((0.030, 0, 0.0125), (0.004, 0.10, 0.002), "LedGreen", bevel=0.0005)
    # 立面：出票口、纸币口、卡槽
    x = 0.215
    a.span(x - 0.004, x + 0.010, -0.28, 0.06, 0.52, 0.70, "SteelDark", bevel=0.004)                     # 出票斗
    a.span(x + 0.008, x + 0.0125, -0.255, 0.035, 0.545, 0.675, "Black", bevel=0.001)
    with slope(a, (x + 0.018, 0.545), (x + 0.010, 0.672), -0.11):
        a.box((0, 0, 0), (0.004, 0.285, 0.122), "GlassDark", bevel=0.001)
    a.tube([(x + 0.008, -0.25, 0.548), (x + 0.030, -0.20, 0.545), (x + 0.030, -0.02, 0.545), (x + 0.008, 0.03, 0.548)], 0.007, "Steel", seg=8, fillet=0.02)
    for z, g in ((0.665, "LedGreen"), (0.565, "LedGreen")):
        a.box((x + 0.004, 0.185, z), (0.016, 0.16, 0.066), "PlasticDark", bevel=0.006)
        a.box((x + 0.0115, 0.185, z), (0.004, 0.10, 0.006), "Black", bevel=0.0)
        a.box((x + 0.0125, 0.185, z + 0.018), (0.002, 0.09, 0.004), g, bevel=0.0005)
    a.span(x, x + 0.006, -0.30, 0.30, 0.11, 0.48, "MetalWhite", bevel=0.003)                            # 维护门
    a.cyl((x + 0.004, 0.265, 0.30), (x + 0.013, 0.265, 0.30), 0.012, "Chrome", seg=18)
    a.picture("Signs/map", (x + 0.0075, -0.15, 0.31), 0.22, 0.167)
    a.picture("Signs/nosmoke", (x + 0.0075, 0.10, 0.345), 0.17, 0.081)
    a.hit(-0.30, 0.225, -0.35, 0.35, 0.0, 1.75)
    a.hit(0.225, 0.295, -0.35, 0.35, 0.74, 0.90)


@asset("CheckinKiosk", (0.50, 0.60, 1.60))
def checkin_kiosk(a):
    a.prism(rounded_rect(0.50, 0.46, 0.07), 0.022, "Steel", plane="xy", offset=0.011, bevel=0.006, seg=3)
    for sx in (-1, 1):
        for sy in (-1, 1):
            bolt(a, (sx * 0.21, sy * 0.19, 0.022), "+z", 0.010)
    a.prism([(-0.20, 0.02), (0.10, 0.02), (0.085, 0.30), (0.115, 0.80), (0.175, 0.93), (-0.20, 0.93)], 0.36, "MetalWhite", plane="xz", bevel=0.012, seg=3, grain="z")     # 柱身
    for s in (-1, 1):
        a.prism([(-0.185, 0.04), (-0.12, 0.04), (-0.12, 0.90), (-0.185, 0.90)], 0.004, "MetalTeal", plane="xz", offset=s * 0.181, bevel=0.001)
    a.prism([(-0.205, 0.93), (0.195, 0.93), (0.215, 0.965), (0.045, 1.585), (-0.005, 1.60), (-0.065, 1.585), (-0.10, 1.15), (-0.205, 1.02)], 0.56, "MetalWhite", plane="xz", bevel=0.014, seg=3, grain="y")   # 机头
    with slope(a, (0.215, 0.965), (0.045, 1.585)):
        a.box((0.003, 0, 0.0), (0.012, 0.565, 0.615), "GlossBlack", bevel=0.005, seg=3)
        a.picture("Screens/checkin", (0.0105, 0, 0.018), 0.375, 0.537)
        for s in (-1, 1):
            a.box((0.0095, s * 0.262, 0), (0.004, 0.008, 0.54), "LightCool", bevel=0.0015)
        a.cyl((0.009, 0.232, 0.22), (0.013, 0.232, 0.22), 0.012, "GlossBlack", seg=18)
    # 证件扫描台+登机牌出口
    a.box((0.165, 0, 0.925), (0.17, 0.60, 0.030), "PlasticDark", bevel=0.010, seg=3)
    a.box((0.185, -0.15, 0.9415), (0.095, 0.15, 0.005), "GlassDark", bevel=0.002)
    a.box((0.185, -0.068, 0.9415), (0.085, 0.006, 0.004), "LedGreen", bevel=0.001)
    x = 0.118
    a.box((x + 0.010, 0.0, 0.79), (0.036, 0.27, 0.085), "PlasticDark", bevel=0.008)
    a.box((x + 0.0285, 0.0, 0.80), (0.004, 0.22, 0.010), "Black", bevel=0.0)
    a.box((x + 0.029, 0.0, 0.822), (0.003, 0.22, 0.005), "LedGreen", bevel=0.0005)
    with a.at((x + 0.045, 0.02, 0.797), (0, 28, 2)):
        a.box((0, 0, 0), (0.085, 0.19, 0.0012), "Wax", bevel=0.0)
        a.picture("Goods/label", (0.005, -0.03, 0.0012), 0.11, 0.07, face="+z")
    a.box((0.098, -0.09, 0.62), (0.022, 0.12, 0.09), "PlasticBlack", bevel=0.006)                        # 读卡器
    a.box((0.1100, -0.09, 0.63), (0.004, 0.075, 0.006), "Black", bevel=0.0)
    a.box((0.1100, -0.09, 0.60), (0.002, 0.07, 0.022), "LedGreen", bevel=0.0005)
    a.box((0.090, 0.09, 0.62), (0.022, 0.10, 0.09), "Steel", bevel=0.004)
    for i in range(4):
        a.box((0.1015, 0.09, 0.59 + i * 0.018), (0.003, 0.07, 0.006), "Black", bevel=0.0)
    a.picture("Signs/sign7", (0.0945, 0, 0.42), 0.30, 0.07, tilt=-3.4)
    a.box((0.0875, 0, 0.22), (0.010, 0.28, 0.24), "MetalWhite", bevel=0.003, rot=(0, -3.06, 0))
    a.cyl((0.088, 0.115, 0.26), (0.099, 0.115, 0.26), 0.010, "Chrome", seg=16)
    a.hit(-0.20, 0.13, -0.18, 0.18, 0.0, 0.93)
    with slope(a, (0.10, 0.93), (-0.03, 1.60)):
        a.hit(-0.10, 0.10, -0.29, 0.29, -0.33, 0.33)
    a.hit(-0.25, 0.25, -0.23, 0.23, 0.0, 0.025)


@asset("ChargeStation", (0.40, 0.50, 1.35))
def charge_station(a):
    """共享充电宝柜：上屏、两列卡槽、充电搁板和连着线的手机。"""
    a.prism(rounded_rect(0.40, 0.50, 0.05), 0.025, "MetalDark", plane="xy", offset=0.0125, bevel=0.006, seg=3)
    a.span(-0.13, 0.08, -0.205, 0.205, 0.025, 0.40, "MetalWhite", bevel=0.010, seg=3, grain="z")
    a.span(-0.14, 0.13, -0.235, 0.235, 0.40, 1.35, "GlossWhite", bevel=0.022, seg=4, grain="z")
    a.span(0.126, 0.135, -0.215, 0.215, 0.60, 1.325, "GlossBlack", bevel=0.004)
    for i in range(3):
        a.picture("Screens/phone%d" % i, (0.1362, (i - 1) * 0.133, 1.19), 0.125, 0.232)
    for c in range(2):                                          # 12个卡槽，缺两个
        for r in range(6):
            y, z = (c - 0.5) * 0.195, 0.645 + r * 0.066
            a.box((0.1352, y, z), (0.004, 0.165, 0.048), "Black", bevel=0.001)
            if (c, r) not in ((1, 2), (0, 4)):
                a.box((0.134, y, z), (0.020, 0.150, 0.034), "PlasticGreen" if (r + c) % 4 else "PlasticWhite", bevel=0.005)
                a.box((0.1445, y - 0.050, z), (0.002, 0.018, 0.004), "LightCool", bevel=0.0005)
            a.box((0.1375, y + 0.087, z), (0.003, 0.006, 0.020), "LedGreen" if (c, r) not in ((1, 2), (0, 4)) else "LedRed", bevel=0.0005)
    a.prism(rounded_rect(0.16, 0.44, 0.03), 0.018, "Oak", plane="xy", offset=0.545, bevel=0.004, loc=(0.115, 0, 0), grain="y")      # 搁板
    for i, (y, r) in enumerate(((-0.12, 12), (0.10, -20))):
        with a.at((0.12, y, 0.5545), (0, 0, r)):
            a.box((0, 0, 0.0045), (0.145, 0.072, 0.008), "GlossBlack", bevel=0.003)
            a.picture("Screens/phone%d" % i, (0, 0, 0.0092), 0.064, 0.135, face="+z")
        a.tube([(0.130, y * 0.6, 0.505), (0.155, y * 0.7, 0.50), (0.206, y * 0.9, 0.530), (0.208, y, 0.562), (0.185, y + 0.002, 0.560)], 0.0018, "PlasticWhite" if i else "PlasticBlack", seg=6, fillet=0.02)
    a.box((0.084, 0, 0.30), (0.008, 0.26, 0.07), "PlasticDark", bevel=0.002)                             # 插座
    for k in (-1, 0, 1):
        a.box((0.0885, k * 0.075, 0.30), (0.003, 0.05, 0.045), "PlasticWhite", bevel=0.001)
        for s in (-1, 1):
            a.box((0.0903, k * 0.075 + s * 0.009, 0.302), (0.001, 0.003, 0.013), "Black", bevel=0.0)
    a.box((0.082, 0, 0.15), (0.006, 0.34, 0.16), "MetalWhite", bevel=0.002)
    a.picture("Signs/shock", (0.0862, 0, 0.16), 0.19, 0.09)
    a.hit(-0.14, 0.14, -0.235, 0.235, 0.0, 1.35)
    a.hit(0.14, 0.195, -0.22, 0.22, 0.52, 0.57)


# ------------------------------------------------------------------ 信息屏
def screen_seams(a, x, y0, y1, z0, z1, ny, nz, face=1, t=0.0035):
    """LED模组拼缝。"""
    for i in range(1, ny):
        a.box((x, y0 + (y1 - y0) * i / ny, (z0 + z1) / 2), (0.0012, t, z1 - z0), "Black", bevel=0.0)
    for i in range(1, nz):
        a.box((x, (y0 + y1) / 2, z0 + (z1 - z0) * i / nz), (0.0012, y1 - y0, t), "Black", bevel=0.0)


@asset("BoardTrain", (0.45, 2.40, 2.60), tile="Screens/trains", sign="Signs/sign0", frame="MetalBlue")
@asset("BoardFlight", (0.45, 2.40, 2.60), tile="Screens/flights", sign="Signs/sign6", frame="MetalDark")
def board(a, tile, sign, frame):
    """双立柱双面信息屏。"""
    a.cut = 0.3
    z0, z1 = 1.28, 2.54
    for s in (-1, 1):
        y = s * 0.98
        a.prism(rounded_rect(0.45, 0.30, 0.05), 0.016, "Steel", plane="xy", offset=0.008, bevel=0.004, loc=(0, y, 0))
        a.cyl((0, y, 0.015), (0, y, 0.06), 0.075, "Steel", r2=0.055, seg=28)
        a.cyl((0, y, 0.05), (0, y, z0 + 0.02), 0.048, "Steel", seg=28)
        a.cyl((0, y, z0 - 0.06), (0, y, z0 + 0.005), 0.056, "MetalDark", seg=28)
        for sx in (-1, 1):
            for k in (-1, 1):
                bolt(a, (sx * 0.18, y + k * 0.105, 0.016), "+z", 0.012, h=0.010)
        a.cyl((0, y, z1 - 0.01), (0, y, 2.60), 0.040, "Steel", r2=0.030, seg=24)
    a.rod((0, -0.98, 0.55), (0, 0.98, 0.55), 0.018, "Steel", seg=16)
    a.span(-0.075, 0.075, -1.20, 1.20, z0, z1, frame, bevel=0.014, seg=3, grain="y")
    for s in (-1, 1):
        with a.at(rot=(0, 0, 0 if s > 0 else 180)):
            a.span(0.072, 0.083, -1.175, 1.175, z0 + 0.025, z1 - 0.025, "PlasticBlack", bevel=0.004)
            a.picture(tile, (0.0845, 0, 1.925), 2.26, 1.126)
            screen_seams(a, 0.0852, -1.13, 1.13, 1.362, 2.488, 4, 2, t=0.0025)
            a.picture(sign, (0.0845, -0.99, 1.327), 0.22, 0.0514)
            a.box((0.084, 0.98, 1.327), (0.004, 0.20, 0.030), "GrilleDark", bevel=0.001)
            a.sphere((0.085, 0.82, 1.327), 0.005, "LedGreen", seg=8)
            for k in (-1, 1):
                for z in (z0 + 0.05, z1 - 0.05):
                    bolt(a, (0.083, k * 1.16, z), "+x", 0.005, "SteelDark", 0.002)
    for s in (-1, 1):                                           # 侧面散热条
        for i in range(12):
            a.box((0, s * 1.2005, 1.60 + i * 0.05), (0.08, 0.002, 0.014), "Black", bevel=0.0)
    a.tube([(0.03, 0.98, 1.27), (0.065, 0.98, 1.0), (0.052, 0.98, 0.3), (0.06, 0.98, 0.04)], 0.007, "PlasticBlack", seg=8, fillet=0.1)
    a.hit(-0.085, 0.085, -1.20, 1.20, z0, z1)
    for s in (-1, 1):
        a.hit_capsule((0, s * 0.98, 0.05), (0, s * 0.98, 1.25), 0.05)
        a.hit(-0.22, 0.22, s * 0.98 - 0.15, s * 0.98 + 0.15, 0.0, 0.02)


@asset("WallBoardTrain", (0.16, 3.20, 1.75), tile="Screens/trains", frame="Alu")
@asset("WallBoardFlight", (0.16, 3.20, 1.75), tile="Screens/flights", frame="MetalDark")
def wall_board(a, tile, frame):
    a.ground = False
    a.wall = True
    a.cut = 0.35
    for s in (-1, 1):                                           # 墙上挂架
        a.box((-0.066, s * 0.95, 0.90), (0.027, 0.10, 1.10), "Galvanized", bevel=0.003)
    a.span(-0.055, 0.045, -1.585, 1.585, 0.015, 1.735, "MetalBlack", bevel=0.006)
    rim(a, -0.07, 0.08, -1.60, 1.60, 0.0, 1.75, 0.045, frame, bevel=0.005)
    a.span(0.04, 0.056, -1.555, 1.555, 0.045, 1.705, "PlasticBlack", bevel=0.003)
    a.picture(tile, (0.0575, 0, 0.930), 3.04, 1.512)
    screen_seams(a, 0.0583, -1.52, 1.52, 0.174, 1.686, 6, 3)
    a.span(0.055, 0.064, -1.54, 1.54, 0.055, 0.158, "MetalDark", bevel=0.003)                          # 下巴：喇叭、灯、铭牌
    for s in (-1, 1):
        a.box((0.0655, s * 1.15, 0.106), (0.003, 0.60, 0.066), "GrilleDark", bevel=0.001)
    a.picture("Signs/sign9" if "Train" in a.name else "Signs/sign6", (0.0652, 0, 0.106), 0.34, 0.0794)
    for i, m in enumerate(("LedGreen", "LedGreen", "LedRed")):
        a.sphere((0.0645, 0.26 + i * 0.025, 0.106), 0.006, m, seg=8)
    for s in (-1, 1):
        for i in range(14):
            a.box((-0.012, s * 1.6003, 0.40 + i * 0.07), (0.07, 0.002, 0.018), "Black", bevel=0.0)
    a.tube([(-0.05, 0.60, 1.74), (-0.052, 0.60, 1.749)], 0.010, "PlasticGrey", seg=10)


@asset("BigScreen", (0.55, 6.00, 3.60), ferry=False)
@asset("BigScreenFerry", (0.55, 6.00, 3.60), ferry=True)
def big_screen(a, ferry):
    """落地LED大屏：基座、屏体(模组拼缝)、背后支架和检修门。"""
    a.cut = 0.45
    z0, z1 = 0.34, 3.60
    a.span(-0.275, 0.275, -3.0, 3.0, 0.0, 0.07, "MetalBlack", bevel=0.004)
    a.span(-0.255, 0.255, -2.975, 2.975, 0.07, 0.30, "MetalGrey", bevel=0.010, grain="y")
    a.span(-0.270, 0.270, -2.99, 2.99, 0.30, 0.335, "Steel", bevel=0.006, grain="y")
    for i in range(1, 6):
        a.box((0.2545, -3.0 + i, 0.185), (0.003, 0.005, 0.21), "Black", bevel=0.0)
    for i in range(6):
        with a.at((0, -2.5 + i, 0)):
            louvers(a, 0.257, -0.26, 0.26, 0.125, 0.245, 5, "MetalDark", depth=0.012)
    a.span(-0.10, 0.115, -2.99, 2.99, z0, z1 - 0.008, "MetalBlack", bevel=0.012, seg=3, grain="y")
    rim(a, 0.07, 0.13, -3.0, 3.0, z0, z1, 0.050, "Alu", bevel=0.005)
    x = 0.1185
    p0, p1, q0, q1 = -2.94, 2.94, z0 + 0.06, z1 - 0.06           # 画面范围 5.88 x 3.14
    a.span(0.110, 0.117, p0 - 0.01, p1 + 0.01, q0 - 0.01, q1 + 0.01, "PlasticBlack", bevel=0.002)

    def part(tile, y0, y1, zb, zt, cut=(0, 0, 1, 1)):
        crop(a, tile, cut, (x, (y0 + y1) / 2, (zb + zt) / 2), y1 - y0 - 0.02, zt - zb - 0.02)
    if ferry:
        part("Screens/ferry", p0, p1, q0 + 0.58, q1)
        part("Screens/security", p0, p1, q0, q0 + 0.58, (0, 0.575, 1, 0.815))
    else:
        ym = p0 + 3.78
        part("Screens/trains", p0, ym, q1 - 1.89, q1)
        part("Screens/ferry", p0, ym, q0, q1 - 1.89, (0, 0.02, 1, 0.80))
        part("Screens/flights", ym, p1, q1 - 1.06, q1)
        part("Screens/security", ym, p1, q1 - 2.01, q1 - 1.06)
        part("Screens/desk0", ym, p1, q0, q1 - 2.01, (0.035, 0.055, 0.592, 0.572))
    screen_seams(a, x + 0.001, p0, p1, q0, q1, 12, 6, t=0.003)
    # 背面：检修门、风扇、桁架斜撑
    for i in range(6):
        y = -2.5 + i
        a.box((-0.103, y, 1.95), (0.010, 0.94, 2.90), "MetalGrey", bevel=0.004, grain="z")
        a.box((-0.112, y + 0.40, 1.9), (0.012, 0.03, 0.12), "Steel", bevel=0.003)
        with a.at((0, y, 0), (0, 0, 180)):
            louvers(a, 0.116, -0.22, 0.22, 2.95, 3.20, 8, "MetalDark", depth=0.012)
            louvers(a, 0.116, -0.22, 0.22, 0.65, 0.90, 8, "MetalDark", depth=0.012)
    for y in (-2.0, 0.0, 2.0):
        a.tube([(-0.235, y, 0.33), (-0.235, y, 1.2), (-0.115, y, 2.6)], None, "Galvanized", flat=(0.05, 0.04))
        a.box((-0.175, y, 1.2), (0.12, 0.035, 0.04), "Galvanized", bevel=0.003)
    a.hit(-0.275, 0.275, -3.0, 3.0, 0.0, 0.335)
    a.hit(-0.11, 0.12, -3.0, 3.0, 0.335, 3.60)


# ------------------------------------------------------------------ 安检
@asset("SecurityScanner", (3.00, 1.10, 1.45))
def security_scanner(a):
    """通道式X光机：皮带沿X穿过隧道，两头滚筒台，操作员在+Y侧。"""
    yc, zb = -0.075, 0.60                                       # 隧道中线、皮带面高
    tw, th = 0.66, 0.46
    b = 0.62                                                    # 机体半长
    # 机座、两侧机壳、顶壳
    a.span(-b, b, -0.55, 0.40, 0.09, zb - 0.05, "MetalWhite", bevel=0.010, seg=3)
    prof = [(-0.55, zb - 0.06), (-0.55, 1.10), (-0.50, 1.20), (0.35, 1.20), (0.40, 1.10), (0.40, zb - 0.06), (yc + tw / 2, zb - 0.06), (yc + tw / 2, zb + th), (yc - tw / 2, zb + th), (yc - tw / 2, zb - 0.06)]
    a.prism(prof, 2 * b, "MetalWhite", plane="yz", bevel=0.010, seg=3, grain="x")
    for s in (-1, 1):                                           # 隧道口：深色端框、警示条、铅帘
        e = s * b
        g0, g1 = yc - tw / 2 - 0.05, yc + tw / 2 + 0.05
        for p in ((g0, g0 + 0.048, zb - 0.02, zb + th + 0.05), (g1 - 0.048, g1, zb - 0.02, zb + th + 0.05), (g0 + 0.048, g1 - 0.048, zb + th + 0.002, zb + th + 0.05)):
            a.span(*sorted((e - s * 0.004, e + s * 0.022)), *p, "MetalBlue", bevel=0.005)
        crop(a, "Signs/hazard", (0, 0, 1, 0.2), (e + s * 0.0035, yc, 1.145), 0.66, 0.035, face="+x" if s > 0 else "-x")
        for layer in (0.02, 0.10):
            for i in range(9):
                y = yc - tw / 2 + 0.012 + (i + 0.5) * (tw - 0.024) / 9
                x = e - s * layer
                k = a.rnd.uniform(-0.012, 0.012)
                out = 0.0 if not (s > 0 and layer == 0.02 and 2 <= i <= 6) else 0.17      # 被箱子顶开的几条
                lift = 0.0 if not out else 0.26
                a.tube([(x, y, zb + th - 0.004), (x + s * (out * 0.35 + k), y, zb + th * 0.55 + lift * 0.35), (x + s * (out + k * 1.5), y, zb + 0.012 + lift)], None, "Rubber", flat=((tw - 0.024) / 9 - 0.004, 0.004), fillet=0.08)
    # 操作员一侧：显示器、键盘台、急停；机壳侧面的检修门
    a.span(-0.42, 0.42, 0.395, 0.55, 1.005, 1.035, "MetalDark", bevel=0.006)
    for x in (-0.36, 0.36):
        a.prism([(0.40, 1.005), (0.54, 1.005), (0.40, 0.90)], 0.008, "MetalDark", plane="yz", offset=x, bevel=0.001)
    with a.at((0, 0.478, 1.035), (0, 0, 90)):
        keyboard(a, 0, 0.12, 0.0, 0, mouse=False)
    a.box((0.28, 0.475, 1.045), (0.15, 0.11, 0.022), "PlasticGrey", bevel=0.004)
    a.cyl((0.31, 0.475, 1.055), (0.31, 0.475, 1.072), 0.016, "PlasticYellow", seg=16)
    a.cyl((0.31, 0.475, 1.070), (0.31, 0.475, 1.088), 0.020, "PlasticRed", seg=20, bevel=0.005)
    for i, m in enumerate(("PlasticGreen", "PlasticBlue")):
        a.cyl((0.235 + i * 0.032, 0.475, 1.055), (0.235 + i * 0.032, 0.475, 1.062), 0.010, m, seg=14)
    for x, t in ((-0.20, "Screens/desk0"), (0.20, "Screens/hmi")):  # 矮座双屏
        a.box((x, 0.23, 1.205), (0.20, 0.14, 0.012), "PlasticBlack", bevel=0.004)
        with a.at((x, 0.25, 1.325), (6, 0, 0)):
            a.box((0, -0.010, 0), (0.385, 0.024, 0.236), "PlasticBlack", bevel=0.006)
            a.box((0, -0.030, -0.03), (0.12, 0.030, 0.14), "PlasticBlack", bevel=0.006)
            a.picture(t, (0, 0.0030, 0.003), 0.365, 0.212, face="+y")
    for s, f in ((-1, "-y"), (1, "+y")):
        yy = -0.55 if s < 0 else 0.40
        for x0, x1 in ((-b + 0.03, -0.01), (0.01, b - 0.03)):
            a.span(x0, x1, *sorted((yy, yy + s * 0.006)), 0.12, 0.53, "MetalGrey", bevel=0.003)
            a.box(((x0 + x1) / 2, yy + s * 0.008, 0.46), (0.10, 0.008, 0.022), "PlasticBlack", bevel=0.003)
        with a.at((0.30 if s < 0 else -0.30, yy + s * 0.006, 0), (0, 0, s * 90)):
            louvers(a, 0.003, -0.18, 0.18, 0.16, 0.36, 9, "MetalDark", depth=0.008)
    a.picture("Signs/shock", (-0.40, -0.5512, 0.72), 0.20, 0.096, face="-y")
    a.picture("Signs/sign2", (0.10, -0.5515, 0.93), 0.62, 0.145, face="-y", thick=0.002)
    a.box((0, -0.552, 0.80), (1.18, 0.004, 0.016), "MetalBlue", bevel=0.001)
    for x in (-0.25, 0.25):                                     # 顶上的三色灯
        a.cyl((x * 1.9, -0.42, 1.20), (x * 1.9, -0.42, 1.225), 0.022, "PlasticBlack", seg=16)
        a.cyl((x * 1.9, -0.42, 1.225), (x * 1.9, -0.42, 1.265), 0.018, "LedGreen" if x > 0 else "LedRed", seg=16)
        a.cyl((x * 1.9, -0.42, 1.265), (x * 1.9, -0.42, 1.272), 0.019, "PlasticBlack", seg=16)
    # 皮带(环形)+侧梁
    L = 1.04
    belt = [(-L, yc, zb - 0.004), (L, yc, zb - 0.004), (L + 0.035, yc, zb - 0.040), (L, yc, zb - 0.076), (-L, yc, zb - 0.076), (-L - 0.035, yc, zb - 0.040)]
    a.tube(belt, None, "Rubber", closed=True, flat=(tw - 0.07, 0.006), fillet=0.03)
    for s in (-1, 1):
        for x0, x1 in ((b, 1.06), (-1.06, -b)):
            a.span(x0, x1, yc + s * (tw / 2 - 0.005) - 0.022, yc + s * (tw / 2 - 0.005) + 0.022, zb - 0.10, zb + 0.010, "Steel", bevel=0.004)
    # 两头滚筒台
    for s in (-1, 1):
        x0, x1 = 1.08, 1.50
        for k in (-1, 1):
            y = yc + k * (tw / 2 - 0.005)
            a.span(*sorted((s * x0, s * (x1 - 0.004))), y - 0.022, y + 0.022, zb - 0.10, zb - 0.004, "Steel", bevel=0.004)
            a.box((s * 1.465, y, 0.26), (0.045, 0.045, 0.49), "Steel", bevel=0.004, grain="z")
            a.cyl((s * 1.465, y, 0.0), (s * 1.465, y, 0.02), 0.030, "Rubber", seg=18)
            a.box((s * 1.02, y, 0.28), (0.045, 0.045, 0.46), "Steel", bevel=0.004, grain="z")
            a.cyl((s * 1.02, y, 0.0), (s * 1.02, y, 0.055), 0.024, "Rubber", seg=18)
        a.span(*sorted((s * 1.02, s * 1.465)), yc - 0.015, yc + 0.015, 0.15, 0.18, "Steel", bevel=0.003)
        for xx in (1.02, 1.465):
            a.span(*sorted((s * (xx - 0.015), s * (xx + 0.015))), yc - tw / 2, yc + tw / 2, 0.15, 0.18, "Steel", bevel=0.003)
        for i in range(8):
            x = s * (x0 + 0.030 + i * 0.052)
            a.cyl((x, yc - tw / 2 + 0.02, zb - 0.020), (x, yc + tw / 2 - 0.02, zb - 0.018), 0.021, "Chrome", seg=18)
        a.span(*sorted((s * 1.488, s * 1.50)), yc - tw / 2, yc + tw / 2, zb - 0.09, zb + 0.022, "Steel", bevel=0.004)     # 挡板
    level_feet(a, 0.52, 0.40, 0.10, 0.035)
    # 过包：箱子+筐
    with a.at((0.83, yc, zb - 0.001), (0, 0, 8)):
        with a.at((0, 0, 0.125), (0, 90, 0)):
            suitcase(a, (0, 0, -0.30), size=(0.22, 0.36, 0.48), mat="LacRed", tag=False)
    with a.at((-1.25, yc + 0.02, zb + 0.002), (0, 0, -6)):      # 塑料安检筐
        t = 0.005
        a.box((0, 0, 0.004), (0.36, 0.48, 0.006), "PlasticGrey", bevel=0.002)
        for s in (-1, 1):
            a.box((s * 0.185, 0, 0.055), (t, 0.49, 0.105), "PlasticGrey", bevel=0.002, rot=(0, s * 6, 0))
            a.box((0, s * 0.245, 0.055), (0.37, t, 0.105), "PlasticGrey", bevel=0.002, rot=(-s * 6, 0, 0))
        a.tube([(x, y, 0.108) for x, y in rounded_rect(0.40, 0.51, 0.02)], 0.006, "PlasticGrey", seg=8, closed=True)
        a.box((0.06, 0.10, 0.012), (0.15, 0.072, 0.009), "GlossBlack", bevel=0.003)
        a.cushion((-0.04, -0.08, 0.035), (0.22, 0.24, 0.06), "CottonDenim", puff=0.015, round_=0.02, wrinkle=0.012)
        a.tube([(0.10, -0.15, 0.015), (0.13, -0.02, 0.02), (0.05, 0.02, 0.02), (0.02, 0.18, 0.015)], None, "LeatherBrown", flat=(0.004, 0.03), fillet=0.05)
    a.hit(-b, b, -0.55, 0.40, 0.0, zb)
    a.hit(-b, b, -0.55, 0.40, zb + 0.40, 1.22)
    for s in (-1, 1):
        a.hit(*sorted((s * b, s * 1.5)), yc - tw / 2 - 0.02, yc + tw / 2 + 0.02, 0.45, zb)
        a.hit(*sorted((s * 1.0, s * 1.49)), yc - tw / 2 - 0.02, yc + tw / 2 + 0.02, 0.0, 0.2)
    a.hit(-0.40, 0.40, 0.20, 0.55, 1.0, 1.45)


@asset("MetalGate", (0.60, 0.95, 2.15))
def metal_gate(a):
    """安检门：两侧探测板+顶横梁，人沿X穿过。"""
    for s in (-1, 1):
        y = s * 0.435
        a.prism(rounded_rect(0.56, 0.072, 0.034), 1.94, "PlasticGrey", plane="xy", offset=1.02, bevel=0.0, loc=(0, y, 0), grain="z", smooth=60)
        a.prism(rounded_rect(0.60, 0.080, 0.038), 0.06, "PlasticDark", plane="xy", offset=0.03, bevel=0.006, loc=(0, y, 0), smooth=60)
        for k in (-1, 1):                                       # 大面嵌板+分区线
            a.span(-0.225, 0.225, *sorted((y + k * 0.0355, y + k * 0.0385)), 0.16, 1.90, "PlasticWhite", bevel=0.001, grain="z")
            for i in range(1, 6):
                a.box((0, y + k * 0.0388, 0.16 + i * 0.29), (0.45, 0.0012, 0.005), "PlasticDark", bevel=0.0)
        for e in (-1, 1):                                       # 前后边的分区灯条
            a.box((e * 0.2805, y, 1.04), (0.006, 0.026, 1.72), "PlasticBlack", bevel=0.002)
            for i in range(12):
                a.box((e * 0.2835, y, 0.24 + i * 0.145), (0.004, 0.014, 0.12), "LedGreen" if i not in (5, 6) or s < 0 or e < 0 else "LedRed", bevel=0.001)
    a.box((0, 0, 2.06), (0.56, 0.95, 0.18), "PlasticGrey", bevel=0.030, seg=4, grain="y")
    a.box((0, 0, 1.968), (0.50, 0.78, 0.012), "PlasticDark", bevel=0.002)
    for e, f in ((1, "+x"), (-1, "-x")):
        a.box((e * 0.279, 0, 2.06), (0.010, 0.70, 0.115), "GlossBlack", bevel=0.003)
        a.picture("Signs/sign2", (e * 0.2848, -0.12 * e, 2.06), 0.40, 0.0934, face=f)
        a.picture("Screens/clock", (e * 0.2848, 0.18 * e, 2.06), 0.15, 0.084, face=f)
        for i in range(3):
            a.sphere((e * 0.284, (0.285 + i * 0.022) * e, 2.06), 0.007, ("LedGreen", "LedRed", "LedGreen")[i], seg=8)
    for s in (-1, 1):                                           # 地脚
        for e in (-1, 1):
            bolt(a, (e * 0.275, s * 0.435, 0.06), "+z", 0.008)
        a.hit(-0.30, 0.30, *sorted((s * 0.475, s * 0.395)), 0.0, 2.0)
    a.hit(-0.28, 0.28, -0.475, 0.475, 1.96, 2.15)


@asset("Turnstile", (1.30, 1.20, 1.05))
def turnstile(a):
    """一个通道的翼闸：两台机箱，玻璃门开着贴在两边。人沿X走。"""
    for s in (-1, 1):
        with a.at((0, s * 0.485, 0), (0, 0, 0)):
            a.prism(rounded_rect(1.22, 0.17, 0.08), 0.08, "MetalBlack", plane="xy", offset=0.04, bevel=0.002, smooth=60)
            a.prism(rounded_rect(1.27, 0.215, 0.10), 0.85, "Steel", plane="xy", offset=0.505, bevel=0.004, grain="z", smooth=60)
            a.prism(rounded_rect(1.30, 0.23, 0.11), 0.035, "GlossBlack", plane="xy", offset=0.952, bevel=0.010, seg=3, smooth=60)
            a.prism(rounded_rect(1.275, 0.222, 0.105), 0.006, "LightCool", plane="xy", offset=0.932, bevel=0.0, smooth=60)
            for k in (-1, 1):                                   # 侧面检修盖+百叶
                a.span(-0.42, 0.42, *sorted((k * 0.107, k * 0.1105)), 0.14, 0.88, "Steel", bevel=0.001, grain="x")
                for x in (-0.14, 0.14):
                    a.box((x, k * 0.1108, 0.51), (0.003, 0.0015, 0.74), "Black", bevel=0.0)
                a.cyl((0.0, k * 0.110, 0.82), (0.0, k * 0.116, 0.82), 0.010, "Chrome", seg=14)
                for i in range(5):
                    a.box((-0.28, k * 0.1112, 0.20 + i * 0.022), (0.18, 0.002, 0.007), "Black", bevel=0.0)
            for i in range(7):                                  # 红外对射孔(通道内侧)
                a.cyl((-0.52 + i * 0.173, -s * 0.104, 0.62), (-0.52 + i * 0.173, -s * 0.1125, 0.62), 0.010, "GlossBlack", seg=12)
            for e in (-1, 1):                                   # 两端：票卡读头、二维码、通行灯
                with a.at((e * 0.47, 0, 0.9695), (0, 0, 0 if e > 0 else 180)):
                    a.prism(rounded_rect(0.18, 0.13, 0.02), 0.012, "PlasticDark", plane="xy", offset=0.006, bevel=0.004)
                    a.box((0.01, 0, 0.0125), (0.10, 0.09, 0.002), "GlassDark", bevel=0.0005)
                    a.picture("Screens/phone2", (0.01, 0, 0.0142), 0.05, 0.07, face="+z")
                    a.box((0.072, 0, 0.0125), (0.010, 0.10, 0.002), "LedGreen", bevel=0.0005)
                a.box((e * 0.634, 0, 0.72), (0.006, 0.10, 0.10), "GlossBlack", bevel=0.002)
                x = e * 0.6385
                if (s > 0) == (e > 0):                          # 右手边放行箭头，左手边红叉
                    a.prism([(-0.030, 0.70), (-0.010, 0.70), (-0.010, 0.68), (0.010, 0.68), (0.010, 0.70), (0.030, 0.70), (0.0, 0.755)], 0.003, "LedGreen", plane="yz", offset=x, bevel=0.0)
                else:
                    for q in (45, -45):
                        a.box((x, 0, 0.72), (0.003, 0.075, 0.013), "LedRed", bevel=0.0, rot=(q, 0, 0))
            # 门轴+开着的玻璃门(贴着通道侧)
            a.cyl((0.0, -s * 0.128, 0.10), (0.0, -s * 0.128, 1.02), 0.020, "Steel", seg=20)
            a.cyl((0.0, -s * 0.128, 1.02), (0.0, -s * 0.128, 1.05), 0.022, "Chrome", r2=0.016, seg=20)
            a.prism([(-0.31, 0.30), (-0.33, 0.34), (-0.31, 0.96), (-0.27, 0.99), (-0.018, 0.99), (-0.018, 0.30)], 0.010, "GlassBlue", plane="xz", offset=-s * 0.128, bevel=0.002)
            for z in (0.40, 0.88):
                a.box((-0.035, -s * 0.128, z), (0.055, 0.026, 0.06), "Chrome", bevel=0.004)
            a.prism([(-0.29, 0.62), (-0.04, 0.62), (-0.04, 0.66), (-0.29, 0.66)], 0.0125, "PlasticRed", plane="xz", offset=-s * 0.128, bevel=0.0)
            a.hit(-0.645, 0.645, -0.113, 0.113, 0.0, 0.97)


# ------------------------------------------------------------------ 柜台
@asset("CheckinCounter", (1.10, 1.90, 2.35))
def checkin_counter(a):
    """值机柜台：-Y侧柜台，+Y侧行李皮带秤，后立柱托着上方屏。旅客在+X。"""
    y0, y1 = -0.95, 0.22
    yc = (y0 + y1) / 2
    a.span(0.06, 0.44, y0 + 0.03, y1 - 0.03, 0.0, 0.09, "MetalBlack", bevel=0.003)
    a.span(0.40, 0.46, y0, y1, 0.09, 1.06, "LacWhite", bevel=0.004, grain="z")                          # 前脸
    for i in range(1, 3):
        a.box((0.4605, y0 + (y1 - y0) * i / 3, 0.50), (0.002, 0.004, 0.80), "Black", bevel=0.0)
    a.span(0.458, 0.472, y0, y1, 0.74, 0.93, "LacNavy", bevel=0.003)
    a.picture("Signs/sign7", (0.4745, yc, 0.835), 0.72, 0.168, thick=0.002)
    a.span(0.458, 0.466, y0, y1, 0.095, 0.115, "LightCool", bevel=0.002)
    for y in (y0 + 0.012, y1 - 0.012):                          # 侧板
        a.prism([(-0.40, 0.0), (0.42, 0.0), (0.42, 1.06), (0.16, 1.06), (0.10, 0.76), (-0.40, 0.76)], 0.024, "LacWhite", plane="xz", offset=y, bevel=0.003, grain="z")
    a.span(0.14, 0.55, y0, y1, 1.06, 1.10, "QuartzDark", bevel=0.006, seg=3, grain="y")                  # 高台面
    a.span(-0.42, 0.40, y0 + 0.024, y1 - 0.024, 0.725, 0.755, "Oak", bevel=0.003, grain="y")             # 员工台面
    a.span(-0.34, 0.10, y0 + 0.03, y0 + 0.40, 0.08, 0.72, "LacGrey", bevel=0.003)
    with a.at((0, 0, 0), (0, 0, 180)):
        for k in range(3):
            a.door(0.342, -(y0 + 0.40), -(y0 + 0.03), 0.09 + k * 0.21, 0.295 + k * 0.21, "LacGrey", handle="bar")
    monitor(a, 0.02, -0.30, 0.755, 172, "Screens/desk1", 0.46)
    keyboard(a, -0.26, -0.40, 0.755, 180)
    a.box((-0.02, -0.76, 0.83), (0.26, 0.24, 0.15), "PlasticGrey", bevel=0.015, seg=3)                  # 登机牌打印机
    a.box((-0.02, -0.76, 0.908), (0.16, 0.19, 0.006), "PlasticDark", bevel=0.002)
    with a.at((-0.15, -0.76, 0.85), (0, -24, 0)):
        a.box((0, 0, 0), (0.09, 0.15, 0.0015), "Wax", bevel=0.0)
    papers(a, -0.24, 0.07, 0.755, 8, 6)
    # 高台上：证件扫描座、行李条、提示牌
    a.box((0.40, -0.30, 1.115), (0.13, 0.15, 0.030), "PlasticBlack", bevel=0.006, rot=(0, 8, 0))
    a.box((0.40, -0.30, 1.1305), (0.09, 0.11, 0.003), "GlassDark", bevel=0.001, rot=(0, 8, 0))
    a.cyl((0.30, -0.80, 1.10), (0.30, -0.80, 1.15), 0.055, "Wax", seg=28)
    a.cyl((0.30, -0.80, 1.149), (0.30, -0.80, 1.152), 0.022, "Cardboard", seg=20)
    with a.at((0.40, 0.06, 1.10), (0, -12, -8)):
        a.picture("Screens/security", (0.006, 0, 0.065), 0.27, 0.118, thick=0.006, back="Alu")
    a.box((0.40, 0.06, 1.104), (0.07, 0.24, 0.010), "Alu", bevel=0.002)
    # 皮带秤
    b0, b1 = 0.265, 0.875
    bc = (b0 + b1) / 2
    a.span(-0.55, 0.52, b0, b1, 0.0, 0.05, "MetalBlack", bevel=0.003)
    a.span(-0.55, 0.53, b0 + 0.01, b1 - 0.01, 0.05, 0.235, "Steel", bevel=0.005)
    a.tube([(-0.52, bc, 0.278), (0.50, bc, 0.278), (0.535, bc, 0.255), (0.50, bc, 0.232), (-0.52, bc, 0.232), (-0.54, bc, 0.255)], None, "Rubber", closed=True, flat=(b1 - b0 - 0.09, 0.006), fillet=0.015)
    for y in (b0 + 0.02, b1 - 0.02):
        a.span(-0.55, 0.55, y - 0.018, y + 0.018, 0.05, 0.33, "Steel", bevel=0.006)
        a.span(-0.53, 0.53, y - 0.021, y + 0.021, 0.318, 0.336, "PlasticBlack", bevel=0.006)
        crop(a, "Signs/hazard", (0, 0, 0.12, 1), (0.5508, y, 0.19), 0.030, 0.25)
    a.box((0.474, 0.10, 0.60), (0.028, 0.15, 0.085), "PlasticBlack", bevel=0.005)                       # 重量显示
    crop(a, "Screens/clock", (0.50, 0.28, 0.82, 0.72), (0.4888, 0.10, 0.60), 0.12, 0.058)
    with a.at((-0.02, bc + 0.01, 0.281), (0, 0, 8)):
        suitcase(a, (0, 0, 0), (0, 0, 0), (0.25, 0.43, 0.60), "LacTaupe", ribs=7)
    # 上方屏
    for y in (-0.905, 0.915):
        a.cyl((-0.48, y, 0.0), (-0.48, y, 0.012), 0.034, "Steel", seg=24)
        a.cyl((-0.48, y, 0.01), (-0.48, y, 2.33), 0.025, "Steel", seg=20)
    a.span(-0.505, -0.40, -0.95, 0.95, 1.90, 2.35, "MetalDark", bevel=0.010, seg=3, grain="y")
    a.span(-0.402, -0.392, -0.93, 0.93, 1.92, 2.33, "GlossBlack", bevel=0.003)
    crop(a, "Screens/flights", (0, 0, 1, 0.405), (-0.3905, 0.0, 2.125), 1.82, 0.375)
    with a.at(rot=(0, 0, 180)):
        louvers(a, 0.507, -0.5, 0.5, 2.0, 2.2, 8, "MetalBlack", depth=0.010)
    a.hit(0.08, 0.55, y0, y1, 0.0, 1.10)
    a.hit(-0.42, 0.08, y0, y1, 0.0, 0.76)
    a.hit(-0.55, 0.55, b0, b1 + 0.02, 0.0, 0.335)
    a.hit(-0.15, 0.12, 0.34, 0.80, 0.335, 0.94)
    a.hit(-0.51, -0.39, -0.95, 0.95, 1.90, 2.35)


@asset("TicketCounter", (1.00, 2.00, 2.25))
def ticket_counter(a):
    """双窗口售票台：玻璃隔断、传声孔、递票槽、上方灯箱。"""
    a.span(-0.40, 0.26, -0.97, 0.97, 0.0, 0.09, "MetalBlack", bevel=0.003)
    a.span(0.25, 0.30, -1.0, 1.0, 0.09, 1.00, "LacWhite", bevel=0.004)
    for i in range(4):                                          # 前脸嵌木板
        a.span(0.298, 0.308, -0.985 + i * 0.4925 + 0.004, -0.985 + (i + 1) * 0.4925 - 0.004, 0.12, 0.95, "Walnut", bevel=0.002, grain="z")
    a.span(0.298, 0.306, -0.99, 0.99, 0.955, 0.985, "LightPanel", bevel=0.002)
    for s in (-1, 1):
        a.span(-0.45, 0.25, *sorted((s * 1.0, s * 0.972)), 0.0, 1.00, "LacWhite", bevel=0.003, grain="z")
    a.span(0.16, 0.50, -1.0, 1.0, 1.00, 1.04, "QuartzGrey", bevel=0.008, seg=3, grain="y")                # 旅客台面
    for y in (-0.80, 0.80, 0.0):                                # 台面托架
        a.prism([(0.308, 1.0), (0.46, 1.0), (0.308, 0.86)], 0.012, "Steel", plane="xz", offset=y, bevel=0.002)
    a.span(-0.48, 0.25, -0.972, 0.972, 0.735, 0.765, "Oak", bevel=0.003, grain="y")                      # 员工台面
    for y in (-0.80, 0.0, 0.80):                                # 台下柜
        a.span(-0.42, 0.20, y - 0.16, y + 0.16, 0.09, 0.734, "LacGrey", bevel=0.003)
        with a.at((0, 0, 0), (0, 0, 180)):
            for k in range(3):
                a.door(0.422, -y - 0.16, -y + 0.16, 0.10 + k * 0.21, 0.305 + k * 0.21, "LacGrey", handle="knob", hmat="Steel")
    # 玻璃隔断
    xg = 0.235
    for y in (-0.975, 0.0, 0.975):
        a.box((xg, y, 1.44), (0.05, 0.05, 0.82), "Alu", bevel=0.005, grain="z")
    a.box((xg, 0, 1.828), (0.05, 1.90, 0.045), "Alu", bevel=0.004)
    for s in (-1, 1):
        y = s * 0.4875
        a.span(xg - 0.005, xg + 0.005, y - 0.4625, y + 0.4625, 1.15, 1.806, "Glass", bevel=0.0)
        for yy in (y - 0.30, y + 0.30):                         # 玻璃下的夹座
            a.box((xg, yy, 1.095), (0.030, 0.05, 0.115), "Steel", bevel=0.004)
        a.cyl((xg - 0.012, y, 1.46), (xg + 0.012, y, 1.46), 0.085, "Steel", seg=40, bevel=0.004)         # 传声盘
        for ring, n in ((0.0, 1), (0.028, 6), (0.056, 12)):
            for i in range(n):
                t = 2 * math.pi * i / n
                for k in (-1, 1):
                    a.cyl((xg + k * 0.0115, y + ring * math.cos(t), 1.46 + ring * math.sin(t)), (xg + k * 0.0128, y + ring * math.cos(t), 1.46 + ring * math.sin(t)), 0.0065, "Black", seg=10, bevel=0.0002)
        a.prism(rounded_rect(0.26, 0.34, 0.04), 0.003, "SteelDark", plane="xy", offset=1.0412, bevel=0.0005, loc=(xg + 0.01, y, 0))      # 递票槽
        a.tube([(p[0] + xg + 0.01, p[1] + y, 1.043) for p in rounded_rect(0.27, 0.35, 0.045)], 0.005, "Steel", seg=8, closed=True)
        with a.at((xg + 0.06, y + 0.03, 1.0435), (0, 0, 16)):
            a.box((0, 0, 0.0006), (0.054, 0.086, 0.0012), "Wax", bevel=0.0)
            a.picture("Goods/label", (0, 0, 0.0016), 0.084, 0.052, face="+z")
        # 员工侧设备
        monitor(a, 0.04, y - 0.14, 0.765, 170, "Screens/desk1" if s < 0 else "Screens/desk2", 0.44)
        keyboard(a, -0.28, y - 0.12, 0.765, 180)
        a.box((-0.02, y + 0.29, 0.83), (0.24, 0.20, 0.13), "PlasticDark", bevel=0.010, seg=3)
        a.box((-0.02, y + 0.29, 0.898), (0.12, 0.15, 0.005), "PlasticGrey", bevel=0.002)
        # 旅客侧小屏
        a.box((0.315, y + 0.34, 1.046), (0.09, 0.12, 0.012), "PlasticBlack", bevel=0.004)
        with a.at((0.31, y + 0.34, 1.05), (0, -18, 0)):
            a.box((0, 0, 0.085), (0.016, 0.20, 0.135), "PlasticBlack", bevel=0.004)
            a.picture("Screens/trains", (0.0088, 0, 0.087), 0.185, 0.115)
    a.lathe([(0, 0), (0.03, 0), (0.03, 0.09), (0.027, 0.09), (0.026, 0.005), (0, 0.004)], "PlasticBlack", seg=20, center=(0.40, 0.0, 1.04))
    for i in range(3):
        a.rod((0.40 + 0.006 * i, 0.004 * i, 1.05), (0.395 + 0.012 * i, -0.02 + 0.02 * i, 1.17), 0.004, ("PlasticBlue", "PlasticBlack", "PlasticRed")[i], seg=6)
    # 灯箱头
    a.span(0.02, 0.30, -1.0, 1.0, 1.85, 2.25, "MetalBlue", bevel=0.010, seg=3, grain="y")
    a.picture("Signs/sign1", (0.3032, 0, 2.05), 1.45, 0.335, thick=0.002)
    with a.at(rot=(0, 0, 180)):
        louvers(a, -0.018, -0.6, 0.6, 1.98, 2.12, 7, "MetalBlue", depth=0.010)
    for z in (1.868, 2.232):
        a.box((0.301, 0, z), (0.006, 1.97, 0.012), "Alu", bevel=0.002)
    for s in (-1, 1):
        a.box((0.16, s * 0.49, 1.848), (0.16, 0.60, 0.008), "LightPanel", bevel=0.002)
        a.box((0.06, s * 0.975, 1.31), (0.03, 0.03, 1.10), "Alu", bevel=0.003, grain="z")     # 后撑
    a.hit(-0.48, 0.31, -1.0, 1.0, 0.0, 1.02)
    a.hit(0.31, 0.50, -1.0, 1.0, 0.95, 1.04)
    a.hit(0.20, 0.27, -1.0, 1.0, 1.04, 1.85)
    a.hit(0.02, 0.31, -1.0, 1.0, 1.85, 2.25)


def u_band(ro, ri, xc, xb, n=40):
    """U形带的平面轮廓：前面半圆(圆心(xc,0))，两端直着退到xb。"""
    def arc(r):
        return [(xc + r * math.sin(math.pi * i / n), -r * math.cos(math.pi * i / n)) for i in range(n + 1)]
    return [(xb, -ro)] + arc(ro) + [(xb, ro), (xb, ri)] + arc(ri)[::-1] + [(xb, -ri)]


def arc_picture(a, tile, xc, r, width, z, h, n=14):
    """贴在圆柱面上的图，正中朝+X。"""
    atlas, u0, v0, u1, v1 = flib.PRINTS[tile]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rows = [[bm.verts.new((xc + r * math.cos(width / r * (i / n - 0.5)), r * math.sin(width / r * (i / n - 0.5)), z + (j - 0.5) * h)) for i in range(n + 1)] for j in (0, 1)]
    for i in range(n):
        f = bm.faces.new([rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]])
        for l, (p, q) in zip(f.loops, ((i, 0), (i + 1, 0), (i + 1, 1), (i, 1))):
            l[uv].uv = (u0 + (u1 - u0) * p / n, v1 + (v0 - v1) * q)
    bm.normal_update()
    a.merge(bm, "Print" + atlas)


def leaflets(a, x, y, z, rot=0.0):
    """折页架：三格，每格一叠宣传单。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.004), (0.13, 0.36, 0.007), "GlossBlack", bevel=0.002)
        for i in range(3):
            with a.at((-0.015, (i - 1) * 0.118, 0.007), (0, -16, 0)):
                a.box((-0.012, 0, 0.11), (0.003, 0.112, 0.22), "GlossBlack", bevel=0.001)
                for k in range(3):
                    a.box((-0.006 + k * 0.004, a.rnd.uniform(-0.002, 0.002), 0.107 - k * 0.002), (0.003, 0.100, 0.205), "Wax", bevel=0.0)
                a.picture(("Posters/art1", "Posters/art0", "Posters/art2")[i], (0.0040, 0, 0.105), 0.099, 0.204)
                a.box((0.010, 0, 0.030), (0.003, 0.112, 0.06), "GlossBlack", bevel=0.0)


@asset("InfoDesk", (1.60, 2.60, None))
def info_desk(a):
    """半圆问询台：木格栅前脸、石材高台面、里圈员工台。"""
    from fam_home import mug
    xc, xb = -0.50, -0.80

    def band(ro, ri, z0, z1, mat, x=xb, **kw):
        a.prism(u_band(ro, ri, xc, x), z1 - z0, mat, plane="xy", offset=(z0 + z1) / 2, smooth=30, **kw)
    band(1.215, 1.17, 0.0, 0.09, "MetalBlack", x=-0.78, bevel=0.002)
    band(1.250, 1.205, 0.09, 1.10, "LacCream", x=-0.79, bevel=0.003)
    band(1.262, 1.245, 0.09, 0.115, "LightPanel", x=-0.792, bevel=0.002)
    band(1.262, 1.245, 1.055, 1.075, "LightPanel", x=-0.792, bevel=0.002)
    band(1.30, 0.95, 1.105, 1.15, "Quartz", bevel=0.008, seg=3)
    band(1.205, 0.62, 0.7155, 0.745, "Oak", x=-0.803, bevel=0.003)
    band(1.02, 1.00, 0.745, 1.105, "LacCream", x=-0.79, bevel=0.002)
    gap = 0.60 / 1.27                                            # 正中留给招牌
    n, zt = 96, 1.045
    for i in range(n):
        t = -math.pi / 2 + math.pi * (i + 0.5) / n
        with a.at((xc + 1.250 * math.cos(t), 1.250 * math.sin(t), 0), (0, 0, math.degrees(t))):
            for q0, q1 in (((0.125, 0.54), (0.93, zt)) if abs(t) < gap else ((0.125, zt),)):
                a.box((0.009, 0, (q0 + q1) / 2), (0.020, 0.026, q1 - q0), "Walnut", bevel=0.003, grain="z")
    for s in (-1, 1):
        for i in range(7):
            a.box((xc - 0.02 - i * 0.041, s * 1.259, 0.585), (0.026, 0.020, 0.92), "Walnut", bevel=0.003, grain="z")
        a.span(xb, xb + 0.03, *sorted((s * 1.265, s * 0.63)), 0.0, 0.715, "LacCream", bevel=0.003, grain="z")                   # 端头封板
        a.span(xb, xb + 0.03, *sorted((s * 1.265, s * 0.99)), 0.715, 1.104, "LacCream", bevel=0.003, grain="z")
    th = 1.16 / 1.272
    poly = [(xc + r * math.cos(t), r * math.sin(t)) for r, d in ((1.272, 1), (1.250, -1)) for t in [d * (-th / 2 + th * i / 16) for i in range(17)]]
    a.prism(poly, 0.37, "LacNavy", plane="xy", offset=0.735, bevel=0.003)
    arc_picture(a, "Signs/sign4", xc, 1.2735, 1.10, 0.735, 0.257)
    # 工位：两台显示器、键盘、电话；台面：折页、铃、地图
    for s in (-1, 1):
        t = s * 42
        c, d = math.cos(math.radians(t)), math.sin(math.radians(t))
        monitor(a, xc + 0.88 * c, 0.88 * d, 0.745, t + 180, "Screens/desk2" if s < 0 else "Screens/desk1", 0.46)
        keyboard(a, xc + 0.70 * c, 0.70 * d, 0.745, t + 180)
        with a.at((xc, 0, 0), (0, 0, s * 74)):
            a.span(0.66, 1.15, -0.20, 0.20, 0.06, 0.714, "LacGrey", bevel=0.003)
            with a.at((0, 0, 0), (0, 0, 180)):
                for k in range(3):
                    a.door(-0.659, -0.2, 0.2, 0.065 + k * 0.215, 0.275 + k * 0.215, "LacGrey", handle="bar")
    papers(a, xc + 0.80, 0.02, 0.745, 90, 6)
    mug(a, xc + 0.72, 0.28, 0.745, "GlossMint")
    with a.at((xc + 0.38, -0.90, 0.745), (0, 0, 118)):          # 电话
        a.box((0, 0, 0.022), (0.18, 0.17, 0.035), "PlasticBlack", bevel=0.010, seg=3, rot=(0, 6, 0))
        a.tube([(-0.07, -0.055, 0.055), (-0.06, -0.055, 0.066), (0.06, -0.055, 0.058), (0.07, -0.055, 0.044)], None, "PlasticBlack", flat=(0.042, 0.022), fillet=0.02)
        for r in range(4):
            for c in range(3):
                a.box((0.055 - r * 0.026, 0.015 + c * 0.024, 0.041 + r * 0.0026), (0.016, 0.017, 0.006), "PlasticGrey", bevel=0.002)
    z = 1.15
    leaflets(a, xc + 1.10 * math.cos(0.62), 1.10 * math.sin(0.62), z, math.degrees(0.62))
    a.lathe([(0, 0), (0.04, 0), (0.042, 0.010), (0.036, 0.018), (0.030, 0.034), (0.010, 0.043), (0, 0.044)], "Brass", seg=28, center=(xc + 1.17, -0.02, z), smooth=70)
    a.cyl((xc + 1.17, -0.02, z + 0.043), (xc + 1.17, -0.02, z + 0.052), 0.005, "Chrome", seg=10)
    with a.at((xc + 1.12 * math.cos(-0.36), 1.12 * math.sin(-0.36), z), (0, 0, -21)):
        a.picture("Signs/map", (0, 0, 0.0035), 0.34, 0.24, face="+z")
        a.box((0, 0, 0.001), (0.242, 0.342, 0.0016), "Wax", bevel=0.0)
    for t in (-72, -36, 0, 36, 72):
        with a.at((xc, 0, 0), (0, 0, t)):
            a.hit(0.95, 1.27, -0.40, 0.40, 0.0, 1.15)
            a.hit(0.66, 0.95, -0.24, 0.24, 0.0, 0.75)
    for s in (-1, 1):
        a.hit(xb, xc, *sorted((s * 1.29, s * 0.64)), 0.0, 1.10)


@asset("GateDesk", (0.70, 1.50, 1.15))
def gate_desk(a):
    """登机口检票台：前脸灯箱、高台面、登机牌扫描机、话筒、朝里的屏。"""
    a.span(-0.22, 0.24, -0.70, 0.70, 0.0, 0.08, "MetalBlack", bevel=0.003)
    a.prism([(0.20, 0.08), (0.255, 0.08), (0.325, 1.02), (0.20, 1.02)], 1.44, "LacCharcoal", plane="xz", bevel=0.004, grain="y")
    for s in (-1, 1):
        a.prism([(-0.31, 0.0), (0.262, 0.0), (0.335, 1.02), (0.10, 1.02), (0.02, 0.89), (-0.31, 0.89)], 0.03, "Walnut", plane="xz", offset=s * 0.735, bevel=0.003, grain="z")
    a.span(0.06, 0.35, -0.75, 0.75, 1.02, 1.06, "QuartzDark", bevel=0.006, seg=3, grain="y")
    a.span(-0.35, 0.20, -0.72, 0.72, 0.855, 0.885, "Walnut", bevel=0.003, grain="y")
    with slope(a, (0.2665, 0.23), (0.3105, 0.90)):
        a.box((0.004, 0, 0.0), (0.012, 1.36, 0.66), "LacGrey", bevel=0.004)
        for i in range(1, 4):
            a.box((0.0105, 0, -0.33 + i * 0.165), (0.002, 1.36, 0.004), "Black", bevel=0.0)
        a.picture("Signs/sign6", (0.0165, 0, 0.13), 1.02, 0.238, thick=0.005, back="Alu")
        a.box((0.0115, 0, -0.318), (0.006, 1.34, 0.012), "LightCool", bevel=0.002)
    for c in range(2):                                          # 员工侧柜门
        a.span(-0.27, 0.20, -0.72 + c * 0.72, c * 0.72, 0.08, 0.60, "LacGrey", bevel=0.003)
        with a.at(rot=(0, 0, 180)):
            a.door(0.272, -c * 0.72, 0.72 - c * 0.72, 0.085, 0.595, "LacGrey", handle="bar", side=1 if c else -1)
    monitor(a, -0.02, 0.28, 0.885, 180, "Screens/desk1", 0.38)
    keyboard(a, -0.24, 0.26, 0.885, 180)
    a.box((-0.08, -0.42, 0.945), (0.24, 0.21, 0.12), "PlasticGrey", bevel=0.012, seg=3)                   # 打印机
    with a.at((-0.21, -0.42, 0.965), (0, -20, 0)):
        a.box((0, 0, 0), (0.09, 0.15, 0.0015), "Wax", bevel=0.0)
    with a.at((0.20, -0.50, 1.06), (0, 0, 0)):                  # 登机牌扫描机
        a.prism([(-0.11, 0.0), (0.11, 0.0), (0.11, 0.035), (0.02, 0.09), (-0.11, 0.09)], 0.19, "PlasticDark", plane="xz", bevel=0.008, seg=3)
        with slope(a, (0.11, 0.035), (0.02, 0.09)):
            a.box((0.0015, 0, 0.0), (0.004, 0.12, 0.072), "GlassDark", bevel=0.001)
            a.box((0.0015, 0.078, 0.0), (0.004, 0.012, 0.072), "LedGreen", bevel=0.001)
    a.cyl((0.16, -0.10, 1.06), (0.16, -0.10, 1.078), 0.045, "PlasticBlack", seg=28, bevel=0.005)           # 鹅颈话筒
    a.tube([(0.16, -0.10, 1.07), (0.15, -0.10, 1.11), (0.10, -0.10, 1.135), (0.03, -0.10, 1.125)], 0.0035, "MetalBlack", seg=8, fillet=0.03)
    a.cyl((0.035, -0.10, 1.126), (-0.005, -0.10, 1.118), 0.010, "Rubber", seg=14, bevel=0.004)
    papers(a, 0.22, 0.46, 1.06, 94, 5)
    a.hit(0.02, 0.34, -0.75, 0.75, 0.0, 1.06)
    a.hit(-0.35, 0.02, -0.75, 0.75, 0.0, 0.89)


# ------------------------------------------------------------------ 行李
def stadium(L, rm, t):
    """跑道形中线(直段半长L，端圆半径rm)上t(0~1)处：垂足/圆心(0,cy)和外法线。"""
    p = 4 * L + 2 * math.pi * rm
    d = (t % 1.0) * p
    if d < 2 * L:
        return -L + d, 1.0, 0.0
    d -= 2 * L
    if d < math.pi * rm:
        return L, math.cos(d / rm), math.sin(d / rm)
    d -= math.pi * rm
    if d < 2 * L:
        return L - d, -1.0, 0.0
    d -= 2 * L
    return -L, -math.cos(d / rm), -math.sin(d / rm)


def stadium_loft(a, L, rm, profile, mat, n=120, smooth=35.0):
    """把剖面[(离中线的半径,高)](外轮廓从下到上)沿跑道形走一圈。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    per = 4 * L + 2 * math.pi * rm
    dist = [0.0]
    for p, q in zip(profile, profile[1:]):
        dist.append(dist[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
    grid = []
    for i in range(n):
        cy, nx, ny = stadium(L, rm, i / n)
        grid.append([bm.verts.new((nx * r, cy + ny * r, z)) for r, z in profile])
    for i in range(n):
        A, B = grid[i], grid[(i + 1) % n]
        for k in range(len(profile) - 1):
            f = bm.faces.new([A[k], B[k], B[k + 1], A[k + 1]])
            for l, (u, v) in zip(f.loops, ((i, k), (i + 1, k), (i + 1, k + 1), (i, k + 1))):
                l[uv].uv = (u / n * per, dist[v])
    bm.normal_update()
    a.merge(bm, mat, smooth)


@asset("BaggageCarousel", (3.00, 7.00, 1.00))
def baggage_carousel(a):
    """跑道形行李转盘：斜面叠鳞片橡胶板，中岛不锈钢，双面指示牌。"""
    a.cut = 0.4
    L, rm = 2.0, 1.10
    r0, z0, r1, z1 = 1.43, 0.385, 0.70, 0.735                    # 斜面外沿/内沿
    stadium_loft(a, L, rm, [(1.36, 0.0), (1.36, 0.09)], "MetalBlack")
    stadium_loft(a, L, rm, [(1.36, 0.089), (1.455, 0.089), (1.46, 0.094), (1.46, 0.335)], "Steel")
    stadium_loft(a, L, rm, [(1.455, 0.330), (1.492, 0.334), (1.50, 0.345), (1.50, 0.385), (1.492, 0.398), (1.46, 0.400), (1.445, 0.392), (1.44, 0.34)], "Rubber", smooth=60)
    for i in range(28):                                         # 裙板分缝
        cy, nx, ny = stadium(L, rm, (i + 0.5) / 28)
        a.box((nx * 1.4605, cy + ny * 1.4605, 0.212), (0.003, 0.004, 0.235), "Black", bevel=0.0, rot=(0, 0, math.degrees(math.atan2(ny, nx))))
    n = 46
    for i in range(n):                                          # 鳞片板：后一片压在前一片上
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        nu, nv = 6, 5
        g = []
        for k in range(nv + 1):
            row = []
            for j in range(nu + 1):
                u, v = j / nu, k / nv
                t = (i + v * 1.14 + 0.34 * 4 * u * (1 - u) - 0.1) / n
                cy, nx, ny = stadium(L, rm, t)
                r = r0 + (r1 - r0) * u
                z = z0 + (z1 - z0) * u + 0.004 + 0.022 * v + 0.010 * math.sin(math.pi * u)
                row.append((nx * r, cy + ny * r, z, r, t * 15.0))
            g.append(row)
        top = [[bm.verts.new(p[:3]) for p in row] for row in g]
        low = [bm.verts.new((p[0], p[1], p[2] - 0.010)) for p in g[-1]]
        for k in range(nv):
            for j in range(nu):
                q = [(k, j), (k + 1, j), (k + 1, j + 1), (k, j + 1)]
                f = bm.faces.new([top[p][o] for p, o in q])
                for l, (p, o) in zip(f.loops, q):
                    l[uv].uv = (g[p][o][3], g[p][o][4])
        for j in range(nu):
            f = bm.faces.new([top[nv][j], low[j], low[j + 1], top[nv][j + 1]])
            for l in f.loops:
                l[uv].uv = (l.vert.co.x, l.vert.co.z)
        bm.normal_update()
        a.merge(bm, "Rubber", 30.0)
        a.tube([(p[0], p[1], p[2] + 0.001) for p in g[-1]], None, "RubberGrey", flat=(0.016, 0.005), smooth=40)      # 板边
        cy, nx, ny = stadium(L, rm, (i + 0.62) / n)             # 压钉
        for r in (1.385, 0.76):
            z = z0 + (z1 - z0) * (r0 - r) / (r0 - r1) + 0.020
            a.cyl((nx * r, cy + ny * r, z - 0.006), (nx * r, cy + ny * r, z + 0.004), 0.011, "Steel", seg=10)
    stadium_loft(a, L, rm, [(0.745, 0.70), (0.745, 0.755), (0.735, 0.765), (0.70, 0.765)], "Rubber", smooth=60)
    stadium_loft(a, L, rm, [(0.715, 0.74), (0.715, 0.80), (0.700, 0.815), (0.0001, 0.825)], "Steel", smooth=30)
    for i in range(7):                                          # 中岛盖板缝
        y = -2.4 + i * 0.8
        w = 1.40 if abs(y) < 2.0 else 2 * math.sqrt(0.70 ** 2 - (abs(y) - 2.0) ** 2)
        a.box((0, y, 0.8215), (w, 0.004, 0.010), "Black", bevel=0.0)
    for y in (-1.45, 1.45):                                     # 双面灯牌
        for s in (-1, 1):
            a.cyl((0, y + s * 0.32, 0.81), (0, y + s * 0.32, 0.85), 0.020, "Steel", seg=16)
        a.box((0, y, 0.922), (0.07, 0.80, 0.156), "MetalBlack", bevel=0.008, seg=3)
        for f, s in (("+x", 1), ("-x", -1)):
            crop(a, "Signs/sign5", (0, 0.08, 1, 0.92), (s * 0.0362, y, 0.922), 0.72, 0.1405, face=f)
    a.box((0, 0, 0.865), (0.42, 0.56, 0.10), "MetalYellow", bevel=0.010, seg=3)                           # 急停和告示
    a.cyl((0, 0.18, 0.915), (0, 0.18, 0.925), 0.030, "PlasticGrey", seg=24)
    a.cyl((0, 0.18, 0.925), (0, 0.18, 0.955), 0.024, "PlasticRed", seg=24, bevel=0.006)
    for s, f in ((1, "+x"), (-1, "-x")):
        crop(a, "Signs/step", (0, 0, 1, 0.62), (s * 0.2112, -0.06 * s, 0.866), 0.26, 0.078, face=f)
    # 行李
    bags = [(0.07, "LacNavy", (0.24, 0.42, 0.58), 0), (0.20, "LacRed", (0.20, 0.36, 0.48), 24), (0.335, "LacSage", (0.26, 0.45, 0.60), -12), (0.45, "LacYellow", (0.21, 0.36, 0.50), 90),
            (0.63, "LacCharcoal", (0.25, 0.43, 0.60), 8), (0.70, "LacTaupe", (0.22, 0.38, 0.50), -30), (0.90, "LacPink", (0.22, 0.38, 0.50), 14)]
    tilt = math.degrees(math.atan2(z1 - z0, r0 - r1))
    for t, m, (d, w, h), turn in bags:
        cy, nx, ny = stadium(L, rm, t)
        r = 1.07
        z = z0 + (z1 - z0) * (r0 - r) / (r0 - r1) + 0.034
        with a.at((nx * r, cy + ny * r, z), (0, tilt, math.degrees(math.atan2(ny, nx)))):
            with a.at((0, 0, d / 2), (0, 0, turn)):
                with a.at((0, 0, 0), (0, 90, 0)):
                    suitcase(a, (0, 0, -0.045 - h / 2), size=(d, w, h), mat=m, ribs=5)
    cy, nx, ny = stadium(L, rm, 0.545)
    with a.at((nx * 1.05, cy + ny * 1.05, 0.60), (0, tilt, math.degrees(math.atan2(ny, nx)))):
        with a.at((0.20, 0, 0.09), (0, -90, 0)):
            backpack(a, (0, 0, 0), (0, 0, 0), "CottonDenim")
    a.hit(-1.48, 1.48, -2.0, 2.0, 0.0, 0.45)
    a.hit(-0.74, 0.74, -2.5, 2.5, 0.45, 0.83)
    for s in (-1, 1):
        a.hit(-1.28, 1.28, *sorted((s * 2.0, s * 2.75)), 0.0, 0.45)
        a.hit(-0.80, 0.80, *sorted((s * 2.75, s * 3.25)), 0.0, 0.45)


def cart(a, x=0.0, ad="Signs/sign5", grip="PlasticBlue"):
    """机场行李手推车：往+X推，把手在-X端。平台前低后高，能一辆套一辆。"""
    with a.at((x, 0, 0)):
        for s in (-1, 1):
            a.tube([(-0.435, s * 0.245, 1.00), (-0.415, s * 0.245, 0.86), (-0.335, s * 0.245, 0.27), (-0.28, s * 0.24, 0.235), (0.30, s * 0.185, 0.165), (0.405, s * 0.13, 0.16)], 0.0125, "Chrome", seg=12, fillet=0.06)
            a.tube([(-0.315, s * 0.245, 0.245), (-0.36, s * 0.262, 0.115)], None, "Galvanized", flat=(0.035, 0.012))              # 后轮架
            a.cyl((-0.36, s * 0.262, 0.075), (-0.36, s * 0.290, 0.075), 0.075, "Rubber", seg=28, bevel=0.008)
            a.cyl((-0.36, s * 0.260, 0.075), (-0.36, s * 0.293, 0.075), 0.045, "PlasticGrey", seg=20)
            a.cyl((-0.36, s * 0.292, 0.075), (-0.36, s * 0.298, 0.075), 0.010, "Chrome", seg=12)
            caster(a, 0.335, s * 0.125, 0.046)
            a.cyl((0.335, s * 0.125, 0.10), (0.335, s * 0.14, 0.165), 0.010, "Galvanized", seg=10)
        a.tube([(0.405, -0.13, 0.16), (0.448, 0, 0.16), (0.405, 0.13, 0.16)], 0.0125, "Chrome", seg=12, fillet=0.05)
        a.tube([(0.43, -0.155, 0.155), (0.462, -0.05, 0.155), (0.462, 0.05, 0.155), (0.43, 0.155, 0.155)], None, "Rubber", flat=(0.012, 0.05), fillet=0.05)     # 防撞条
        a.rod((-0.36, -0.262, 0.115), (-0.36, 0.262, 0.115), 0.010, "Galvanized", seg=10)
        for i in range(5):                                      # 平台纵条+横撑
            k = (i - 2) / 2
            a.tube([(-0.315, k * 0.185, 0.258), (0.30, k * 0.14, 0.180), (0.40, k * 0.10, 0.172)], 0.006, "Chrome", seg=8, fillet=0.05)
        for x0, w, z in ((-0.30, 0.235, 0.245), (0.0, 0.212, 0.205), (0.29, 0.186, 0.168)):
            a.rod((x0, -w, z), (x0, w, z), 0.008, "Chrome", seg=10)
        a.tube([(0.36, -0.14, 0.17), (0.385, -0.14, 0.27), (0.385, 0.14, 0.27), (0.36, 0.14, 0.17)], 0.009, "Chrome", seg=10, fillet=0.03)       # 前挡
        for z, xx in ((0.40, -0.353), (0.60, -0.380)):          # 靠背横杆
            a.rod((xx, -0.245, z), (xx, 0.245, z), 0.008, "Chrome", seg=10)
        a.cyl((-0.440, -0.270, 1.015), (-0.440, 0.270, 1.015), 0.019, grip, seg=16, bevel=0.006)
        a.cyl((-0.440, -0.06, 1.015), (-0.440, 0.06, 1.015), 0.0205, "PlasticBlack", seg=16)
        a.rod((-0.452, -0.23, 0.965), (-0.452, 0.23, 0.965), 0.008, "PlasticRed", seg=10)                  # 刹车杆
        for s in (-1, 1):
            a.rod((-0.428, s * 0.245, 0.965), (-0.452, s * 0.225, 0.965), 0.006, "Chrome", seg=8)
            a.box((-0.440, s * 0.255, 1.0), (0.036, 0.040, 0.05), "PlasticBlack", bevel=0.008)
        with slope(a, (-0.382, 0.64), (-0.412, 0.86)):          # 广告牌
            a.box((0, 0, 0), (0.010, 0.44, 0.20), "MetalWhite", bevel=0.003)
            for f, s in (("+x", 1), ("-x", -1)):
                a.picture(ad, (s * 0.0062, 0, 0), 0.42, 0.098, face=f)


@asset("LuggageCart", (0.95, 0.60, 1.05))
def luggage_cart(a):
    with a.at((0, 0, 0), (0, 0, 0), (1, 1, 1.012)):
        cart(a)
    a.hit(-0.34, 0.46, -0.24, 0.24, 0.0, 0.27)
    with slope(a, (-0.34, 0.27), (-0.44, 1.04)):
        a.hit(-0.02, 0.02, -0.27, 0.27, -0.39, 0.39)


@asset("LuggageCartRow", (2.20, 0.62, 1.05))
def luggage_cart_row(a):
    for i in range(5):
        with a.at((0, 0, 0), (0, 0, 0), (1, 1.03, 1.012)):
            cart(a, -0.625 + i * 0.3125)
    a.hit(-1.08, 1.08, -0.26, 0.26, 0.0, 0.45)
    a.hit(-1.10, 0.28, -0.29, 0.29, 0.45, 1.04)


@asset("Suitcases", (0.60, 0.95, 0.75))
def suitcases(a):
    suitcase(a, (-0.12, -0.23, 0), (0, 0, 8), (0.27, 0.45, 0.645), "LacNavy", ribs=7)
    suitcase(a, (-0.10, 0.235, 0), (0, 0, -9), (0.23, 0.38, 0.50), "LacYellow", ribs=5, tag=False)
    with a.at((0.165, 0.27, 0.0), (0, 0, 18)):                  # 小皮箱
        a.box((0, 0, 0.155), (0.135, 0.36, 0.27), "LeatherBrown", bevel=0.018, seg=4)
        for y in (-0.10, 0.10):
            a.tube([(x, y, z + 0.155) for x, z in rounded_rect(0.141, 0.276, 0.02, 3)], None, "LeatherTan", closed=True, flat=(0.028, 0.004))
            a.box((0.0725, y, 0.20), (0.008, 0.036, 0.030), "Brass", bevel=0.002)
        for sy in (-1, 1):
            for sz in (-1, 1):
                a.box((0, sy * 0.163, 0.155 + sz * 0.118), (0.142, 0.042, 0.042), "LeatherTan", bevel=0.014, seg=3)
            a.cyl((0, sy * 0.14, 0.0), (0, sy * 0.14, 0.022), 0.012, "Brass", seg=12)
        a.tube([(0, -0.055, 0.288), (0, -0.05, 0.318), (0, 0.05, 0.318), (0, 0.055, 0.288)], None, "LeatherTan", flat=(0.010, 0.024), fillet=0.018)
    backpack(a, (0.165, -0.16, 0.0), (0, -8, -14), "CottonTeal", h=0.40)
    a.hit(-0.28, 0.04, -0.47, 0.0, 0.0, 0.72)
    a.hit(-0.25, 0.04, 0.03, 0.46, 0.0, 0.57)
    a.hit(0.06, 0.28, -0.32, 0.46, 0.0, 0.36)


@asset("StanchionLine", (0.36, 2.00, 1.00))
def stanchion_line(a):
    for s in (-1, 1):
        y = s * 0.82
        a.cyl((0, y, 0), (0, y, 0.010), 0.176, "Rubber", seg=48)
        a.lathe([(0.18, 0.008), (0.18, 0.016), (0.172, 0.024), (0.10, 0.036), (0.045, 0.050), (0.034, 0.075), (0.030, 0.085)], "Steel", seg=48, center=(0, y, 0), smooth=60)
        a.cyl((0, y, 0.07), (0, y, 0.885), 0.030, "Steel", seg=28)
        a.cyl((0, y, 0.872), (0, y, 0.972), 0.036, "PlasticBlack", seg=28, bevel=0.004)
        a.lathe([(0.036, 0.970), (0.037, 0.980), (0.032, 0.992), (0.018, 0.999), (0, 1.0)], "Chrome", seg=28, center=(0, y, 0), smooth=70)
        for k in (s * 90, 0, 180):                              # 备用卡口
            with a.at((0, y, 0.922), (0, 0, k)):
                a.box((0.036, 0, 0), (0.008, 0.016, 0.066), "PlasticDark", bevel=0.002)
        a.box((0, s * 0.776, 0.922), (0.018, 0.020, 0.062), "PlasticBlack" if s < 0 else "Chrome", bevel=0.004)
    pts = [(0, -0.775 + 1.55 * i / 16, 0.922 - 0.012 * (1 - (i / 8 - 1) ** 2)) for i in range(17)]
    a.tube(pts, None, "CanvasBlue", flat=(0.0022, 0.048), smooth=60)
    for dz in (-0.0195, 0.0195):                                # 织带边线
        a.tube([(0, p[1], p[2] + dz) for p in pts], None, "CottonWhite", flat=(0.0030, 0.004))
    for s in (-1, 1):
        a.hit_capsule((0, s * 0.82, 0.05), (0, s * 0.82, 0.95), 0.045)
    a.hit(-0.01, 0.01, -0.78, 0.78, 0.88, 0.95)


# ------------------------------------------------------------------ 吊挂灯箱指示牌(z=0在灯箱底，吊杆向上)
@asset("SignHang_Wait", (0.14, 1.85, 0.75), k=0)
@asset("SignHang_Ticket", (0.14, 1.85, 0.75), k=1)
@asset("SignHang_Security", (0.14, 1.85, 0.75), k=2)
@asset("SignHang_Exit", (0.14, 1.85, 0.75), k=3)
@asset("SignHang_Info", (0.14, 1.85, 0.75), k=4)
@asset("SignHang_Baggage", (0.14, 1.85, 0.75), k=5)
@asset("SignHang_Gate", (0.14, 1.85, 0.75), k=6)
@asset("SignHang_Checkin", (0.14, 1.85, 0.75), k=7)
@asset("SignHang_Ferry", (0.14, 1.85, 0.75), k=8)
@asset("SignHang_Platform", (0.14, 1.85, 0.75), k=9)
def sign_hang(a, k):
    a.ground = False
    a.no_hit()
    W, H = 1.85, 0.485
    a.span(-0.056, 0.056, -W / 2 + 0.03, W / 2 - 0.03, 0.012, H - 0.012, "MetalDark", bevel=0.004)
    for z in (0.014, H - 0.014):                                # 上下铝槽+两端弧盖
        a.box((0, 0, z), (0.128, W - 0.06, 0.024), "Alu", bevel=0.006, seg=3)
    for s in (-1, 1):
        a.prism(rounded_rect(0.14, 0.05, 0.022), H, "Alu", plane="xy", offset=H / 2, bevel=0.004, loc=(0, s * (W / 2 - 0.025), 0), grain="z", smooth=60)
    for f, s in (("+x", 1), ("-x", -1)):
        a.span(*sorted((s * 0.054, s * 0.0585)), -W / 2 + 0.05, W / 2 - 0.05, 0.028, H - 0.028, "PlasticWhite", bevel=0.001)
        a.picture("Signs/sign%d" % k, (s * 0.0595, 0, H / 2), 1.74, 0.4065, face=f)
        for z in (0.0335, H - 0.0335):                          # 画面上下的亮边
            a.box((s * 0.0595, 0, z), (0.004, 1.74, 0.006), "LightCool", bevel=0.001)
    for s in (-1, 1):                                           # 吊杆、接头、天花盘、电源线
        y = s * 0.62
        a.box((0, y, H + 0.006), (0.07, 0.10, 0.014), "Steel", bevel=0.003)
        a.cyl((0, y, H + 0.010), (0, y, H + 0.045), 0.015, "Steel", seg=16)
        a.cyl((0, y, H + 0.04), (0, y, 0.742), 0.008, "Steel", seg=12)
        a.cyl((0, y, 0.728), (0, y, 0.75), 0.045, "Steel", r2=0.048, seg=28)
        for q in (-1, 1):
            bolt(a, (0, y + q * 0.036, H + 0.013), "+z", 0.006)
    a.tube([(0.0, 0.50, H), (0.0, 0.52, H + 0.05), (0.0, 0.60, H + 0.09), (0.011, 0.618, 0.73)], 0.004, "PlasticBlack", seg=6, fillet=0.03)
