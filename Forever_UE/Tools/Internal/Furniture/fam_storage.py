# 超市和仓库家具：货架、冷柜、收银台、购物车、托盘货架、叉车等。坐标约定见flib.py：+X正面、原点底面中心。
# 前半是货物/托盘/脚轮等小件(fam_industry也用)，后半是成品。
import math

from flib import PRINTS, asset, rounded_rect
from mathutils import Vector, noise

import bmesh


# ------------------------------------------------------------------ 图集裁片(只在内存里加名字)
def crop(name, src, x0, y0, x1, y1):
    atlas, u0, v0, u1, v1 = PRINTS[src]
    PRINTS[name] = (atlas, u0 + (u1 - u0) * x0, v0 + (v1 - v0) * y0, u0 + (u1 - u0) * x1, v0 + (v1 - v0) * y1)


for _i in range(24):
    crop("Goods/lab%d" % _i, "Goods/pack%d" % _i, 0.0, 0.0, 1.0, 0.70)             # 瓶贴：品名+图案
for _i in range(16):
    crop("Goods/card%d" % _i, "Goods/price%d" % (_i // 4), (_i % 4) / 4 + 0.012, 0.03, (_i % 4 + 1) / 4 - 0.012, 0.97)
crop("Signs/coldband", "Signs/cold", 0.0, 0.27, 1.0, 0.68)
crop("Signs/cashier", "Signs/sign10", 0.30, 0.04, 0.99, 0.96)


# ------------------------------------------------------------------ 自由曲面
def surf(a, fn, nu, nv, mat, tile=None, size=(1.0, 1.0), smooth=180.0, flip=False):
    """fn(u,v)->点，u、v取0~1的网格曲面。tile=图集名时贴整幅图(u向右v向上)，否则按size(米)平铺。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    if tile:
        atlas, u0, v0, u1, v1 = PRINTS[tile]
        mat = "Print" + atlas
        ou = ov = 0
    else:
        u0, v0, u1, v1 = 0.0, 0.0, size[0], size[1]
        ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    g = [[bm.verts.new(fn(i / nu, j / nv)) for i in range(nu + 1)] for j in range(nv + 1)]
    for j in range(nv):
        for i in range(nu):
            q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
            if flip:
                q = q[::-1]
            f = bm.faces.new([g[t][s] for s, t in q])
            for l, (s, t) in zip(f.loops, q):
                p, r = s / nu, t / nv
                l[uv].uv = (u0 + (u1 - u0) * p, v1 + (v0 - v1) * r) if tile else (ou + p * u1, ov + r * v1)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bm.normal_update()
    a.merge(bm, mat, smooth)


def rect_loft(a, rings, mat, steps=4, smooth=35.0, matrix=None, caps=(True, True)):
    """圆角矩形逐层放样，rings=[(中心x,中心y,宽x,宽y,圆角,z)]。开口容器=外壁往上写再把内壁往下写。"""
    bm = bmesh.new()
    rows = []
    for cx, cy, wx, wy, r, z in rings:
        r = min(r, wx * 0.49, wy * 0.49)
        rows.append([bm.verts.new((cx + x, cy + y, z)) for x, y in rounded_rect(wx, wy, r, steps)])
    n = len(rows[0])
    for A, B in zip(rows, rows[1:]):
        for k in range(n):
            j = (k + 1) % n
            bm.faces.new([A[k], A[j], B[j], B[k]])
    if caps[0]:
        bm.faces.new(rows[0][::-1])
    if caps[1]:
        bm.faces.new(rows[-1])
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    a.slices(bm)
    bm.normal_update()
    a.box_uv(bm, "y")
    a.merge(bm, mat, smooth, matrix)


def wire(a, pts, r, mat, seg=5, closed=False, fillet=0.0):
    """细铁丝：不切段，省面。"""
    keep, a.cut = a.cut, 9.0
    a.tube(pts, r, mat, seg=seg, closed=closed, fillet=fillet, caps=False)
    a.cut = keep


def plain(a, x0, x1, y0, y1, z0, z1, mat, bevel=0.0):
    """不倒角的小方块(孔、胶带、标记)。"""
    a.span(x0, x1, y0, y1, z0, z1, mat, bevel=bevel, seg=1)


def bolt(a, pos, face="+x", r=0.008, mat="Galvanized"):
    n = {"x": (1, 0, 0), "y": (0, 1, 0), "z": (0, 0, 1)}[face[1]]
    s = 1 if face[0] == "+" else -1
    a.cyl(pos, [pos[i] + n[i] * s * r * 0.8 for i in range(3)], r, mat, seg=6, bevel=0.001, smooth=20)


def caster(a, x, y, h=0.10, mat="Rubber", fork="Galvanized", rot=0.0, w=0.026):
    """万向轮，h=到底板的总高。"""
    r = h * 0.40
    with a.at((x, y, 0), (0, 0, rot)):
        a.cyl((0.012, -w / 2, r), (0.012, w / 2, r), r, mat, seg=20, bevel=0.004)
        a.cyl((0.012, -w / 2 - 0.003, r), (0.012, w / 2 + 0.003, r), r * 0.45, "PlasticGrey", seg=14)
        for s in (-1, 1):
            a.prism([(-0.004, h - 0.008), (-0.022, h - 0.008), (0.002, r * 0.7), (0.022, r * 0.7), (0.024, h - 0.008)], 0.003, fork, plane="xz", offset=s * (w / 2 + 0.006), bevel=0.0)
        a.box((0, 0, h - 0.004), (0.058, 0.058, 0.008), fork, bevel=0.002, seg=1)


# ------------------------------------------------------------------ 商品
def bag(a, tile, x, y, z, w, d, h, rot=0.0):
    """立着的软袋：底部撑开、顶部压边。x,y=中心。"""
    s1 = Vector((a.rnd.uniform(0, 99), a.rnd.uniform(0, 99), 0))

    def side(sgn):
        def fn(u, v):
            p = u * 2 - 1
            k = min(1.0, v * 5 + 0.35) * max(0.0, 1 - v ** 5) ** 0.6 * max(0.0, 1 - abs(p) ** 5) ** 0.5
            x_ = d / 2 * k + 0.006 * k * noise.noise(Vector((u * 5, v * 6, sgn * 3)) + s1)
            return (sgn * (x_ + 0.0004), sgn * w / 2 * p * (0.93 + 0.07 * abs(2 * v - 1) ** 3), h * v)
        return fn
    with a.at((x, y, z), (0, 0, rot)):
        for s in (1, -1):
            surf(a, side(s), 6, 7, None, tile=tile)


def bottle(a, n, x, y, z, r, h, mat, cap="GlossRed", lite=False, seg=14):
    if lite:
        a.lathe([(r, 0), (r, h * 0.66), (r * 0.4, h * 0.88), (0, h)], mat, seg=10, center=(x, y, z), rings=False)
        a.can("Goods/lab%d" % n, (x, y, z + h * 0.16), r + 0.0006, h * 0.42, seg=10)
        return
    a.lathe([(0, 0.002), (r * 0.8, 0), (r, r * 0.25), (r, h * 0.14), (r * 0.97, h * 0.15), (r * 0.97, h * 0.60), (r, h * 0.61), (r * 0.96, h * 0.68), (r * 0.42, h * 0.87), (r * 0.40, h * 0.92)], mat, seg=seg, center=(x, y, z), rings=False, smooth=50)
    with a.at((x, y, z + h * 0.155), (0, 0, a.rnd.uniform(-25, 25))):
        a.can("Goods/lab%d" % n, (0, 0, 0), r * 1.0, h * 0.44, seg=seg)
    a.lathe([(r * 0.50, h * 0.90), (r * 0.50, h * 0.995), (r * 0.42, h), (0, h)], cap, seg=12, center=(x, y, z), rings=False)


def tin(a, n, x, y, z, r, h, lid="Alu", seg=16, tile="Goods/lab%d"):
    """罐头/杯子/广口瓶。"""
    with a.at((x, y, z), (0, 0, a.rnd.uniform(-22, 22))):
        a.can(tile % n, (0, 0, 0.003), r, h - 0.006, seg=seg)
        a.lathe([(r * 0.96, 0), (r * 1.02, 0.001), (r * 1.02, 0.004), (r, 0.005)], lid, seg=seg, rings=False)
        a.lathe([(r, h - 0.005), (r * 1.025, h - 0.003), (r * 1.02, h), (r * 0.93, h), (r * 0.91, h - 0.003), (0, h - 0.003)], lid, seg=seg, rings=False)


def milk(a, n, x, y, z, w, h, rot=0.0):
    """屋顶盒。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.package("Goods/pack%d" % n, (0, 0, h * 0.39), (w, w, h * 0.78), bevel=0.0015)
        t = w / 2 - 0.001
        a.prism([(-t, h * 0.78), (t, h * 0.78), (0.003, h * 0.94), (0.003, h), (-0.003, h), (-0.003, h * 0.94)], w - 0.003, "GlossWhite", plane="xz", bevel=0.0)


# 名字 -> (形状, 包装图号, 宽, 深, 高, 瓶身材质, 盖材质)
KINDS = {
    "cereal": ("box", 2, 0.175, 0.065, 0.245), "cookie": ("box", 4, 0.125, 0.055, 0.20), "choco": ("box", 14, 0.085, 0.035, 0.15), "coffee": ("box", 7, 0.105, 0.075, 0.17),
    "tooth": ("box", 17, 0.052, 0.045, 0.19), "powder": ("box", 3, 0.18, 0.09, 0.24), "tissue": ("box", 11, 0.115, 0.095, 0.20), "jellybox": ("box", 15, 0.12, 0.08, 0.18),
    "chips": ("bag", 5, 0.17, 0.09, 0.24), "candy": ("bag", 22, 0.14, 0.07, 0.19), "noodle": ("bag", 8, 0.14, 0.075, 0.19), "jelly": ("bag", 15, 0.145, 0.07, 0.18),
    "flour": ("bag", 20, 0.16, 0.09, 0.23), "rice": ("bag", 12, 0.22, 0.12, 0.295), "dog": ("bag", 21, 0.24, 0.12, 0.30), "soap": ("bag", 3, 0.19, 0.10, 0.245), "paper": ("bag", 11, 0.21, 0.13, 0.24),
    "tin": ("tin", 18, 0.080, 0.080, 0.105), "cola_can": ("tin", 16, 0.066, 0.066, 0.12), "yogurt": ("tin", 9, 0.075, 0.075, 0.09), "jar": ("jar", 7, 0.085, 0.085, 0.14), "orange_can": ("tin", 0, 0.066, 0.066, 0.12),
    "cola": ("bottle", 16, 0.072, 0.072, 0.245, "GlossBlack", "GlossRed"), "tea": ("bottle", 6, 0.068, 0.068, 0.225, "GlossGreen", "GlossWhite"), "water": ("bottle", 10, 0.068, 0.068, 0.225, "GlassBlue", "GlossBlue"),
    "soy": ("bottle", 13, 0.070, 0.070, 0.240, "GlossBlack", "GlossYellow"), "oil": ("bottle", 19, 0.115, 0.115, 0.285, "GlossYellow", "GlossGreen"), "juice": ("bottle", 0, 0.080, 0.080, 0.235, "FruitOrange", "GlossWhite"),
    "shampoo": ("bottle", 23, 0.072, 0.072, 0.215, "GlossWhite", "GlossBlue"), "lotion": ("bottle", 23, 0.066, 0.066, 0.19, "GlossMint", "GlossWhite"), "milk": ("milk", 1, 0.078, 0.078, 0.215), "ojuice": ("milk", 0, 0.078, 0.078, 0.215),
}


def product(a, kind, x, y, z, rot=0.0, lite=False):
    """一件商品，正面朝+X、前沿在x。"""
    k = KINDS[kind]
    n, w, d, h = k[1:5]
    cx = x - d / 2
    if k[0] == "box":
        a.package("Goods/pack%d" % n, (cx, y, z + h / 2), (d, w, h), rot=rot)
    elif k[0] == "bag":
        bag(a, "Goods/pack%d" % n, cx, y, z, w, d, h, rot)
    elif k[0] in ("tin", "jar"):
        tin(a, n, cx, y, z, w / 2, h, "GlossYellow" if k[0] == "jar" else "Alu", seg=12 if lite else 16)
    elif k[0] == "milk":
        milk(a, n, cx, y, z, w, h, rot)
    else:
        bottle(a, n, cx, y, z, w / 2, h, k[5], k[6], lite)


def stock(a, x, y0, y1, z, kinds, hmax, rows=2, gap=0.004):
    """在层板上从y0到y1铺满商品，一种3~5个面位。x=前沿，hmax=到上层的净高。"""
    i, used, miss, groups = a.rnd.randrange(len(kinds)), 0.0, 0, []
    while miss < len(kinds):                                   # 先排面位，剩下的缝均匀摊开
        kind = kinds[i % len(kinds)]
        i += 1
        w, d, h = KINDS[kind][2:5]
        n = min(a.rnd.randint(2, 3) if w > 0.15 else a.rnd.randint(3, 5), int((y1 - y0 - used) / (w + gap)))
        if h > hmax or n < 1:
            miss += 1
            continue
        miss = 0
        groups.append((kind, n))
        used += n * (w + gap)
    if not groups:
        print("  WARN %s empty shelf %s hmax %.2f" % (a.name, kinds, hmax))
        return
    extra = min(0.03, (y1 - y0 - used) / sum(n for _, n in groups))
    y = (y0 + y1) / 2 - (used + extra * sum(n for _, n in groups)) / 2
    for kind, n in groups:
        form, _, w, d, h = KINDS[kind][:5]
        for _ in range(n):
            layers = 2 if form in ("box", "tin") and 2 * h < hmax else 1
            for r in range(rows):
                if r == 0 and a.rnd.random() < 0.07:              # 被拿走一个
                    continue
                px = x - r * (d + gap) - a.rnd.uniform(0, 0.012)
                for k in range(layers if r or a.rnd.random() < 0.8 else 1):
                    product(a, kind, px, y + (w + gap + extra) / 2, z + k * (h + 0.0005), rot=a.rnd.uniform(-3, 3), lite=r > 0)
            y += w + gap + extra


def price_strip(a, x, y0, y1, z, h=0.036, tilt=0.0):
    """价签条：每段4个价，拼满。"""
    n = max(1, round((y1 - y0) / (h * 4)))
    w = (y1 - y0) / n
    for i in range(n):
        a.picture("Goods/price%d" % a.rnd.randrange(4), (x, y0 + w * (i + 0.5), z), w, h, tilt=tilt)


def price_card(a, x, y, z, face="+x", w=0.085, tilt=8, stick=0.0):
    a.picture("Goods/card%d" % a.rnd.randrange(16), (x, y, z), w, w * 0.95, thick=0.002, tilt=tilt, face=face)
    if stick:
        a.rod((x - 0.006, y, z - w * 0.5 - stick), (x - 0.006, y, z), 0.002, "Alu", seg=6)


# ------------------------------------------------------------------ 纸箱/麻袋/托盘
def carton(a, x, y, z, sx, sy, sz, rot=0.0, mat="Cardboard", marks=True):
    """封好的纸箱：胶带、唛头、面单。x,y=中心，z=底。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, sz / 2), (sx, sy, sz), mat, bevel=0.004, seg=1, grain="z")
        t = min(0.05, sx * 0.2)
        along_y = sy >= sx
        tape = "PlasticBeige" if mat == "Cardboard" else "PlasticGrey"
        if along_y:
            plain(a, -t / 2, t / 2, -sy / 2 - 0.0008, sy / 2 + 0.0008, sz - 0.0005, sz + 0.0008, tape)
            for s in (-1, 1):
                plain(a, -t / 2, t / 2, s * (sy / 2) - 0.0008, s * (sy / 2) + 0.0008, sz - 0.07, sz + 0.0006, tape)
        else:
            plain(a, -sx / 2 - 0.0008, sx / 2 + 0.0008, -t / 2, t / 2, sz - 0.0005, sz + 0.0008, tape)
            for s in (-1, 1):
                plain(a, s * (sx / 2) - 0.0008, s * (sx / 2) + 0.0008, -t / 2, t / 2, sz - 0.07, sz + 0.0006, tape)
        if marks:
            w = min(0.16, sy * 0.42, sz * 0.8)
            for s, f in ((1, "+x"), (-1, "-x")):
                k = a.rnd.random()
                if k < 0.75:
                    a.picture("Goods/boxmark", (s * (sx / 2 + 0.0009), s * (sy / 2 - w * 0.5 - 0.025), sz * 0.36), w, w * 0.64, face=f)
                if k > 0.35:
                    a.picture("Goods/label", (s * (sx / 2 + 0.0010), -s * (sy / 2 - w * 0.5 - 0.02), sz * 0.62), w * 0.85, w * 0.56, face=f)
            for s, f in ((1, "+y"), (-1, "-y")):
                if a.rnd.random() < 0.7:
                    w2 = min(0.15, sx * 0.5, sz * 0.8)
                    a.picture(a.rnd.choice(["Goods/boxmark", "Goods/label"]), (-s * sx * 0.16, s * (sy / 2 + 0.0010), sz * 0.40), w2, w2 * 0.64, face=f)


def open_carton(a, x, y, z, sx, sy, sz, rot=0.0):
    """敞口纸箱，四片翻盖。"""
    t = 0.004
    with a.at((x, y, z), (0, 0, rot)):
        a.span(-sx / 2, sx / 2, -sy / 2, sy / 2, 0, t, "Cardboard", bevel=0.001, seg=1)
        for s in (-1, 1):
            a.box((s * (sx / 2 - t / 2), 0, sz / 2), (t, sy, sz), "Cardboard", bevel=0.001, seg=1, grain="z")
            a.box((0, s * (sy / 2 - t / 2), sz / 2), (sx - 2 * t, t, sz), "Cardboard", bevel=0.001, seg=1, grain="z")
            with a.at((s * (sx / 2 - t / 2), 0, sz), (0, s * 35, 0)):
                a.box((s * sx * 0.24, 0, 0), (sx * 0.48, sy - 0.008, t * 0.8), "Cardboard", bevel=0.001, seg=1)
            with a.at((0, s * (sy / 2 - t / 2), sz), (-s * 55, 0, 0)):
                a.box((0, s * sx * 0.22, 0), (sx - 0.012, sx * 0.44, t * 0.8), "Cardboard", bevel=0.001, seg=1)
        a.picture("Goods/boxmark", (sx / 2 + 0.0008, sy * 0.2, sz * 0.4), 0.13, 0.083)


def sack(a, x, y, z, sx, sy, sz, mat="Canvas", rot=0.0, side=None, top=None, seam=True):
    """平放的编织/布袋，沿Y长，两头缝口。side/top=印在长侧面(+X和-X)/顶面的图。"""
    sd = Vector((a.rnd.uniform(0, 99), a.rnd.uniform(0, 99), a.rnd.uniform(0, 99)))
    e = 0.50

    def pw(c):
        return math.copysign(abs(c) ** e, c)

    def point(ct, st, w, out=0.0):
        k = max(0.0, 1 - abs(w) ** 5) ** 0.55
        hw, hh = sx / 2 * (0.88 + 0.12 * k), sz / 2 * (0.05 + 0.95 * k)
        zc = sz / 2 * (0.62 + 0.38 * k)
        px, pz = hw * ct, hh * st
        n = noise.noise(Vector((ct * 1.6, w * sy * 5, st * 1.6)) + sd) * 0.010 + noise.noise(Vector((ct * 4, w * sy * 13, st * 4)) + sd) * 0.004
        l = math.hypot(px, pz) + 1e-6
        g = 1 + (n * k + out) / l
        return (px * g, w * sy / 2 + 0.004 * math.sin(ct * 9) * (1 - k), max(0.0005, zc + pz * g))

    def body(u, v):
        t = -2 * math.pi * u
        return point(pw(math.cos(t)), pw(math.sin(t)), -math.cos(math.pi * v) * 0.55 + (v * 2 - 1) * 0.45)
    with a.at((x, y, z), (0, 0, rot)):
        surf(a, body, 24, 18, mat, size=(2 * (sx + sz), sy), flip=True)
        if side:
            pw_, ph = min(sy * 0.62, sz * 0.62 * 1.55), sz * 0.62
            for s in (1, -1):
                def lab(u, v, s=s):
                    sv = (v - 0.5) * ph / (sz / 2)
                    return point(s * max(0.0, 1 - abs(sv) ** (2 / e)) ** (e / 2), sv, s * (u - 0.5) * pw_ / (sy / 2), 0.0034)
                surf(a, lab, 14, 8, None, tile=side)
        if top:
            ph = sx * 0.62
            pw_ = min(sy * 0.8, ph * 1.55)

            def lab(u, v):
                c = -(v - 0.5) * ph / (sx / 2)
                return point(c, max(0.0, 1 - abs(c) ** (2 / e)) ** (e / 2), (u - 0.5) * pw_ / (sy / 2), 0.0034)
            surf(a, lab, 10, 8, None, tile=top)
        if seam:                                               # 缝口线
            for s in (-1, 1):
                wire(a, [(sx * 0.42 * (i / 6 * 2 - 1), s * sy * 0.488, sz * 0.335 + 0.003 * (i % 2)) for i in range(7)], 0.0035, "CottonRed" if mat != "Canvas" else "CottonBlue", seg=5)


def pallet(a, wood="Plank", z=0.0, dx=1.0, dy=1.2, nails=True):
    """四面进叉木托盘，高0.144。"""
    n = 7
    for i in range(n):                                         # 面板沿Y
        w = 0.10 if i % 2 else 0.12
        x = -dx / 2 + 0.06 + (dx - 0.12) * i / (n - 1)
        a.box((x, a.rnd.uniform(-0.002, 0.002), z + 0.133), (w, dy - a.rnd.uniform(0, 0.006), 0.022), wood, bevel=0.003, seg=1, grain="y")
        for y in (-dy / 2 + 0.07, 0.01, dy / 2 - 0.07):
            for s in (-0.02, 0.02) if nails else ():
                a.cyl((x + s, y, z + 0.1435), (x + s, y, z + 0.1449), 0.005, "SteelDark", seg=6, bevel=0)
    for y in (-dy / 2 + 0.07, 0.0, dy / 2 - 0.07):
        a.box((0, y, z + 0.111), (dx, 0.10, 0.022), wood, bevel=0.002, seg=1, grain="x")
        for x in (-dx / 2 + 0.07, 0.0, dx / 2 - 0.07):
            a.box((x, y, z + 0.061), (0.14, 0.10, 0.078), "Plywood", bevel=0.003, seg=1, grain="y")
        a.box((0, y, z + 0.011), (dx, 0.10, 0.022), wood, bevel=0.002, seg=1, grain="x")


def drum(a, x, y, z, mat="PlasticBlue", r=0.28, h=0.62):
    a.lathe([(0, 0), (r * 0.9, 0), (r * 0.97, 0.015), (r * 0.98, h * 0.30), (r, h * 0.32), (r, h * 0.35), (r * 0.98, h * 0.37), (r * 0.98, h * 0.63), (r, h * 0.65), (r, h * 0.68), (r * 0.98, h * 0.70), (r * 0.94, h * 0.92), (r, h * 0.94), (r, h), (r * 0.9, h), (r * 0.88, h - 0.025), (0, h - 0.02)], mat, seg=36, center=(x, y, z))
    for s in (-1, 1):
        a.cyl((x, y + s * r * 0.6, z + h - 0.024), (x, y + s * r * 0.6, z + h - 0.004), 0.03, "PlasticBlack", seg=12)
    with a.at((x, y, z + h * 0.38), (0, 0, a.rnd.uniform(-20, 20))):
        surf(a, lambda u, v: ((r * 0.985) * math.cos((u - .5) * 0.8), (r * 0.985) * math.sin((u - .5) * 0.8), v * 0.14), 6, 1, None, tile="Goods/label")


def tote(a, x, y, z, sx, sy, sz, mat="PlasticBlue", rot=0.0, lid=True):
    """带盖周转箱。"""
    with a.at((x, y, z), (0, 0, rot)):
        rect_loft(a, [(0, 0, sx * 0.90, sy * 0.92, 0.02, 0), (0, 0, sx * 0.96, sy * 0.96, 0.025, sz * 0.80), (0, 0, sx, sy, 0.025, sz * 0.81), (0, 0, sx, sy, 0.025, sz * 0.90), (0, 0, sx * 0.95, sy * 0.96, 0.02, sz * 0.90), (0, 0, sx * 0.90, sy * 0.92, 0.02, 0.01)], mat, steps=2)
        if lid:
            for s in (-1, 1):
                a.box((s * sx * 0.245, 0, sz * 0.95), (sx * 0.48, sy * 0.96, sz * 0.10), mat, bevel=0.006, seg=2)
            for i in range(6):
                a.box((0, sy * (i - 2.5) / 6.5, sz * 0.955), (0.03, sy * 0.07, sz * 0.11), mat, bevel=0.002, seg=1)
        a.picture("Goods/label", (sx * 0.485, 0, sz * 0.42), sz * 0.48, sz * 0.32, tilt=-4)


def cartons(a, z, hmax, nx=2, ny=3, hs=(0.20, 0.30), dx=0.98, dy=1.18, full=True, mat="Cardboard"):
    """码在托盘上的一垛纸箱，一层一层来；full=False时顶层缺几箱。"""
    top = z
    h = a.rnd.uniform(*hs)
    n = max(1, int(hmax / h))
    for k in range(n):
        for i in range(nx):
            for j in range(ny):
                if not full and k == n - 1 and (i + j * 2) % 3 == 0:
                    continue
                sx, sy = dx / nx, dy / ny
                carton(a, -dx / 2 + sx * (i + 0.5), -dy / 2 + sy * (j + 0.5), top, sx - 0.008, sy - 0.008, h - 0.002, rot=a.rnd.uniform(-0.9, 0.9), mat=mat)
        top += h
    return top


def stretch_wrap(a, sx, sy, z0, z1, mat="Glass"):
    """缠绕膜：四周一圈带竖褶的薄膜，顶上收口。"""
    sd = Vector((a.rnd.uniform(0, 99), 0, 0))
    ring = rounded_rect(sx, sy, 0.03, 3)
    P = [Vector((x, y, 0)) for x, y in ring]
    L = [0.0]
    for p, q in zip(P, P[1:] + P[:1]):
        L.append(L[-1] + (q - p).length)
    n = 96

    def at(s):
        s = (s % 1.0) * L[-1]
        for i in range(len(P)):
            if s <= L[i + 1] + 1e-9:
                t = (s - L[i]) / max(1e-9, L[i + 1] - L[i])
                return P[i].lerp(P[(i + 1) % len(P)], t)
        return P[0]

    def fn(u, v):
        p = at(u)
        z = z0 + (z1 - z0) * v
        o = Vector((p.x / sx, p.y / sy, 0)).normalized()
        k = noise.noise(Vector((u * 30 + v * 2.5, v * 5, 0)) + sd)
        return tuple(p + o * (0.005 + 0.005 * k) + Vector((0, 0, z)))
    surf(a, fn, n, 10, mat, size=(L[-1], z1 - z0), smooth=70)
    for i, zz in enumerate((0.12, 0.45, 0.80)):                # 一圈圈的膜边
        for d in (0.0, 0.004):
            wire(a, [tuple(Vector(at(k / 48)) * 1.008 + Vector((0, 0, z0 + (z1 - z0) * (zz + 0.05 * math.sin(k / 48 * 2 * math.pi + i)) + d))) for k in range(48)], 0.0018, "GlassFrost", seg=4, closed=True)


# ------------------------------------------------------------------ 超市
def shelf_side(a, rail, levels, hw, deep=(0.44, 0.42, 0.40, 0.38), zs=(0.50, 0.80, 1.09, 1.37), top=1.64, body="MetalCream"):
    """单侧货架(朝+X)：底座+层板+价签+货。levels[0]=底座上的货。"""
    plain(a, 0.06, 0.425, -hw, hw, 0.0, 0.105, "MetalDark", bevel=0.002)
    a.span(0.036, 0.462, -hw, hw, 0.105, 0.145, body, bevel=0.004)
    a.span(0.450, 0.470, -hw, hw, 0.100, 0.152, rail, bevel=0.003, seg=1)
    price_strip(a, 0.4708, -hw + 0.01, hw - 0.01, 0.126)
    stock(a, 0.440, -hw + 0.03, hw - 0.03, 0.1455, levels[0], zs[0] - 0.145 - 0.036)
    for k, (z, dp) in enumerate(zip(zs, deep)):
        a.span(0.020, dp - 0.010, -hw + 0.001, hw - 0.001, z - 0.020, z, body, bevel=0.002, seg=1)
        a.span(dp - 0.014, dp, -hw + 0.001, hw - 0.001, z - 0.034, z + 0.010, rail, bevel=0.003, seg=1)
        price_strip(a, dp + 0.0008, -hw + 0.01, hw - 0.01, z - 0.012)
        for s in (-1, 1):                                      # 托臂
            a.prism([(0.030, z - 0.105), (0.030, z - 0.020), (dp * 0.92, z - 0.020), (dp * 0.92, z - 0.034)], 0.004, body, plane="xz", offset=s * (hw - 0.030), bevel=0.0)
        nxt = zs[k + 1] - 0.04 if k + 1 < len(zs) else top
        stock(a, dp - 0.020, -hw + 0.03, hw - 0.03, z + 0.0005, levels[k + 1], nxt - z)


@asset("MarketShelf_A", (0.95, 1.25, 1.65), rail="PlasticRed", levels=(("rice", "flour", "rice"), ("cereal", "powder", "cookie"), ("chips", "noodle", "jelly"), ("cookie", "coffee", "candy", "jellybox"), ("chips", "choco", "candy", "cookie")))
@asset("MarketShelf_B", (0.95, 1.25, 1.65), rail="PlasticBlue", levels=(("oil", "cola", "oil"), ("cola", "tea", "juice", "water"), ("soy", "juice", "tea", "oil"), ("tin", "jar", "cola_can", "orange_can"), ("jar", "tin", "cola_can")))
@asset("MarketShelf_C", (0.95, 1.25, 1.65), rail="PlasticGreen", levels=(("dog", "rice", "dog"), ("soap", "powder", "paper"), ("paper", "powder", "soap"), ("shampoo", "lotion", "tooth", "tissue"), ("tissue", "tooth", "shampoo", "lotion")))
def market_shelf(a, rail, levels):
    """双面中岛货架，两端敞开，能一节接一节。"""
    hw = 0.625
    for s in (-1, 1):
        a.box((0, s * (hw - 0.0125), 0.81), (0.064, 0.025, 1.62), "MetalGrey", bevel=0.002, seg=1, grain="z")
        for i in range(24):                                    # 立柱挂孔
            for sx in (-1, 1):
                plain(a, sx * 0.0322 - 0.0006, sx * 0.0322 + 0.0006, s * (hw - 0.0125) - 0.003, s * (hw - 0.0125) + 0.003, 0.20 + i * 0.058, 0.228 + i * 0.058, "Black")
    for k in range(4):                                         # 背板一块块
        z0, z1 = 0.15 + k * 0.365, 0.15 + (k + 1) * 0.365 - 0.004
        for sx in (-1, 1):
            a.box((sx * 0.009, 0, (z0 + z1) / 2), (0.016, 2 * hw - 0.052, z1 - z0), "Grille" if k == 3 else "MetalCream", bevel=0.002, seg=1)
    a.span(-0.038, 0.038, -hw, hw, 1.62, 1.65, rail, bevel=0.005)
    shelf_side(a, rail, levels, hw)
    with a.at((0, 0, 0), (0, 0, 180)):
        shelf_side(a, rail, levels, hw)
    a.hit(-0.475, 0.475, -hw, hw, 0.0, 0.50)
    a.hit(-0.43, 0.43, -hw, hw, 0.50, 1.65)


@asset("MarketShelfEnd", (0.45, 0.95, 1.60))
def market_end(a):
    """端头促销架：红色背板+海报，三层货和底座堆头。"""
    hw, b = 0.475, -0.225
    a.span(b, b + 0.018, -hw, hw, 0.0, 1.60, "MetalRed", bevel=0.003)
    for s in (-1, 1):
        a.prism([(b + 0.018, 0.0), (b + 0.43, 0.0), (b + 0.43, 0.16), (b + 0.30, 0.22), (b + 0.10, 1.08), (b + 0.018, 1.12)], 0.016, "MetalRed", plane="xz", offset=s * (hw - 0.008), bevel=0.002)
    a.span(b + 0.018, 0.205, -hw + 0.016, hw - 0.016, 0.0, 0.10, "MetalDark", bevel=0.002)
    a.span(b + 0.018, 0.215, -hw + 0.016, hw - 0.016, 0.10, 0.14, "MetalCream", bevel=0.004)
    a.span(0.213, 0.223, -hw + 0.016, hw - 0.016, 0.098, 0.148, "PlasticYellow", bevel=0.002)
    price_strip(a, 0.2238, -hw + 0.03, hw - 0.03, 0.123, h=0.038)
    stock(a, 0.205, -hw + 0.03, hw - 0.03, 0.1405, ("cola", "oil"), 0.31, rows=3)
    for k, (z, dp, goods) in enumerate(((0.48, 0.17, ("chips", "chips", "candy")), (0.78, 0.12, ("cereal", "cookie")), (1.06, 0.06, ("cola_can", "orange_can", "jar")))):
        a.span(b + 0.018, dp, -hw + 0.018, hw - 0.018, z - 0.02, z, "MetalCream", bevel=0.002, seg=1)
        a.span(dp - 0.004, dp + 0.010, -hw + 0.018, hw - 0.018, z - 0.036, z + 0.010, "PlasticYellow", bevel=0.003, seg=1)
        price_strip(a, dp + 0.0108, -hw + 0.03, hw - 0.03, z - 0.013, h=0.038)
        stock(a, dp - 0.012, -hw + 0.03, hw - 0.03, z + 0.0005, goods, 0.27 if k < 2 else 0.13, rows=2)
    a.picture("Posters/sale", (b + 0.0195 + 0.012, 0, 1.385), 0.31, 0.385, thick=0.010, back="PlasticWhite")                 # 海报+两侧爆炸贴
    for s in (-1, 1):
        with a.at((b + 0.020, s * 0.315, 1.40), (0, 0, 0)):
            star = [((0.115 if i % 2 == 0 else 0.092) * math.cos(i * math.pi / 14), (0.115 if i % 2 == 0 else 0.092) * math.sin(i * math.pi / 14)) for i in range(28)]
            a.prism(star, 0.006, "GlossYellow", plane="yz", offset=0.003, bevel=0.001)
            a.picture("Goods/card%d" % (4 + s * 3), (0.0075, 0, 0), 0.125, 0.115)
    a.span(b - 0.0015, b + 0.035, -hw, hw, 1.585, 1.602, "PlasticYellow", bevel=0.003)
    a.hit(b, 0.225, -hw, hw, 0.0, 0.46)
    a.hit(b, 0.08, -hw, hw, 0.46, 1.20)
    a.hit(b, b + 0.04, -hw, hw, 1.20, 1.60)


@asset("FreezerUpright", (0.75, 1.90, 2.05))
def freezer_upright(a):
    """三门立式冷柜：里面亮灯、五层饮料奶品。"""
    b, hw = -0.375, 0.95
    for s in (-1, 1):
        a.box((-0.02, s * (hw - 0.02), 1.025), (0.71, 0.04, 2.05), "MetalWhite", bevel=0.005, grain="z")
        a.box((-0.02, s * (hw - 0.042), 1.02), (0.62, 0.006, 1.56), "GlossWhite", bevel=0.001, seg=1)
    a.span(b, b + 0.04, -hw + 0.04, hw - 0.04, 0.0, 2.05, "MetalWhite", bevel=0.002)
    a.span(b + 0.04, b + 0.046, -hw + 0.045, hw - 0.045, 0.24, 1.80, "GlossWhite", bevel=0.001, seg=1)
    a.span(b + 0.04, 0.315, -hw + 0.04, hw - 0.04, 1.80, 2.045, "MetalWhite", bevel=0.003)
    a.span(b + 0.04, 0.315, -hw + 0.04, hw - 0.04, 0.10, 0.24, "MetalWhite", bevel=0.003)
    a.span(b + 0.06, 0.28, -hw + 0.05, hw - 0.05, 0.0, 0.10, "PlasticBlack", bevel=0.002)
    for i in range(3):                                         # 底部散热栅
        y0 = -0.89 + i * 0.60
        a.span(0.314, 0.322, y0, y0 + 0.58, 0.115, 0.225, "GrilleDark", bevel=0.002, seg=1)
    a.span(0.314, 0.338, -hw + 0.005, hw - 0.005, 1.815, 2.045, "GlossBlue", bevel=0.006)                                     # 灯箱眉头
    for i in range(3):
        a.picture("Signs/coldband", (0.3388, (i - 1) * 0.612, 1.93), 0.606, 0.196)
    a.box((0.20, 0, 1.793), (0.05, 1.80, 0.012), "LightCool", bevel=0.003, seg=1)
    dw = (2 * hw - 0.08) / 3
    for y in (-hw + 0.055, -dw / 2, dw / 2, hw - 0.055):      # 门框立梃内侧灯条
        a.box((0.295, y, 1.02), (0.03, 0.034, 1.56), "Alu", bevel=0.003, seg=1, grain="z")
        a.box((0.274, y, 1.02), (0.012, 0.020, 1.48), "LightCool", bevel=0.003, seg=1)
    sets = [("water", "cola", "tea"), ("cola", "juice", "tea", "water"), ("ojuice", "milk"), ("milk", "ojuice", "yogurt"), ("yogurt", "cola_can", "orange_can")]
    for z, goods in zip((0.265, 0.585, 0.885, 1.185, 1.485), sets):
        a.span(b + 0.05, 0.235, -hw + 0.046, hw - 0.046, z - 0.014, z, "PlasticWhite", bevel=0.002, seg=1)
        a.span(0.230, 0.240, -hw + 0.046, hw - 0.046, z - 0.030, z + 0.012, "PlasticWhite", bevel=0.002, seg=1)
        price_strip(a, 0.2408, -hw + 0.07, hw - 0.07, z - 0.009, h=0.034)
        stock(a, 0.222, -hw + 0.07, hw - 0.07, z + 0.0005, goods, 0.26, rows=2)
    for i in range(3):                                         # 玻璃门
        y0, y1 = -hw + 0.04 + i * dw + 0.002, -hw + 0.04 + (i + 1) * dw - 0.002
        z0, z1 = 0.245, 1.808
        a.span(0.311, 0.316, y0 + 0.006, y1 - 0.006, z0 + 0.006, z0 + 0.03, "Rubber", bevel=0.001, seg=1)
        f = 0.036
        for p in ((y0, y0 + f, z0, z1), (y1 - f, y1, z0, z1), (y0 + f, y1 - f, z0, z0 + f), (y0 + f, y1 - f, z1 - f, z1)):
            a.span(0.316, 0.346, *p, "PlasticBlack", bevel=0.004, seg=2)
        a.span(0.328, 0.334, y0 + f - 0.004, y1 - f + 0.004, z0 + f - 0.004, z1 - f + 0.004, "Glass", bevel=0.0005, seg=1)
        hy = y1 - 0.018 if i < 2 else y0 + 0.018
        a.handle((0.346, hy, 1.10), 0.46, "Alu", "z", out=0.026, r=0.0075)
        oy = y0 + 0.03 if i < 2 else y1 - 0.03
        for z in (z0 - 0.004, z1 + 0.004):
            a.cyl((0.335, oy, z - 0.006), (0.335, oy, z + 0.006), 0.010, "Alu", seg=12)
        a.picture("Goods/card%d" % (3 + 5 * i), (0.3346, y0 + 0.11, 1.68), 0.10, 0.09)
    a.hit(b, 0.35, -hw, hw, 0.0, 2.05)


@asset("FreezerChest", (0.95, 1.90, 0.95))
def freezer_chest(a):
    """岛式冷冻柜：圆角箱体、滑动玻璃盖、里面冰品。"""
    rect_loft(a, [(0, 0, 0.82, 1.77, 0.05, 0.10), (0, 0, 0.88, 1.83, 0.07, 0.13), (0, 0, 0.925, 1.875, 0.09, 0.32), (0, 0, 0.93, 1.88, 0.09, 0.80), (0, 0, 0.94, 1.89, 0.09, 0.82), (0, 0, 0.94, 1.89, 0.09, 0.885),
                  (0, 0, 0.92, 1.87, 0.085, 0.90), (0, 0, 0.80, 1.75, 0.05, 0.90), (0, 0, 0.79, 1.74, 0.05, 0.885), (0, 0, 0.77, 1.72, 0.05, 0.60)], "GlossWhite", steps=6, smooth=40)
    rect_loft(a, [(0, 0, 0.74, 1.68, 0.04, 0.0), (0, 0, 0.76, 1.70, 0.04, 0.11)], "PlasticBlack")
    for z0, z1, m, g in ((0.47, 0.52, "Rubber", 0.012), (0.335, 0.35, "GlossBlue", 0.003), (0.36, 0.40, "GlossBlue", 0.003)):    # 防撞条、色带
        rect_loft(a, [(0, 0, 0.93 + g, 1.88 + g, 0.09, z0), (0, 0, 0.93 + g * 1.6, 1.88 + g * 1.6, 0.09, (z0 + z1) / 2), (0, 0, 0.93 + g, 1.88 + g, 0.09, z1)], m, steps=6, caps=(False, False), smooth=60)
    rect_loft(a, [(0, 0, 0.78, 1.73, 0.05, 0.878), (0, 0, 0.765, 1.715, 0.05, 0.866), (0, 0, 0.78, 1.73, 0.05, 0.860)], "LightCool", steps=4, caps=(False, False))
    for s, f in ((1, "+x"), (-1, "-x")):                       # 侧面：标牌、散热栅、温控
        a.picture("Signs/coldband", (s * 0.4662, 0, 0.665), 0.74, 0.24, face=f)
        a.box((s * 0.452, -s * 0.50, 0.225), (0.010, 0.50, 0.12), "GrilleDark", bevel=0.003, seg=1, rot=(0, s * 8, 0))
        a.box((s * 0.468, s * 0.66, 0.70), (0.010, 0.17, 0.07), "PlasticDark", bevel=0.004)
        a.box((s * 0.4735, s * 0.63, 0.70), (0.003, 0.07, 0.035), "GlossBlack", bevel=0.001, seg=1)
        a.sphere((s * 0.473, s * 0.71, 0.715), 0.006, "LedGreen", seg=10)
        a.cyl((s * 0.470, s * 0.71, 0.69), (s * 0.479, s * 0.71, 0.69), 0.010, "PlasticGrey", seg=14)
    for s in (-1, 1):                                          # 盖轨
        a.box((s * 0.395, 0, 0.912), (0.035, 1.76, 0.026), "Alu", bevel=0.004, grain="y")
        a.box((0, s * 0.868, 0.912), (0.76, 0.028, 0.026), "Alu", bevel=0.004, grain="x")
    for y0, y1, z, s in ((-0.855, 0.05, 0.930, 1), (-0.05, 0.855, 0.917, -1)):                                              # 两片玻璃盖
        def lid(u, v, y0=y0, y1=y1, z=z):
            x = (u - 0.5) * 0.75
            return (x, y0 + (y1 - y0) * v, z + 0.016 * (1 - (2 * u - 1) ** 2))
        surf(a, lid, 12, 2, "Glass", smooth=180)
        surf(a, lambda u, v, l=lid: (l(u, v)[0], l(u, v)[1], l(u, v)[2] - 0.004), 12, 2, "Glass", smooth=180, flip=True)
        for y in (y0, y1):
            a.tube([(x_, y, z + 0.016 * (1 - (x_ / 0.375) ** 2)) for x_ in [(-0.375 + 0.75 * k / 8) for k in range(9)]], None, "Alu", flat=(0.022, 0.014))
        gy = y0 + 0.03 if s > 0 else y1 - 0.03
        a.box((0, gy, z + 0.024), (0.22, 0.030, 0.016), "PlasticBlue", bevel=0.006)
    plain(a, -0.385, 0.385, -0.86, 0.86, 0.598, 0.602, "GlossWhite")
    for y in (-0.43, 0.0, 0.43):                               # 铁丝隔篮
        for k in range(5):
            wire(a, [(-0.38, y, 0.64 + k * 0.05), (0.38, y, 0.64 + k * 0.05)], 0.002, "PlasticWhite")
        for k in range(16):
            wire(a, [(-0.36 + k * 0.048, y, 0.61), (-0.36 + k * 0.048, y, 0.84)], 0.0016, "PlasticWhite")
    for c, (goods, form) in enumerate(((15, "box"), (9, "tub"), (1, "box"), (0, "bag"))):                                   # 四格冰品
        y0 = -0.845 + c * 0.43
        if form == "tub":
            for i in range(8):
                for j in range(4):
                    for k in range(2 if (i + j) % 4 else 1):
                        x_, y_ = -0.335 + i * 0.0955, y0 + 0.055 + j * 0.10
                        tin(a, goods, x_, y_, 0.602 + k * 0.095, 0.044, 0.092, "GlossWhite", seg=14)
        elif form == "box":
            for i in range(4):
                for j in range(4):
                    for k in range(a.rnd.randint(3, 4)):
                        with a.at((-0.285 + i * 0.19, y0 + 0.052 + j * 0.102, 0.602 + k * 0.047 + 0.022), (0, -90, a.rnd.uniform(-4, 4))):
                            a.package("Goods/pack%d" % (goods if i % 2 else goods + (1 if goods == 1 else -1)), (0, 0, 0), (0.043, 0.095, 0.18), bevel=0.004)
        else:
            for i in range(4):
                for j in range(3):
                    for k in range(2):
                        with a.at((-0.20 + i * 0.185, y0 + 0.07 + j * 0.135, 0.645 + k * 0.07), (a.rnd.uniform(-7, 7), -90 + a.rnd.uniform(-8, 8), a.rnd.uniform(-12, 12))):
                            bag(a, "Goods/pack%d" % (22 if (i + j) % 3 == 0 else 15), 0, 0, 0, 0.14, 0.055, 0.19)
    a.hit(-0.47, 0.47, -0.95, 0.95, 0.0, 0.94)


# ------------------------------------------------------------------ 蔬果
def slat_crate(a, sx, sy, sz, mat="Plywood"):
    """木条箱，底在z=0，开口向上。"""
    a.span(-sx / 2, sx / 2, -sy / 2, sy / 2, 0, 0.008, mat, bevel=0.001, seg=1, grain="y")
    for s in (-1, 1):
        for k in range(2):
            z = 0.028 + k * (sz - 0.038)
            a.box((s * (sx / 2 - 0.004), 0, z), (0.008, sy, 0.042), mat, bevel=0.0015, seg=1, grain="y")
            a.box((0, s * (sy / 2 - 0.004), z), (sx - 0.016, 0.008, 0.042), mat, bevel=0.0015, seg=1, grain="x")
        for t in (-1, 1):
            a.box((s * (sx / 2 - 0.017), t * (sy / 2 - 0.017), sz / 2), (0.018, 0.018, sz), mat, bevel=0.001, seg=1, grain="z")


def heap(a, sx, sy, z, r, mats, layers=2, scale=(1, 1, 0.92), stem=True):
    """一箱圆果：底层铺满、上层错半格堆起来。"""
    plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, z - 0.02, z, "Soil")
    for k in range(layers):
        ix, iy = sx - 2 * r * (1 + 0.9 * k), sy - 2 * r * (1 + 0.9 * k)
        nx, ny = max(1, round(ix / (2 * r)) + 1), max(1, round(iy / (2 * r)) + 1)
        for i in range(nx):
            for j in range(ny):
                if k and a.rnd.random() < 0.12:
                    continue
                px = -ix / 2 + (ix * i / (nx - 1) if nx > 1 else ix / 2)
                py = -iy / 2 + (iy * j / (ny - 1) if ny > 1 else iy / 2)
                q = r * a.rnd.uniform(0.92, 1.03)
                with a.at((px + a.rnd.uniform(-.1, .1) * r, py + a.rnd.uniform(-.1, .1) * r, z + r * 0.8 + k * r * 1.35), (a.rnd.uniform(-35, 35), a.rnd.uniform(-35, 35), 0)):
                    a.lathe([(0, -q * 0.82 * scale[2]), (q * 0.5, -q * 0.90 * scale[2]), (q * 0.92, -q * 0.45), (q, 0.05 * q), (q * 0.88, q * 0.55), (q * 0.45, q * 0.90 * scale[2]), (0, q * 0.74 * scale[2])], a.rnd.choice(mats), seg=11, smooth=180, rings=False)
                    if stem and k == layers - 1:
                        a.tube([(0, 0, q * 0.68), (q * 0.08, 0, q * 1.05)], r * 0.05, "PlankDark", seg=4, caps=False)


def cabbage(a, x, y, z, r, mat="Lettuce"):
    a.sphere((x, y, z + r * 0.75), r * 0.72, mat, seg=12)
    for k in range(13):
        t = k * 2.399
        e = 0.35 + 0.75 * (k / 13)
        a.leaf((x + r * 0.25 * math.cos(t), y + r * 0.25 * math.sin(t), z + r * 0.22 * (1 + k / 13)), (math.cos(t), math.sin(t), 1.3 * e), r * 1.55, r * 1.5, mat if k % 3 else "LeafLight", droop=-1.5 if k > 6 else -0.7, fold=0.35, seg=5, tip=3.0)


def veg_crate(a, kind, sx, sy, sz):
    z = sz * 0.55
    if kind == "lettuce":
        for i in range(2):
            for j in range(3):
                cabbage(a, -sx * 0.24 + i * sx * 0.48, -sy * 0.32 + j * sy * 0.32, z - 0.045, 0.078, "Lettuce" if (i + j) % 2 else "LeafLight")
        plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, 0.03, 0.035, "LeafDark")
    elif kind == "carrot":
        plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, z - 0.03, z - 0.02, "Soil")
        for i in range(26):
            k = i % 2
            y = -sy / 2 + 0.035 + (i // 2) * (sy - 0.07) / 12
            with a.at((0.035 - a.rnd.uniform(0, 0.02), y, z - 0.002 + k * 0.028), (a.rnd.uniform(0, 360), 0, 0)):
                with a.at((0, 0, 0), (0, 90, a.rnd.uniform(-5, 5))):
                    a.lathe([(0, -0.14), (0.010, -0.128), (0.017, -0.10), (0.0165, 0.0), (0.011, 0.07), (0.004, 0.11), (0, 0.115)], "FruitOrange", seg=9, smooth=180, rings=False)
            if k:
                for q in range(3):
                    a.leaf((-0.10, y, z + 0.028), (-1, a.rnd.uniform(-.5, .5), a.rnd.uniform(0.2, 0.9)), 0.09, 0.025, "Leaf", droop=0.6, seg=3)
    elif kind == "cucumber":
        plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, z - 0.03, z - 0.02, "Soil")
        for i in range(24):
            k = i % 2
            y = -sy / 2 + 0.04 + (i // 2) * (sy - 0.08) / 11 + k * 0.008
            l, b = a.rnd.uniform(0.20, 0.25), a.rnd.uniform(-0.012, 0.012)
            a.tube([(-l / 2, y, z + k * 0.034), (-l * 0.46, y + b * 0.2, z + k * 0.034), (0, y + b, z + k * 0.034 + 0.004), (l * 0.46, y + b * 0.2, z + k * 0.034), (l / 2, y, z + k * 0.034)], 0.019, "GlossGreen" if i % 3 else "LeafDark", seg=9, fillet=0.08, smooth=180)
    elif kind == "eggplant":
        plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, z - 0.03, z - 0.02, "Soil")
        for i in range(14):
            k = i % 2
            y = -sy / 2 + 0.05 + (i // 2) * (sy - 0.10) / 6
            with a.at((0.01, y, z + 0.005 + k * 0.045), (0, 90 + a.rnd.uniform(-6, 6), a.rnd.uniform(-7, 7))):
                a.lathe([(0, 0.13), (0.026, 0.122), (0.038, 0.085), (0.036, 0.03), (0.027, -0.04), (0.018, -0.085), (0.0, -0.10)], "FruitPurple", seg=12, smooth=180, rings=False)
                a.lathe([(0.024, -0.052), (0.023, -0.085), (0.008, -0.100), (0.005, -0.13), (0, -0.13)], "Leaf", seg=8, smooth=60, rings=False)
    elif kind == "banana":
        plain(a, -sx / 2 + 0.01, sx / 2 - 0.01, -sy / 2 + 0.01, sy / 2 - 0.01, z - 0.03, z - 0.02, "Canvas")
        for h in range(4):
            with a.at((-0.085, -sy / 2 + 0.08 + h * (sy - 0.16) / 3, z + 0.045), (0, 8, a.rnd.uniform(-8, 8))):
                for i in range(5):
                    t = (i - 2) * 0.24
                    c, s = math.cos(t), math.sin(t)
                    R = 0.11
                    pts = []
                    for k in range(8):
                        q = k / 7 * 1.65
                        d = R * math.sin(q) * 1.45
                        pts.append((d * c, i * 0.013 - 0.026 + d * s, R * (math.cos(q) - 1) * 0.75 + 0.02))
                    a.tube(pts, 0.0155, "GlossYellow", seg=7, smooth=180)
                    a.tube([pts[-1], (pts[-1][0] + 0.006 * c, pts[-1][1], pts[-1][2] - 0.010)], 0.008, "PlankDark", seg=6)
                a.tube([(0.004, -0.026, 0.02), (-0.018, 0.0, 0.03), (0.004, 0.026, 0.02)], 0.011, "LeafDry", seg=6)
    else:
        m, r, st = {"apple": (["FruitApple", "FruitApple", "Tomato"], 0.037, True), "orange": (["FruitOrange"], 0.039, False), "green": (["FruitGreen"], 0.037, True), "tomato": (["Tomato"], 0.034, True), "potato": (["Bread"], 0.035, False)}[kind]
        heap(a, sx - 0.02, sy - 0.02, z - 0.015, r, m, stem=st)


@asset("FreshStand", (1.10, 1.60, 1.35))
def fresh_stand(a):
    """三级阶梯斜面果蔬架，背后招牌。"""
    hw = 0.80
    side = [(-0.50, 0.03), (0.535, 0.03), (0.535, 0.50), (0.175, 0.605), (0.175, 0.695), (-0.185, 0.80), (-0.185, 0.89), (-0.50, 0.98)]
    for s in (-1, 1):
        a.prism(side, 0.024, "Plank", plane="xz", offset=s * (hw - 0.012), bevel=0.003, grain="x")
        for x in (-0.48, 0.515):
            a.box((x, s * (hw - 0.045), 0.25 if x > 0 else 0.48), (0.04, 0.04, 0.50 if x > 0 else 0.96), "PlankDark", bevel=0.004, grain="z")
    for k in range(4):                                         # 正面木板
        a.box((0.5375, 0, 0.098 + k * 0.112), (0.020, 2 * hw - 0.004, 0.106), "Plank", bevel=0.003, grain="y")
    tiers = ((0.350, 0.515, ("apple", "orange", "green")), (-0.010, 0.710, ("tomato", "lettuce", "banana")), (-0.370, 0.905, ("carrot", "eggplant", "cucumber")))
    for x, z, kinds in tiers:
        with a.at((x, 0, z), (0, 16, 0)):
            a.box((0, 0, -0.014), (0.355, 2 * hw - 0.05, 0.018), "Plank", bevel=0.002, grain="y")
            a.box((0.180, 0, 0.004), (0.016, 2 * hw - 0.05, 0.055), "PlankDark", bevel=0.003, grain="y")
            for c, kind in enumerate(kinds):
                with a.at((-0.008, (c - 1) * 0.515, -0.004), (0, 0, a.rnd.uniform(-0.8, 0.8))):
                    slat_crate(a, 0.335, 0.49, 0.105)
                    veg_crate(a, kind, 0.335, 0.49, 0.105)
                price_card(a, 0.196, (c - 1) * 0.515 + 0.12, 0.035, w=0.085, tilt=0)
    for x0, x1, z0, z1 in ((0.165, 0.182, 0.55, 0.685), (-0.195, -0.178, 0.74, 0.88)):                                       # 台阶竖板
        a.span(x0, x1, -hw + 0.026, hw - 0.026, z0, z1, "PlankDark", bevel=0.002, grain="y")
    a.span(-0.497, -0.484, -hw + 0.03, hw - 0.03, 0.10, 0.95, "Plank", bevel=0.002, grain="y")
    for s in (-1, 1):                                          # 招牌立柱
        a.box((-0.52, s * 0.70, 0.67), (0.030, 0.045, 1.34), "PlankDark", bevel=0.004, grain="z")
    a.box((-0.505, 0, 1.205), (0.022, 1.58, 0.29), "PlankDark", bevel=0.005, grain="y")
    a.picture("Signs/fresh", (-0.4925, 0, 1.205), 1.42, 0.245)
    for s in (-1, 1):                                          # 两盏小射灯
        a.tube([(-0.505, s * 0.45, 1.345), (-0.505, s * 0.45, 1.348), (-0.40, s * 0.45, 1.348)], 0.006, "MetalBlack", seg=8)
        a.cyl((-0.385, s * 0.45, 1.335), (-0.405, s * 0.45, 1.29), 0.022, "MetalBlack", r2=0.034, seg=16)
    a.hit(-0.55, 0.55, -hw, hw, 0.0, 0.50)
    a.hit(-0.55, 0.18, -hw, hw, 0.50, 0.72)
    a.hit(-0.55, -0.18, -hw, hw, 0.72, 0.95)
    a.hit(-0.54, -0.48, -0.79, 0.79, 0.95, 1.35)


# ------------------------------------------------------------------ 收银台/购物车
def plastic_bag(a, w=0.26, h=0.36, mat="PlasticWhite"):
    """挂着的背心袋，从z=0往下垂。"""
    for k in range(5):
        x = k * 0.006
        sd = Vector((k * 3.7, 0, 0))

        def fn(u, v, x=x, sd=sd):
            p = (u - 0.5) * 2
            return (x + 0.006 * noise.noise(Vector((u * 7, v * 6, 0)) + sd), p * w / 2 * (1 - 0.10 * math.sin(v * math.pi)), -h * (1 - v) + (0.0 if abs(p) > 0.55 else -0.06 * (1 - abs(p) / 0.55) ** 0.4) * (v == 1.0))
        surf(a, fn, 12, 7, mat, size=(w, h))
        surf(a, lambda u, v, f=fn: (f(u, v)[0] - 0.0012, f(u, v)[1], f(u, v)[2]), 12, 7, mat, size=(w, h), flip=True)


@asset("CheckoutLane", (0.95, 2.30, 1.35))
def checkout(a):
    """传送带收银台：+X顾客侧(带糖果格)，-X收银员侧。"""
    x0, x1 = -0.14, 0.455
    a.span(x0 + 0.03, x1 - 0.03, -1.12, 1.12, 0.0, 0.09, "PlasticBlack", bevel=0.003)
    a.span(x0, 0.28, -1.14, 1.14, 0.09, 0.76, "LacWhite", bevel=0.004)
    a.span(0.28, x1 - 0.010, -0.16, 1.14, 0.09, 0.76, "LacWhite", bevel=0.004)
    for i in range(3):                                         # 顾客侧面板
        y0 = -0.145 + i * 0.43
        a.span(x1 - 0.010, x1 + 0.004, y0, y0 + 0.424, 0.11, 0.62, "LacRed" if i == 1 else "LacWhite", bevel=0.004)
    a.span(x1 - 0.012, x1 + 0.012, -0.16, 1.14, 0.64, 0.70, "Rubber", bevel=0.010, seg=3)
    a.picture("Posters/sale", (x1 + 0.0115, 0.497, 0.365), 0.36, 0.455, thick=0.006, back="PlasticWhite")
    for y in (0.07, 0.925):
        a.span(x1 + 0.003, x1 + 0.007, y - 0.16, y + 0.16, 0.145, 0.16, "LacRed", bevel=0.001, seg=1)
        a.span(x1 + 0.003, x1 + 0.007, y - 0.16, y + 0.16, 0.175, 0.18, "LacRed", bevel=0.001, seg=1)
    for y in (-1.13, -0.17):                                   # 糖果格
        a.box((0.366, y, 0.425), (0.175, 0.018, 0.67), "LacRed", bevel=0.002, grain="z")
    for z, goods in ((0.105, ("candy", "chips")), (0.33, ("choco", "jellybox", "coffee")), (0.545, ("choco", "tooth", "cola_can"))):
        a.span(0.28, x1 - 0.004, -1.12, -0.18, z - 0.015, z, "LacWhite", bevel=0.002, seg=1)
        a.span(x1 - 0.010, x1 + 0.002, -1.12, -0.18, z - 0.022, z + 0.020, "PlasticRed", bevel=0.002, seg=1)
        price_strip(a, x1 + 0.0028, -1.11, -0.19, z - 0.001, h=0.034)
        stock(a, x1 - 0.016, -1.11, -0.19, z + 0.0005, goods, 0.21 if z < 0.5 else 0.20, rows=1)
    a.span(x0 - 0.01, x1 + 0.010, -1.15, 1.15, 0.76, 0.785, "Steel", bevel=0.005, grain="y")                                 # 台面不锈钢包边
    for s in (x0 + 0.018, x1 - 0.018):
        a.box((s, -0.46, 0.805), (0.040, 1.36, 0.045), "Alu", bevel=0.006, grain="y")
    a.box(((x0 + x1) / 2, -0.47, 0.806), (x1 - x0 - 0.08, 1.30, 0.032), "Rubber", bevel=0.014, seg=4, grain="y")             # 传送带
    for y in (-1.135, 0.195):
        a.box(((x0 + x1) / 2, y, 0.796), (x1 - x0 - 0.075, 0.028, 0.024), "Steel", bevel=0.003)
    cx = (x0 + x1) / 2
    a.box((cx, 0.36, 0.797), (x1 - x0 - 0.02, 0.30, 0.026), "Steel", bevel=0.004)                                            # 扫描台
    a.box((cx, 0.36, 0.8108), (0.17, 0.13, 0.003), "GlassDark", bevel=0.001, seg=1)
    a.box((cx, 0.36, 0.8095), (0.145, 0.012, 0.002), "LedRed", bevel=0.0005, seg=1)
    a.box((x0 + 0.035, 0.36, 0.90), (0.045, 0.22, 0.18), "PlasticBlack", bevel=0.008)
    a.box((x0 + 0.0585, 0.36, 0.91), (0.003, 0.15, 0.10), "GlassDark", bevel=0.001, seg=1)
    a.box((cx, 0.82, 0.790), (x1 - x0 - 0.04, 0.62, 0.012), "Steel", bevel=0.003, grain="y")                                 # 装袋台+围边
    for p in (((x0 + 0.01, 0.84, 0.835), (0.016, 0.60, 0.085)), ((x1 - 0.01, 0.84, 0.835), (0.016, 0.60, 0.085)), ((cx, 1.135, 0.835), (x1 - x0 - 0.01, 0.016, 0.085))):
        a.box(p[0], p[1], "Alu", bevel=0.004)
    with a.at((cx + 0.02, 0.83, 0.797), (0, 0, 0)):            # 挂袋架
        wire(a, [(-0.02, -0.15, 0), (-0.02, -0.15, 0.36), (0.07, -0.15, 0.36)], 0.006, "Chrome", seg=8, fillet=0.02)
        wire(a, [(-0.02, 0.15, 0), (-0.02, 0.15, 0.36), (0.07, 0.15, 0.36)], 0.006, "Chrome", seg=8, fillet=0.02)
        wire(a, [(-0.02, -0.15, 0.30), (-0.02, 0.15, 0.30)], 0.004, "Chrome", seg=6)
        a.box((0, 0, 0.004), (0.10, 0.34, 0.008), "Steel", bevel=0.003)
        with a.at((0.012, 0, 0.365)):
            plastic_bag(a, 0.29, 0.34)
    for i in range(2):                                         # 收银员侧柜门
        y0 = -1.13 + i * 0.585
        a.span(x0 - 0.014, x0, y0, y0 + 0.580, 0.11, 0.74, "LacWhite", bevel=0.003, grain="z")
        a.handle((x0 - 0.014, y0 + (0.53 if i == 0 else 0.05), 0.60), 0.16, "Steel", "z", out=0.026, normal="-x")
    a.span(x0 - 0.014, x0, 0.80, 1.13, 0.11, 0.74, "LacRed", bevel=0.003, grain="z")
    a.box((x0 - 0.016, 0.965, 0.42), (0.004, 0.22, 0.12), "Grille", bevel=0.001, seg=1)
    # 收银员侧工作台
    a.span(-0.455, x0, 0.05, 0.78, 0.735, 0.760, "LacCharcoal", bevel=0.004)
    a.span(-0.43, x0, 0.07, 0.09, 0.0, 0.735, "LacWhite", bevel=0.003, grain="z")
    a.span(-0.43, x0, 0.74, 0.76, 0.0, 0.735, "LacWhite", bevel=0.003, grain="z")
    a.span(-0.45, x0, 0.22, 0.62, 0.63, 0.725, "MetalBlack", bevel=0.004)                                                    # 钱箱
    a.span(-0.458, -0.45, 0.225, 0.615, 0.637, 0.718, "MetalDark", bevel=0.003)
    a.cyl((-0.458, 0.42, 0.68), (-0.463, 0.42, 0.68), 0.010, "Chrome", seg=14)
    a.picture("Signs/keyboard", (-0.375, 0.36, 0.781), 0.28, 0.105, face="+z", thick=0.018, back="PlasticDark")
    a.cyl((-0.22, 0.40, 0.76), (-0.22, 0.40, 0.772), 0.075, "PlasticBlack", seg=28)
    a.rod((-0.22, 0.40, 0.77), (-0.22, 0.40, 1.12), 0.014, "PlasticBlack", seg=14)
    with a.at((-0.235, 0.40, 1.06), (0, 12, 0)):                # 朝收银员的屏
        a.box((0, 0, 0), (0.022, 0.34, 0.25), "PlasticBlack", bevel=0.006)
        a.picture("Screens/desk1", (-0.0118, 0, 0.004), 0.315, 0.21, face="-x")
    with a.at((-0.19, 0.40, 1.10), (0, 8, 0)):                  # 朝顾客的小屏
        a.box((0, 0, 0), (0.020, 0.19, 0.11), "PlasticBlack", bevel=0.005)
        a.picture("Screens/vending", (0.0108, 0, 0), 0.10, 0.10)
    a.box((-0.36, 0.66, 0.815), (0.16, 0.13, 0.11), "PlasticDark", bevel=0.010, seg=3)                                       # 小票机
    a.box((-0.39, 0.66, 0.885), (0.002, 0.075, 0.07), "Wax", bevel=0.0005, seg=1, rot=(0, -12, 0))
    a.tube([(-0.20, 0.56, 0.765), (-0.20, 0.60, 0.80), (-0.18, 0.66, 0.77)], 0.004, "PlasticBlack", seg=6, fillet=0.02)
    with a.at((-0.20, 0.17, 0.765), (0, 0, 20)):               # 刷卡机
        a.box((0, 0, 0.035), (0.085, 0.17, 0.05), "PlasticDark", bevel=0.010, rot=(0, 14, 0))
        a.picture("Screens/phone0", (0.0, 0.03, 0.064), 0.05, 0.05, face="+z")
    # 通道灯柱
    px, py = x0 + 0.02, 0.60
    a.rod((px, py, 0.78), (px, py, 1.24), 0.014, "Alu", seg=16)
    a.cyl((px, py, 0.785), (px, py, 0.80), 0.032, "Alu", seg=20)
    a.box((px, py, 1.278), (0.07, 0.34, 0.125), "PlasticRed", bevel=0.010, seg=3)
    for s, f in ((1, "+x"), (-1, "-x")):
        a.picture("Signs/cashier", (px + s * 0.0356, py, 1.278), 0.30, 0.103, face=f)
    a.cyl((px, py, 1.3405), (px, py, 1.35), 0.03, "LedGreen", seg=20)
    # 带上的东西
    z = 0.8225
    with a.at((0.17, -0.12, z + 0.034), (0, -90, 18)):
        a.package("Goods/pack2", (0, 0, 0), (0.065, 0.185, 0.27))
    product(a, "milk", 0.14, -0.36, z, rot=10)
    product(a, "cola", 0.30, -0.34, z)
    product(a, "water", 0.22, -0.43, z)
    product(a, "chips", 0.18, -0.55, z, rot=-20)
    a.box((cx, -0.70, z + 0.018), (0.40, 0.032, 0.034), "PlasticYellow", bevel=0.008, seg=3)                                 # 分隔条
    product(a, "noodle", 0.10, -0.84, z, rot=14)
    product(a, "tissue", 0.28, -0.86, z, rot=-8)
    for i in range(4):
        a.sphere((0.02 + 0.075 * (i % 2), -0.99 + 0.07 * (i // 2), z + 0.034), 0.036, "FruitOrange", seg=12)
    product(a, "tin", 0.26, -1.00, z)
    a.hit(x0 - 0.01, x1 + 0.015, -1.15, 1.15, 0.0, 0.82)
    a.hit(-0.46, x0, 0.05, 0.78, 0.60, 0.79)
    a.hit(-0.27, -0.15, 0.22, 0.78, 0.79, 1.34)


def cart(a, gate):
    """一辆购物车，篮口后沿在x=0，车头朝+X，把手在-X。"""
    L = 0.80

    def sec(t):                                                # 该处截面：上半宽、下半宽、上z、下z
        return 0.262 - 0.070 * t, 0.232 - 0.070 * t, 0.955 - 0.045 * t, 0.505 + 0.095 * t
    w, m = 0.0024, "Chrome"
    n = 15
    for i in range(n):                                         # U形肋
        t = i / (n - 1)
        yt, yb, zt, zb = sec(t)
        xt, xb = t * (L + 0.02), t * (L - 0.05)
        wire(a, [(xt, -yt, zt), (xb, -yb, zb), (xb, yb, zb), (xt, yt, zt)], w, m, seg=5)
    for k in range(7):                                         # 围着三面的横丝
        s = k / 6
        P = []
        for t, sg in ((0, -1), (1, -1), (1, 1), (0, 1)):
            yt, yb, zt, zb = sec(t)
            P.append((t * ((L - 0.05) + 0.07 * s), sg * (yb + (yt - yb) * s), zb + (zt - zb) * s))
        wire(a, P, 0.0055 if k == 6 else w, m, seg=8 if k == 6 else 5, fillet=0.03)
    for k in range(9):                                         # 底+车头竖丝
        s = (k / 8 * 2 - 1) * 0.92
        a0, a1 = sec(0), sec(1)
        wire(a, [(0, s * a0[1], a0[3]), (L - 0.05, s * a1[1], a1[3]), (L + 0.02, s * a1[0], a1[2])], w, m, seg=5)
    r = 0.0105                                                 # 车架
    for s in (-1, 1):
        a.tube([(-0.085, s * 0.268, 1.005), (-0.012, s * 0.268, 0.93), (-0.012, s * 0.262, 0.46), (0.03, s * 0.262, 0.175), (0.10, s * 0.255, 0.150), (0.76, s * 0.175, 0.150)], r, m, seg=10, fillet=0.05)
        a.tube([(0.50, s * 0.205, 0.150), (0.70, s * 0.165, 0.60)], r * 0.85, m, seg=8)
        a.rod((-0.012, s * 0.262, 0.50), (0.06, s * 0.225, 0.51), 0.008, m, seg=8)
    a.rod((0.50, -0.205, 0.150), (0.50, 0.205, 0.150), r * 0.8, m, seg=8)
    a.rod((0.76, -0.175, 0.150), (0.76, 0.175, 0.150), r * 0.8, m, seg=8)
    a.cyl((-0.087, -0.255, 1.010), (-0.087, 0.255, 1.010), 0.0165, "PlasticRed", seg=16, bevel=0.004)                        # 把手
    for s in (-1, 1):
        a.cyl((-0.087, s * 0.255, 1.010), (-0.087, s * 0.285, 1.010), 0.021, "PlasticDark", seg=16, bevel=0.005)
    a.box((-0.087, 0.0, 1.012), (0.048, 0.12, 0.040), "PlasticDark", bevel=0.010, seg=3)                                     # 投币锁
    a.box((-0.087, 0.0, 1.0335), (0.020, 0.030, 0.004), "Chrome", bevel=0.001, seg=1)
    for x, y in ((0.035, 0.262), (0.76, 0.175)):
        for s in (-1, 1):
            caster(a, x, s * y, 0.142, "RubberGrey", "Galvanized", rot=a.rnd.uniform(-12, 12) if x > 0.5 else 0, w=0.028)
    if gate:                                                   # 最后一辆的后挡板+儿童座
        yt, yb, zt, zb = sec(0)
        for k in range(11):
            s = k / 10 * 2 - 1
            wire(a, [(0.0, s * yb, zb), (0.0, s * yt, zt - 0.02)], w, m)
        for k in range(5):
            f = k / 4
            wire(a, [(0.0, -(yb + (yt - yb) * f), zb + (zt - 0.02 - zb) * f), (0.0, yb + (yt - yb) * f, zb + (zt - 0.02 - zb) * f)], w * 1.3, m)
        a.box((0.016, 0, 0.83), (0.012, 0.38, 0.17), "PlasticRed", bevel=0.005, rot=(0, -4, 0))
        a.picture("Posters/sale", (0.0095, 0, 0.83), 0.11, 0.145, face="-x")
    else:                                                      # 被后车顶起来的挡板
        with a.at((0.0, 0, 0.93), (0, -62, 0)):
            for k in range(9):
                y = (k / 8 * 2 - 1) * 0.215
                wire(a, [(0, y, 0), (0, y * 0.92, -0.36)], w, m)
            for k in range(4):
                wire(a, [(0, -0.215 + 0.004 * k, -0.02 - k * 0.11), (0, 0.215 - 0.004 * k, -0.02 - k * 0.11)], w * 1.3, m)


@asset("CartRow", (1.90, 0.60, 1.05))
def cart_row(a):
    for i in range(5):
        with a.at((-0.83 + i * 0.239, 0, 0.0)):
            cart(a, i == 0)
    a.hit(-0.94, 0.95, -0.29, 0.29, 0.50, 1.03)
    a.hit(-0.84, 0.92, -0.28, 0.28, 0.0, 0.18)


@asset("BasketStack", (0.36, 0.48, 0.80))
def basket_stack(a):
    """带轮底座上套叠的手提篮。"""
    a.box((0, 0, 0.075), (0.28, 0.38, 0.022), "MetalDark", bevel=0.008)
    for sx in (-1, 1):
        for s in (-1, 1):
            caster(a, sx * 0.10, s * 0.15, 0.065, rot=a.rnd.uniform(-40, 40))
    n, pitch, h = 6, 0.079, 0.235
    for i in range(n):
        m = "PlasticRed" if i % 3 != 1 else "PlasticBlue"
        z = 0.088 + i * pitch
        with a.at((a.rnd.uniform(-0.002, 0.002), 0, z), (0, 0, 0)):
            bx, by, tx, ty = 0.125, 0.180, 0.165, 0.222        # 底/口的半宽
            rect_loft(a, [(0, 0, 2 * bx, 2 * by, 0.04, 0), (0, 0, 2 * bx + 0.006, 2 * by + 0.006, 0.04, 0.035), (0, 0, 2 * bx, 2 * by, 0.037, 0.035), (0, 0, 2 * bx - 0.006, 2 * by - 0.006, 0.037, 0.005)], m, steps=3)
            rect_loft(a, [(0, 0, 2 * tx - 0.016, 2 * ty - 0.016, 0.05, h - 0.045), (0, 0, 2 * tx, 2 * ty, 0.055, h - 0.012), (0, 0, 2 * tx + 0.020, 2 * ty + 0.020, 0.06, h - 0.010), (0, 0, 2 * tx + 0.020, 2 * ty + 0.020, 0.06, h - 0.002), (0, 0, 2 * tx - 0.004, 2 * ty - 0.004, 0.055, h), (0, 0, 2 * tx - 0.022, 2 * ty - 0.022, 0.05, h - 0.045)], m, steps=4, caps=(False, False))
            z0, z1 = 0.034, h - 0.044

            def line(p, q):
                a.tube([p, q], None, m, flat=(0.0065, 0.004))
            for k in range(13):                                # 竖栅
                y = (k / 12 * 2 - 1) * 0.145
                for s in (-1, 1):
                    line((s * (bx + 0.001), y, z0), (s * (tx - 0.010), y * 1.22, z1))
            for k in range(9):
                x = (k / 8 * 2 - 1) * 0.095
                for s in (-1, 1):
                    line((x, s * (by + 0.001), z0), (x * 1.30, s * (ty - 0.010), z1))
            f = 0.5
            rect_loft(a, [(0, 0, 2 * (bx + (tx - bx) * f) + 0.001, 2 * (by + (ty - by) * f) + 0.001, 0.045, 0.105), (0, 0, 2 * (bx + (tx - bx) * f) + 0.004, 2 * (by + (ty - by) * f) + 0.004, 0.045, 0.117), (0, 0, 2 * (bx + (tx - bx) * f) - 0.004, 2 * (by + (ty - by) * f) - 0.004, 0.045, 0.117), (0, 0, 2 * (bx + (tx - bx) * f) - 0.006, 2 * (by + (ty - by) * f) - 0.006, 0.045, 0.105)], m, steps=3, caps=(False, False))
            if i == n - 1:                                     # 顶上那只：提手立起来+倒伏各一
                a.tube([(0.0, -ty - 0.008, h - 0.004), (0.02, -ty + 0.01, h + 0.075), (0.02, ty - 0.01, h + 0.075), (0.0, ty + 0.008, h - 0.004)], None, "PlasticBlack", flat=(0.018, 0.007), fillet=0.05)
                a.cyl((0.02, -0.07, h + 0.075), (0.02, 0.07, h + 0.075), 0.0115, "PlasticBlack", seg=14, bevel=0.003)
                a.tube([(0.0, -ty - 0.008, h + 0.003), (-0.15, -ty + 0.05, h + 0.008), (-0.15, ty - 0.05, h + 0.008), (0.0, ty + 0.008, h + 0.003)], None, "PlasticBlack", flat=(0.018, 0.007), fillet=0.05)
            else:
                for s in (-1, 1):
                    a.box((0, s * (ty + 0.007), h - 0.002), (0.05, 0.010, 0.016), "PlasticBlack", bevel=0.003, seg=1)
    a.hit(-0.17, 0.17, -0.23, 0.23, 0.0, 0.72)


# ------------------------------------------------------------------ 托盘和托盘货架
@asset("PalletBoxes_A", (1.00, 1.20, 1.30))
def pallet_a(a):
    """整托纸箱，缠绕膜。"""
    pallet(a)
    z = 0.146
    for k in range(4):
        for i in range(2):
            for j in range(3):
                carton(a, -0.2375 + i * 0.475, -0.385 + j * 0.385, z, 0.470, 0.380, 0.278, rot=a.rnd.uniform(-0.6, 0.6))
        z += 0.2805
    stretch_wrap(a, 0.965, 1.165, 0.10, 1.272)
    def top(u, v, o=0.0):                                      # 盖顶的一张膜：起皱，四边翻下来
        x, y = (u - .5) * 1.06, (v - .5) * 1.26
        over = max(0.0, abs(x) - 0.478, abs(y) - 0.578)
        n = noise.noise(Vector((x * 9 + y * 4, y * 5, 2.2))) * 0.008 + noise.noise(Vector((x * 26, y * 17, 5.1))) * 0.004
        return (max(-0.492, min(0.492, x)), max(-0.592, min(0.592, y)), z + 0.009 + max(0.0, n) - over * 1.6 - o)
    surf(a, top, 34, 40, "Glass", size=(1.0, 1.2))
    surf(a, lambda u, v: top(u, v, 0.0015), 34, 40, "Glass", size=(1.0, 1.2), flip=True)
    a.picture("Goods/label", (0.4945, 0.20, 0.92), 0.21, 0.14, thick=0.003)
    a.hit(-0.5, 0.5, -0.6, 0.6, 0.0, 1.28)


@asset("PalletBoxes_B", (1.00, 1.20, 1.30))
def pallet_b(a):
    """打包带捆扎+护角的大箱。"""
    pallet(a, "PlankGrey")
    z0 = 0.146
    z = z0
    for k, h in enumerate((0.385, 0.385, 0.375)):
        for j in range(2):
            carton(a, 0, -0.295 + j * 0.59, z, 0.955, 0.582, h - 0.002, rot=a.rnd.uniform(-0.4, 0.4), mat="Cardboard" if (j + k) % 3 else "Wax")
        z += h
    w, d = 0.5925, 0.4845
    for sx in (-1, 1):                                         # 纸护角
        for s in (-1, 1):
            a.box((sx * (d - 0.018), s * (w + 0.0005), (z0 + z) / 2), (0.048, 0.004, z - z0), "OakPale", bevel=0.001, seg=1, grain="z")
            a.box((sx * (d + 0.0005), s * (w - 0.018), (z0 + z) / 2), (0.004, 0.048, z - z0), "OakPale", bevel=0.001, seg=1, grain="z")
    t = 0.0035
    for y in (-0.36, 0.30):                                    # 竖向带
        a.tube([(-d - t, y, 0.125), (-d - t, y, z + t), (d + t, y, z + t), (d + t, y, 0.125)], None, "PlasticGreen", flat=(0.016, 0.0034))
        a.box((d + t + 0.002, y, 0.80), (0.005, 0.022, 0.034), "Galvanized", bevel=0.001, seg=1)
    for zz in (0.36, 0.95):                                    # 横向带
        a.tube([(-d - t, -w - t, zz), (d + t, -w - t, zz), (d + t, w + t, zz), (-d - t, w + t, zz)], None, "PlasticGreen", flat=(0.0016, 0.016), closed=True)
        a.box((d + t + 0.002, 0.08, zz), (0.005, 0.034, 0.022), "Galvanized", bevel=0.001, seg=1)
    with a.at((-0.10, 0.22, z + 0.003), (0, 0, 25)):           # 顶上单据夹
        a.box((0, 0, 0.003), (0.23, 0.32, 0.005), "PlasticDark", bevel=0.001, seg=1)
        a.picture("Books/paper", (0.0, 0, 0.0064), 0.29, 0.21, face="+z")
        a.box((-0.10, 0, 0.010), (0.025, 0.10, 0.010), "Chrome", bevel=0.003)
    a.hit(-0.5, 0.5, -0.6, 0.6, 0.0, 1.29)


@asset("PalletBoxes_C", (1.00, 1.20, 0.75))
def pallet_c(a):
    """半托混装：麻袋、纸箱、周转箱。"""
    pallet(a)
    z = 0.146
    for k in range(4):
        for i in range(2 if k < 3 else 1):
            sack(a, -0.245 + i * 0.49, -0.255 + a.rnd.uniform(-0.012, 0.012), z + k * 0.118, 0.475, 0.66, 0.132, "Canvas" if k % 2 == 0 else "LinenWhite", rot=a.rnd.uniform(-2.5, 2.5) + (0 if k % 2 else 180), side="Goods/feed", top="Goods/feed" if k >= 2 else None)
    for i in range(2):
        carton(a, -0.245 + i * 0.485, 0.34, z, 0.465, 0.48, 0.32, rot=a.rnd.uniform(-2, 2))
    carton(a, -0.24, 0.32, z + 0.322, 0.40, 0.42, 0.245, rot=-5, mat="Wax")
    tote(a, 0.25, 0.335, z + 0.322, 0.36, 0.48, 0.27, "PlasticBlue", rot=4)
    a.hit(-0.5, 0.5, -0.6, 0.6, 0.0, 0.60)
    a.hit(-0.46, 0.46, 0.09, 0.58, 0.60, 0.72)


def load(a, y, z, style, hmax):
    """货架上一个托盘的货。"""
    with a.at((0, y, z), (0, 0, a.rnd.uniform(-0.8, 0.8))):
        pallet(a, a.rnd.choice(["Plank", "PlankGrey"]), nails=False)
        z0 = 0.146
        h = hmax - z0
        if style == "boxes":
            cartons(a, z0, h, 2, 3, (0.19, 0.24), full=False)
        elif style == "big":
            cartons(a, z0, h, 2, 2, (0.24, 0.32))
        elif style == "wrap":
            t = cartons(a, z0, h, 2, 3, (0.20, 0.26), dx=0.94, dy=1.12)
            stretch_wrap(a, 0.955, 1.135, 0.11, t)
        elif style == "white":
            cartons(a, z0, h, 3, 3, (0.15, 0.20), full=False, mat="Wax")
        elif style == "sacks":
            n = max(1, int(h / 0.115))
            for k in range(n):
                for i in range(2):
                    if k == n - 1 and i == 0 and n > 2:
                        continue
                    sack(a, -0.245 + i * 0.49, 0, z0 + k * 0.112, 0.48, 1.06, 0.126, a.rnd.choice(["Canvas", "LinenWhite"]), side="Goods/feed", rot=a.rnd.uniform(-1.5, 1.5))
        elif style == "drums":
            for i in range(2):
                for j in range(2):
                    drum(a, -0.24 + i * 0.48, -0.295 + j * 0.59, z0, "PlasticBlue" if (i + j) % 3 else "MetalRed", 0.228, min(h, 0.56))
        elif style == "totes":
            n = max(1, int(h / 0.20))
            for k in range(n):
                for i in range(2):
                    for j in range(3):
                        if k == n - 1 and (i + j) % 3 == 2:
                            continue
                        tote(a, -0.24 + i * 0.48, -0.385 + j * 0.385, z0 + k * 0.198, 0.465, 0.37, 0.205, ("PlasticBlue", "PlasticGrey", "PlasticGreen")[(j + k) % 3])
        elif style == "open":
            carton(a, -0.22, -0.30, z0, 0.46, 0.52, 0.26, rot=2)
            open_carton(a, 0.22, -0.28, z0, 0.42, 0.50, 0.24, rot=-4)
            for i in range(5):
                a.cyl((0.10 + i * 0.058, -0.46, z0 + 0.05), (0.10 + i * 0.058, -0.10, z0 + 0.05), 0.027, "PlasticWhite" if i % 2 else "PlasticGrey", seg=12)
            carton(a, 0.0, 0.32, z0, 0.60, 0.42, 0.20, rot=8)


def rack(a, height, levels, loads, body="MetalBlue", beam="MetalOrange"):
    """一跨托盘货架。levels=各层横梁顶面高，loads[层][左右]=(样式,含托盘限高)或None，第0层在地上。"""
    hw, hd = 1.35, 0.55
    px, py = hd - 0.045, hw - 0.045
    for s in (-1, 1):
        for sx in (-1, 1):
            x, y = sx * px, s * py
            for t in (-1, 1):                                  # C形立柱：两翼+腹板
                a.box((x, y + t * 0.0415, height / 2), (0.076, 0.005, height), body, bevel=0.0015, seg=1, grain="z")
            a.box((x + sx * 0.0365, y, height / 2), (0.005, 0.083, height), body, bevel=0.0015, seg=1, grain="z")
            for k in range(int((height - 0.12) / 0.075)):      # 冲孔
                z = 0.10 + k * 0.075
                for t in (-0.018, 0.018):
                    plain(a, x + sx * 0.0388, x + sx * 0.0396, y + t - 0.006, y + t + 0.006, z - 0.011, z + 0.011, "Black") if sx > 0 else plain(a, x - 0.0396, x - 0.0388, y + t - 0.006, y + t + 0.006, z - 0.011, z + 0.011, "Black")
            a.box((x - sx * 0.005, y, 0.004), (0.10, 0.088, 0.008), "Galvanized", bevel=0.001, seg=1)
            for t in (-0.028, 0.028):
                bolt(a, (x - sx * 0.02, y + t, 0.008), "+z", 0.007)
            if sx > 0:                                         # 前立柱防撞护脚
                a.box((hd - 0.003, y, 0.20), (0.006, 0.088, 0.36), "MetalYellow", bevel=0.002, seg=1, grain="z")
                for k in range(4):
                    a.picture("Signs/hazard", (hd + 0.0006, y, 0.065 + k * 0.088), 0.084, 0.086)
        z, up = 0.16, True                                     # 片架横撑+斜撑
        y = s * py
        a.box((0, y, z), (2 * px - 0.07, 0.030, 0.035), "Galvanized", bevel=0.002, seg=1)
        while z + 0.55 < height - 0.05:
            a.tube([(-px + 0.03, y, z if up else z + 0.55), (px - 0.03, y, z + 0.55 if up else z)], None, "Galvanized", flat=(0.030, 0.030))
            z += 0.55
            up = not up
        a.box((0, y, min(z + 0.10, height - 0.06)), (2 * px - 0.07, 0.030, 0.035), "Galvanized", bevel=0.002, seg=1)
    by = hw - 0.092
    for k, z in enumerate(levels):
        for sx in (-1, 1):                                     # 横梁(带台阶)+挂片
            x = sx * (px + 0.005)
            a.span(x - 0.024, x + 0.024, -by, by, z - 0.115, z - 0.030, beam, bevel=0.004, seg=2, grain="y")
            xo = sorted((x + sx * 0.024, x - sx * 0.004))
            a.span(xo[0], xo[1], -by, by, z - 0.031, z, beam, bevel=0.003, seg=1, grain="y")
            for s in (-1, 1):
                a.box((x + sx * 0.030, s * (by + 0.010), z - 0.060), (0.012, 0.045, 0.18), beam, bevel=0.002, seg=1, grain="z")
                bolt(a, (x + sx * 0.036, s * (by + 0.015), z - 0.10), "+x" if sx > 0 else "-x", 0.006)
            if sx > 0:
                a.picture("Goods/label", (x + 0.0248, -0.62, z - 0.072), 0.105, 0.070)
                a.picture("Goods/label", (x + 0.0248, 0.62, z - 0.072), 0.105, 0.070)
        for i in range(9):                                     # 网片层板
            wire(a, [(-px, -by + 0.06 + i * (2 * by - 0.12) / 8, z - 0.034), (px, -by + 0.06 + i * (2 * by - 0.12) / 8, z - 0.034)], 0.012, "Galvanized", seg=4)
        for i in range(12):
            wire(a, [(-px + 0.03 + i * (2 * px - 0.06) / 11, -by, z - 0.018), (-px + 0.03 + i * (2 * px - 0.06) / 11, by, z - 0.018)], 0.0035, "Galvanized", seg=4)
    tops = []
    for k, pair in enumerate(loads):
        z = 0.0 if k == 0 else levels[k - 1] - 0.012
        for c, l in enumerate(pair):
            if l:
                load(a, (c - 0.5) * 1.235, z, l[0], l[1])
                tops.append((c, z, z + l[1]))
    for s in (-1, 1):                                          # 碰撞：两片立架+每层货
        a.hit(-hd, hd, s * py - 0.045, s * py + 0.045, 0.0, height)
    return tops


def rack_hits(a, boxes):
    for y0, y1, z0, z1 in boxes:
        a.hit(-0.53, 0.53, y0, y1, z0, z1)


@asset("PalletRack_A", (1.10, 2.70, 2.30))
def rack_a(a):
    rack(a, 2.30, (0.92, 1.64), ((("wrap", 0.76), ("boxes", 0.74)), (("big", 0.58), ("totes", 0.56)), (("boxes", 0.60), ("sacks", 0.52))))
    rack_hits(a, ((-1.26, 1.26, 0.0, 0.74), (-1.26, 1.26, 0.80, 1.46), (-1.26, 1.26, 1.52, 2.20)))


@asset("PalletRack_B", (1.10, 2.70, 2.30))
def rack_b(a):
    rack(a, 2.30, (0.92, 1.64), ((("drums", 0.74), ("sacks", 0.62)), (("open", 0.42), None), (None, ("white", 0.56))))
    with a.at((0.06, 0.62, 0.908), (0, 0, 3)):                 # 空托盘摞两个
        pallet(a, "PlankGrey")
        with a.at((0.01, 0.01, 0.146), (0, 0, 2)):
            pallet(a, "Plank")
    rack_hits(a, ((-1.26, 1.26, 0.0, 0.72), (-1.26, 0.0, 0.80, 1.32), (0.0, 1.26, 0.80, 1.20), (-1.26, 1.26, 1.52, 1.66), (0.0, 1.26, 1.66, 2.18)))


@asset("PalletRackTall", (1.10, 2.70, 4.60))
def rack_tall(a):
    a.cut = 0.36
    rack(a, 4.60, (1.00, 1.92, 2.84, 3.76), ((("boxes", 0.84), ("wrap", 0.82)), (("sacks", 0.74), ("big", 0.78)), (("wrap", 0.76), ("white", 0.72)), (("totes", 0.76), ("boxes", 0.76)), (("big", 0.78), ("drums", 0.70))))
    rack_hits(a, ((-1.26, 1.26, 0.0, 0.82), (-1.26, 1.26, 0.88, 1.74), (-1.26, 1.26, 1.80, 2.64), (-1.26, 1.26, 2.72, 3.56), (-1.26, 1.26, 3.64, 4.48)))


# ------------------------------------------------------------------ 叉车等
def tyre(a, x, y, z, r, w, hub="MetalCream", out=1, lugs=22):
    """实心胎：胎体+花纹块+轮辋+螺栓。轴沿Y，out=外侧方向。"""
    with a.at((x, y, z), (-90 * out, 0, 0)):                   # 局部+Z=外侧
        h = w / 2
        a.lathe([(r * 0.58, -h), (r * 0.90, -h), (r * 0.965, -h * 0.80), (r * 0.965, h * 0.80), (r * 0.90, h), (r * 0.62, h), (r * 0.60, h * 0.82), (r * 0.56, h * 0.82)], "Rubber", seg=44, smooth=40)
        for i in range(lugs):
            t = 2 * math.pi * i / lugs
            for s in (-1, 1):
                q = t + (0.5 * 2 * math.pi / lugs if s > 0 else 0)
                a.box((r * 0.950 * math.cos(q), r * 0.950 * math.sin(q), s * h * 0.46), (r * 0.07, 2 * math.pi * r / lugs * 0.62, h * 0.80), "Rubber", bevel=0.004, seg=1, rot=(s * 14, 0, math.degrees(q)))
        a.lathe([(r * 0.575, -h * 0.9), (r * 0.575, h * 0.86), (r * 0.54, h * 0.90), (r * 0.50, h * 0.70), (r * 0.46, h * 0.42), (r * 0.30, h * 0.36), (r * 0.26, h * 0.70), (r * 0.10, h * 0.74), (0, h * 0.74)], hub, seg=36, smooth=35)
        for i in range(6):
            t = i * math.pi / 3
            a.cyl((r * 0.38 * math.cos(t), r * 0.38 * math.sin(t), h * 0.38), (r * 0.38 * math.cos(t), r * 0.38 * math.sin(t), h * 0.50), 0.011, "Galvanized", seg=6, smooth=20)


def arc(cx, cz, r, a0, a1, n):
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


@asset("Forklift", (2.60, 1.15, 2.10))
def forklift(a):
    """电动平衡重叉车，货叉朝+X。"""
    body, dark = "MetalOrange", "MetalDark"
    # ---- 车轮
    fx, fz, fr = 0.03, 0.265, 0.265
    rx, rz, rr = -0.93, 0.205, 0.205
    for s in (-1, 1):
        tyre(a, fx, s * 0.475, fz, fr, 0.175, out=s)
        tyre(a, rx, s * 0.435, rz, rr, 0.145, out=s, lugs=18)
    a.cyl((fx, -0.40, fz), (fx, 0.40, fz), 0.07, dark, seg=20)
    a.box((rx, 0, rz), (0.10, 0.72, 0.08), dark, bevel=0.01)
    # ---- 车架、电池箱、配重
    a.span(-1.10, 0.10, -0.34, 0.34, 0.13, 0.40, dark, bevel=0.012)
    hood = [(rx, 0.475)] + arc(rx, rz, 0.27, 78, 12, 8) + [(-0.655, 0.20), (-0.30, 0.20), (-0.30, 0.86), (-0.34, 0.90), (rx, 0.90)]
    a.prism(hood, 0.94, body, plane="xz", bevel=0.022, seg=4, grain="x")
    cw = arc(rx, rz, 0.27, 168, 102, 8) + [(rx + 0.004, 0.475), (rx + 0.004, 0.965), (-1.10, 0.985), (-1.20, 0.955), (-1.262, 0.87), (-1.292, 0.72), (-1.30, 0.52), (-1.288, 0.34), (-1.262, 0.235)]
    a.prism(cw, 1.00, dark, plane="xz", bevel=0.040, seg=5, grain="y", smooth=45)
    a.span(-1.24, rx - 0.02, -0.27, 0.27, 0.15, 0.50, dark, bevel=0.02)
    for s, f in ((1, "+y"), (-1, "-y")):                       # 侧面：盖板缝、散热栅、编号、电池标
        a.box((-0.60, s * 0.4712, 0.655), (0.56, 0.004, 0.36), body, bevel=0.002, seg=1)
        a.box((-0.60, s * 0.4735, 0.60), (0.34, 0.004, 0.15), "GrilleDark", bevel=0.001, seg=1)
        a.picture("Signs/shock", (-0.60, s * 0.4745, 0.765), 0.17, 0.078, face=f)
        a.box((-0.60, s * 0.477, 0.845), (0.12, 0.012, 0.026), "PlasticBlack", bevel=0.004)
        for x in (-0.86, -0.34):
            for z in (0.50, 0.81):
                bolt(a, (x, s * 0.473, z), f, 0.007)
    for k in range(8):                                         # 尾部警示条
        a.picture("Signs/hazard", (-1.3010, -0.385 + k * 0.11, 0.565), 0.11, 0.07, face="-x", tilt=1)
    a.picture("Goods/label", (-1.2900, 0.0, 0.76), 0.24, 0.15, face="-x", tilt=8)
    for s in (-1, 1):                                          # 尾灯
        a.box((-1.262, s * 0.40, 0.855), (0.03, 0.10, 0.05), "PlasticBlack", bevel=0.008)
        a.box((-1.2785, s * 0.40, 0.855), (0.006, 0.082, 0.034), "LedRed", bevel=0.003, rot=(0, 8, 0))
    a.cyl((-1.30, 0, 0.40), (-1.19, 0, 0.40), 0.035, "Black", seg=20)                                                        # 牵引销孔
    a.rod((-1.265, 0, 0.36), (-1.265, 0, 0.47), 0.012, "Galvanized", seg=10)
    # ---- 踏板、地板、前罩
    a.span(-0.30, 0.04, -0.45, 0.45, 0.375, 0.405, dark, bevel=0.006)
    a.span(-0.29, 0.02, -0.40, 0.40, 0.404, 0.412, "Rubber", bevel=0.002, seg=1)
    for s in (-1, 1):
        a.box((-0.225, s * 0.49, 0.245), (0.20, 0.10, 0.022), dark, bevel=0.005)                                              # 上车踏步
        for k in range(5):
            a.box((-0.295 + k * 0.035, s * 0.49, 0.258), (0.008, 0.085, 0.006), "Galvanized", bevel=0.002, seg=1)
        for x in (-0.31, -0.14):
            a.box((x, s * 0.465, 0.315), (0.02, 0.03, 0.14), dark, bevel=0.003)
        fender = arc(fx, fz, 0.335, 6, 168, 14) + arc(fx, fz, 0.295, 168, 6, 14)                                             # 前轮罩
        a.prism(fender, 0.195, body, plane="xz", offset=s * 0.475, bevel=0.008, seg=2, smooth=50)
    a.prism([(0.03, 0.40), (0.115, 0.40), (0.115, 0.86), (0.05, 1.00), (-0.03, 1.00), (-0.02, 0.92), (0.03, 0.80)], 0.80, body, plane="xz", bevel=0.018, seg=3)    # 前罩
    a.prism([(0.058, 0.995), (0.030, 1.035), (-0.075, 1.020), (-0.085, 0.975), (-0.02, 0.965)], 0.74, "PlasticDark", plane="xz", bevel=0.012, seg=3)           # 仪表台
    with a.at((-0.083, -0.20, 1.045), (0, 18, 0)):             # 显示屏
        a.box((0.0, 0, 0.03), (0.022, 0.17, 0.11), "PlasticBlack", bevel=0.006)
        a.picture("Screens/hmi", (-0.0118, 0, 0.03), 0.145, 0.085, face="-x")
    for i in range(3):                                         # 液压手柄
        y = -0.36 + i * 0.045
        a.rod((-0.02, y, 1.02), (-0.06, y, 1.13), 0.0045, "Chrome", seg=8)
        a.sphere((-0.062, y, 1.138), 0.015, ("PlasticBlack", "PlasticRed", "PlasticYellow")[i], seg=12, scale=(1, 1, 1.25))
    a.cyl((0.02, 0.06, 0.96), (-0.135, 0.06, 1.105), 0.032, "PlasticDark", r2=0.026, seg=18)                                  # 方向盘
    with a.at((-0.155, 0.06, 1.125), (0, -47, 0)):
        ring = [(0.155 * math.cos(t * math.pi / 14), 0.155 * math.sin(t * math.pi / 14), 0) for t in range(28)]
        a.tube(ring, 0.0125, "PlasticBlack", seg=10, closed=True)
        a.cyl((0, 0, -0.025), (0, 0, 0.012), 0.040, "PlasticBlack", seg=24, bevel=0.006)
        for t in (90, 210, 330):
            c, s = math.cos(math.radians(t)), math.sin(math.radians(t))
            a.tube([(0.03 * c, 0.03 * s, 0), (0.15 * c, 0.15 * s, 0)], None, "PlasticBlack", flat=(0.026, 0.008))
        a.rod((0.0, 0.150, 0.01), (0.0, 0.150, 0.04), 0.006, "Chrome", seg=8)
        a.sphere((0.0, 0.150, 0.052), 0.020, "PlasticBlack", seg=14)
    for i, y in enumerate((0.10, 0.0, -0.14)):                 # 踏板
        a.box((-0.02, y, 0.47), (0.016, 0.065 if i < 2 else 0.05, 0.085 if i < 2 else 0.13), "Rubber", bevel=0.004, rot=(0, 35, 0))
        a.rod((-0.015, y, 0.46), (0.05, y, 0.52), 0.006, "SteelDark", seg=8)
    # ---- 座椅
    a.box((-0.62, 0, 0.925), (0.44, 0.40, 0.05), "PlasticBlack", bevel=0.012)
    a.cushion((-0.60, 0, 0.995), (0.48, 0.48, 0.125), "LeatherBlack", puff=0.018, round_=0.05, piping="RubberGrey", dent=0.018)
    for s in (-1, 1):                                          # 侧翼
        a.cushion((-0.62, s * 0.215, 1.025), (0.42, 0.075, 0.10), "LeatherBlack", puff=0.008, round_=0.034)
    with a.at((-0.82, 0, 1.02), (0, -12, 0)):
        a.cushion((0, 0, 0.24), (0.52, 0.46, 0.115), "LeatherBlack", puff=0.018, round_=0.05, rot=(0, 90, 0), piping="RubberGrey", dent=0.0)
        a.box((-0.060, 0, 0.22), (0.022, 0.38, 0.42), "PlasticBlack", bevel=0.010)
    for s in (-1, 1):
        a.tube([(-0.74, s * 0.265, 0.95), (-0.76, s * 0.285, 1.14), (-0.56, s * 0.285, 1.16)], 0.011, "MetalBlack", seg=10, fillet=0.04)
        a.box((-0.64, s * 0.285, 1.178), (0.20, 0.05, 0.03), "LeatherBlack", bevel=0.010, seg=3)
    a.tube([(-0.70, 0.24, 0.99), (-0.60, 0.20, 1.06), (-0.50, 0.0, 1.075), (-0.60, -0.20, 1.06)], None, "CottonBlack", flat=(0.045, 0.003), fillet=0.06)      # 安全带
    # ---- 护顶架
    g = "MetalBlack"
    for s in (-1, 1):
        a.tube([(0.10, s * 0.405, 0.42), (0.085, s * 0.405, 1.00), (-0.10, s * 0.425, 2.055)], None, g, flat=(0.052, 0.050), fillet=0.10)
        a.tube([(-1.06, s * 0.42, 0.93), (-1.04, s * 0.42, 1.30), (-0.99, s * 0.425, 2.055)], None, g, flat=(0.052, 0.050), fillet=0.10)
        a.box((-0.545, s * 0.425, 2.065), (0.98, 0.050, 0.055), g, bevel=0.010)
        a.tube([(0.075, s * 0.443, 1.04), (0.06, s * 0.478, 1.08), (0.0, s * 0.478, 1.42), (0.01, s * 0.443, 1.46)], 0.009, "RubberGrey", seg=8, fillet=0.03)       # 扶手
    for x in (-0.08, -1.01):
        a.box((x, 0, 2.065), (0.055, 0.88, 0.055), g, bevel=0.010)
    for i in range(9):
        a.box((-0.175 - i * 0.0925, 0, 2.066), (0.018, 0.82, 0.048), g, bevel=0.004, seg=1, rot=(0, 24, 0))
    # 灯、警示灯、后视镜、灭火器
    for s in (-1, 1):
        a.box((0.02, s * 0.355, 1.83), (0.05, 0.03, 0.03), g, bevel=0.004)
        a.cyl((0.00, s * 0.345, 1.83), (0.065, s * 0.345, 1.825), 0.045, "PlasticBlack", r2=0.056, seg=24, bevel=0.005)
        a.cyl((0.060, s * 0.345, 1.825), (0.070, s * 0.345, 1.8243), 0.047, "LightPanel", seg=24, bevel=0.003)
    a.cyl((-1.035, 0.25, 1.985), (-1.035, 0.25, 2.035), 0.042, "PlasticBlack", seg=20)                                       # 警示灯(倒挂在后梁下)
    a.lathe([(0.0, -0.085), (0.028, -0.080), (0.038, -0.06), (0.039, 0.0)], "FruitOrange", seg=20, center=(-1.035, 0.25, 1.985), smooth=60)
    a.tube([(-0.10, 0.45, 1.90), (-0.06, 0.50, 1.88), (-0.06, 0.52, 1.80)], 0.006, g, seg=8, fillet=0.02)
    a.box((-0.06, 0.52, 1.72), (0.018, 0.10, 0.17), "PlasticBlack", bevel=0.008)
    a.box((-0.0700, 0.52, 1.72), (0.003, 0.084, 0.15), "Mirror", bevel=0.001, seg=1)
    a.lathe([(0, 0), (0.048, 0), (0.05, 0.01), (0.05, 0.22), (0.03, 0.26), (0.016, 0.27), (0.016, 0.30), (0, 0.30)], "GlossRed", seg=20, center=(-1.00, -0.335, 1.06))
    a.box((-1.00, -0.335, 1.375), (0.06, 0.02, 0.03), "PlasticBlack", bevel=0.004)
    a.box((-1.02, -0.375, 1.17), (0.03, 0.06, 0.03), g, bevel=0.003)
    # ---- 门架：外、内两节槽钢，油缸，链条
    for s in (-1, 1):
        for p, q, z0, z1, m in ((0.345, 0.0, 0.07, 2.05, "MetalBlack"), (0.285, 0.012, 0.11, 2.00, "SteelDark")):
            a.box((0.215 + q, s * p, (z0 + z1) / 2), (0.125, 0.016, z1 - z0), m, bevel=0.003, seg=1, grain="z")                # 腹板
            for t in (-1, 1):
                a.box((0.215 + q + t * 0.055, s * (p - 0.022), (z0 + z1) / 2), (0.015, 0.045, z1 - z0), m, bevel=0.003, seg=1, grain="z")
        a.cyl((0.155, s * 0.215, 0.14), (0.155, s * 0.215, 1.08), 0.030, "MetalBlack", seg=18)                                 # 起升油缸
        a.cyl((0.155, s * 0.215, 1.08), (0.155, s * 0.215, 1.11), 0.036, "Galvanized", seg=18)
        a.rod((0.155, s * 0.215, 1.10), (0.155, s * 0.215, 1.93), 0.019, "Chrome", seg=16)
        a.cyl((0.235, s * 0.205 - 0.014, 1.90), (0.235, s * 0.205 + 0.014, 1.90), 0.050, "SteelDark", seg=24, bevel=0.005)      # 链轮
        for x in (0.283, 0.187):                               # 链条：一节节链片
            z0 = 0.50 if x > 0.2 else 1.12
            n = int((1.90 - z0) / 0.028)
            for k in range(n):
                a.box((x, s * 0.205, z0 + 0.014 + k * 0.028), (0.011, 0.022 if k % 2 else 0.016, 0.031), "SteelDark", bevel=0.0, seg=1)
        a.cyl((-0.02, s * 0.30, 0.46), (0.13, s * 0.315, 0.60), 0.030, "MetalBlack", seg=16)                                   # 倾斜油缸
        a.rod((0.10, s * 0.312, 0.573), (0.18, s * 0.32, 0.645), 0.016, "Chrome", seg=12)
        a.tube([(0.205, s * 0.15, 1.965), (0.150, s * 0.145, 1.88), (0.145, s * 0.13, 1.20), (0.15, s * 0.11, 0.70), (0.06, s * 0.10, 0.55)], 0.009, "Rubber", seg=8, fillet=0.06)          # 油管
    for z, h, x in ((2.022, 0.055, 0.165), (0.16, 0.09, 0.165), (1.18, 0.07, 0.150)):
        a.box((x, 0, z), (0.030, 0.69, h), "MetalBlack", bevel=0.005)
    a.box((0.228, 0, 1.972), (0.085, 0.56, 0.050), "SteelDark", bevel=0.005)
    a.picture("Signs/hazard", (0.1815, 0.0, 2.022), 0.16, 0.05)
    # ---- 货叉架、挡货架、货叉
    for z in (0.17, 0.50):
        a.box((0.325, 0, z), (0.038, 0.92, 0.095), dark, bevel=0.006)
    for y in (-0.21, 0.21):
        a.box((0.302, y, 0.335), (0.035, 0.07, 0.42), dark, bevel=0.005)
    for s in (-1, 1):
        for y in (0.452, 0.27, 0.09):
            a.box((0.318, s * y, 0.84), (0.020 if y < 0.4 else 0.032, 0.020 if y < 0.4 else 0.026, 0.62), dark, bevel=0.004)
    a.box((0.318, 0, 1.145), (0.032, 0.93, 0.035), dark, bevel=0.005)
    for s in (-1, 1):
        y = s * 0.265
        a.prism([(0.345, 0.055), (0.385, 0.040), (0.80, 0.040), (1.30, 0.048), (1.30, 0.058), (0.90, 0.080), (0.395, 0.084), (0.386, 0.096), (0.386, 0.58), (0.345, 0.58)], 0.110, "SteelDark", plane="xz", offset=y, bevel=0.006, seg=2)
        a.box((0.352, y, 0.585), (0.05, 0.075, 0.06), "SteelDark", bevel=0.006)
        a.rod((0.352, y, 0.60), (0.352, y, 0.645), 0.009, "Galvanized", seg=8)
        a.picture("Signs/hazard", (0.3868, y, 0.46), 0.10, 0.10)
    a.hit(-1.30, 0.12, -0.50, 0.50, 0.0, 0.98)
    a.hit(0.10, 0.36, -0.46, 0.46, 0.04, 1.16)
    for s in (-1, 1):
        a.hit(0.13, 0.29, s * 0.31 - 0.07, s * 0.31 + 0.07, 1.16, 2.05)
    a.hit(-1.04, -0.06, -0.45, 0.45, 2.02, 2.10)
    a.hit(0.36, 1.30, -0.32, 0.32, 0.03, 0.09)


@asset("HandPallet", (1.55, 0.60, 1.20))
def hand_pallet(a):
    """手动液压搬运车，叉朝+X，手柄在-X。"""
    m = "MetalYellow"
    with a.at((-0.225, 0, 0)):
        for s in (-1, 1):
            y = s * 0.215
            a.prism([(0.0, 0.062), (0.0, 0.115), (0.90, 0.112), (0.985, 0.090), (1.0, 0.075), (0.985, 0.066), (0.90, 0.062)], 0.165, m, plane="xz", offset=y, bevel=0.010, seg=3, smooth=45)
            a.span(0.04, 0.80, y - 0.060, y + 0.060, 0.045, 0.063, "MetalBlack", bevel=0.002, seg=1)
            for x in (0.80, 0.885):                            # 承重轮
                a.cyl((x, y - 0.045, 0.040), (x, y + 0.045, 0.040), 0.040, "PlasticGrey", seg=20, bevel=0.005)
                a.cyl((x, y - 0.050, 0.040), (x, y + 0.050, 0.040), 0.014, "SteelDark", seg=12)
            a.box((0.842, y, 0.052), (0.15, 0.012, 0.03), "MetalBlack", bevel=0.003)
            a.picture("Signs/hazard", (0.93, y, 0.1085), 0.12, 0.055, face="+z", tilt=-9)
            a.picture("Goods/label", (0.16, y, 0.1158), 0.10, 0.066, face="+z")
            a.prism([(0.0, 0.11), (0.14, 0.113), (0.015, 0.30), (-0.03, 0.33), (-0.05, 0.33), (-0.05, 0.11)], 0.012, m, plane="xz", offset=s * 0.135, bevel=0.003)
        a.box((-0.03, 0, 0.095), (0.07, 0.595, 0.055), m, bevel=0.010, seg=3)
        a.box((-0.035, 0, 0.325), (0.10, 0.30, 0.022), m, bevel=0.005)
        a.box((-0.012, 0, 0.215), (0.010, 0.27, 0.20), m, bevel=0.003)
        a.picture("Goods/boxmark", (-0.0062, 0, 0.225), 0.17, 0.11)
        # 油泵+转向轮
        a.cyl((-0.10, 0, 0.11), (-0.10, 0, 0.32), 0.042, "MetalBlack", seg=24)
        a.rod((-0.10, 0, 0.31), (-0.10, 0, 0.40), 0.022, "Chrome", seg=18)
        a.cyl((-0.10, 0, 0.385), (-0.10, 0, 0.405), 0.034, "SteelDark", seg=20)
        a.box((-0.10, 0, 0.135), (0.14, 0.13, 0.07), "MetalBlack", bevel=0.012)
        a.cyl((-0.155, 0.055, 0.15), (-0.155, 0.055, 0.28), 0.020, "MetalBlack", seg=16)
        a.rod((-0.155, 0.055, 0.27), (-0.155, 0.055, 0.315), 0.011, "Chrome", seg=12)
        for s in (-1, 1):
            a.cyl((-0.10, s * 0.042, 0.092), (-0.10, s * 0.090, 0.092), 0.092, "PlasticBlack", seg=32, bevel=0.008)
            a.cyl((-0.10, s * 0.086, 0.092), (-0.10, s * 0.094, 0.092), 0.052, m, seg=24)
            a.cyl((-0.10, s * 0.094, 0.092), (-0.10, s * 0.102, 0.092), 0.018, "Galvanized", seg=6, smooth=20)
            a.prism([(-0.13, 0.16), (-0.10, 0.22), (-0.14, 0.33), (-0.195, 0.33), (-0.195, 0.26)], 0.010, m, plane="xz", offset=s * 0.060, bevel=0.002)
        # 手柄杆+环形把手
        P0, P1 = Vector((-0.165, 0, 0.29)), Vector((-0.46, 0, 1.02))
        a.cyl(P0 + Vector((0, -0.07, 0)), P0 + Vector((0, 0.07, 0)), 0.016, "Galvanized", seg=14)
        a.tube([P0, P1], 0.019, m, seg=16)
        a.tube([P0 + Vector((0.004, 0, 0.0)), P0 + (P1 - P0) * 0.30], 0.026, "MetalBlack", seg=16)
        d = (P1 - P0).normalized()
        e = P1 + d * 0.155
        loop = [P1, P1 + Vector((0, 0.085, 0)) + d * 0.035, e + Vector((0, 0.095, 0)), e + Vector((0, -0.095, 0)), P1 + Vector((0, -0.085, 0)) + d * 0.035]
        a.tube(loop, 0.0135, "MetalBlack", seg=12, closed=True, fillet=0.035)
        a.cyl(e + Vector((0, -0.062, 0)), e + Vector((0, 0.062, 0)), 0.018, "Rubber", seg=16, bevel=0.004)
        a.tube([P1 + Vector((-0.005, 0.0, 0)), P1 + d * 0.09 + Vector((-0.018, 0, 0))], None, "PlasticRed", flat=(0.030, 0.007))     # 手拉释放板
        a.box(tuple(P1), (0.045, 0.06, 0.05), "MetalBlack", bevel=0.010, seg=3, rot=(0, -22, 0))
        a.tube([P1 + Vector((-0.012, 0.018, 0)), P0 + (P1 - P0) * 0.4 + Vector((-0.03, 0.018, 0)), (-0.18, 0.02, 0.24)], 0.004, "Rubber", seg=6, fillet=0.05)
    a.hit(-0.22, 0.77, -0.30, -0.13, 0.0, 0.12)
    a.hit(-0.22, 0.77, 0.13, 0.30, 0.0, 0.12)
    a.hit(-0.42, -0.21, -0.15, 0.15, 0.0, 0.36)
    a.hit_capsule((-0.40, 0, 0.36), (-0.70, 0, 1.10), 0.07)


@asset("PackingTable", (0.80, 1.80, 1.60))
def packing_table(a):
    """打包台：钢架木面、上层物料架、拷贝纸卷、秤和面单机。"""
    hw, hd = 0.90, 0.40
    for s in (-1, 1):
        for x in (-hd + 0.03, hd - 0.05):
            top = 1.60 if x < 0 else 0.80
            a.box((x, s * (hw - 0.03), top / 2 + 0.01), (0.04, 0.04, top - 0.02), "MetalGrey", bevel=0.003, grain="z")
            a.cyl((x, s * (hw - 0.03), 0), (x, s * (hw - 0.03), 0.022), 0.026, "Rubber", seg=16)
        a.box((-0.01, s * (hw - 0.03), 0.775), (0.66, 0.034, 0.05), "MetalGrey", bevel=0.003)
        a.box((-0.01, s * (hw - 0.03), 0.20), (0.66, 0.034, 0.04), "MetalGrey", bevel=0.003)
        a.prism([(-hd + 0.045, 1.20), (-hd + 0.045, 1.345), (-0.08, 1.345), (-0.08, 1.325)], 0.006, "MetalGrey", plane="xz", offset=s * (hw - 0.03), bevel=0.001)
    for x in (-hd + 0.03, hd - 0.05):
        a.box((x, 0, 0.775), (0.034, 2 * hw - 0.10, 0.05), "MetalGrey", bevel=0.003)
    a.span(-hd, hd, -hw, hw, 0.80, 0.838, "Plywood", bevel=0.005, grain="y")
    a.span(hd - 0.004, hd + 0.002, -hw, hw, 0.803, 0.835, "PlasticBlack", bevel=0.001, seg=1)
    a.span(-hd + 0.02, hd - 0.04, -hw + 0.04, hw - 0.04, 0.215, 0.235, "Plywood", bevel=0.003, grain="y")
    a.span(-hd + 0.02, -0.06, -hw, hw, 1.345, 1.367, "Plywood", bevel=0.003, grain="y")
    a.span(-0.064, -0.052, -hw, hw, 1.340, 1.395, "MetalBlue", bevel=0.002, seg=1)
    price = [(-0.60, "Goods/label"), (-0.05, "Goods/boxmark"), (0.52, "Goods/label")]
    for y, t in price:
        a.picture(t, (-0.0512, y, 1.368), 0.072, 0.046)
    a.span(-hd + 0.012, -hd + 0.020, -hw + 0.05, hw - 0.05, 0.86, 1.30, "Grille", bevel=0.001, seg=1)                          # 洞洞板+挂的工具
    for i, y in enumerate((0.20, 0.32)):
        a.rod((-hd + 0.02, y, 1.22), (-hd + 0.065, y, 1.225), 0.004, "Chrome", seg=8)
    for i, (y, m) in enumerate(((0.20, "PlasticBeige"), (0.32, "PlasticBlue"))):                                              # 胶带卷
        for k in range(2):
            with a.at((-hd + 0.034 + k * 0.025, y, 1.183), (0, 90, 0)):
                a.lathe([(0.038, -0.011), (0.052, -0.011), (0.052, 0.011), (0.038, 0.011), (0.038, -0.011)], m, seg=28)
    for s in (-1, 1):                                          # 剪刀
        with a.at((-hd + 0.026, 0.46, 1.14), (s * 9, 0, 0)):
            a.prism([(-0.008, 0.0), (0.008, 0.0), (0.0, -0.12)], 0.003, "Steel", plane="yz", offset=0.002 * s, bevel=0.0)
            a.tube([(0.002 * s, s * 0.012 + 0.016 * math.cos(t * math.pi / 6), 0.028 + 0.026 * math.sin(t * math.pi / 6)) for t in range(12)], 0.004, "PlasticRed", seg=6, closed=True)
    a.box((-0.14, 0, 1.337), (0.09, 1.10, 0.014), "MetalWhite", bevel=0.004)                                                  # 灯管
    a.box((-0.14, 0, 1.327), (0.06, 1.05, 0.010), "LightCool", bevel=0.004)
    # 上层：扁箱、纸箱、泡沫卷
    with a.at((-0.22, -0.56, 1.368)):
        for k in range(3):
            carton(a, 0, -0.17 + k * 0.20, 0, 0.24, 0.185, (0.16, 0.20, 0.13)[k], rot=a.rnd.uniform(-5, 5))
        carton(a, 0.0, -0.16, 0.162, 0.18, 0.15, 0.066, rot=9)
    for i in range(3):
        a.cyl((-0.335 + i * 0.112, 0.18, 1.368 + 0.056), (-0.335 + i * 0.112, 0.52, 1.368 + 0.056), 0.055, "PlasticWhite" if i != 1 else "GlassBlue", seg=24, bevel=0.003) if i < 2 else None
    tote(a, -0.22, 0.715, 1.368, 0.28, 0.30, 0.19, "PlasticBlue", lid=False)
    for i in range(5):
        a.cyl((-0.30 + i * 0.04, 0.66 + 0.04 * (i % 3), 1.46), (-0.28 + i * 0.04, 0.68 + 0.04 * (i % 3), 1.56), 0.016, "Cardboard", seg=10)
    # 台面
    zt = 0.8385
    open_carton(a, 0.06, -0.02, zt, 0.34, 0.46, 0.22, rot=6)
    for i, kind in enumerate(("cereal", "jar", "milk", "cookie")):
        with a.at((0.06, -0.02, zt + 0.006), (0, 0, 6)):
            product(a, kind, 0.02 + 0.10 * (i % 2), -0.13 + i * 0.08, 0, rot=a.rnd.uniform(-10, 10))
    for i in range(9):                                         # 填充纸团
        t = i * 2.4
        with a.at((0.06 + 0.10 * math.cos(t), -0.02 + 0.16 * math.sin(t), zt + 0.16), (a.rnd.uniform(0, 90), a.rnd.uniform(0, 90), 0)):
            a.pillow((0, 0, 0), (0.12, 0.11, 0.06), "Wax", wrinkle=0.05, res=8)
    with a.at((0.12, -0.60, zt)):                              # 台秤
        a.box((0, 0, 0.022), (0.32, 0.34, 0.032), "PlasticDark", bevel=0.008)
        for s in (-1, 1):
            for t in (-1, 1):
                a.cyl((s * 0.12, t * 0.13, 0), (s * 0.12, t * 0.13, 0.008), 0.016, "Rubber", seg=12)
        a.box((0, 0, 0.044), (0.31, 0.33, 0.012), "Steel", bevel=0.004)
        a.rod((-0.17, 0.12, 0.02), (-0.17, 0.12, 0.26), 0.010, "Alu", seg=12)
        a.box((-0.17, 0.12, 0.29), (0.035, 0.18, 0.09), "PlasticDark", bevel=0.008, rot=(0, -12, 0))
        a.picture("Screens/clock", (-0.1510, 0.12, 0.296), 0.12, 0.05, tilt=12)
        carton(a, 0.01, 0.0, 0.051, 0.22, 0.26, 0.15, rot=-7)
    with a.at((-0.06, 0.52, zt), (0, 0, -6)):                  # 面单机
        a.box((0, 0, 0.075), (0.24, 0.20, 0.15), "PlasticGrey", bevel=0.018, seg=4)
        a.box((0.112, 0, 0.065), (0.024, 0.15, 0.018), "Black", bevel=0.002, seg=1)
        a.box((-0.02, 0, 0.152), (0.15, 0.17, 0.008), "PlasticDark", bevel=0.003)
        a.sphere((0.10, 0.07, 0.135), 0.005, "LedGreen", seg=8)
        a.picture("Goods/label", (0.168, 0, 0.056), 0.12, 0.10, face="+z", tilt=-14)
        surf(a, lambda u, v: (0.115 + 0.10 * v, (u - 0.5) * 0.125, 0.066 - 0.022 * v * v), 2, 5, "Wax", size=(0.12, 0.1))
    with a.at((0.22, 0.36, zt), (0, 0, 35)):                   # 封箱器
        a.cyl((0, -0.028, 0.055), (0, 0.028, 0.055), 0.052, "PlasticBeige", seg=28)
        a.cyl((0, -0.033, 0.055), (0, 0.033, 0.055), 0.036, "PlasticRed", seg=24)
        a.box((-0.005, 0.034, 0.055), (0.16, 0.006, 0.030), "PlasticRed", bevel=0.002)
        a.cyl((0.075, -0.030, 0.045), (0.075, 0.036, 0.045), 0.014, "PlasticDark", seg=14)
        a.tube([(-0.06, 0, 0.06), (-0.13, 0, 0.045), (-0.15, 0, 0.02)], 0.015, "PlasticRed", seg=12, fillet=0.03)
    # 下层：折扁的箱板+牛皮纸卷
    for k in range(9):
        a.box((-0.02 + a.rnd.uniform(-0.01, 0.01), -0.42 + a.rnd.uniform(-0.01, 0.01), 0.242 + k * 0.0125), (0.56, 0.72, 0.011), "Cardboard", bevel=0.002, seg=1, rot=(0, 0, a.rnd.uniform(-2, 2)), grain="x")
    with a.at((0.0, 0.42, 0.235)):
        a.cyl((0.0, -0.34, 0.10), (0.0, 0.34, 0.10), 0.10, "Cardboard", seg=36, bevel=0.002)
        a.cyl((0.0, -0.345, 0.10), (0.0, 0.345, 0.10), 0.030, "Wax", seg=20)
        surf(a, lambda u, v: (0.10 * math.sin(-v * 0.1) + 0.1 + 0.001 + 0.02 * v * v, (u - 0.5) * 0.66, 0.10 - 0.095 * v), 2, 5, "Cardboard", size=(0.66, 0.2))
        a.cyl((-0.21, -0.30, 0.07), (-0.21, 0.30, 0.07), 0.07, "PlasticWhite", seg=28)
    a.hit(-hd, hd, -hw, hw, 0.78, 0.845)
    a.hit(-hd, hd - 0.03, -hw, hw, 0.17, 0.40)
    a.hit(-hd, -hd + 0.05, -hw, hw, 0.845, 1.35)
    a.hit(-hd, -0.05, -hw, hw, 1.33, 1.56)
    for s in (-1, 1):
        a.hit(-hd, hd - 0.03, s * (hw - 0.03) - 0.02, s * (hw - 0.03) + 0.02, 0.0, 0.78)


@asset("StepLadder", (0.95, 0.62, 1.60))
def step_ladder(a):
    """仓库登高车：从+X上去，四级踏板+平台扶手。"""
    m = "MetalBlue"
    hw = 0.285
    n, rise = 4, 0.215
    for s in (-1, 1):
        y = s * hw
        a.tube([(0.455, y, 0.10), (0.435, y, 0.20), (-0.10, y, 0.90), (-0.155, y, 1.20)], 0.0145, m, seg=14, fillet=0.05)                # 斜梁
        a.tube([(0.36, y, 0.31), (0.30, y, 0.95), (-0.02, y, 1.565), (-0.42, y, 1.565), (-0.42, y, 0.08)], 0.0145, m, seg=14, fillet=0.09)                      # 扶手+后柱
        a.tube([(-0.40, y, 1.20), (-0.02, y, 1.20), (0.15, y, 1.22)], 0.011, m, seg=10)
        a.rod((-0.42, y, 0.135), (0.455, y, 0.135), 0.0145, m, seg=14)
        a.rod((-0.42, y, 0.135), (0.16, y, 0.56), 0.010, m, seg=10)
        a.tube([(-0.05, y, 0.84), (-0.05, y, 1.20)], 0.011, m, seg=10)
        a.cyl((0.452, y, 0.0), (0.452, y, 0.11), 0.019, "Rubber", seg=16, bevel=0.004)
        caster(a, -0.42, y, 0.125, "RubberGrey", "Galvanized", w=0.028)
    for k in range(n):
        z = rise * (k + 1)
        last = k == n - 1
        x1 = 0.40 - k * 0.165
        x0 = x1 - (0.19 if not last else 0.31)
        a.span(x0, x1, -hw + 0.012, hw - 0.012, z - 0.028, z, "MetalGrey", bevel=0.004)
        for i in range(9 if not last else 14):                 # 防滑条
            x = x0 + 0.018 + i * 0.0205
            if x < x1 - 0.015:
                a.span(x, x + 0.008, -hw + 0.03, hw - 0.03, z - 0.0005, z + 0.003, "Galvanized", bevel=0.001, seg=1)
        a.span(x1 - 0.006, x1 + 0.003, -hw + 0.012, hw - 0.012, z - 0.032, z + 0.004, "MetalYellow", bevel=0.002, seg=1)
        for s in (-1, 1):
            a.prism([(x0 + 0.02, z - 0.028), (x1 - 0.02, z - 0.028), ((x0 + x1) / 2 + 0.03, z - 0.10)], 0.005, m, plane="xz", offset=s * (hw - 0.016), bevel=0.001)
    for z in (0.135, 0.55, 1.20, 1.565):
        a.rod((-0.42, -hw, z), (-0.42, hw, z), 0.0125, m, seg=12)
    a.span(-0.424, -0.412, -hw + 0.015, hw - 0.015, 0.865, 0.945, "MetalYellow", bevel=0.002, seg=1)                            # 挡脚板
    a.span(-0.41, -0.395, -hw + 0.012, hw - 0.012, 0.80, 0.862, m, bevel=0.002, seg=1)
    a.span(-0.408, -0.10, -hw + 0.013, hw - 0.013, 0.81, 0.833, m, bevel=0.002, seg=1)
    a.picture("Signs/step", (-0.4075, 0, 1.385), 0.30, 0.15, thick=0.004)
    for s in (-1, 1):
        a.box((-0.414, s * 0.13, 1.385), (0.006, 0.02, 0.36), "Galvanized", bevel=0.001, seg=1)
    a.hit(-0.44, 0.46, -0.30, 0.30, 0.0, 0.22)
    a.hit(-0.44, 0.24, -0.30, 0.30, 0.22, 0.43)
    a.hit(-0.44, 0.08, -0.30, 0.30, 0.43, 0.65)
    a.hit(-0.44, -0.09, -0.30, 0.30, 0.65, 0.87)
    for s in (-1, 1):
        a.hit(-0.43, 0.05, s * hw - 0.018, s * hw + 0.018, 0.87, 1.58)


@asset("CageTrolley", (0.75, 0.85, 1.65))
def cage_trolley(a):
    """物流笼车：三面网、前面两道拦带，装包裹。"""
    hx, hy = 0.355, 0.405
    m = "Galvanized"
    for sx in (-1, 1):
        for s in (-1, 1):
            caster(a, sx * (hx - 0.05), s * (hy - 0.05), 0.15, "PlasticBlue", m, rot=a.rnd.uniform(-60, 60) if sx > 0 else 0, w=0.032)
            a.tube([(sx * hx, s * hy, 0.16), (sx * hx, s * hy, 1.62)], 0.0145, m, seg=12)
            a.sphere((sx * hx, s * hy, 1.631), 0.019, "PlasticBlue", seg=12)
    a.tube([(-hx, -hy, 0.175), (hx, -hy, 0.175), (hx, hy, 0.175), (-hx, hy, 0.175)], None, m, closed=True, flat=(0.030, 0.040))
    a.span(-hx + 0.01, hx - 0.01, -hy + 0.01, hy - 0.01, 0.185, 0.200, "PlasticBlue", bevel=0.004)
    for s in (-1, 1):                                          # 两侧网
        for z in (0.45, 0.80, 1.15, 1.50, 1.61):
            a.rod((-hx, s * hy, z), (hx, s * hy, z), 0.009, m, seg=8)
        for k in range(9):
            x = -hx + 2 * hx * (k + 1) / 10
            wire(a, [(x, s * hy, 0.19), (x, s * hy, 1.61)], 0.0032, m, seg=5)
        for k in range(12):
            wire(a, [(-hx, s * hy + 0.004 * s, 0.25 + k * 0.11), (hx, s * hy + 0.004 * s, 0.25 + k * 0.11)], 0.0028, m, seg=5)
    for z in (0.45, 0.80, 1.15, 1.50, 1.61):                   # 背网
        a.rod((-hx, -hy, z), (-hx, hy, z), 0.009, m, seg=8)
    for k in range(11):
        y = -hy + 2 * hy * (k + 1) / 12
        wire(a, [(-hx, y, 0.19), (-hx, y, 1.61)], 0.0032, m, seg=5)
    a.box((-hx - 0.012, 0, 1.30), (0.006, 0.30, 0.20), "PlasticWhite", bevel=0.003)
    a.picture("Goods/label", (-hx - 0.0156, 0, 1.30), 0.27, 0.175, face="-x")
    for z, c in ((0.62, "CottonNavy"), (1.06, "CottonNavy")):  # 拦带
        a.tube([(hx + 0.006, -hy, z), (hx + 0.012, -0.10, z - 0.012), (hx + 0.012, 0.12, z - 0.012), (hx + 0.006, hy, z)], None, c, flat=(0.040, 0.003))
        a.box((hx + 0.014, 0.10, z - 0.012), (0.012, 0.055, 0.050), "PlasticBlack", bevel=0.004)
    z = 0.2005                                                 # 包裹
    carton(a, -0.17, -0.19, z, 0.33, 0.40, 0.32, rot=1)
    carton(a, 0.17, -0.18, z, 0.30, 0.42, 0.26, rot=-2)
    carton(a, 0.0, 0.215, z, 0.62, 0.34, 0.24, rot=1.5)
    carton(a, 0.02, 0.20, z + 0.242, 0.48, 0.36, 0.30, rot=-3, mat="Wax")
    carton(a, 0.16, -0.17, z + 0.262, 0.31, 0.38, 0.22, rot=3)
    carton(a, -0.17, -0.20, z + 0.322, 0.30, 0.34, 0.26, rot=-3)
    tote(a, 0.02, 0.195, z + 0.544, 0.40, 0.36, 0.22, "PlasticGrey", rot=3)
    carton(a, 0.14, -0.18, z + 0.484, 0.28, 0.36, 0.28, rot=-5)
    carton(a, -0.18, -0.18, z + 0.584, 0.26, 0.34, 0.20, rot=4)
    carton(a, 0.05, 0.20, z + 0.766, 0.34, 0.26, 0.17, rot=-12)
    with a.at((0.10, -0.17, z + 0.79), (0, 0, 14)):            # 快递袋
        a.pillow((0, 0, 0.035), (0.30, 0.36, 0.10), "PlasticGrey", wrinkle=0.02, res=14)
        a.picture("Goods/label", (0.0, 0.0, 0.093), 0.15, 0.10, face="+z")
    a.hit(-0.37, 0.37, -0.42, 0.42, 0.0, 1.22)
    a.hit(-0.37, -0.33, -0.42, 0.42, 1.22, 1.64)
    for s in (-1, 1):
        a.hit(-0.37, 0.37, s * 0.405 - 0.018, s * 0.405 + 0.018, 1.22, 1.64)
