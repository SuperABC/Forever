# 商业家具：收银、货架、理发/美容/按摩、照相馆、手机店、书店、服装店。占地尺寸由布局代码写死，用dims锁住。
# 坐标约定见flib.py：+X正面(朝顾客/朝过道)、-X靠墙、原点底面中心。前半段是通用小件(餐饮家族fam_food也用)。
import math

import bmesh
from mathutils import Matrix, Vector, noise

from fam_home import book_stack, bowl, ellipse_loft, laptop, mug, rounded, row_of_books, vase
from flib import PRINTS, asset, rounded_rect


# ------------------------------------------------------------------ 自由曲面工具
def smooth_keys(keys, n):
    """关键截面参数之间Catmull-Rom插值，取n+1个。"""
    out, m = [], len(keys) - 1
    for i in range(n + 1):
        t = i / n * m
        k = min(int(t), m - 1)
        f = t - k
        q = [keys[max(k - 1, 0)], keys[k], keys[k + 1], keys[min(k + 2, m)]]
        out.append(tuple(0.5 * (2 * b + (c - p) * f + (2 * p - 5 * b + 4 * c - d) * f * f + (3 * b - p - 3 * c + d) * f ** 3) for p, b, c, d in zip(*q)))
    return out


def ering(cx, cy, z, rx, ry, seg=28, p=2.0):
    """水平的超椭圆截面，p>2越方。"""
    out = []
    for k in range(seg):
        t = 2 * math.pi * k / seg
        c, s = math.cos(t), math.sin(t)
        out.append(Vector((cx + rx * math.copysign(abs(c) ** (2 / p), c), cy + ry * math.copysign(abs(s) ** (2 / p), s), z)))
    return out


def loft(a, rows, mat, cap0=True, cap1=True, smooth=50.0):
    """一串点数相同的闭合截面放样，两端封口。U绕截面、V沿长度，单位米。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    V = [[bm.verts.new(p) for p in r] for r in rows]
    n = len(rows[0])
    per = max(sum((Vector(r[k]) - Vector(r[k - 1])).length for k in range(n)) for r in rows)
    L = [0.0]
    for p, q in zip(rows, rows[1:]):
        L.append(L[-1] + sum((Vector(p[k]) - Vector(q[k])).length for k in range(n)) / n)
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    for i in range(len(rows) - 1):
        for k in range(n):
            j = (k + 1) % n
            f = bm.faces.new([V[i][k], V[i][j], V[i + 1][j], V[i + 1][k]])
            for l, (p, q) in zip(f.loops, ((k, i), (k + 1, i), (k + 1, i + 1), (k, i + 1))):
                l[uv].uv = (p / n * per + ou, L[q] + ov)
    for on, r in ((cap0, V[0]), (cap1, V[-1])):
        if not on:
            continue
        c = bm.verts.new(sum((v.co for v in r), Vector()) / n)
        for k in range(n):
            f = bm.faces.new([c, r[k], r[(k + 1) % n]])
            for l in f.loops:
                l[uv].uv = (l.vert.co.x + l.vert.co.z + ou, l.vert.co.y + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:                                         # 接近水平的面按平面铺，免得纹理绕着圈放射
        if abs(f.normal.z) > 0.85:
            for l in f.loops:
                l[uv].uv = (l.vert.co.y + ou, l.vert.co.x + ov)
    a.merge(bm, mat, smooth)


def sheet(a, fn, nu, nv, mat, thick=0.003, smooth=180.0):
    """参数曲面fn(u,v)->(x,y,z)加厚成薄片(布帘、背景纸、毛巾)。"""
    P = [[Vector(fn(i / nu, j / nv)) for i in range(nu + 1)] for j in range(nv + 1)]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")

    def normal(i, j):
        du = P[j][min(i + 1, nu)] - P[j][max(i - 1, 0)]
        dv = P[min(j + 1, nv)][i] - P[max(j - 1, 0)][i]
        n = du.cross(dv)
        return n.normalized() if n.length > 1e-12 else Vector((0, 0, 1))
    U, W = [0.0], [0.0]
    for i in range(nu):
        U.append(U[-1] + sum((P[j][i + 1] - P[j][i]).length for j in range(nv + 1)) / (nv + 1))
    for j in range(nv):
        W.append(W[-1] + sum((P[j + 1][i] - P[j][i]).length for i in range(nu + 1)) / (nu + 1))
    G = [[[bm.verts.new(P[j][i] + normal(i, j) * thick * s) for i in range(nu + 1)] for j in range(nv + 1)] for s in (0.5, -0.5)]
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)

    def face(vs, idx):
        f = bm.faces.new(vs)
        for l, (i, j) in zip(f.loops, idx):
            l[uv].uv = (U[i] + ou, W[j] + ov)
    for s in (0, 1):
        for j in range(nv):
            for i in range(nu):
                q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                q = q[::-1] if s else q
                face([G[s][y][x] for x, y in q], q)
    rim = [(i, 0) for i in range(nu)] + [(nu, j) for j in range(nv)] + [(i, nv) for i in range(nu, 0, -1)] + [(0, j) for j in range(nv, 0, -1)]
    for (x0, y0), (x1, y1) in zip(rim, rim[1:] + rim[:1]):
        face([G[0][y1][x1], G[0][y0][x0], G[1][y0][x0], G[1][y1][x1]], [(x1, y1), (x0, y0), (x0, y0), (x1, y1)])
    bm.normal_update()
    a.merge(bm, mat, smooth)


def wob(x, y, z=0.0, s=1.0):
    return noise.noise(Vector((x * s + 13.1, y * s + 4.7, z * s)))


# ------------------------------------------------------------------ 商品小件
def bag(a, tile, x, y, z, w, h, d, rot=0.0):
    """鼓起来的包装袋(薯片/大米)，正面朝+X。"""
    atlas, u0, v0, u1, v1 = PRINTS[tile]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    nu, nv = 8, 12
    g = {}
    for s in (1, -1):
        for j in range(nv + 1):
            for i in range(nu + 1):
                if s < 0 and (i in (0, nu) or j in (0, nv)):
                    g[s, i, j] = g[1, i, j]
                    continue
                p, q = math.sin(math.pi * (i / nu - 0.5)), math.sin(math.pi * (j / nv - 0.5))
                b = math.sqrt(max(0.0, (1 - p * p) * (1 - q ** 4)))
                g[s, i, j] = bm.verts.new((s * b * d / 2 + 0.004 * b * wob(p * 3, q * 3, z + y * 9), p * w / 2 * (1 - 0.05 * (1 - q * q)), (q + 1) / 2 * h))
    for s in (1, -1):
        for j in range(nv):
            for i in range(nu):
                q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                q = q if s > 0 else q[::-1]
                f = bm.faces.new([g[s, p, r] for p, r in q])
                for l, (p, r) in zip(f.loops, q):
                    t = 0.5 + 0.5 * math.sin(math.pi * (p / nu - 0.5)) * s
                    l[uv].uv = (u0 + (u1 - u0) * t, v1 + (v0 - v1) * (0.5 + 0.5 * math.sin(math.pi * (r / nv - 0.5))))
    bm.normal_update()
    a.merge(bm, "Print" + atlas, 100.0, Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(rot), 4, "Z"))


def tin(a, tile, x, y, z, r=0.033, h=0.118):
    """易拉罐/罐头。"""
    a.can(tile, (x, y, z + 0.005), r, h - 0.010)
    a.lathe([(0, 0.003), (r * 0.8, 0.003), (r * 0.86, 0), (r, 0.005)], "Alu", seg=14, center=(x, y, z), rings=False)
    a.lathe([(r, h - 0.005), (r * 0.9, h), (r * 0.84, h), (r * 0.82, h - 0.004), (0, h - 0.004)], "Alu", seg=14, center=(x, y, z), rings=False)


BOTTLE = {
    "round": ([(0, 0), (.92, 0), (1, .03), (1, .70), (.86, .78), (.40, .85), (.40, .88), (0, .88)], (.44, .86, 1.0), (.12, .62)),
    "slim": ([(0, 0), (.94, 0), (1, .02), (1, .58), (.90, .68), (.42, .84), (.38, .94), (0, .94)], (.43, .92, 1.0), (.16, .50)),        # 酒/酱油
    "pet": ([(0, 0), (.80, 0), (1, .04), (1, .30), (.93, .34), (.93, .38), (1, .42), (1, .66), (.80, .78), (.40, .90), (.40, .94), (0, .94)], (.46, .92, 1.0), (.42, .64)),
    "jar": ([(0, 0), (.95, 0), (1, .05), (1, .62), (.96, .66), (0, .66)], (1.03, .64, 1.0), None),
    "square": ([(0, 0), (.95, 0), (1, .02), (1, .72), (.95, .76), (.30, .77), (.30, .82), (0, .82)], (.42, .80, 1.0), None),
}


def bottle(a, x, y, z, kind="round", mat="GlossWhite", cap="PlasticWhite", r=0.03, h=0.2, tile=None, seg=14):
    """瓶子。tile=瓶身贴的包装图。kind另有 pump(按压头) / spray(扳机喷头)。"""
    prof, (cr, c0, c1), lab = BOTTLE["round" if kind in ("pump", "spray") else kind]
    hb = h if kind not in ("pump", "spray") else h * 0.86
    a.lathe([(p * r, q * hb) for p, q in prof], mat, seg=seg, center=(x, y, z), smooth=50, rings=False)
    if kind == "pump":
        a.rod((x, y, z + hb * 0.86), (x, y, z + h * 0.97), r * 0.14, cap, seg=8)
        a.cyl((x, y, z + hb * 0.86), (x, y, z + hb * 0.96), r * 0.46, cap, seg=12)
        a.tube([(x - r * 0.35, y, z + h * 0.975), (x + r * 0.95, y, z + h * 0.975), (x + r * 1.05, y, z + h * 0.94)], None, cap, flat=(r * 0.42, r * 0.28))
    elif kind == "spray":
        a.cyl((x, y, z + hb * 0.86), (x, y, z + hb * 0.97), r * 0.5, cap, seg=12)
        a.box((x + r * 0.35, y, z + h * 0.94), (r * 2.0, r * 0.62, h * 0.09), cap, bevel=0.003)
        a.box((x + r * 0.95, y, z + h * 0.85), (r * 0.22, r * 0.42, h * 0.14), "PlasticRed", bevel=0.002, rot=(0, -18, 0))
        a.cyl((x + r * 1.3, y, z + h * 0.95), (x + r * 1.6, y, z + h * 0.95), r * 0.2, "PlasticRed", seg=8)
    else:
        a.cyl((x, y, z + c0 * h), (x, y, z + c1 * h), cr * r, cap, seg=seg, bevel=0.0015)
    if tile and lab:
        a.can(tile, (x, y, z + lab[0] * hb), r + 0.0006, (lab[1] - lab[0]) * hb, seg=seg)


def goods(a, x, y0, y1, z, hmax, depth, menu, gap=0.12):
    """一层货：从y0到y1摆满，商品正面在x、往后码depth。menu=[(种类, 图号, 宽, 高, 深), ...]，每种连着摆2~3列。"""
    y, i = y0 + 0.004, a.rnd.randrange(len(menu))
    while True:
        kind, tile, w, h, d = menu[i % len(menu)]
        i += 1
        h = min(h, hmax)
        n = a.rnd.choice((1, 2, 2, 3)) if w > 0.09 else a.rnd.choice((2, 3, 3))
        if y + w > y1:
            return
        for _ in range(n):
            if y + w > y1:
                break
            back = max(1, min(3, int(depth / (d + 0.004))))
            front = 0 if a.rnd.random() > gap else 1           # 偶尔最前一个被买走了
            t = "Goods/pack%d" % tile
            for k in range(front, back):
                cx, cy, r = x - d / 2 - k * (d + 0.004) - a.rnd.uniform(0, 0.008), y + w / 2 + a.rnd.uniform(-0.002, 0.002), a.rnd.uniform(-5, 5)
                if kind == "box":
                    a.package(t, (cx, cy, z + h / 2), (d, w - 0.004, h), r)
                elif kind == "bag":
                    bag(a, t, cx, cy, z, w - 0.002, h, d, r)
                elif kind == "tin":
                    tin(a, t, cx, cy, z, w / 2 - 0.002, h)
                else:
                    m = {"round": "GlossWhite", "pet": "GlassBlue", "slim": "GlossBlack", "jar": "GlossCream"}[kind]
                    c = {"round": "PlasticBlue", "pet": "PlasticBlue", "slim": "PlasticRed", "jar": "Brass"}[kind]
                    bottle(a, cx, cy, z, kind, m, c, w / 2 - 0.002, h, t)
            y += w + 0.003
        y += 0.006


SNACKS = [("bag", 5, 0.15, 0.23, 0.07), ("box", 4, 0.11, 0.20, 0.06), ("bag", 13, 0.13, 0.20, 0.06), ("box", 14, 0.085, 0.15, 0.04), ("bag", 22, 0.12, 0.18, 0.05), ("box", 15, 0.12, 0.16, 0.06)]
GROCERY = [("box", 2, 0.13, 0.25, 0.06), ("box", 8, 0.12, 0.17, 0.09), ("tin", 18, 0.076, 0.11, 0.076), ("box", 6, 0.09, 0.17, 0.07), ("tin", 7, 0.10, 0.15, 0.10), ("bag", 8, 0.14, 0.19, 0.05)]
DRINKS = [("pet", 10, 0.068, 0.23, 0.068), ("box", 1, 0.075, 0.21, 0.075), ("tin", 16, 0.068, 0.12, 0.068), ("box", 0, 0.085, 0.23, 0.07), ("pet", 6, 0.068, 0.22, 0.068), ("box", 9, 0.065, 0.14, 0.05)]
HEAVY = [("bag", 12, 0.22, 0.31, 0.11), ("slim", 13, 0.07, 0.28, 0.07), ("round", 19, 0.10, 0.29, 0.10), ("bag", 20, 0.19, 0.27, 0.10), ("bag", 21, 0.20, 0.30, 0.11)]
CLEAN = [("box", 3, 0.16, 0.25, 0.08), ("round", 23, 0.078, 0.24, 0.06), ("box", 11, 0.13, 0.10, 0.11), ("round", 3, 0.095, 0.27, 0.07), ("box", 17, 0.05, 0.19, 0.04), ("bag", 3, 0.17, 0.25, 0.09)]


def price_strip(a, x, y0, y1, z, h=0.036, back="PlasticWhite", tilt=8):
    """层板前沿的价签条。"""
    n = max(1, round((y1 - y0) / (h * 4.1)))
    w = (y1 - y0) / n
    for i in range(n):
        a.picture("Goods/price%d" % a.rnd.randrange(4), (x, y0 + (i + 0.5) * w, z), w, h * 0.94, tilt=tilt)
    with a.at((x - 0.0030, (y0 + y1) / 2, z), (0, -tilt, 0)):
        a.box((0, 0, 0), (0.004, y1 - y0 + 0.004, h), back, bevel=0.001, seg=1)


def deck(a, x0, x1, y0, y1, z, mat="MetalCream", strip=True):
    """钣金层板：z=上表面。前沿翻边挂价签条，底下两根托臂。"""
    a.span(x0, x1 - 0.010, y0, y1, z - 0.022, z, mat, bevel=0.002)
    a.span(x1 - 0.012, x1 - 0.005, y0, y1, z - 0.038, z + 0.004, mat, bevel=0.0015)
    if strip:
        price_strip(a, x1, y0 + 0.004, y1 - 0.004, z - 0.017)
    for y in (y0 + 0.012, y1 - 0.012):
        a.prism([(x0, z - 0.022), (x1 - 0.05, z - 0.022), (x1 - 0.05, z - 0.032), (x0, z - 0.072)], 0.004, mat, plane="xz", offset=y, bevel=0.0008, seg=1)


def upright(a, x, y, h, mat="MetalGrey", z0=0.0, sides=(1,)):
    """货架立柱，每面两列挂孔；sides=(1,-1)前后都有。"""
    a.box((x, y, (z0 + h) / 2), (0.040, 0.030, h - z0), mat, bevel=0.002)
    for k in range(int((h - z0 - 0.2) / 0.05)):
        for s in (-1, 1):
            for f in sides:
                a.box((x + f * 0.0202, y + s * 0.006, z0 + 0.14 + k * 0.05), (0.001, 0.004, 0.024), "Black", bevel=0)


def basket(a, x, y, z, d, w, h, mat="Wicker"):
    """敞口编筐。"""
    rows = [[Vector((x + p * k, y + q * k2, z + zz)) for p, q in rounded(1, 1, 0.16)] for k, k2, zz in ((d * 0.84, w * 0.88, 0), (d, w, h), (d + 0.008, w + 0.008, h + 0.006), (d - 0.004, w - 0.004, h + 0.008), (d - 0.016, w - 0.016, h), (d * 0.82, w * 0.86, 0.012))]
    loft(a, rows, mat, smooth=40)


def eyeglasses(a, x, y, z, rot=0.0, mat="GlossBlack", lens="GlassDark"):
    """一副眼镜，镜片朝+X。"""
    with a.at((x, y, z), (0, 0, rot)):
        for s in (-1, 1):
            ring = [(0.004 * abs(p) / 0.024, s * 0.034 + p, 0.023 + q) for p, q in rounded(0.050, 0.040, 0.016)[::2]]
            a.tube(ring, 0.0020, mat, seg=6, closed=True)
            a.prism([(p[1], p[2]) for p in ring], 0.0012, lens, plane="yz", offset=0.002, bevel=0)
            a.tube([(0.003, s * 0.060, 0.030), (-0.010, s * 0.066, 0.030), (-0.105, s * 0.064, 0.030), (-0.138, s * 0.060, 0.008)], 0.0018, mat, seg=6, fillet=0.02)
        a.tube([(0.001, -0.011, 0.028), (0.004, 0, 0.031), (0.001, 0.011, 0.028)], 0.0020, mat, seg=6, fillet=0.01)


def watch(a, x, y, z, rot=0.0, strap="LeatherBrown", case="Chrome", pad="VelvetGrey"):
    """套在小软枕上的手表，表盘朝+X斜上。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.prism([(-0.030, 0), (0.030, 0), (0.006, 0.048), (-0.030, 0.052)], 0.052, pad, plane="xz", bevel=0.006)
        with a.at((0.022, 0, 0.032), (0, 62, 0)):
            a.tube([(0.026, 0, 0.003), (0.037, 0, -0.012), (0.030, 0, -0.040), (-0.030, 0, -0.040), (-0.037, 0, -0.012), (-0.026, 0, 0.003)], None, strap, flat=(0.018, 0.0028), fillet=0.012)
            a.lathe([(0, 0), (0.018, 0), (0.0205, 0.003), (0.0205, 0.006), (0.0185, 0.0095), (0.0172, 0.0095), (0.0170, 0.008)], case, seg=24)
            with a.at((0, 0, 0.0083), (0, 0, 180)):
                a.picture("Signs/clock", (0, 0, 0), 0.026, 0.026, face="+z")
            a.lathe([(0.0172, 0.0084), (0.0116, 0.0087)], "GlossBlack" if strap != "LeatherBrown" else "GlossWhite", seg=24)
            a.cyl((0, 0.0200, 0.005), (0, 0.0235, 0.005), 0.0022, case, seg=8)


def ring_box(a, x, y, z, rot=0.0, mat="LeatherRed"):
    """打开的戒指盒。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.013), (0.052, 0.052, 0.026), mat, bevel=0.005)
        a.box((0, 0, 0.0262), (0.044, 0.044, 0.004), "FlowerWhite", bevel=0.001)
        with a.at((-0.026, 0, 0.028), (0, -20, 0)):
            a.box((0, 0, 0.024), (0.014, 0.052, 0.050), mat, bevel=0.004)
            a.box((0.0072, 0, 0.024), (0.001, 0.042, 0.040), "FlowerWhite", bevel=0)
        a.tube([(0, 0.0085 * math.cos(t * math.pi / 8), 0.036 + 0.0085 * math.sin(t * math.pi / 8)) for t in range(16)], 0.0012, "Gold", seg=6, closed=True)
        a.lathe([(0, 0), (0.0032, 0.003), (0.002, 0.005), (0, 0.005)], "GlassBlue", seg=8, center=(0, 0, 0.0445))


def necklace(a, x, y, z, h=0.16, cloth="VelvetNavy", mat="Gold"):
    """颈模+项链，朝+X。"""
    rows = [ering(x + cx, y, z + zz * h, rx, ry, 20) for cx, rx, ry, zz in smooth_keys([(0, 0.035, 0.052, 0.0), (0, 0.034, 0.055, 0.25), (-0.004, 0.026, 0.050, 0.50), (-0.010, 0.016, 0.022, 0.70), (-0.012, 0.014, 0.018, 1.0)], 12)]
    loft(a, rows, cloth)
    a.tube([(x - 0.026, y, z + h * 0.80), (x - 0.008, y + 0.021, z + h * 0.74), (x + 0.018, y + 0.034, z + h * 0.48), (x + 0.036, y, z + h * 0.24), (x + 0.018, y - 0.034, z + h * 0.48), (x - 0.008, y - 0.021, z + h * 0.74)], 0.0014, mat, seg=6, closed=True, fillet=0.02)
    a.sphere((x + 0.037, y, z + h * 0.20), 0.0055, "GlassBlue", seg=10, scale=(0.6, 1, 1.4))


def bar_frame(a, mat, y, x0, x1, z0, z1, w, t, bevel=0.003):
    """XZ平面里的口字架(外尺寸)，料宽w(沿Y)厚t。flib的flat扫掠在直角处会变粗，直角框用这个。"""
    for z in (z0 + t / 2, z1 - t / 2):
        a.box(((x0 + x1) / 2, y, z), (x1 - x0, w, t), mat, bevel=bevel)
    for x in (x0 + t / 2, x1 - t / 2):
        a.box((x, y, (z0 + z1) / 2), (t, w, z1 - z0 - 2 * t + 0.001), mat, bevel=bevel)


def casters(a, dx, dy, z=0.07, r=0.030, mat="MetalGrey"):
    """四个万向轮，顶在高z处接架子。"""
    for sx in (-1, 1):
        for s in (-1, 1):
            x, y = sx * dx, s * dy
            a.cyl((x - 0.006, y - 0.010, r), (x - 0.006, y + 0.010, r), r, "Rubber", seg=18, bevel=0.004)
            a.cyl((x - 0.006, y - 0.0115, r), (x - 0.006, y + 0.0115, r), r * 0.5, "PlasticGrey", seg=14)
            for k in (-1, 1):
                a.prism([(x - 0.016, r * 0.8), (x + 0.004, r * 0.8), (x + 0.014, z - 0.012), (x - 0.014, z - 0.012)], 0.003, mat, plane="xz", offset=y + k * 0.015, bevel=0.0006, seg=1)
            a.cyl((x, y, z - 0.013), (x, y, z), 0.019, mat, seg=16)


def towel_roll(a, x, y, z, r=0.04, length=0.26, mat="CottonWhite", axis="y"):
    """卷起来的毛巾，端面露出一圈圈。"""
    with a.at((x, y, z + r), (90, 0, 0) if axis == "y" else (0, 90, 0)):
        a.lathe([(0, -length / 2 + 0.006), (r * 0.3, -length / 2 + 0.003), (r * 0.34, -length / 2 + 0.010), (r * 0.6, -length / 2), (r * 0.65, -length / 2 + 0.008), (r * 0.94, -length / 2 + 0.002), (r, -length / 2 + 0.010),
                 (r * 1.01, 0), (r, length / 2 - 0.010), (r * 0.94, length / 2 - 0.002), (r * 0.65, length / 2 - 0.008), (r * 0.6, length / 2), (r * 0.34, length / 2 - 0.010), (r * 0.3, length / 2 - 0.003), (0, length / 2 - 0.006)], mat, seg=24, smooth=60)
        a.tube([(r * 1.0, 0.004, -length / 2 + 0.008), (r * 1.0, 0.004, length / 2 - 0.008)], 0.004, mat, seg=6)


def towel_stack(a, x, y, z, n=3, d=0.20, w=0.30, t=0.035, mats=("CottonWhite", "CottonSage")):
    """叠好的毛巾，折边朝+X。"""
    for i in range(n):
        m = mats[i % len(mats)]
        with a.at((x + a.rnd.uniform(-0.006, 0.006), y + a.rnd.uniform(-0.006, 0.006), z + i * t), (0, 0, a.rnd.uniform(-2, 2))):
            for k in range(2):
                a.cushion((0, 0, t * (0.25 + 0.5 * k)), (d, w, t * 0.52), m, puff=0.002, round_=0.008, wrinkle=0.0015, res=0.05)
            a.cyl((d / 2 - 0.010, -w / 2 + 0.004, t / 2), (d / 2 - 0.010, w / 2 - 0.004, t / 2), t * 0.49, m, seg=14, bevel=0.004)


# ------------------------------------------------------------------ 收银台、货架
@asset("CashierCounter", (0.65, 1.60, None))
def cashier_counter(a):
    """顾客侧+X高台面，收银员侧-X低台面+抽屉。"""
    a.span(-0.27, 0.23, -0.77, 0.77, 0.0, 0.08, "LacCharcoal", bevel=0.002)
    for s in (-1, 1):                                          # 侧板
        a.span(-0.30, 0.275, s * 0.787 - 0.013, s * 0.787 + 0.013, 0.08, 0.80, "Oak", bevel=0.002, grain="z")
        a.span(0.06, 0.275, s * 0.787 - 0.013, s * 0.787 + 0.013, 0.80, 1.00, "Oak", bevel=0.002, grain="z")
    a.span(0.245, 0.262, -0.774, 0.774, 0.08, 1.00, "LacCharcoal", bevel=0.001)
    n = 38                                                     # 正面竖格栅，上下夹实板
    for i in range(n):
        y = -0.755 + 1.51 * i / (n - 1)
        a.span(0.260, 0.282, y - 0.011, y + 0.011, 0.20, 0.90, "Oak", bevel=0.002, grain="z")
    a.span(0.260, 0.290, -0.774, 0.774, 0.085, 0.20, "LacCream", bevel=0.003)
    a.span(0.260, 0.290, -0.774, 0.774, 0.90, 0.975, "LacCream", bevel=0.003)
    a.span(0.262, 0.286, -0.76, 0.76, 0.978, 0.990, "LightPanel", bevel=0.002)
    a.span(0.04, 0.325, -0.80, 0.80, 1.00, 1.03, "Quartz", bevel=0.004)                      # 顾客台面
    a.span(0.04, 0.06, -0.774, 0.774, 0.83, 1.00, "LacCream", bevel=0.001)
    a.span(-0.325, 0.06, -0.80, 0.80, 0.80, 0.83, "Oak", bevel=0.004, grain="y")                   # 工作台面
    with a.at((0, 0, 0), (0, 0, 180)):                          # 收银员侧：两组抽屉+中间开格
        a.span(-0.24, 0.27, -0.774, -0.26, 0.08, 0.80, "LacGrey", bevel=0.002)
        a.span(-0.24, 0.27, 0.26, 0.774, 0.08, 0.80, "LacGrey", bevel=0.002)
        for y0, y1 in ((-0.774, -0.26), (0.26, 0.774)):
            a.door(0.2705, y0, y1, 0.60, 0.795, "LacCream", handle="lip", hmat="Steel")
            a.door(0.2705, y0, y1, 0.345, 0.598, "LacCream", handle="lip", hmat="Steel")
            a.door(0.2705, y0, y1, 0.085, 0.343, "LacCream", handle="lip", hmat="Steel")
        a.span(-0.24, 0.26, -0.26, 0.26, 0.40, 0.418, "Oak", bevel=0.002)
        for i in range(3):                                     # 开格里的购物袋和纸卷
            a.box((0.04 + i * 0.05, -0.08, 0.54), (0.035, 0.26, 0.24), "Cardboard", bevel=0.004, rot=(0, 4 * i - 6, 0))
        for i in range(3):
            a.cyl((0.16, 0.12 + i * 0.045, 0.45), (0.16, 0.16 + i * 0.045, 0.45), 0.032, "LinenWhite", seg=20)
    # 收银机：底座钱箱、斜屏(朝收银员)、客显(朝顾客)
    a.box((-0.14, 0.10, 0.880), (0.34, 0.40, 0.095), "PlasticDark", bevel=0.006)
    a.box((-0.3115, 0.10, 0.882), (0.006, 0.38, 0.072), "PlasticBlack", bevel=0.002)
    a.cyl((-0.3145, 0.10, 0.892), (-0.3185, 0.10, 0.892), 0.010, "Chrome", seg=16)
    a.cyl((-0.10, 0.10, 0.927), (-0.10, 0.10, 0.938), 0.085, "PlasticBlack", seg=32, bevel=0.004)
    a.box((-0.10, 0.10, 1.01), (0.045, 0.07, 0.17), "PlasticBlack", bevel=0.008)
    with a.at((-0.14, 0.10, 1.115), (0, 0, 180)):
        with a.at((0, 0, 0), (0, -22, 0)):
            a.box((0, 0, 0), (0.028, 0.36, 0.245), "PlasticBlack", bevel=0.006)
            a.picture("Screens/desk1", (0.0146, 0, 0.004), 0.335, 0.20)
    a.box((-0.07, 0.10, 1.165), (0.018, 0.21, 0.095), "PlasticBlack", bevel=0.004)
    a.picture("Screens/desk2", (-0.0605, 0.10, 1.165), 0.19, 0.078)
    a.box((-0.20, -0.21, 0.838), (0.13, 0.17, 0.014), "PlasticBlack", bevel=0.003)            # 键盘(朝收银员)
    with a.at((-0.20, -0.21, 0.8458), (0, 0, 180)):
        a.picture("Signs/keyboard", (0, 0, 0), 0.16, 0.11, face="+z")
    with a.at((-0.12, 0.47, 0.83), (0, 0, 176)):                # 小票打印机
        a.box((0, 0, 0.065), (0.19, 0.145, 0.13), "PlasticDark", bevel=0.012, seg=3)
        a.box((0.02, 0, 0.1312), (0.10, 0.12, 0.004), "PlasticBlack", bevel=0.002)
        sheet(a, lambda u, v: (0.078 + 0.05 * v ** 2, (u - 0.5) * 0.078, 0.128 + 0.075 * math.sin(v * 1.9)), 3, 8, "LinenWhite", 0.0008)
        a.sphere((0.096, 0.05, 0.09), 0.003, "LedGreen", seg=8)
    a.cyl((-0.12, -0.46, 0.83), (-0.12, -0.46, 0.84), 0.045, "PlasticBlack", seg=24)           # 扫码枪
    a.tube([(-0.12, -0.46, 0.84), (-0.12, -0.46, 0.95)], 0.010, "PlasticBlack", seg=10)
    a.box((-0.11, -0.46, 0.975), (0.11, 0.065, 0.055), "PlasticDark", bevel=0.014, seg=3, rot=(0, -8, 0))
    a.box((-0.053, -0.46, 0.967), (0.004, 0.052, 0.034), "LedRed", bevel=0.002, rot=(0, -8, 0))
    a.box((-0.145, -0.46, 0.915), (0.032, 0.036, 0.10), "PlasticBlack", bevel=0.008, rot=(0, 14, 0))
    # 刷卡机(朝顾客)
    with a.at((0.20, -0.06, 1.03)):
        a.box((0, 0, 0.012), (0.10, 0.09, 0.024), "PlasticDark", bevel=0.006)
        with a.at((0.0, 0, 0.055), (0, 28, 0)):
            a.box((0, 0, 0), (0.17, 0.082, 0.028), "PlasticBlack", bevel=0.008, seg=3)
            a.picture("Screens/phone0", (-0.035, 0, 0.0146), 0.064, 0.070, face="+z")
            for r in range(4):
                for c in range(3):
                    a.box((0.018 + r * 0.015, (c - 1) * 0.021, 0.0152), (0.010, 0.016, 0.003), "PlasticGreen" if (r, c) == (3, 2) else "PlasticRed" if (r, c) == (3, 0) else "PlasticGrey", bevel=0.001, seg=1)
    # 顾客侧小货架：两层糖果架
    with a.at((0.195, -0.52, 1.0305)):
        for s in (-1, 1):
            a.prism([(-0.10, 0), (0.10, 0), (0.10, 0.05), (-0.02, 0.23), (-0.10, 0.23)], 0.004, "Glass", plane="xz", offset=s * 0.21, bevel=0.001)
        a.span(-0.10, 0.10, -0.208, 0.208, 0.0, 0.005, "Glass", bevel=0.001)
        for x, z in ((0.055, 0.006), (-0.005, 0.060), (-0.06, 0.12)):
            a.span(x - 0.03, x + 0.045, -0.208, 0.208, z, z + 0.004, "Glass", bevel=0.001)
            a.span(x + 0.042, x + 0.045, -0.208, 0.208, z, z + 0.028, "Glass", bevel=0.001)
            for i in range(7):
                t = [22, 14, 15, 5, 17, 4, 22, 14][i if z < 0.1 else i + 1]
                a.package("Goods/pack%d" % t, (x + 0.012, -0.178 + i * 0.059, z + 0.05), (0.022, 0.050, 0.088), a.rnd.uniform(-5, 5), bevel=0.001)
    with a.at((0.19, 0.52, 1.03)):                              # 台面促销立牌+口香糖盒
        a.picture("Posters/sale", (0.0, 0.10, 0.107), 0.145, 0.20, thick=0.006, tilt=10)
        a.box((-0.01, 0.10, 0.006), (0.07, 0.15, 0.010), "Oak", bevel=0.002)
        a.box((0.02, -0.09, 0.022), (0.12, 0.16, 0.040), "LacRed", bevel=0.003)
        for i in range(8):
            a.box((0.02, -0.155 + i * 0.0185, 0.048), (0.10, 0.014, 0.030), ("GlossMint", "GlossBlue", "GlossYellow", "GlossRed")[i // 2], bevel=0.002, seg=1, rot=(4, 0, 0))
    a.hit(0.04, 0.325, -0.80, 0.80, 0.0, 1.03)
    a.hit(-0.325, 0.04, -0.80, 0.80, 0.0, 0.83)
    a.hit(-0.30, 0.0, -0.09, 0.30, 0.83, 1.22)


def wall_shelf_frame(a, levels, d0=0.42, d=0.37, w=1.2, head="LacRed"):
    """靠墙超市货架的架子：立柱、背板、底座、层板、顶上灯箱。"""
    x0 = -0.225
    for s in (-1, 1):
        upright(a, x0 + 0.020, s * (w / 2 - 0.015), 2.0)
        a.span(x0, x0 + 0.40, s * (w / 2 - 0.015) - 0.013, s * (w / 2 - 0.015) + 0.013, 0.004, 0.075, "MetalGrey", bevel=0.003)
        a.cyl((x0 + 0.37, s * (w / 2 - 0.015), 0), (x0 + 0.37, s * (w / 2 - 0.015), 0.012), 0.014, "Rubber", seg=12)
        a.cyl((x0 + 0.03, s * (w / 2 - 0.015), 0), (x0 + 0.03, s * (w / 2 - 0.015), 0.012), 0.014, "Rubber", seg=12)
    for k in range(5):                                         # 背板分五块
        z = 0.09 + k * 0.382
        a.span(x0 + 0.004, x0 + 0.016, -w / 2 + 0.031, w / 2 - 0.031, z, z + 0.379, "MetalCream", bevel=0.002)
    a.span(x0 + 0.38, x0 + 0.395, -w / 2 + 0.031, w / 2 - 0.031, 0.015, 0.125, "MetalGrey", bevel=0.002)
    deck(a, x0 + 0.018, x0 + 0.018 + d0, -w / 2 + 0.003, w / 2 - 0.003, levels[0])
    for z in levels[1:]:
        deck(a, x0 + 0.042, x0 + 0.042 + d, -w / 2 + 0.003, w / 2 - 0.003, z)
    a.span(x0, x0 + 0.30, -w / 2, w / 2, 2.0, 2.03, "MetalCream", bevel=0.003)                       # 顶檐+灯
    a.span(x0 + 0.30, x0 + 0.325, -w / 2, w / 2, 1.94, 2.10, head, bevel=0.004)
    a.span(x0 + 0.325, x0 + 0.328, -w / 2 + 0.03, w / 2 - 0.03, 1.965, 1.975, "Alu", bevel=0.001)
    a.span(x0 + 0.325, x0 + 0.328, -w / 2 + 0.03, w / 2 - 0.03, 2.065, 2.075, "Alu", bevel=0.001)
    a.span(x0 + 0.255, x0 + 0.285, -w / 2 + 0.05, w / 2 - 0.05, 1.985, 2.0, "LightPanel", bevel=0.004)
    a.hit(x0, x0 + 0.05, -w / 2, w / 2, 0, 2.05)
    a.hit(x0 + 0.05, x0 + 0.435, -w / 2, w / 2, 0, levels[0])
    for z in levels[1:]:                                       # 货也算在层板里，人手伸不进去
        a.hit(x0 + 0.05, x0 + 0.41, -w / 2, w / 2, z - 0.03, z + 0.12)


@asset("WallShelf_A", (0.45, 1.20, 2.10))
def wall_shelf_a(a):
    L = [0.15, 0.56, 0.93, 1.28, 1.62]
    wall_shelf_frame(a, L)
    for k, (z, menu, h) in enumerate(zip(L, (HEAVY, DRINKS, GROCERY, SNACKS, SNACKS[::-1] + GROCERY[:2]), (0.33, 0.27, 0.26, 0.26, 0.28))):
        goods(a, 0.205 if k == 0 else 0.175, -0.585, 0.585, z + 0.0005, h, 0.30 if k == 0 else 0.27, menu)
    a.picture("Posters/sale", (0.212, 0.36, 1.20), 0.10, 0.137, thick=0.0012)                     # 摇摇牌


@asset("WallShelf_B", (0.45, 1.20, 2.10))
def wall_shelf_b(a):
    L = [0.15, 0.54, 0.90, 1.24, 1.58]
    wall_shelf_frame(a, L, head="LacSage")
    goods(a, 0.205, -0.585, 0.585, L[0] + 0.0005, 0.30, 0.30, CLEAN)
    for i in range(3):                                         # 第二层：编筐，里面毛巾卷/海绵/牙刷盒
        y = (i - 1) * 0.385
        basket(a, 0.015, y, L[1], 0.30, 0.36, 0.14)
        if i == 0:
            for k in range(6):
                towel_roll(a, -0.06 + 0.075 * (k % 3), y, L[1] + 0.02 + 0.075 * (k // 3), 0.038, 0.27, ("CottonWhite", "CottonSage", "CottonRose")[k % 3])
        elif i == 1:
            for k in range(14):
                a.box((-0.08 + 0.063 * (k % 4), y - 0.12 + 0.078 * (k // 4), L[1] + 0.13 + a.rnd.uniform(-0.02, 0.02)), (0.055, 0.075, 0.035), a.rnd.choice(["FlowerYellow", "CottonTeal", "FlowerPink"]), bevel=0.006,
                      rot=(a.rnd.uniform(-25, 25), a.rnd.uniform(-25, 25), a.rnd.uniform(0, 90)))
        else:
            for k in range(12):
                a.package("Goods/pack17", (-0.085 + 0.05 * (k % 5), y - 0.10 + 0.085 * (k // 5), L[1] + 0.115), (0.036, 0.048, 0.17), a.rnd.uniform(-8, 8))
    # 三层瓶瓶罐罐：一组一组同色
    sets = [("pump", "GlossMint", "PlasticWhite", 0.034, 0.21), ("square", "GlassBlue", "Gold", 0.026, 0.13), ("round", "GlossBlack", "Gold", 0.029, 0.19), ("jar", "GlossWhite", "Gold", 0.034, 0.055), ("pump", "GlossCream", "Brass", 0.031, 0.23),
            ("spray", "GlossWhite", "PlasticBlue", 0.034, 0.25), ("round", "FlowerPink", "PlasticWhite", 0.030, 0.17), ("jar", "GlossMint", "PlasticWhite", 0.032, 0.06), ("slim", "GlassDark", "PlasticBlack", 0.028, 0.22),
            ("square", "GlossRed", "PlasticBlack", 0.024, 0.11), ("pump", "GlossBlue", "PlasticWhite", 0.033, 0.20), ("round", "GlossYellow", "PlasticGreen", 0.032, 0.21)]
    i = 0
    for z in L[2:]:
        y = -0.575
        while True:
            kind, m, c, r, h = sets[i % len(sets)]
            if y + r * 2 * 3 + 0.02 > 0.585:
                break
            for k in range(3):
                for row in range(3):
                    if row == 0 and a.rnd.random() < 0.1:
                        continue
                    yy, xx = y + r + k * (r * 2 + 0.006), 0.168 - r - row * (r * 2 + 0.012)
                    bottle(a, xx, yy, z, kind, m, c, r, h, None, 12)
                    if kind == "jar":
                        bottle(a, xx, yy, z + h, kind, m, c, r, h, None, 12)
                    elif kind != "spray":
                        a.lathe([(r + 0.0008, h * 0.20), (r + 0.0008, h * 0.46)], "LacWhite" if m in ("GlossBlack", "GlossRed", "GlossBlue", "GlassDark") else "LacGreen" if m == "GlossMint" else "LacTaupe", seg=14, center=(xx, yy, z))
            y += 3 * (r * 2 + 0.006) + 0.014
            i += 1
        i += 1


@asset("Gondola_A", (0.90, 1.20, None))
def gondola(a):
    """双面货架。"""
    for s in (-1, 1):
        upright(a, 0.0, s * 0.585, 1.42, sides=(1, -1))
    for k in range(4):
        a.span(-0.010, 0.010, -0.568, 0.568, 0.10 + k * 0.325, 0.422 + k * 0.325, "MetalCream", bevel=0.002)
    a.span(-0.06, 0.06, -0.60, 0.60, 1.42, 1.442, "MetalGrey", bevel=0.004)
    L = [0.15, 0.53, 0.84, 1.14]
    menus = [(HEAVY, DRINKS, GROCERY, SNACKS), (CLEAN, GROCERY, SNACKS, DRINKS)]
    for side in (0, 1):
        with a.at((0, 0, 0), (0, 0, 180 * side)):
            a.span(0.39, 0.405, -0.585, 0.585, 0.012, 0.125, "MetalGrey", bevel=0.002)
            for s in (-1, 1):
                a.span(0.02, 0.40, s * 0.585 - 0.013, s * 0.585 + 0.013, 0.0, 0.08, "MetalGrey", bevel=0.003)
            for k, z in enumerate(L):
                d = 0.45 if k == 0 else 0.385
                deck(a, 0.021, d, -0.597, 0.597, z)
                goods(a, d - 0.025, -0.585, 0.585, z + 0.0005, 0.33 if k == 0 else 0.255, 0.33 if k == 0 else 0.25, menus[side][k])
                a.hit(0.02, d, -0.60, 0.60, 0.0 if k == 0 else z - 0.03, z + (0.0 if k == 0 else 0.12))
    for i in range(3):                                         # 顶上几箱存货
        with a.at((0.0, -0.36 + i * 0.35, 1.5025), (0, 0, a.rnd.uniform(-4, 4))):
            a.box((0, 0, 0), (0.22, 0.30, 0.12), "Cardboard", bevel=0.003)
            a.picture("Goods/boxmark", (0.1112, 0, 0), 0.128, 0.085)
    a.hit(-0.03, 0.03, -0.60, 0.60, 0.0, 1.44)


@asset("DisplayCase", (0.55, 1.30, 1.05))
def display_case(a):
    """玻璃精品柜：木底座+玻璃罩+两层玻璃板+灯条。"""
    a.span(-0.245, 0.235, -0.62, 0.62, 0.0, 0.07, "LacCharcoal", bevel=0.002)
    a.span(-0.270, 0.262, -0.645, 0.645, 0.07, 0.36, "Walnut", bevel=0.002, grain="y")
    for i in range(3):
        a.door(0.2622, -0.645 + i * 0.43, -0.215 + i * 0.43, 0.075, 0.355, "Walnut", thick=0.012, hmat="Brass")
        a.box((0.2755, -0.43 + i * 0.43, 0.338), (0.003, 0.10, 0.010), "Brass", bevel=0.001)
    a.span(-0.262, 0.262, -0.637, 0.637, 0.36, 0.372, "LinenWhite", bevel=0.002)
    for sx in (-1, 1):                                         # 黄铜立柱和上下边框
        for s in (-1, 1):
            a.box((sx * 0.265, s * 0.640, 0.70), (0.016, 0.016, 0.68), "Brass", bevel=0.002)
    for z in (0.367, 1.034):
        for sx in (-1, 1):
            a.box((sx * 0.265, 0, z), (0.016, 1.264, 0.016), "Brass", bevel=0.002)
        for s in (-1, 1):
            a.box((0, s * 0.640, z), (0.514, 0.016, 0.016), "Brass", bevel=0.002)
    a.span(0.262, 0.267, -0.630, 0.630, 0.378, 1.024, "Glass", bevel=0.0005)
    for s in (-1, 1):
        a.span(-0.256, 0.256, s * 0.640 - 0.0025, s * 0.640 + 0.0025, 0.378, 1.024, "Glass", bevel=0.0005)
    a.span(-0.273, 0.273, -0.648, 0.648, 1.042, 1.050, "Glass", bevel=0.002)
    for i in (0, 1):                                           # 背面两扇推拉门
        a.span(-0.262 + 0.008 * i, -0.257 + 0.008 * i, -0.630 + 0.62 * i, 0.01 + 0.62 * i, 0.378, 1.024, "WalnutDark", bevel=0.0005)
        a.cyl((-0.2635 + 0.008 * i, -0.50 + 1.0 * i, 0.70), (-0.261 + 0.008 * i, -0.50 + 1.0 * i, 0.70), 0.018, "Brass", seg=20)
    for z in (0.60, 0.82):
        a.span(-0.235, 0.245, -0.628, 0.628, z - 0.008, z, "Glass", bevel=0.001)
        a.box((0.240, 0, z - 0.012), (0.012, 1.25, 0.007), "LightPanel", bevel=0.002)
        for sx in (-0.20, 0.20):
            for s in (-1, 1):
                a.box((sx, s * 0.626, z - 0.013), (0.02, 0.012, 0.010), "Brass", bevel=0.002)
    a.box((0.240, 0, 1.020), (0.014, 1.25, 0.010), "LightPanel", bevel=0.002)
    for i in range(6):                                         # 上层眼镜
        y = -0.50 + i * 0.20
        a.cyl((0.03, y, 0.820), (0.03, y, 0.826), 0.055, "LacWhite", seg=24)
        eyeglasses(a, 0.115, y, 0.822, a.rnd.uniform(-10, 10), ("GlossBlack", "Gold", "Walnut", "GlossRed", "Chrome", "GlossBlue")[i], "GlassDark" if i % 2 == 0 else "Glass")
        if i % 2:
            eyeglasses(a, -0.04, y + 0.02, 0.822, 10, ("Chrome", "Walnut", "GlossBlack")[i // 2], "GlassBlue")
    for i in range(7):                                         # 中层手表
        watch(a, 0.12, -0.51 + i * 0.17, 0.60, a.rnd.uniform(-4, 4), ("LeatherBrown", "LeatherBlack", "Chrome", "LeatherTan", "Gold", "LeatherBlack", "LeatherBrown")[i], "Gold" if i in (0, 4) else "Chrome")
        if i % 2 == 0:
            a.box((-0.08, -0.51 + i * 0.17, 0.635), (0.085, 0.095, 0.07), ("LeatherGreen", "LeatherRed", "LeatherBlack", "LeatherCream")[i // 2], bevel=0.005)
    for i in range(4):                                         # 下层项链、戒指、皮夹
        necklace(a, -0.04, -0.48 + i * 0.20, 0.372, 0.16, ("VelvetNavy", "VelvetGrey", "VelvetPlum", "VelvetNavy")[i])
        ring_box(a, 0.14, -0.48 + i * 0.20, 0.372, a.rnd.uniform(-12, 12), ("LeatherRed", "LeatherGreen")[i % 2])
    for i in range(3):
        a.box((0.08, 0.33 + i * 0.105, 0.384), (0.11, 0.09, 0.022), ("LeatherTan", "LeatherBlack", "LeatherRed")[i], bevel=0.005, rot=(0, 0, 8))
        a.box((0.137, 0.33 + i * 0.105, 0.386), (0.004, 0.02, 0.010), "Gold", bevel=0.001)
    a.hit(-0.275, 0.275, -0.65, 0.65, 0.0, 1.05)


# ------------------------------------------------------------------ 理发
def hair_dryer(a, loc, rot=(0, 0, 0), mat="GlossBlack"):
    """电吹风，风口朝+X，手柄朝-Z。"""
    with a.at(loc, rot):
        with a.at((0, 0, 0), (0, 90, 0)):
            a.lathe([(0, -0.075), (0.030, -0.075), (0.040, -0.062), (0.042, -0.03), (0.036, 0.03), (0.027, 0.085), (0.024, 0.088), (0.022, 0.075), (0, 0.070)], mat, seg=24, smooth=50)
            a.lathe([(0, -0.0765), (0.026, -0.0765), (0.028, -0.074)], "GrilleDark", seg=20)
            a.lathe([(0.0435, -0.042), (0.0445, -0.036), (0.0430, -0.030)], "Copper", seg=24)
        rows = [[Vector((0.085 + 0.045 * t, p * (0.050 + 0.014 * t), q * (0.050 - 0.032 * t))) for p, q in rounded(1, 1, 0.35)] for t in (0, 0.4, 1.0)]
        loft(a, rows, "PlasticBlack", smooth=50)
        a.tube([(-0.005, 0, -0.03), (-0.015, 0, -0.145)], None, mat, flat=(0.030, 0.034))
        a.box((0.005, 0, -0.07), (0.006, 0.014, 0.030), "Copper", bevel=0.002, rot=(0, 5, 0))


def scissors(a, x, y, z, rot=0.0, l=0.17):
    with a.at((x, y, z + 0.003), (0, 0, rot)):
        for s in (-1, 1):
            with a.at((0, 0, s * 0.0011), (0, 0, s * 9)):
                a.prism([(-0.012, -0.005), (l * 0.55, -0.0005), (l * 0.55, 0.001), (-0.012, 0.005)], 0.0022, "Steel", plane="xy", bevel=0.0004, seg=1)
                a.tube([(-0.010, 0, 0), (-l * 0.20, -s * 0.003, 0)], 0.003, "Steel", seg=8)
                a.tube([(-l * 0.31 + 0.017 * math.cos(t * math.pi / 6), -s * 0.006 + 0.012 * math.sin(t * math.pi / 6), 0) for t in range(12)], 0.0028, "PlasticBlack", seg=6, closed=True)
        a.cyl((0, 0, -0.002), (0, 0, 0.004), 0.004, "Brass", seg=10)


def comb(a, loc, rot=(0, 0, 0), l=0.18, mat="PlasticBlack"):
    with a.at(loc, rot):
        a.box((0, 0, 0), (0.010, l, 0.004), mat, bevel=0.0015)
        for i in range(26):
            a.box((0.016, -l / 2 + 0.006 + i * (l - 0.012) / 25, 0), (0.024, 0.0026 if i < 13 else 0.0016, 0.0024), mat, bevel=0)


@asset("BarberChair", (1.05, 0.70, None))
def barber_chair(a):
    """老式液压理发椅：镀铬底盘、皮坐垫、脚踏。"""
    a.lathe([(0, 0), (0.315, 0), (0.322, 0.010), (0.315, 0.024), (0.20, 0.040), (0.10, 0.052), (0.085, 0.075), (0, 0.075)], "Chrome", seg=56, smooth=50)
    a.cyl((0, 0, 0.07), (0, 0, 0.24), 0.068, "Chrome", seg=36, bevel=0.005)
    a.cyl((0, 0, 0.24), (0, 0, 0.36), 0.042, "Steel", seg=28)
    a.box((0.0, 0, 0.365), (0.34, 0.38, 0.035), "MetalBlack", bevel=0.006)
    a.tube([(-0.05, -0.05, 0.13), (-0.14, -0.16, 0.15), (-0.20, -0.24, 0.13)], 0.011, "Chrome", seg=14, fillet=0.05)               # 液压踏杆
    a.box((-0.215, -0.262, 0.130), (0.075, 0.055, 0.018), "Rubber", bevel=0.006, rot=(0, 0, 48))
    a.cushion((0.035, 0, 0.455), (0.50, 0.50, 0.150), "LeatherRed", puff=0.026, round_=0.045, piping="LeatherCream", dent=0.014, wrinkle=0.004)
    a.span(-0.20, 0.27, -0.235, 0.235, 0.372, 0.395, "Chrome", bevel=0.008, seg=3)
    for s in (-1, 1):                                          # 侧面铸铝扶手架
        y = s * 0.292
        a.tube([(0.20, y, 0.385), (0.26, y, 0.47), (0.25, y, 0.655), (-0.19, y, 0.655), (-0.215, y, 0.385)], None, "Chrome", closed=True, flat=(0.026, 0.040), fillet=0.06)
        a.box((0.0, s * 0.265, 0.385), (0.20, 0.06, 0.030), "Chrome", bevel=0.005)
        a.cushion((0.03, s * 0.300, 0.695), (0.40, 0.088, 0.055), "LeatherRed", puff=0.010, round_=0.022, piping="LeatherCream", wrinkle=0.002)
        a.prism([(0.16, 0.44), (0.19, 0.50), (0.19, 0.60), (-0.13, 0.60), (-0.15, 0.44)], 0.010, "LeatherCream", plane="xz", offset=s * 0.289, bevel=0.003)
        a.lathe([(0, 0), (0.026, 0), (0.024, 0.008), (0.010, 0.012), (0, 0.012)], "Chrome", seg=24, matrix=Matrix.Translation((0.02, s * 0.294, 0.52)) @ Matrix.Rotation(-s * math.pi / 2, 4, "X"))
    with a.at((-0.215, 0, 0.47), (0, -17, 0)):                  # 靠背：三道横向缝线
        a.box((-0.052, 0, 0.27), (0.022, 0.46, 0.50), "Chrome", bevel=0.010, seg=3)
        for k in range(3):
            a.cushion((0, 0, 0.105 + k * 0.163), (0.168, 0.48, 0.098), "LeatherRed", puff=0.022, round_=0.034, rot=(0, 90, 0), wrinkle=0.003)
        for s in (-1, 1):
            a.rod((-0.035, s * 0.06, 0.50), (-0.035, s * 0.06, 0.60), 0.007, "Chrome")
        a.cushion((-0.012, 0, 0.635), (0.130, 0.27, 0.085), "LeatherRed", puff=0.020, round_=0.034, rot=(0, 82, 0), piping="LeatherCream", wrinkle=0.002)
        a.rod((-0.045, -0.20, 0.06), (-0.045, 0.20, 0.06), 0.012, "Chrome", seg=14)
    for s in (-1, 1):                                          # 脚踏架
        a.tube([(0.22, s * 0.16, 0.385), (0.33, s * 0.16, 0.36), (0.46, s * 0.155, 0.16)], 0.013, "Chrome", seg=14, fillet=0.08)
    with a.at((0.475, 0, 0.145), (0, 28, 0)):
        a.prism(rounded(0.15, 0.42, 0.03), 0.018, "Chrome", plane="xy", bevel=0.006, seg=3, smooth=60)
        for i in range(5):
            a.box((-0.048 + i * 0.024, 0, 0.011), (0.013, 0.34, 0.006), "Rubber", bevel=0.002)
    a.rod((0.40, -0.16, 0.252), (0.40, 0.16, 0.252), 0.009, "Chrome")
    a.hit(-0.31, 0.31, -0.31, 0.31, 0, 0.05)
    a.hit_capsule((0, 0, 0.05), (0, 0, 0.36), 0.07)
    a.hit(-0.22, 0.28, -0.25, 0.25, 0.35, 0.53)
    a.hit(-0.36, -0.22, -0.24, 0.24, 0.45, 1.12, rot=(0, -17, 0))
    for s in (-1, 1):
        a.hit(-0.19, 0.24, s * 0.30 - 0.04, s * 0.30 + 0.04, 0.38, 0.72)


@asset("BarberStation", (0.45, 1.20, 2.00))
def barber_station(a):
    """理发镜台：木背板、灯条镜子、悬挑台面+抽屉。"""
    for i in range(6):                                         # 背板竖拼
        y = -0.5 + i * 0.2
        a.span(-0.225, -0.197, y - 0.099, y + 0.099, 0.0, 2.0, "WalnutDark", bevel=0.002, grain="z")
    a.span(-0.197, -0.180, -0.40, 0.40, 0.94, 1.92, "MetalBlack", bevel=0.004)                        # 镜框+镜面+两侧灯条
    a.span(-0.1805, -0.176, -0.385, 0.385, 0.955, 1.905, "Mirror", bevel=0.001)
    for s in (-1, 1):
        a.box((-0.185, s * 0.445, 1.43), (0.026, 0.046, 0.98), "Brass", bevel=0.005)
        a.box((-0.170, s * 0.445, 1.43), (0.012, 0.030, 0.94), "LightPanel", bevel=0.005, seg=3)
    a.span(-0.197, 0.205, -0.58, 0.58, 0.72, 0.84, "Walnut", bevel=0.003)                              # 台面柜
    a.span(-0.197, 0.225, -0.60, 0.60, 0.84, 0.865, "Marble", bevel=0.004)
    for i in range(3):
        a.door(0.2055, -0.58 + i * 0.3867, -0.1933 + i * 0.3867, 0.722, 0.838, "Walnut", thick=0.014, handle="knob", hmat="Brass")
    for s in (-1, 1):                                          # 斜撑+搁脚杆
        a.prism([(-0.197, 0.36), (-0.197, 0.72), (0.16, 0.72), (0.16, 0.70), (-0.15, 0.36)], 0.028, "MetalBlack", plane="xz", offset=s * 0.50, bevel=0.003)
        a.tube([(-0.20, s * 0.22, 0.14), (0.03, s * 0.22, 0.14)], 0.011, "Brass", seg=12)
        a.cyl((-0.197, s * 0.22, 0.14), (-0.190, s * 0.22, 0.14), 0.026, "Brass", seg=20)
    a.tube([(0.03, -0.30, 0.14), (0.03, 0.30, 0.14)], 0.016, "Brass", seg=16)
    # 台上用具
    z = 0.865
    a.box((0.06, -0.34, z + 0.006), (0.20, 0.30, 0.012), "LeatherBlack", bevel=0.004)                  # 工具皮垫
    scissors(a, 0.09, -0.42, z + 0.012, 10)
    scissors(a, 0.07, -0.35, z + 0.012, -6, 0.14)
    comb(a, (0.08, -0.25, z + 0.0145), (0, 0, 80))
    with a.at((0.12, -0.07, z + 0.022), (0, 0, 70)):            # 电推剪
        a.box((0, 0, 0), (0.15, 0.044, 0.040), "PlasticBlack", bevel=0.014, seg=4)
        a.box((0.088, 0, 0.004), (0.034, 0.046, 0.018), "Steel", bevel=0.003)
        a.box((-0.02, 0, 0.0205), (0.03, 0.012, 0.004), "Copper", bevel=0.0015)
        a.tube([(-0.075, 0, -0.005), (-0.14, 0.01, -0.016), (-0.17, 0.05, -0.018), (-0.14, 0.10, -0.018)], 0.0035, "Rubber", seg=6, fillet=0.03)
    a.lathe([(0, 0), (0.042, 0), (0.044, 0.006), (0.044, 0.16), (0.040, 0.16), (0.039, 0.010), (0, 0.010)], "Glass", seg=24, center=(-0.08, -0.20, z))      # 消毒杯插梳子
    a.cyl((-0.08, -0.20, z + 0.010), (-0.08, -0.20, z + 0.105), 0.0385, "GlassBlue", seg=24)
    for i in range(3):
        comb(a, (-0.08 + 0.012 * (i - 1), -0.20 + 0.010 * (i - 1), z + 0.115), (90 + 5 * (i - 1), 0, 30 * i), 0.19, ("PlasticBlack", "PlasticOrange", "PlasticWhite")[i])
    for i, (k, m, c, r, h) in enumerate((("spray", "GlassBlue", "PlasticBlack", 0.034, 0.22), ("round", "GlossBlack", "Gold", 0.026, 0.20), ("pump", "GlossCream", "PlasticBlack", 0.032, 0.21), ("jar", "GlossGreen", "Gold", 0.034, 0.05), ("jar", "GlossBlack", "Gold", 0.034, 0.05))):
        bottle(a, -0.11 + 0.03 * (i % 2), 0.06 + i * 0.085, z, k, m, c, r, h)
    towel_stack(a, 0.08, 0.45, z, 3, 0.18, 0.24, 0.03, ("CottonWhite", "CottonSage"))
    a.tube([(0.07 + 0.046 * math.cos(t * math.pi / 8), 0.18 + 0.046 * math.sin(t * math.pi / 8), z + 0.05) for t in range(16)], 0.004, "Chrome", seg=8, closed=True)          # 吹风机架
    for t in (0.5, 2.6, 4.7):
        a.rod((0.07 + 0.046 * math.cos(t), 0.18 + 0.046 * math.sin(t), z + 0.05), (0.07 + 0.055 * math.cos(t), 0.18 + 0.055 * math.sin(t), z), 0.004, "Chrome")
    hair_dryer(a, (0.068, 0.18, z + 0.160), (0, 0, -25), "GlossRed")
    a.hit(-0.225, -0.17, -0.60, 0.60, 0.0, 2.0)
    a.hit(-0.17, 0.225, -0.60, 0.60, 0.71, 0.865)


@asset("WashChair", (1.50, 0.65, None))
def wash_chair(a):
    """洗头椅：后端-X陶瓷盆，躺椅朝+X。"""
    a.cushion((-0.505, 0, 0.36), (0.30, 0.40, 0.72), "GlossBlack", puff=0.0, round_=0.05, wrinkle=0, res=0.09)                # 盆座
    a.span(-0.66, -0.35, -0.21, 0.21, 0.0, 0.03, "Steel", bevel=0.004)
    with a.at((-0.49, 0, 0.0), (0, 5, 0)):                      # 陶瓷盆：前沿留颈窝
        rows = []
        for rx, ry, z, notch in ((0.10, 0.12, 0.66, 0), (0.19, 0.22, 0.74, 0), (0.245, 0.275, 0.86, 0.3), (0.255, 0.290, 0.945, 1.0), (0.250, 0.285, 0.957, 1.0), (0.235, 0.270, 0.953, 1.0), (0.215, 0.245, 0.88, 0.45), (0.16, 0.185, 0.80, 0), (0.06, 0.07, 0.775, 0)):
            ring = ering(0, 0, z, rx, ry, 48, 2.5)
            for p in ring:
                if p.x > 0:
                    p.z -= notch * 0.075 * math.exp(-(p.y / 0.075) ** 2) * min(1, p.x / 0.15)
            rows.append(ring)
        loft(a, rows, "Ceramic", smooth=80)
        a.cyl((0, 0, 0.774), (0, 0, 0.779), 0.030, "Chrome", seg=24)
        a.box((-0.175, 0, 0.955), (0.095, 0.26, 0.022), "Ceramic", bevel=0.009, seg=3)
        a.cyl((-0.175, 0.06, 0.96), (-0.175, 0.06, 1.015), 0.020, "Chrome", seg=20, bevel=0.004)                       # 龙头+花洒
        a.rod((-0.175, 0.06, 1.01), (-0.145, 0.12, 1.035), 0.006, "Chrome")
        a.cyl((-0.175, -0.06, 0.96), (-0.175, -0.06, 0.985), 0.018, "Chrome", seg=20)
        a.tube([(-0.175, -0.06, 0.98), (-0.175, -0.06, 1.05), (-0.11, -0.05, 1.085)], 0.011, "PlasticBlack", seg=12, fillet=0.03)
        a.cyl((-0.11, -0.05, 1.085), (-0.085, -0.046, 1.070), 0.016, "Chrome", r2=0.030, seg=24)
        a.tube([(-0.175, 0.035, 0.975), (-0.21, 0.02, 1.01), (-0.215, -0.03, 1.0), (-0.182, -0.055, 0.975)], 0.006, "Chrome", seg=8, fillet=0.03)
        a.cushion((0.232, 0, 0.895), (0.07, 0.20, 0.05), "LeatherBlack", puff=0.008, round_=0.02, wrinkle=0)                        # 颈托
    # 躺椅
    a.span(-0.10, 0.36, -0.22, 0.22, 0.0, 0.05, "MetalBlack", bevel=0.006)
    a.span(-0.06, 0.32, -0.19, 0.19, 0.05, 0.33, "LeatherBlack", bevel=0.02, seg=3)
    a.cushion((0.15, 0, 0.39), (0.60, 0.50, 0.17), "LeatherTan", puff=0.030, round_=0.05, piping="LeatherBrown", dent=0.018, wrinkle=0.005, rot=(0, -6, 0))
    with a.at((-0.105, 0, 0.44), (0, -31, 0)):
        a.cushion((0, 0, 0.235), (0.49, 0.50, 0.13), "LeatherTan", puff=0.032, round_=0.045, rot=(0, 90, 0), piping="LeatherBrown", wrinkle=0.005)
        a.box((-0.062, 0, 0.22), (0.014, 0.46, 0.44), "LeatherBrown", bevel=0.005)
    with a.at((0.43, 0, 0.43), (0, 24, 0)):
        a.cushion((0.18, 0, -0.03), (0.37, 0.46, 0.11), "LeatherTan", puff=0.024, round_=0.04, piping="LeatherBrown", wrinkle=0.005)
        a.box((0.16, 0, -0.09), (0.30, 0.40, 0.012), "LeatherBrown", bevel=0.004)
    for s in (-1, 1):                                          # 扶手
        a.tube([(0.30, s * 0.285, 0.10), (0.30, s * 0.285, 0.60), (-0.20, s * 0.285, 0.60), (-0.10, s * 0.285, 0.10)], None, "Chrome", closed=True, flat=(0.022, 0.034), fillet=0.05)
        a.cushion((0.06, s * 0.285, 0.640), (0.46, 0.075, 0.050), "LeatherTan", puff=0.008, round_=0.02, wrinkle=0.002)
        a.box((0.10, s * 0.24, 0.115), (0.16, 0.10, 0.026), "Chrome", bevel=0.004)
    a.hit(-0.665, -0.24, -0.28, 0.28, 0.66, 0.97)
    a.hit(-0.65, -0.36, -0.20, 0.20, 0.0, 0.66)
    a.hit(-0.12, 0.45, -0.32, 0.32, 0.0, 0.50)
    a.hit(-0.32, -0.16, -0.25, 0.25, 0.42, 0.92, rot=(0, -31, 0))
    a.hit(0.42, 0.75, -0.23, 0.23, 0.25, 0.43)


# ------------------------------------------------------------------ 美容、按摩
def mag_lamp(a, x, y, z, tip, mat="LacWhite"):
    """放大镜台灯：从(x,y,z)起两节臂到tip，灯头朝下略斜。"""
    p0, p3 = Vector((x, y, z)), Vector(tip)
    mid = (p0 + p3) / 2 + Vector((-0.04, 0, 0.16))
    a.cyl(p0, p0 + Vector((0, 0, 0.05)), 0.016, mat, seg=16)
    for s in (-1, 1):
        a.rod(p0 + Vector((0, s * 0.006, 0.04)), mid + Vector((0, s * 0.006, 0)), 0.005, mat)
        a.rod(mid + Vector((0, s * 0.006, 0)), p3 + Vector((0, s * 0.006, 0.02)), 0.005, mat)
    a.cyl(mid + Vector((0, -0.016, 0)), mid + Vector((0, 0.016, 0)), 0.014, "PlasticBlack", seg=14)
    a.cyl(p3 + Vector((0, 0, -0.01)), p3 + Vector((0, 0, 0.032)), 0.013, "PlasticBlack", seg=14)
    d = p3 - mid
    d = Vector((d.x, d.y, 0)).normalized()
    with a.at(p3 + d * 0.095, (0, 8, math.degrees(math.atan2(d.y, d.x)))):
        a.lathe([(0.062, -0.012), (0.066, -0.016), (0.088, -0.016), (0.092, -0.008), (0.090, 0.012), (0.080, 0.018), (0.064, 0.014), (0.062, -0.012)], mat, seg=36, smooth=50)
        a.lathe([(0.070, -0.0168), (0.084, -0.0168)], "LightCool", seg=36)
        a.lathe([(0, -0.006), (0.0625, -0.002), (0.0625, 0.002), (0, 0.007)], "Glass", seg=28, smooth=80)


@asset("BeautyBed", (0.80, 1.95, None))
def beauty_bed(a):
    """美容床：木柜座、分段软垫、头端+Y枕头，床尾毯子和毛巾。"""
    a.span(-0.30, 0.30, -0.88, 0.84, 0.0, 0.06, "LacCharcoal", bevel=0.002)
    for y0, y1 in ((-0.91, -0.34), (0.30, 0.87)):              # 两头柜子，中间开格
        a.span(-0.33, 0.315, y0, y1, 0.06, 0.52, "Oak", bevel=0.002)
        a.door(0.3155, y0, y1, 0.292, 0.518, "LacWhite", handle="lip", hmat="Brass")
        a.door(0.3155, y0, y1, 0.065, 0.289, "LacWhite", handle="lip", hmat="Brass")
    a.span(-0.33, -0.318, -0.34, 0.30, 0.06, 0.52, "Oak", bevel=0.001)
    a.span(-0.33, 0.315, -0.34, 0.30, 0.06, 0.08, "Oak", bevel=0.001)
    for i in range(9):                                         # 开格里的毛巾卷
        towel_roll(a, 0.12, -0.23 + 0.105 * (i % 5) + (0.0 if i < 5 else 0.05), 0.08 + (0.087 if i >= 5 else 0), 0.050, 0.30, ("CottonWhite", "CottonRose", "CottonWhite", "CottonCream")[i % 4], "x")
    a.span(-0.36, 0.36, -0.94, 0.90, 0.52, 0.56, "Oak", bevel=0.005, grain="y")
    a.cushion((0, -0.335, 0.635), (0.76, 1.26, 0.150), "LeatherCream", puff=0.018, round_=0.045, piping="LeatherCream", wrinkle=0.003, res=0.05)                                                   # 腿段
    a.cushion((0, 0.630, 0.660), (0.76, 0.66, 0.145), "LeatherCream", puff=0.018, round_=0.045, piping="LeatherCream", wrinkle=0.003, res=0.05, rot=(5, 0, 0))                                       # 背段微抬
    a.box((0, 0.61, 0.580), (0.60, 0.50, 0.04), "MetalBlack", bevel=0.003, rot=(5, 0, 0))
    a.pillow((0, 0.735, 0.80), (0.56, 0.36, 0.12), "CottonWhite", rot=(6, 0, 0))
    a.cloth((1.00, 0.95), (0.0, -0.40, 0.76), [(-0.375, 0.375, -0.965, 0.29, 0.55, 0.712)], "CottonRose", res=0.04, frames=50, thick=0.016, stiff=2.5, crumple=0.015)
    a.cushion((0, 0.08, 0.742), (0.80, 0.15, 0.030), "CottonWhite", puff=0.006, round_=0.014, wrinkle=0.005, res=0.05)                  # 毯头翻边
    towel_roll(a, 0.12, -0.66, 0.728, 0.045, 0.30, "CottonWhite", "y")
    towel_roll(a, 0.02, -0.66, 0.728, 0.045, 0.30, "CottonCream", "y")
    a.hit(-0.34, 0.33, -0.91, 0.87, 0.0, 0.54)
    a.hit(-0.38, 0.38, -0.97, 0.95, 0.54, 0.74)


@asset("BeautyTrolley", (0.42, 0.50, None))
def beauty_trolley(a):
    """三层美容推车+放大镜灯。"""
    casters(a, 0.16, 0.20, 0.075, 0.032, "Chrome")
    for sx in (-1, 1):
        for s in (-1, 1):
            a.rod((sx * 0.175, s * 0.215, 0.07), (sx * 0.175, s * 0.215, 0.90), 0.010, "Chrome", seg=14)
            a.sphere((sx * 0.175, s * 0.215, 0.902), 0.012, "Chrome", seg=12)
            a.box((sx * 0.168, s * 0.207, 0.078), (0.05, 0.05, 0.010), "Chrome", bevel=0.003)
    for z in (0.16, 0.50, 0.82):
        a.prism(rounded(0.39, 0.47, 0.03), 0.012, "LacWhite", plane="xy", offset=z, bevel=0.003, smooth=60)
        a.tube([(p, q, z + 0.030) for p, q in rounded(0.375, 0.455, 0.03)], 0.004, "Chrome", seg=8, closed=True)
    a.tube([(-0.10, 0.215, 0.84), (-0.10, 0.245, 0.88), (0.10, 0.245, 0.88), (0.10, 0.215, 0.84)], 0.009, "Chrome", seg=12, fillet=0.02)           # 推手
    a.span(-0.165, 0.165, -0.205, 0.205, 0.335, 0.49, "LacWhite", bevel=0.004)                      # 抽屉
    a.span(0.1655, 0.180, -0.203, 0.203, 0.338, 0.487, "LacPink", bevel=0.003)
    a.handle((0.180, 0, 0.43), 0.16, "Chrome", "y", out=0.018, r=0.004)
    z = 0.826
    a.lathe([(0, 0), (0.055, 0), (0.085, 0.012), (0.085, 0.015), (0.054, 0.004), (0, 0.004)], "Steel", seg=32, center=(0.08, -0.12, z))     # 器械盘
    for i in range(4):
        a.rod((0.04 + i * 0.02, -0.17, z + 0.008), (0.05 + i * 0.02, -0.07, z + 0.018), 0.002, "Chrome", seg=6)
    for i, (k, m, c, r, h) in enumerate((("pump", "GlossMint", "PlasticWhite", 0.028, 0.18), ("square", "GlassBlue", "Gold", 0.022, 0.12), ("round", "FlowerPink", "Gold", 0.024, 0.15), ("jar", "GlossWhite", "Gold", 0.028, 0.045))):
        bottle(a, -0.10 + 0.07 * (i % 2), -0.15 + i * 0.065, z, k, m, c, r, h)
    bowl(a, 0.10, 0.07, z, "Ceramic", r=0.055, h=0.04, fruit=False)
    a.lathe([(0.048, 0.030), (0.0, 0.033)], "FlowerPink", seg=24, center=(0.10, 0.07, z))
    a.rod((0.11, 0.08, z + 0.03), (0.145, 0.16, z + 0.065), 0.0035, "Oak", seg=8)
    z = 0.506
    towel_stack(a, 0.0, -0.09, z, 4, 0.22, 0.20, 0.032, ("CottonWhite", "CottonRose"))
    a.box((0.0, 0.12, z + 0.05), (0.20, 0.13, 0.10), "GlossWhite", bevel=0.010, seg=3)                # 抽纸盒
    sheet(a, lambda u, v: (0.05 * (u - 0.5), 0.12 + 0.012 * math.sin(u * 5), z + 0.098 + 0.05 * v + 0.008 * math.sin(u * 7)), 6, 4, "LinenWhite", 0.001)
    z = 0.166
    a.box((-0.02, 0.0, z + 0.080), (0.22, 0.30, 0.16), "LacWhite", bevel=0.012, seg=3)               # 蒸汽仪
    a.box((0.092, 0.0, z + 0.085), (0.004, 0.22, 0.09), "GlossBlack", bevel=0.002)
    a.picture("Screens/clock", (0.0945, -0.05, z + 0.092), 0.09, 0.05)
    for i in range(3):
        a.cyl((0.094, 0.03 + i * 0.030, z + 0.085), (0.104, 0.03 + i * 0.030, z + 0.085), 0.010, "Chrome", seg=14)
    a.box((-0.170, 0.10, 0.855), (0.03, 0.05, 0.06), "LacWhite", bevel=0.005)
    mag_lamp(a, -0.170, 0.10, 0.88, (0.00, -0.02, 1.29))
    a.hit(-0.20, 0.20, -0.24, 0.24, 0.0, 0.85)


@asset("MassageBed", (0.75, 2.00, None))
def massage_bed(a):
    """按摩床：木腿架、厚垫、+Y头端的呼吸洞，铺巾。"""
    for sx in (-1, 1):
        for y in (-0.80, 0.70):
            a.box((sx * 0.29, y, 0.29), (0.06, 0.06, 0.58), "Walnut", bevel=0.006, grain="z")
        a.box((sx * 0.29, -0.05, 0.535), (0.035, 1.47, 0.09), "Walnut", bevel=0.004)
        a.box((sx * 0.29, -0.05, 0.16), (0.035, 1.47, 0.06), "Walnut", bevel=0.004)
    for y in (-0.80, -0.05, 0.70):
        a.box((0, y, 0.535), (0.55, 0.035, 0.09), "Walnut", bevel=0.004)
        a.box((0, y, 0.16), (0.55, 0.035, 0.05), "Walnut", bevel=0.004)
    for i in range(7):                                         # 底下搁板条，放毛巾筐
        a.box((-0.24 + i * 0.08, -0.05, 0.194), (0.06, 1.46, 0.014), "Walnut", bevel=0.002)
    basket(a, 0.0, -0.38, 0.202, 0.34, 0.48, 0.20, "Wicker")
    for i in range(6):
        towel_roll(a, -0.10 + 0.10 * (i % 3), -0.38, 0.28 + 0.085 * (i // 3), 0.048, 0.36, ("CottonWhite", "CottonTeal", "CottonWhite")[(i + i // 3) % 3])
    towel_stack(a, 0.02, 0.28, 0.202, 5, 0.34, 0.36, 0.045, ("CottonWhite", "CottonCream"))
    a.box((0, -0.10, 0.59), (0.70, 1.70, 0.022), "Plywood", bevel=0.004)
    a.cushion((0, -0.175, 0.665), (0.73, 1.65, 0.130), "LeatherGreen", puff=0.014, round_=0.045, piping="LeatherGreen", wrinkle=0.003, res=0.055)
    # 头端：带洞的软垫，绕截面一圈放样
    rows = []
    for t in range(17):
        ang = 2 * math.pi * t / 16
        c, s = math.cos(ang), math.sin(ang)
        f, h = 0.5 + 0.5 * math.copysign(abs(c) ** 0.6, c), 0.5 + 0.5 * math.copysign(abs(s) ** 0.6, s)
        inner, outer = ering(0, 0.815, 0, 0.075, 0.090, 40, 2.3), ering(0, 0.825, 0, 0.215, 0.172, 40, 3.2)
        rows.append([Vector((i.x + (o.x - i.x) * f, i.y + (o.y - i.y) * f, 0.625 + 0.09 * h)) for i, o in zip(inner, outer)])
    loft(a, rows, "LeatherGreen", False, False, smooth=70)
    for s in (-1, 1):
        a.rod((s * 0.12, 0.60, 0.622), (s * 0.12, 0.92, 0.622), 0.008, "Chrome")
    a.cloth((0.98, 0.62), (0.0, -0.47, 0.78), [(-0.36, 0.36, -0.995, 0.645, 0.5, 0.728)], "CottonWhite", res=0.035, frames=50, thick=0.010, stiff=1.2, crumple=0.015)
    a.cushion((0, -0.62, 0.755), (0.30, 0.24, 0.045), "CottonTeal", puff=0.008, round_=0.018, wrinkle=0.005)
    a.hit(-0.365, 0.365, -0.99, 0.65, 0.52, 0.735)
    a.hit(-0.21, 0.21, 0.65, 0.99, 0.60, 0.72)
    for sx in (-1, 1):
        a.hit(sx * 0.29 - 0.03, sx * 0.29 + 0.03, -0.83, 0.73, 0.0, 0.58)


@asset("FoldScreen", (0.45, 1.60, 1.75))
def fold_screen(a):
    """四扇折屏：木框、上半格子糊纸、下半布面。"""
    L, H, ang = 0.555, 1.75, 48
    wood = "WalnutDark"
    for i in range(4):
        s = 1 if i % 2 == 0 else -1
        with a.at((0, (i - 1.5) * 0.390, 0), (0, 0, s * ang)):
            for k in (-1, 1):
                a.box((0, k * (L / 2 - 0.016), H / 2 + 0.004), (0.026, 0.032, H - 0.008), wood, bevel=0.003, grain="z")
                a.cyl((0, k * (L / 2 - 0.016), 0), (0, k * (L / 2 - 0.016), 0.012), 0.010, "Rubber", seg=10)
            for z, h in ((0.10, 0.05), (0.62, 0.035), (H - 0.045, 0.05)):
                a.box((0, 0, z), (0.024, L - 0.064, h), wood, bevel=0.003, grain="y")
            a.box((0, 0, 0.365), (0.008, L - 0.06, 0.48), "LinenRust", bevel=0.001)                                  # 下格布面+细边框
            for f in (-1, 1):
                for k in (-1, 1):
                    a.box((f * 0.007, k * (L / 2 - 0.052), 0.365), (0.006, 0.006, 0.45), "Brass", bevel=0.001, seg=1)
                    a.box((f * 0.007, 0, 0.365 + k * 0.222), (0.006, L - 0.11, 0.006), "Brass", bevel=0.001, seg=1)
            a.box((0, 0, 1.165), (0.004, L - 0.06, 1.06), "LinenWhite", bevel=0.001)                                    # 纸
            if i in (1, 2):                                                                                          # 中间两扇山水画，两面都有
                for f, face in ((1, "+x"), (-1, "-x")):
                    a.picture("Posters/art0", (f * 0.0035, 0, 1.13), 0.485, 0.62, face=face)
                for z in (0.80, 1.46, 1.58):
                    a.box((0, 0, z), (0.016, L - 0.064, 0.010), wood, bevel=0.001, seg=1)
                for k in range(1, 6):
                    a.box((0, -L / 2 + 0.032 + k * (L - 0.064) / 6, 1.52), (0.014, 0.008, 0.11), wood, bevel=0.001, seg=1)
                    a.box((0, -L / 2 + 0.032 + k * (L - 0.064) / 6, 0.72), (0.014, 0.008, 0.15), wood, bevel=0.001, seg=1)
            else:
                for k in range(1, 4):
                    a.box((0, -L / 2 + 0.032 + k * (L - 0.064) / 4, 1.165), (0.016, 0.009, 1.06), wood, bevel=0.001, seg=1)
                for k in range(1, 8):
                    a.box((0, 0, 0.64 + k * 1.05 / 8), (0.015, L - 0.064, 0.009), wood, bevel=0.001, seg=1)
            a.hit(-0.013, 0.013, -L / 2, L / 2, 0.0, H)
    for i in range(3):                                         # 合页
        x = -0.200 if i % 2 == 0 else 0.200
        for z in (0.25, 0.90, 1.55):
            a.cyl((x, (i - 1) * 0.390, z - 0.03), (x, (i - 1) * 0.390, z + 0.03), 0.008, "Brass", seg=12)


@asset("FootSpaChair", (1.30, 0.80, None))
def foot_spa_chair(a):
    """足疗椅：软包躺椅+前面泡脚桶。"""
    a.span(-0.42, 0.24, -0.34, 0.34, 0.0, 0.07, "WalnutDark", bevel=0.003)
    a.cushion((-0.09, 0, 0.21), (0.70, 0.74, 0.29), "VelvetTeal", puff=0.004, round_=0.035, wrinkle=0.002, res=0.07)
    for s in (-1, 1):                                          # 宽扶手，木台面
        a.cushion((-0.11, s * 0.320, 0.40), (0.72, 0.155, 0.40), "VelvetTeal", puff=0.010, round_=0.045, wrinkle=0.003, piping="VelvetTeal", res=0.05)
        a.box((-0.02, s * 0.320, 0.609), (0.44, 0.135, 0.020), "Walnut", bevel=0.006, seg=3)
    a.cushion((-0.02, 0, 0.405), (0.60, 0.485, 0.17), "VelvetTeal", puff=0.030, round_=0.05, piping="VelvetTeal", dent=0.018, wrinkle=0.004)
    with a.at((-0.30, 0, 0.42), (0, -24, 0)):                   # 靠背竖向缝线
        a.cushion((-0.055, 0, 0.33), (0.74, 0.62, 0.12), "VelvetTeal", puff=0.010, round_=0.045, rot=(0, 90, 0), wrinkle=0.003, res=0.06)
        for k in range(4):
            a.cushion((0.020, (k - 1.5) * 0.140, 0.31), (0.60, 0.144, 0.10), "VelvetTeal", puff=0.022, round_=0.035, rot=(0, 90, 0), wrinkle=0.002, res=0.04)
        a.cushion((0.060, 0, 0.585), (0.18, 0.40, 0.10), "LinenWhite", puff=0.022, round_=0.035, rot=(0, 90, 0), wrinkle=0.004)
    a.cloth((0.56, 0.40), (0.06, 0, 0.56), [(-0.30, 0.268, -0.235, 0.235, 0.2, 0.505)], "CottonWhite", res=0.03, frames=40, thick=0.009, stiff=0.8, floor=False)
    mug(a, 0.06, 0.315, 0.619, "GlossMint")
    # 泡脚桶：木桶箍铜圈，水面+花瓣
    cx, n = 0.455, 22
    for k in range(n):
        t0, t1 = 2 * math.pi * (k + 0.04) / n, 2 * math.pi * (k + 0.96) / n
        poly = [(cx + 0.190 * math.cos(t0), 0.235 * math.sin(t0)), (cx + 0.190 * math.cos(t1), 0.235 * math.sin(t1)), (cx + 0.168 * math.cos(t1), 0.212 * math.sin(t1)), (cx + 0.168 * math.cos(t0), 0.212 * math.sin(t0))]
        a.prism(poly, 0.30, "Oak", plane="xy", offset=0.15, bevel=0.002, seg=1, grain="z")
    ellipse_loft(a, [(cx, 0, 0, 0.02), (cx, 0.180, 0.224, 0.02), (cx, 0.180, 0.224, 0.215), (cx, 0.0, 0.0, 0.2155)], "Water", seg=40)
    for z in (0.07, 0.235):
        a.tube([(cx + 0.1915 * math.cos(2 * math.pi * k / 40), 0.2365 * math.sin(2 * math.pi * k / 40), z) for k in range(40)], None, "Copper", closed=True, flat=(0.005, 0.022))
    for k in range(16):
        t, q = k * 2.4, 0.15 * math.sqrt((k + 1) / 17)
        a.leaf((cx + q * math.cos(t), 1.2 * q * math.sin(t), 0.2175), (math.cos(t * 1.7), math.sin(t * 1.7), 0.05), 0.030, 0.022, "FlowerRed" if k % 3 else "FlowerPink", droop=0.1, fold=0.1, seg=3)
    a.hit(-0.44, 0.26, -0.39, 0.39, 0.0, 0.47)
    for s in (-1, 1):
        a.hit(-0.46, 0.24, s * 0.32 - 0.07, s * 0.32 + 0.07, 0.47, 0.62)
    a.hit(-0.54, -0.36, -0.31, 0.31, 0.40, 1.12, rot=(0, -24, 0))
    a.hit(0.265, 0.645, -0.235, 0.235, 0.0, 0.30)


# ------------------------------------------------------------------ 照相馆
def tripod_base(a, cx, cy, hub, feet, mat="MetalBlack", tube=0.010, brace=0.45):
    """三脚灯架/相机架的腿：hub=腿根高度，feet=三只脚的(方位角度,半径)。"""
    for t, q in feet:
        t = math.radians(t)
        p = Vector((cx + q * math.cos(t), cy + q * math.sin(t), tube * 1.6))
        h = Vector((cx + 0.022 * math.cos(t), cy + 0.022 * math.sin(t), hub))
        a.rod(p, h, tube, mat, seg=12)
        a.sphere(p, tube * 1.55, "Rubber", seg=10)
        a.rod(p.lerp(h, brace), (cx, cy, 0.016 + (hub - 0.016) * brace * 0.72), tube * 0.6, mat, seg=8)


@asset("PhotoBackdrop", (1.60, 2.80, 2.32))
def photo_backdrop(a):
    """背景纸：两根灯架托三卷纸，一卷放下来拖到地面(+X方向)。"""
    sx = -0.60
    for s in (-1, 1):
        y = s * 1.345
        tripod_base(a, sx, y, 0.55, [(90 * s, 0.040), (180, 0.20), (0, 0.22)], "MetalBlack", 0.009)
        a.rod((sx, y, 0.10), (sx, y, 1.35), 0.015, "MetalBlack", seg=16)
        a.rod((sx, y, 1.35), (sx, y, 2.24), 0.011, "Alu", seg=16)
        a.cyl((sx, y, 1.32), (sx, y, 1.39), 0.021, "PlasticBlack", seg=16)
        a.rod((sx, y, 1.355), (sx + 0.05, y, 1.355), 0.006, "PlasticBlack")
        a.box((sx, y, 2.22), (0.11, 0.024, 0.19), "MetalBlack", bevel=0.004)                         # 三钩挂架
        for x, z in ((-0.045, 2.15), (0.045, 2.15), (0.0, 2.28)):
            a.cyl((sx + x, y - 0.018, z), (sx + x, y + 0.018, z), 0.018, "PlasticBlack", seg=16)
        for k in (-1, 1):                                      # 沙袋压脚
            a.cushion((sx - 0.10, y + k * 0.028, 0.095), (0.15, 0.050, 0.13), "LinenCharcoal", puff=0.008, round_=0.022, wrinkle=0.010)
    for x, z, m, r in ((-0.045, 2.15, "LacPink", 0.036), (0.045, 2.15, "LacSage", 0.034), (0.0, 2.28, "LacNavy", 0.036)):
        a.cyl((sx + x, -1.27, z), (sx + x, 1.27, z), r, m, seg=28, bevel=0.001)
        a.rod((sx + x, -1.35, z), (sx + x, 1.35, z), 0.013, "Alu", seg=14)
    x0, R = sx + 0.079, 0.42                                   # 放下来的纸
    l1, l2, l3 = 2.15 - R, R * math.pi / 2, 0.80 - (x0 + R)
    T = l1 + l2 + l3

    def paper(u, v):
        d = v * T
        y = (u - 0.5) * 2.52
        w = 0.004 * math.sin(y * 2.1 + d * 1.3)
        if d < l1:
            return x0 + w * d / l1, y, 2.15 - d
        if d < l1 + l2:
            t = (d - l1) / R
            return x0 + R * (1 - math.cos(t)) + w * (1 - t / 1.571), y, 0.003 + R * (1 - math.sin(t))
        return x0 + R + (d - l1 - l2), y, 0.003
    sheet(a, paper, 16, 40, "LacSage", 0.003)
    for s in (-1, 1):                                          # 地上两条胶带，上沿两个夹子
        a.box((0.73, s * 1.10, 0.0060), (0.12, 0.05, 0.0012), "LinenCharcoal", bevel=0, rot=(0, 0, 12 * s))
        a.box((x0, s * 1.02, 2.105), (0.035, 0.03, 0.06), "PlasticOrange", bevel=0.004)
    a.tube([(sx + 0.045, 1.315, 2.12), (sx + 0.05, 1.318, 1.5), (sx + 0.045, 1.315, 0.95), (sx + 0.035, 1.312, 1.5), (sx + 0.03, 1.315, 2.12)], 0.003, "PlasticWhite", seg=6, fillet=0.05)     # 拉珠链
    for s in (-1, 1):
        a.hit_capsule((sx, s * 1.345, 0.05), (sx, s * 1.345, 2.22), 0.03)
    a.hit(sx - 0.08, x0 + 0.03, -1.27, 1.27, 0.35, 2.30)
    a.hit(x0 - 0.02, x0 + 0.14, -1.26, 1.26, 0.0, 0.35)


@asset("Softbox", (0.90, 0.90, 2.10))
def softbox(a):
    """八角柔光箱+影室灯+灯架，朝+X略俯。"""
    cx = -0.05
    tripod_base(a, cx, 0, 0.60, [(0, 0.56), (120, 0.50), (240, 0.50)], "MetalBlack", 0.010)
    a.rod((cx, 0, 0.16), (cx, 0, 1.05), 0.016, "MetalBlack", seg=16)
    a.rod((cx, 0, 1.05), (cx, 0, 1.71), 0.012, "Alu", seg=16)
    a.cyl((cx, 0, 1.01), (cx, 0, 1.09), 0.023, "PlasticBlack", seg=16)
    a.rod((cx, 0, 1.05), (cx, 0.055, 1.05), 0.007, "PlasticBlack")
    a.box((cx, 0, 1.675), (0.05, 0.05, 0.10), "PlasticBlack", bevel=0.008)
    with a.at((cx, 0, 1.75), (0, 12, 0)):
        with a.at((0, 0, 0), (0, 90, 0)):
            a.cyl((0, 0, -0.27), (0, 0, 0.08), 0.062, "PlasticDark", seg=32, bevel=0.010)                 # 灯头
            a.cyl((0, 0, -0.273), (0, 0, -0.265), 0.050, "GrilleDark", seg=28)
            a.cyl((0, 0, 0.07), (0, 0, 0.105), 0.085, "Alu", seg=32, bevel=0.004)
            R, Z = 0.435, 0.40
            rows = []                                          # 八角黑布罩
            for r, z in ((0.080, 0.085), (0.20, 0.175), (0.31, 0.265), (0.395, 0.345), (R, Z), (R, Z + 0.035), (R - 0.008, Z + 0.035), (R - 0.010, Z)):
                rows.append([Vector((r * math.cos(math.pi * (k + 0.5) / 4), r * math.sin(math.pi * (k + 0.5) / 4), z)) for k in range(8)])
            loft(a, rows, "LinenCharcoal", True, True, smooth=12)
            a.prism([((R - 0.010) * math.cos(math.pi * (k + 0.5) / 4), (R - 0.010) * math.sin(math.pi * (k + 0.5) / 4)) for k in range(8)], 0.004, "LightPanel", plane="xy", offset=Z + 0.016, bevel=0)
            for k in range(8):                                 # 撑杆和边角搭扣
                t = math.pi * (k + 0.5) / 4
                c, s = math.cos(t), math.sin(t)
                a.rod((0.085 * c, 0.085 * s, 0.092), (0.400 * c, 0.400 * s, 0.343), 0.004, "Alu", seg=8)
                a.box((R * 0.995 * c, R * 0.995 * s, Z + 0.016), (0.014, 0.05, 0.034), "PlasticBlack", bevel=0.003, rot=(0, 0, math.degrees(t)))
        a.tube([(-0.25, 0.02, -0.04), (-0.26, 0.02, -0.25), (-0.08, 0.02, -0.62), (-0.02, 0.018, -0.9)], 0.004, "Rubber", seg=6, fillet=0.1)
    a.hit_capsule((cx, 0, 0.08), (cx, 0, 1.64), 0.035)
    a.hit(cx + 0.06, cx + 0.40, -0.40, 0.40, 1.33, 2.08, rot=(0, 12, 0))


@asset("CameraTripod", (0.75, 0.75, 1.50))
def camera_tripod(a):
    """单反+三脚架，镜头朝+X。"""
    feet = ((0, 0.47), (121, 0.425), (239, 0.425))
    tripod_base(a, 0, 0, 1.02, feet, "MetalBlack", 0.013, brace=0.42)
    for t, q in feet:                                          # 腿上的旋锁套和海绵套
        t = math.radians(t)
        p, h = Vector((q * math.cos(t), q * math.sin(t), 0.021)), Vector((0.022 * math.cos(t), 0.022 * math.sin(t), 1.02))
        for k in (0.30, 0.62):
            a.cyl(p.lerp(h, k), p.lerp(h, k + 0.045), 0.018, "PlasticBlack", seg=14, bevel=0.003)
        a.cyl(p.lerp(h, 0.72), p.lerp(h, 0.92), 0.0175, "RubberGrey", seg=14, bevel=0.003)
    a.cyl((0, 0, 0.99), (0, 0, 1.055), 0.045, "PlasticDark", seg=28, bevel=0.006)
    a.rod((0, 0, 0.30), (0, 0, 1.22), 0.013, "Alu", seg=16)
    a.cyl((0, 0, 1.05), (0, 0, 1.09), 0.022, "PlasticBlack", seg=18)
    a.cyl((0, 0, 1.20), (0, 0, 1.235), 0.030, "PlasticDark", seg=24, bevel=0.004)                        # 云台
    a.sphere((0, 0, 1.262), 0.026, "Steel", seg=20)
    a.box((0, 0, 1.262), (0.036, 0.064, 0.044), "PlasticDark", bevel=0.008)
    a.cyl((0, 0.032, 1.262), (0, 0.062, 1.262), 0.011, "PlasticBlack", seg=14)
    a.box((0, 0, 1.300), (0.062, 0.066, 0.016), "PlasticDark", bevel=0.003)
    a.tube([(-0.02, -0.02, 1.25), (-0.18, -0.05, 1.16)], 0.006, "Steel", seg=10)
    a.cyl((-0.12, -0.039, 1.194), (-0.20, -0.054, 1.149), 0.013, "Rubber", seg=14, bevel=0.004)
    z = 1.309
    a.box((0, 0.005, z + 0.048), (0.060, 0.140, 0.095), "PlasticBlack", bevel=0.014, seg=4)               # 机身
    a.box((0.022, -0.052, z + 0.045), (0.050, 0.038, 0.088), "Rubber", bevel=0.014, seg=4)
    a.prism([(-0.036, 0), (0.036, 0), (0.020, 0.036), (-0.020, 0.036)], 0.070, "PlasticBlack", plane="yz", offset=0.002, bevel=0.010, seg=3, loc=(0, 0.005, z + 0.090))
    a.box((-0.034, 0.005, z + 0.113), (0.012, 0.036, 0.024), "Rubber", bevel=0.005)
    a.box((-0.004, 0.005, z + 0.128), (0.022, 0.020, 0.004), "Steel", bevel=0.001)
    a.cyl((0.0, -0.045, z + 0.093), (0.0, -0.045, z + 0.104), 0.013, "PlasticDark", seg=18)
    a.cyl((0.026, -0.052, z + 0.088), (0.028, -0.052, z + 0.096), 0.007, "Chrome", seg=14)
    a.cyl((0.0, 0.058, z + 0.093), (0.0, 0.058, z + 0.103), 0.014, "PlasticDark", seg=18)
    a.picture("Screens/desk0", (-0.0308, 0.012, z + 0.045), 0.078, 0.052, face="-x")
    with a.at((0.028, 0.005, z + 0.048), (0, 90, 0)):
        a.lathe([(0, 0), (0.036, 0), (0.038, 0.004), (0.038, 0.030), (0.041, 0.033), (0.041, 0.072), (0.039, 0.075), (0.039, 0.100), (0.0435, 0.104), (0.0435, 0.138), (0.0415, 0.138), (0.0365, 0.112), (0.0345, 0.108), (0.0, 0.098)], "PlasticBlack", seg=36, smooth=35)
        a.lathe([(0.0350, 0.108), (0.020, 0.114), (0, 0.117)], "GlassDark", seg=28, smooth=80)
        a.lathe([(0.0412, 0.066), (0.0416, 0.069), (0.0412, 0.072)], "GlossRed", seg=36)
        for k in range(36):
            t = 2 * math.pi * k / 36
            a.box((0.0412 * math.cos(t), 0.0412 * math.sin(t), 0.050), (0.0016, 0.0036, 0.022), "Rubber", bevel=0, rot=(0, 0, math.degrees(t)))
    a.tube([(0.0, 0.078, z + 0.085), (-0.02, 0.10, z + 0.02), (-0.03, 0.085, z - 0.13), (-0.03, -0.06, z - 0.15), (-0.02, -0.095, z + 0.02), (0.0, -0.070, z + 0.085)], None, "LeatherBrown", flat=(0.020, 0.003), fillet=0.05)     # 背带
    a.hit_capsule((0, 0, 0.45), (0, 0, 1.25), 0.06)
    a.hit(-0.04, 0.16, -0.075, 0.08, 1.24, 1.45)
    for t in (0, 121, 239):
        t = math.radians(t)
        a.hit_capsule((0.40 * math.cos(t), 0.40 * math.sin(t), 0.05), (0.04 * math.cos(t), 0.04 * math.sin(t), 0.95), 0.025)


@asset("Stool_A", (0.38, 0.38, 0.50))
def stool_a(a):
    """圆木凳。"""
    a.prism([(0.186 * math.cos(t * math.pi / 32), 0.186 * math.sin(t * math.pi / 32)) for t in range(64)], 0.036, "Oak", plane="xy", offset=0.482, bevel=0.012, seg=5, smooth=60)
    for k in range(4):
        t = math.pi * (k / 2 + 0.25)
        c, s = math.cos(t), math.sin(t)
        a.cyl((0.178 * c, 0.178 * s, 0.0016), (0.118 * c, 0.118 * s, 0.465), 0.012, "Oak", r2=0.018, seg=18)
        t2 = t + math.pi / 2
        q, z = (0.154, 0.19) if k % 2 == 0 else (0.147, 0.24)
        a.rod((q * c, q * s, z), (q * math.cos(t2), q * math.sin(t2), z), 0.0085, "Oak", seg=12)
    for t in (0, 45):                                          # 两块错45度，贴着圆
        a.hit(-0.170, 0.170, -0.075, 0.075, 0.44, 0.50, rot=(0, 0, t))
        a.hit(-0.170, 0.170, -0.075, 0.075, 0.44, 0.50, rot=(0, 0, t + 90))
    a.hit(-0.14, 0.14, -0.14, 0.14, 0.0, 0.44)


# ------------------------------------------------------------------ 手机店
def phone(a, loc, rot=(0, 0, 0), screen="Screens/phone0", w=0.074, h=0.155, t=0.008, body="GlossBlack"):
    """手机/平板，屏幕朝+X，竖着，loc=下沿中心。"""
    with a.at(loc, rot):
        a.prism([(p, q + h / 2) for p, q in rounded(w, h, min(w, h) * 0.13)], t, body, plane="yz", bevel=0.002, seg=2, smooth=60)
        if screen:
            a.picture(screen, (t / 2 + 0.0005, 0, h / 2), w * 0.92, h * 0.955)
        a.box((-t / 2 - 0.001, w * 0.28, h * 0.86), (0.004, w * 0.28, h * 0.13), "PlasticDark", bevel=0.0015)


def phone_stand(a, x, y, z, rot=0.0, i=0):
    """亚克力底座+铝斜撑+手机+防盗线+价签。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.box((0, 0, 0.004), (0.10, 0.095, 0.008), "GlossWhite", bevel=0.003)
        a.prism([(-0.035, 0.008), (0.012, 0.008), (-0.018, 0.070), (-0.026, 0.070)], 0.034, "Alu", plane="xz", bevel=0.003)
        phone(a, (0.016, 0, 0.012), (0, -26, 0), "Screens/phone%d" % (i % 3), body=("GlossBlack", "GlossBlue", "Gold", "GlossWhite", "GlossMint")[i % 5])
        a.box((0.012, 0, 0.0125), (0.018, 0.05, 0.009), "Alu", bevel=0.002)
        a.tube([(-0.034, 0, 0.055), (-0.055, 0.004, 0.045), (-0.062, 0.008, 0.012), (-0.066, 0.012, 0.0)], 0.0022, "PlasticWhite", seg=6, fillet=0.02)
        with a.at((0.040, 0.0, 0.0082)):
            a.box((0.006, 0.066, 0.006), (0.030, 0.042, 0.010), "Glass", bevel=0.002)
            a.picture("Goods/label", (0.006, 0.066, 0.0118), 0.038, 0.026, face="+z")


@asset("PhoneTable", (0.90, 1.80, None))
def phone_table(a):
    """体验台：厚橡木台面，前后两排手机，中间平板和笔记本。"""
    for i in range(5):                                         # 拼板台面
        a.box((-0.36 + i * 0.18, 0, 0.775), (0.1788, 1.80, 0.05), "Oak", bevel=0.002, grain="y")
    for s in (-1, 1):                                          # 板式腿+横撑
        a.box((0, s * 0.80, 0.375), (0.82, 0.055, 0.75), "Oak", bevel=0.004, grain="z")
        a.box((0, s * 0.80, 0.008), (0.80, 0.05, 0.016), "MetalBlack", bevel=0.002)
    a.span(-0.36, 0.36, -0.773, 0.773, 0.64, 0.75, "LacWhite", bevel=0.002)
    for side in (0, 180):
        with a.at((0, 0, 0), (0, 0, side)):
            for i in range(3):
                a.door(0.3605, -0.773 + i * 0.5153, -0.2577 + i * 0.5153, 0.642, 0.748, "LacWhite", thick=0.014, handle="lip", hmat="Alu")
    a.span(-0.30, 0.30, -0.773, 0.773, 0.16, 0.185, "Oak", bevel=0.003, grain="y")                    # 下层板放包装盒
    for i in range(11):
        y = -0.68 + i * 0.135
        n = a.rnd.randrange(2, 5)
        for k in range(n):
            m = ("GlossWhite", "LacBlack", "GlossBlue", "LacTaupe")[(i // 2) % 4]
            with a.at((0.12 + a.rnd.uniform(-0.01, 0.01), y, 0.185 + k * 0.047), (0, 0, a.rnd.uniform(-4, 4))):
                a.box((0, 0, 0.0232), (0.19, 0.11, 0.045), m, bevel=0.002)
                a.box((0.0953, 0, 0.0232), (0.001, 0.075, 0.016), "LacGrey" if m != "LacTaupe" else "LacCream", bevel=0)
        a.box((-0.15, y, 0.245), (0.20, 0.12, 0.12), ("GlossWhite", "LacTaupe")[i % 2], bevel=0.003)
    z = 0.80
    k = 0
    for side in (0, 180):
        with a.at((0, 0, z), (0, 0, side)):
            for i in range(7):
                phone_stand(a, 0.32, -0.75 + i * 0.25, 0, a.rnd.uniform(-2, 2), k)
                k += 1
            for y in (-0.50, 0.02):                            # 平板斜架
                with a.at((0.11, y, 0)):
                    a.box((-0.03, 0, 0.006), (0.15, 0.16, 0.012), "Alu", bevel=0.004)
                    a.tube([(-0.07, 0, 0.01), (-0.06, 0, 0.09)], None, "Alu", flat=(0.05, 0.008))
                    with a.at((0.02, 0, 0.018), (0, -32, 0)):
                        a.prism([(p, q + 0.09) for p, q in rounded(0.25, 0.18, 0.012)], 0.007, "Alu", plane="yz", bevel=0.002, smooth=60)
                        a.picture("Screens/desk%d" % (k % 3), (0.0041, 0, 0.09), 0.232, 0.160)
    with a.at((0, 0.50, z), (0, 0, 8)):                         # 耳机架
        a.cyl((0, 0, 0), (0, 0, 0.012), 0.055, "Walnut", seg=32, bevel=0.003)
        a.rod((0, 0, 0.012), (0, 0, 0.14), 0.006, "Brass")
        a.tube([(0, 0.078 * math.cos(math.pi * t / 12), 0.072 + 0.078 * math.sin(math.pi * t / 12)) for t in range(13)], None, "PlasticBlack", flat=(0.018, 0.006))
        for s in (-1, 1):
            a.cyl((0, s * 0.062, 0.055), (0, s * 0.088, 0.055), 0.034, "PlasticBlack", seg=24, bevel=0.007)
            a.cyl((0, s * 0.050, 0.055), (0, s * 0.064, 0.055), 0.031, "LeatherBlack", seg=24, bevel=0.006)
            a.cyl((0, s * 0.087, 0.055), (0, s * 0.0895, 0.055), 0.020, "Copper", seg=20)
    a.hit(-0.45, 0.45, -0.90, 0.90, 0.64, 0.80)
    for s in (-1, 1):
        a.hit(-0.41, 0.41, s * 0.80 - 0.03, s * 0.80 + 0.03, 0.0, 0.64)
    a.hit(-0.30, 0.30, -0.77, 0.77, 0.15, 0.32)


def screwdriver(a, loc, rot, mat):
    with a.at(loc, rot):
        a.rod((0, 0, 0), (0, 0, 0.07), 0.0016, "Steel", seg=8)
        a.lathe([(0, 0.065), (0.0045, 0.067), (0.0060, 0.080), (0.0050, 0.100), (0.0060, 0.135), (0.0045, 0.148), (0, 0.149)], mat, seg=10)


@asset("RepairBench", (0.70, 1.40, 1.50))
def repair_bench(a):
    """手机维修台：坐在+X一侧；背后洞洞板挂工具，小抽屉柜，显微镜，拆开的手机。"""
    for s in (-1, 1):
        bar_frame(a, "MetalGrey", s * 0.64, -0.33, 0.33, 0.0, 0.715, 0.045, 0.035)
        a.box((-0.325, s * 0.64, 1.11), (0.03, 0.04, 0.78), "MetalGrey", bevel=0.003)
    a.box((-0.31, 0, 0.45), (0.025, 1.24, 0.05), "MetalGrey", bevel=0.003)
    a.span(-0.35, 0.35, -0.70, 0.70, 0.715, 0.75, "Birch", bevel=0.004, grain="y")
    a.span(0.350, 0.352, -0.695, 0.695, 0.718, 0.747, "PlasticDark", bevel=0.0005)
    a.span(-0.25, 0.28, 0.24, 0.615, 0.12, 0.70, "MetalGrey", bevel=0.004)                           # 吊柜
    for k in range(3):
        a.door(0.2805, 0.24, 0.615, 0.125 + k * 0.191, 0.314 + k * 0.191, "MetalBlue", handle="lip", hmat="Alu")
    a.span(-0.335, -0.325, -0.618, 0.618, 0.98, 1.44, "Grille", bevel=0.001)                             # 洞洞板
    for z in (0.975, 1.445):
        a.box((-0.328, 0, z), (0.026, 1.24, 0.022), "MetalGrey", bevel=0.003)
    a.box((-0.22, 0, 1.485), (0.24, 1.36, 0.03), "MetalGrey", bevel=0.004)                             # 顶灯
    a.box((-0.20, 0, 1.467), (0.14, 1.20, 0.010), "LightCool", bevel=0.003)
    for s in (-1, 1):
        a.box((-0.22, s * 0.64, 1.465), (0.20, 0.03, 0.03), "MetalGrey", bevel=0.003)
    for i in range(6):                                         # 挂着的钳子、剪刀
        y, m = -0.54 + i * 0.085, ("PlasticRed", "PlasticBlue", "PlasticYellow")[i % 3]
        a.rod((-0.325, y, 1.335), (-0.295, y, 1.340), 0.003, "Chrome", seg=8)
        for s in (-1, 1):
            a.tube([(-0.312, y + s * 0.004, 1.345), (-0.312, y + s * 0.016, 1.27), (-0.312, y + s * 0.012, 1.215)], 0.0055, m, seg=8, fillet=0.03)
            a.prism([(y + s * 0.0005, 1.335), (y + s * 0.011, 1.345), (y + s * 0.009, 1.375), (y + s * 0.0005, 1.405)], 0.007, "Steel", plane="yz", offset=-0.312, bevel=0.001, seg=1)
        a.cyl((-0.318, y, 1.342), (-0.306, y, 1.342), 0.007, "Steel", seg=12)
    for i in range(3):                                         # 挂盒
        y = -0.50 + i * 0.125
        a.prism([(-0.324, 1.03), (-0.25, 1.03), (-0.235, 1.085), (-0.324, 1.12)], 0.11, ("PlasticBlue", "PlasticYellow", "PlasticRed")[i], plane="xz", offset=y, bevel=0.005)
        a.box((-0.282, y, 1.086), (0.07, 0.095, 0.025), ("Copper", "SteelDark", "PlasticGrey")[i], bevel=0.004, rot=(0, 10, 0))
    # 小抽屉零件柜
    a.box((-0.25, 0.36, 0.90), (0.15, 0.56, 0.30), "PlasticDark", bevel=0.004)
    for r in range(5):
        for c in range(7):
            y, z = 0.36 - 0.231 + c * 0.077, 0.786 + r * 0.057
            m = "GlassBlue" if r > 1 else "PlasticGrey"
            a.box((-0.171, y, z), (0.012, 0.071, 0.051), m, bevel=0.002)
            a.box((-0.163, y, z + 0.010), (0.008, 0.026, 0.006), m, bevel=0.001, seg=1)
            a.box((-0.1645, y, z - 0.010), (0.001, 0.036, 0.014), "LinenWhite", bevel=0)
    z = 0.75
    a.box((0.10, -0.12, z + 0.0015), (0.44, 0.74, 0.003), "PlasticGreen", bevel=0.001)                 # 防静电垫+磁吸分格盘
    a.box((0.23, 0.14, z + 0.007), (0.13, 0.17, 0.008), "PlasticBlue", bevel=0.002)
    for i in range(4):
        for j in range(3):
            a.box((0.185 + j * 0.044, 0.08 + i * 0.040, z + 0.0113), (0.040, 0.036, 0.001), "LacWhite", bevel=0)
            if (i + j) % 2:
                for k in range(3):
                    a.cyl((0.175 + j * 0.044 + k * 0.009, 0.075 + i * 0.040 + (k % 2) * 0.008, z + 0.0117), (0.175 + j * 0.044 + k * 0.009, 0.075 + i * 0.040 + (k % 2) * 0.008, z + 0.0135), 0.0022, "Steel", seg=8)
    with a.at((0.17, -0.12, z + 0.0035), (0, 0, 8)):            # 拆开的手机：后壳+主板电池，旁边屏幕
        a.prism(rounded(0.155, 0.074, 0.010), 0.005, "Alu", plane="xy", offset=0.0025, bevel=0.0015, smooth=60)
        a.prism(rounded(0.148, 0.067, 0.008), 0.001, "PlasticBlack", plane="xy", offset=0.0055, bevel=0)
        a.box((0.02, 0.012, 0.0075), (0.085, 0.036, 0.003), "PlasticDark", bevel=0.001)
        a.picture("Goods/label", (0.02, 0.012, 0.0092), 0.030, 0.020, face="+z")
        a.box((-0.045, 0.0, 0.0070), (0.040, 0.058, 0.002), "PlasticGreen", bevel=0.0005)
        for i in range(6):
            a.box((-0.058 + 0.013 * (i % 3), -0.016 + 0.026 * (i // 3), 0.0086), (0.009, 0.011, 0.0016), "Steel" if i % 2 else "Black", bevel=0.0003, seg=1)
        a.box((0.02, -0.022, 0.0070), (0.09, 0.014, 0.002), "PlasticGreen", bevel=0.0005)
        a.cyl((-0.062, 0.022, 0.006), (-0.062, 0.022, 0.011), 0.006, "GlassDark", seg=14)
    with a.at((0.16, -0.235, z + 0.0035), (0, 0, -12)):
        a.prism(rounded(0.152, 0.071, 0.009), 0.003, "GlossBlack", plane="xy", offset=0.0015, bevel=0.0008, smooth=60)
        a.tube([(-0.06, 0.034, 0.003), (-0.065, 0.055, 0.006), (-0.05, 0.072, 0.003)], None, "Copper", flat=(0.012, 0.0008), fillet=0.01)
    for i in range(5):                                         # 螺丝刀架+散放的镊子
        screwdriver(a, (-0.02 + 0.0 * i, 0.10 + i * 0.026, z + 0.012), (0, 0, 0), ("PlasticRed", "PlasticBlue", "PlasticYellow", "PlasticGreen", "PlasticBlack")[i])
    a.box((-0.02, 0.152, z + 0.022), (0.035, 0.145, 0.040), "Walnut", bevel=0.004)
    screwdriver(a, (0.24, -0.02, z + 0.009), (0, 90, 120), "PlasticRed")
    for s in (-1, 1):
        a.tube([(0.10, -0.35, z + 0.006), (0.17, -0.35 + s * 0.007, z + 0.006), (0.225, -0.35 + s * 0.001, z + 0.006)], None, "Steel", flat=(0.006, 0.0014), fillet=0.02)
    # 体视显微镜
    with a.at((0.02, -0.12, z)):
        a.box((-0.10, 0, 0.012), (0.16, 0.20, 0.018), "LacWhite", bevel=0.006)
        a.rod((-0.13, 0, 0.02), (-0.13, 0, 0.36), 0.013, "Chrome", seg=18)
        a.box((-0.11, 0, 0.25), (0.08, 0.06, 0.075), "LacWhite", bevel=0.010, seg=3)
        for s in (-1, 1):
            a.cyl((-0.115, s * 0.030, 0.25), (-0.115, s * 0.052, 0.25), 0.020, "PlasticBlack", seg=20, bevel=0.003)
        a.cyl((0.0, 0, 0.17), (0.0, 0, 0.23), 0.030, "PlasticBlack", r2=0.040, seg=28)
        a.cyl((0.0, 0, 0.168), (0.0, 0, 0.1705), 0.024, "GlassBlue", seg=24)
        a.box((-0.005, 0, 0.265), (0.10, 0.10, 0.075), "LacWhite", bevel=0.018, seg=4)
        a.tube([(-0.065, 0, 0.25), (-0.04, 0, 0.25)], 0.02, "LacWhite")
        for s in (-1, 1):
            a.cyl((0.015, s * 0.031, 0.285), (0.070, s * 0.031, 0.360), 0.018, "LacWhite", seg=20, bevel=0.003)
            a.cyl((0.067, s * 0.031, 0.356), (0.084, s * 0.031, 0.379), 0.021, "Rubber", seg=20, bevel=0.003)
        a.lathe([(0.030, 0.158), (0.044, 0.158), (0.046, 0.164), (0.044, 0.172), (0.030, 0.172), (0.030, 0.158)], "PlasticBlack", seg=28)
        a.lathe([(0.032, 0.1572), (0.042, 0.1572)], "LightCool", seg=28)
    # 焊台+烙铁
    a.box((-0.22, -0.50, z + 0.055), (0.18, 0.15, 0.105), "PlasticDark", bevel=0.008)
    a.picture("Screens/clock", (-0.129, -0.515, z + 0.070), 0.075, 0.040)
    a.cyl((-0.130, -0.455, z + 0.065), (-0.112, -0.455, z + 0.065), 0.014, "PlasticGrey", seg=20)
    a.sphere((-0.129, -0.455, z + 0.030), 0.004, "LedRed", seg=8)
    a.cyl((0.03, -0.60, z), (0.03, -0.60, z + 0.012), 0.045, "MetalBlack", seg=24)
    a.tube([(0.03 + 0.016 * math.cos(t * 0.9), -0.60 + 0.016 * math.sin(t * 0.9), z + 0.02 + t * 0.0022) for t in range(42)], 0.0016, "Steel", seg=6)
    a.rod((0.03, -0.60, z + 0.05), (0.03, -0.60, z + 0.13), 0.003, "Copper")
    a.lathe([(0, 0.125), (0.008, 0.125), (0.010, 0.14), (0.0085, 0.22), (0.010, 0.25), (0, 0.255)], "PlasticBlue", seg=14, center=(0.03, -0.60, z))
    a.tube([(0.03, -0.60, z + 0.25), (0.02, -0.60, z + 0.30), (-0.08, -0.58, z + 0.22), (-0.10, -0.55, z + 0.06), (-0.14, -0.53, z + 0.03)], 0.004, "Rubber", seg=8, fillet=0.06)
    a.hit(-0.35, 0.35, -0.70, 0.70, 0.70, 0.75)
    a.hit(-0.25, 0.30, 0.24, 0.62, 0.12, 0.70)
    for s in (-1, 1):
        a.hit(-0.33, 0.33, s * 0.64 - 0.02, s * 0.64 + 0.02, 0.0, 0.70)
    a.hit(-0.35, -0.15, -0.66, 0.66, 0.75, 1.50)


# ------------------------------------------------------------------ 书店
def book_pile(a, x, y, z, n, cover, rot=0.0, w=0.21, d=0.15, t=0.022):
    """同一本书叠一摞，封面朝上(从+X看是正的)。"""
    edge = ("LacNavy", "LacRed", "LacNavy", "LacGreen", "LacGreen", "LacOrange", "LacTaupe", "LacOrange")[cover % 8]
    for i in range(n):
        with a.at((x + a.rnd.uniform(-0.003, 0.003), y + a.rnd.uniform(-0.003, 0.003), z + i * t), (0, 0, rot + a.rnd.uniform(-2.5, 2.5))):
            a.box((0.001, 0.002, t / 2), (w - 0.005, d - 0.004, t - 0.005), "Wax", bevel=0.001, seg=1)
            for k in (0.0013, t - 0.0016):
                a.box((0, 0, k), (w, d, 0.0024), edge, bevel=0.0006, seg=1)
            a.box((0, -d / 2 + 0.0012, t / 2), (w, 0.0024, t - 0.001), edge, bevel=0.0006, seg=1)
            if i == n - 1:
                a.picture("Books/cover%d" % cover, (0, 0, t + 0.0002), d * 0.985, w * 0.985, face="+z")


def book_out(a, x, y, z, cover, tilt=10, w=0.155, h=0.215):
    """封面朝外靠着的书，(x,y,z)=下沿中心。"""
    with a.at((x, y, z), (0, -tilt, 0)):
        a.picture("Books/cover%d" % cover, (0.0008, 0, h / 2), w, h)
        a.box((-0.010, 0, h / 2), (0.016, w - 0.006, h - 0.006), "Wax", bevel=0.001, seg=1)
        for k in (-0.0005, -0.0195):
            a.box((k - 0.0004, 0, h / 2), (0.002, w, h), ("LacNavy", "LacRed", "LacNavy", "LacGreen")[cover % 4], bevel=0.0005, seg=1)


@asset("TallBookcase", (0.35, 1.20, 2.30))
def tall_bookcase(a):
    """书店高书柜：满格书、一层封面朝外、顶上分区牌和灯。"""
    wood, w = "Walnut", 1.20
    for s in (-1, 1):
        a.box((-0.0125, s * (w / 2 - 0.015), 1.0675), (0.315, 0.030, 2.135), wood, bevel=0.003, grain="z")
    a.box((-0.0125, 0, 1.07), (0.305, 0.022, 1.94), wood, bevel=0.002, grain="z")
    a.span(-0.170, -0.160, -w / 2 + 0.02, w / 2 - 0.02, 0.08, 2.14, wood, bevel=0.0005, grain="z")
    a.span(-0.15, 0.12, -w / 2 + 0.03, w / 2 - 0.03, 0.0, 0.08, "LacCharcoal", bevel=0.002)
    levels = [0.08, 0.43, 0.76, 1.09, 1.42, 1.75]
    for z in levels + [2.06]:
        a.span(-0.160, 0.145, -w / 2 + 0.030, w / 2 - 0.030, z, z + 0.026, wood, bevel=0.002, grain="y")
        if z < 2.0:
            a.span(0.1455, 0.150, -w / 2 + 0.030, w / 2 - 0.030, z + 0.002, z + 0.024, "Brass", bevel=0.001)        # 黄铜标签轨
            for s in (-1, 1):
                a.box((0.151, s * 0.16, z + 0.013), (0.001, 0.07, 0.016), "LinenWhite", bevel=0)
    for c in (0, 1):
        y0, y1 = (-w / 2 + 0.034, -0.014) if c == 0 else (0.014, w / 2 - 0.034)
        for k, z in enumerate(levels):
            z += 0.0265
            if k == 3:                                         # 齐眉一层封面朝外
                for i in range(3):
                    cv = (i * 3 + c * 2 + 1) % 8
                    y = y0 + (i + 0.5) * (y1 - y0) / 3
                    book_out(a, 0.085, y, z, cv, 9)
                    book_out(a, 0.062, y + 0.004, z, cv, 9)
            else:
                end = row_of_books(a, 0.115, y0, y1 - a.rnd.choice((0.0, 0.0, 0.07, 0.16)), z, hmin=0.19, hmax=0.265)
                if y1 - end > 0.13:
                    book_pile(a, 0.0, (end + y1) / 2 + 0.01, z, a.rnd.randrange(3, 6), a.rnd.randrange(8), 0, 0.20, min(0.14, y1 - end - 0.02))
    a.span(-0.170, 0.160, -w / 2, w / 2, 2.135, 2.165, wood, bevel=0.005, grain="y")                    # 顶线+分区牌
    a.box((0.02, 0, 2.232), (0.030, 0.62, 0.135), "LacNavy", bevel=0.005)
    a.picture("Signs/quiet", (0.0362, 0, 2.232), 0.255, 0.121)
    for s in (-1, 1):
        a.box((0.0358, s * 0.215, 2.232), (0.002, 0.13, 0.004), "Brass", bevel=0.0005, seg=1)
        a.tube([(0.02, s * 0.47, 2.165), (0.02, s * 0.47, 2.25), (0.145, s * 0.47, 2.27)], 0.006, "Brass", seg=10, fillet=0.03)           # 小射灯
        a.lathe([(0.0, 0.0), (0.037, -0.035), (0.040, -0.035), (0.020, 0.015), (0, 0.02)], "Brass", seg=22, matrix=Matrix.Translation((0.150, s * 0.47, 2.262)) @ Matrix.Rotation(math.radians(25), 4, "Y"), smooth=50)
        a.sphere((0.143, s * 0.47, 2.246), 0.016, "LightPanel", seg=12)
    a.hit(-0.175, 0.150, -0.60, 0.60, 0.0, 2.17)


@asset("BookTable", (1.00, 1.60, None))
def book_table(a):
    """新书台：两层台面，一摞摞平放的书，中间小架子立着推荐书。"""
    a.prism(rounded(1.00, 1.60, 0.04), 0.035, "Oak", plane="xy", offset=0.7075, bevel=0.005, grain="y", smooth=60)
    for s in (-1, 1):
        a.box((s * 0.42, 0, 0.655), (0.022, 1.42, 0.07), "Oak", bevel=0.003)
        a.box((0, s * 0.72, 0.655), (0.82, 0.022, 0.07), "Oak", bevel=0.003)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.43, s * 0.73, 0.0008), (sx * 0.415, s * 0.715, 0.69), 0.020, "Oak", r2=0.034, seg=20)
    a.box((0, 0, 0.20), (0.74, 1.36, 0.022), "Oak", bevel=0.003, grain="y")
    for sx in (-1, 1):
        a.box((sx * 0.385, 0, 0.20), (0.05, 1.44, 0.03), "Oak", bevel=0.003, grain="y")
    for i in range(6):
        book_pile(a, 0.20, -0.55 + i * 0.22, 0.211, a.rnd.randrange(5, 10), (i * 5) % 8, 0)
        book_pile(a, -0.20, -0.55 + i * 0.22, 0.211, a.rnd.randrange(5, 10), (i * 3 + 2) % 8, 180)
    z = 0.725
    for k, x in enumerate((0.375, -0.375)):                     # 外圈两排
        for i in range(7):
            book_pile(a, x, -0.66 + i * 0.22, z, a.rnd.randrange(3, 8), (i * 3 + k * 4) % 8, 0 if x > 0 else 180)
    a.prism(rounded(0.44, 1.10, 0.02), 0.022, "Oak", plane="xy", offset=0.865, bevel=0.004, grain="y", smooth=60)       # 中间抬高一层
    for s in (-1, 1):
        a.box((0, s * 0.50, 0.79), (0.38, 0.022, 0.130), "Oak", bevel=0.002)
    for s in (-1, 1):
        for k, x in enumerate((0.11, -0.11)):
            for i in range(2):
                book_pile(a, x, s * (0.26 + i * 0.19), 0.876, a.rnd.randrange(2, 5), (i + k * 2 + (3 if s > 0 else 0)) % 8, 0 if x > 0 else 180)
    with a.at((0, 0, 0.876)):                                   # 推荐书架：两面
        a.box((0, 0, 0.006), (0.20, 0.22, 0.012), "Walnut", bevel=0.003)
        for side in (0, 180):
            with a.at((0, 0, 0), (0, 0, side)):
                a.box((0.030, 0, 0.11), (0.008, 0.18, 0.20), "Walnut", bevel=0.002, rot=(0, -14, 0))
                a.box((0.082, 0, 0.018), (0.008, 0.18, 0.016), "Walnut", bevel=0.002)
                book_out(a, 0.074, 0, 0.013, 5 if side else 0, 14)
    a.hit(-0.50, 0.50, -0.80, 0.80, 0.62, 0.80)
    a.hit(-0.22, 0.22, -0.55, 0.55, 0.80, 0.95)
    a.hit(-0.40, 0.40, -0.72, 0.72, 0.18, 0.36)
    for s in (-1, 1):
        a.hit(-0.45, 0.45, s * 0.73 - 0.03, s * 0.73 + 0.03, 0.0, 0.62)


# ------------------------------------------------------------------ 服装
def hanger(a, w=0.40, mat="Oak"):
    """衣架，挂钩中心在原点(横杆沿Y穿过)，衣架平面=XZ。"""
    a.tube([(0.015, 0, -0.006), (0.0155, 0, 0.008), (0, 0, 0.0165), (-0.0145, 0, 0.007), (-0.011, 0, -0.012), (0, 0, -0.026), (0, 0, -0.066)], 0.0018, "Chrome", seg=6, fillet=0.008)
    a.tube([(-w / 2 + 0.01, 0, -0.072 - w * 0.12), (0, 0, -0.072), (w / 2 - 0.01, 0, -0.072 - w * 0.12)], None, mat, flat=(0.012, 0.018), fillet=0.05)


def garment(a, kind, mat, w=0.42, L=0.70, trim=None, long_sleeve=True, front=-1):
    """挂着的一件衣服(衣架坐标系：肩线沿X，厚度沿Y，往下挂)。kind: shirt / tee / coat / dress。front=门襟朝-Y还是+Y。"""
    ph, f1 = a.rnd.uniform(0, 6), a.rnd.uniform(34, 48)
    sd = a.rnd.uniform(0, 50)
    fat = {"shirt": 1.0, "tee": 0.85, "coat": 1.5, "dress": 1.0}[kind]
    n, seg = 12, 26

    def hw(s):
        if kind == "dress":                                    # 收腰、下摆放开
            return w / 2 * (1.22 - 0.50 * math.exp(-((s - 0.60) / 0.20) ** 2) - 0.22 * s ** 1.5)
        return w / 2 * (1.03 - 0.05 * math.sin(math.pi * s) - 0.03 * s)

    def ht(s):
        return fat * (0.021 + 0.008 * math.sin(math.pi * min(1, s * 1.05)) - 0.018 * max(0, s - 0.82) / 0.18)

    def shoulder(x):
        return -0.080 - 0.21 * abs(x) - 0.9 * max(0, abs(x) - w / 2 + 0.03) ** 1.2
    rows = []
    for i in range(n + 1):
        s = i / n
        s = s if i < n - 2 else 1 - (n - i) * 0.045            # 肩部加密
        row = []
        for k in range(seg):
            t = 2 * math.pi * k / seg
            c, q = math.cos(t), math.sin(t)
            x = hw(s) * math.copysign(abs(c) ** 0.75, c)
            y = ht(s) * math.copysign(abs(q) ** 0.8, q)
            loose = (1 - s) ** 0.7 * min(1.0, abs(x) / 0.05)
            y += loose * ((0.016 if kind == "dress" else 0.009) * math.sin(x * f1 + ph) + 0.010 * wob(x * 7, s * 3, sd))
            y += 0.004 * wob(x * 18, s * 9, sd + 3) * (1 - s)
            zh = shoulder(0) - L + 0.006 * math.sin(x * f1 * 0.5 + ph)
            row.append(Vector((x, y, zh + (shoulder(x) - zh) * s)))
        rows.append(row)
    loft(a, rows, mat, smooth=75)
    sl = 0 if kind == "dress" and not long_sleeve else (0.56 if long_sleeve else 0.20)
    if sl:                                                     # 袖子：从肩点垂下，略外张
        for sx in (-1, 1):
            rr, m = [], 10 if long_sleeve else 5
            top = shoulder(w / 2 - 0.02) - 0.004
            for i in range(m + 1):
                t = i / m
                out = 0.018 + (0.030 if long_sleeve else 0.055) * t ** 0.8 + 0.010 * math.sin(t * 3 + ph)
                rx = (0.058 - 0.020 * t) * fat ** 0.4 * min(1.0, 0.45 + t * 5)
                ry = (0.017 + 0.004 * math.sin(t * 9 + ph)) * fat ** 0.7 * min(1.0, 0.55 + t * 4)
                z = top + 0.010 - sl * t
                ring = ering(sx * (w / 2 - 0.045 + out), 0.006 * math.sin(t * 4 + ph), z, rx, ry, 14, 2.2)
                for p in ring:
                    p.z -= (abs(p.x) - w / 2 + 0.03) * (0.5 if t < 0.15 else 0.12)
                    p.y += 0.0035 * wob(p.x * 20, p.z * 16, sd)
                rr.append(ring)
            loft(a, rr, mat, smooth=75)
            if long_sleeve and trim:
                cx = sx * (w / 2 - 0.045 + 0.048 + 0.010 * math.sin(3 + ph))
                loft(a, [ering(cx, 0.006 * math.sin(4 + ph), top + 0.010 - sl + dz, 0.040 * fat ** 0.4, 0.020 * fat ** 0.7, 14, 2.2) for dz in (0.000, 0.045)], trim, smooth=60)
    zt = shoulder(0)
    if kind in ("shirt", "coat"):                              # 翻领
        c = trim or mat
        r = 0.062 if kind == "coat" else 0.054
        loft(a, [ering(0, 0.002 * front, zt + dz, rx, ry, 20) for dz, rx, ry in ((-0.030, r + 0.012, 0.030 * fat ** 0.4), (0.012, r, 0.024 * fat ** 0.3), (0.018, r - 0.004, 0.022), (0.012, r - 0.010, 0.018), (-0.02, r - 0.012, 0.016))], c, False, False, smooth=60)
        for sx in (-1, 1):
            hh = 0.17 if kind == "coat" else 0.050
            y = front * (ht(0.88) + 0.004)
            a.prism([(sx * 0.004, zt - 0.030 - hh), (sx * (0.085 if kind == "coat" else 0.052), zt - 0.055), (sx * 0.054, zt - 0.004), (sx * 0.022, zt - 0.010)], 0.005, c, plane="xz", offset=y, bevel=0.0015, seg=1)

        def placket(u, v):
            s = 0.02 + v * 0.80
            zh = zt - L
            return (u - 0.5) * 0.030, front * (ht(s) + 0.0025 + 0.003 * wob(0, s * 9, sd)), zh + (zt - zh) * s
        sheet(a, placket, 2, 10, mat, 0.002)
        for i in range(3 if kind == "coat" else 5):
            s = 0.80 - i * (0.17 if kind == "coat" else 0.15)
            a.cyl((0.0 if kind == "shirt" else 0.012, front * (ht(s) + 0.002), zt - L + L * s), (0.0 if kind == "shirt" else 0.012, front * (ht(s) + 0.0065), zt - L + L * s), 0.0095 if kind == "coat" else 0.005, "PlasticBlack" if kind == "coat" else "LacWhite", seg=10)
        if kind == "coat":                                     # 口袋盖
            for sx in (-1, 1):
                a.box((sx * w * 0.27, front * (ht(0.35) + 0.010), zt - L * 0.63), (0.11, 0.008, 0.045), mat, bevel=0.003, rot=(0, sx * 6, 0))
    else:
        loft(a, [ering(0, 0, zt + dz, rx, ry, 18) for dz, rx, ry in ((-0.022, 0.078, 0.021), (-0.002, 0.068, 0.019), (0.000, 0.063, 0.016), (-0.012, 0.062, 0.013))], trim or mat, False, False, smooth=60)
        if kind == "dress":                                    # 腰带
            z = zt - L + L * 0.60
            rx = hw(0.60) + 0.004
            loft(a, [ering(0, 0, z + dz, rx, ht(0.60) + 0.007, 22, 2.6) for dz in (-0.016, 0.016)], trim or "LeatherBrown", smooth=60)


def trousers_hung(a, mat, w=0.36, L=0.95):
    """夹在裤架上的长裤，对折挂。"""
    a.tube([(0.015, 0, -0.006), (0.0155, 0, 0.008), (0, 0, 0.0165), (-0.0145, 0, 0.007), (-0.011, 0, -0.012), (0, 0, -0.026), (0, 0, -0.07)], 0.0018, "Chrome", seg=6, fillet=0.008)
    a.rod((-w / 2, 0, -0.07), (w / 2, 0, -0.07), 0.004, "Chrome")
    for sx in (-1, 1):
        a.box((sx * w * 0.36, 0, -0.085), (0.018, 0.020, 0.040), "Chrome", bevel=0.003)
    for sx in (-1, 1):
        rows = []
        for i in range(10):
            t = i / 9
            rows.append(ering(sx * (w * 0.25 + 0.006 * t), 0.004 * math.sin(t * 5 + sx), -0.095 - L * t, w * (0.255 - 0.085 * t), 0.015 - 0.003 * t + 0.002 * math.sin(t * 8), 16, 2.6))
        loft(a, rows, mat, smooth=70)
    a.box((0, 0, -0.112), (w * 1.02, 0.036, 0.036), mat, bevel=0.010, seg=3)


def folded(a, x, y, z, mat, rot=0.0, w=0.27, d=0.32, t=0.032, collar=False, trim=None):
    """叠好的一件上衣，领口朝-X，折边朝+X。"""
    with a.at((x, y, z), (0, 0, rot)):
        a.cushion((0, 0, t * 0.27), (d, w, t * 0.54), mat, puff=0.002, round_=0.008, wrinkle=0.002, res=0.07)
        a.cushion((-0.003, 0, t * 0.74), (d - 0.006, w - 0.004, t * 0.54), mat, puff=0.003, round_=0.008, wrinkle=0.002, res=0.07)
        a.cyl((d / 2 - 0.013, -w / 2 + 0.004, t / 2), (d / 2 - 0.013, w / 2 - 0.004, t / 2), t * 0.49, mat, seg=12, bevel=0.005)
        if collar:
            c = trim or mat
            loft(a, [[Vector((-d / 2 + 0.050 + r * 0.75 * math.cos(q * math.pi / 8), r * math.sin(q * math.pi / 8), t + dz)) for q in range(16)] for r, dz in ((0.052, -0.004), (0.046, 0.010), (0.041, 0.012), (0.036, 0.009), (0.032, -0.004))], c, False, False, smooth=70)
            a.box((0.02, 0, t + 0.0022), (d * 0.62, 0.022, 0.0025), c, bevel=0.001, seg=1)
            for i in range(3):
                a.cyl((-0.05 + i * 0.065, 0, t + 0.002), (-0.05 + i * 0.065, 0, t + 0.0055), 0.005, "LacWhite", seg=8)


SHIRTS = ["CottonWhite", "CottonBlue", "CottonNavy", "CottonSage", "LinenBeige", "CottonPink", "CottonBlack", "LinenRust", "CottonTeal", "CottonYellow", "LinenGrey", "CottonRose", "CottonDenim", "CottonKhaki", "CottonRed"]


def straight_rail(a):
    """直排衣架：方管架+横杆+底板+脚轮。"""
    for s in (-1, 1):
        y = s * 0.715
        a.box((0, y, 0.095), (0.56, 0.034, 0.030), "MetalBlack", bevel=0.004)
        a.box((0, y, 0.84), (0.030, 0.030, 1.48), "MetalBlack", bevel=0.004)
        a.prism([(-0.12, 0.11), (0.12, 0.11), (0.015, 0.22), (-0.015, 0.22)], 0.006, "MetalBlack", plane="xz", offset=y, bevel=0.001)
        for sx in (-1, 1):
            a.cyl((sx * 0.25, y - 0.011, 0.033), (sx * 0.25, y + 0.011, 0.033), 0.033, "Rubber", seg=20, bevel=0.005)
            a.cyl((sx * 0.25, y - 0.013, 0.033), (sx * 0.25, y + 0.013, 0.033), 0.016, "PlasticGrey", seg=14)
            for k in (-1, 1):
                a.box((sx * 0.25, y + k * 0.016, 0.058), (0.024, 0.003, 0.060), "Chrome", bevel=0.001)
    a.rod((0, -0.73, 1.555), (0, 0.73, 1.555), 0.0135, "Brass", seg=18)
    for s in (-1, 1):
        a.cyl((0, s * 0.728, 1.555), (0, s * 0.745, 1.555), 0.022, "Brass", seg=20, bevel=0.003)
        a.hit(-0.28, 0.28, s * 0.715 - 0.02, s * 0.715 + 0.02, 0.0, 0.12)
        a.hit(-0.02, 0.02, s * 0.715 - 0.02, s * 0.715 + 0.02, 0.12, 1.58)
    for i in range(5):
        a.box((-0.20 + i * 0.10, 0, 0.122), (0.086, 1.47, 0.018), "Oak", bevel=0.002, grain="y")


@asset("RackStraight_A", (0.60, 1.50, None))
def rack_a(a):
    """衬衫和T恤。"""
    straight_rail(a)
    y, i = -0.63, 0
    while y < 0.64:
        m = SHIRTS[(i // 2 * 4 + 1) % len(SHIRTS)]
        with a.at((0, y, 1.555), (0, 0, a.rnd.uniform(-7, 7))):
            hanger(a, 0.40)
            tee = (i // 4) % 2 == 1
            garment(a, "tee" if tee else "shirt", m, w=a.rnd.uniform(0.40, 0.43), L=a.rnd.uniform(0.66, 0.74), long_sleeve=not tee, trim=None)
        y += a.rnd.uniform(0.062, 0.076)
        i += 1
    a.hit(-0.25, 0.25, -0.67, 0.67, 0.78, 1.50)
    for k in range(4):                                         # 底板上叠的牛仔裤和鞋盒
        for q in range(3 + k % 2):
            folded(a, 0.02, -0.52 + k * 0.30, 0.131 + q * 0.036, ("CottonDenim", "CottonKhaki", "CottonNavy", "CottonGrey")[k], 0, 0.25, 0.32, 0.036)
    a.box((0.0, 0.60, 0.195), (0.32, 0.20, 0.125), "LacCream", bevel=0.003)
    a.box((0.0, 0.60, 0.250), (0.326, 0.206, 0.03), "LacRed", bevel=0.003)
    a.hit(-0.25, 0.25, -0.69, 0.69, 0.11, 0.26)


@asset("RackStraight_B", (0.60, 1.50, None))
def rack_b(a):
    """大衣、连衣裙、长裤。"""
    straight_rail(a)
    y, i = -0.62, 0
    plan = [("coat", "TweedBrown"), ("coat", "TweedBrown"), ("coat", "TweedCharcoal"), ("coat", "LeatherBlack"), ("coat", "TweedCream"), ("trousers", "CottonKhaki"), ("trousers", "CottonNavy"), ("trousers", "CottonGrey"), ("dress", "LinenGreen"), ("dress", "CottonRed"),
            ("dress", "LinenMustard"), ("dress", "CottonBlack"), ("dress", "VelvetPlum"), ("dress", "LinenPink"), ("dress", "CottonTeal"), ("dress", "CottonBlue")]
    for kind, m in plan:
        if y > 0.64:
            break
        with a.at((0, y, 1.555), (0, 0, a.rnd.uniform(-6, 6))):
            if kind == "trousers":
                trousers_hung(a, m)
            else:
                hanger(a, 0.42, "WalnutDark")
                garment(a, kind, m, w=0.43 if kind == "coat" else 0.37, L=a.rnd.uniform(0.86, 1.02) if kind == "coat" else a.rnd.uniform(0.95, 1.10), long_sleeve=kind == "coat" or i % 3 == 0, trim=None if kind == "coat" else ("LeatherBrown", "LeatherBlack")[i % 2])
        y += 0.098 if kind == "coat" else 0.066 if kind == "trousers" else 0.078
        i += 1
    for k in range(3):                                         # 底板上几双鞋
        for s in (-1, 1):
            shoe(a, 0.02, -0.45 + k * 0.45 + s * 0.048, 0.131, 0, ("LeatherBrown", "LeatherBlack", "LeatherTan")[k], heel=k == 1)
    a.hit(-0.25, 0.25, -0.67, 0.67, 0.45, 1.50)


@asset("RackRound", (1.10, 1.10, None))
def rack_round(a):
    """圆形衣架：一圈衣服，顶上特价牌。"""
    R = 0.325
    a.rod((0, 0, 0.05), (0, 0, 1.26), 0.016, "Chrome", seg=20)
    for k in range(4):                                         # 十字脚+轮
        t = math.pi * (k / 2 + 0.25)
        c, s = math.cos(t), math.sin(t)
        a.tube([(0, 0, 0.12), (0.10 * c, 0.10 * s, 0.10), (0.44 * c, 0.44 * s, 0.072)], None, "Chrome", flat=(0.032, 0.022), fillet=0.04)
        with a.at((0.42 * c, 0.42 * s, 0), (0, 0, math.degrees(t) + 90)):
            a.cyl((0, -0.010, 0.030), (0, 0.010, 0.030), 0.030, "Rubber", seg=18, bevel=0.004)
            a.cyl((0, 0, 0.048), (0, 0, 0.066), 0.014, "Chrome", seg=14)
        a.rod((0.016 * c, 0.016 * s, 1.215), (R * c, R * s, 1.215), 0.009, "Chrome", seg=12)
    a.tube([(R * math.cos(2 * math.pi * k / 48), R * math.sin(2 * math.pi * k / 48), 1.215) for k in range(48)], 0.0135, "Chrome", seg=14, closed=True)
    n = 23
    for i in range(n):
        t = 2 * math.pi * (i + 0.25) / n
        kind = ("shirt", "tee", "shirt")[(i // 4) % 3]
        with a.at((R * math.cos(t), R * math.sin(t), 1.215), (0, 0, math.degrees(t) + a.rnd.uniform(-4, 4))):
            hanger(a, 0.36)
            garment(a, kind, SHIRTS[(i // 2 * 7 + 2) % len(SHIRTS)], w=0.365, L=a.rnd.uniform(0.62, 0.72), long_sleeve=kind == "shirt", front=-1)
    a.rod((0, 0, 1.25), (0, 0, 1.30), 0.006, "Chrome")
    a.box((0, 0, 1.395), (0.008, 0.155, 0.208), "PlasticWhite", bevel=0.002)
    a.picture("Posters/sale", (0.0046, 0, 1.395), 0.145, 0.198)
    a.picture("Posters/sale", (-0.0046, 0, 1.395), 0.145, 0.198, face="-x")
    a.hit_capsule((0, 0, 0.60), (0, 0, 1.18), 0.42)
    a.hit(-0.32, 0.32, -0.32, 0.32, 0.0, 0.12)
    a.hit_capsule((0, 0, 0.10), (0, 0, 1.45), 0.03)


@asset("FoldTable", (0.90, 1.50, None))
def fold_table(a):
    """两层陈列台，叠好的毛衣衬衫。"""
    a.prism(rounded(0.90, 1.50, 0.03), 0.035, "Walnut", plane="xy", offset=0.6125, bevel=0.005, grain="y", smooth=60)
    for s in (-1, 1):
        bar_frame(a, "Brass", s * 0.68, -0.42, 0.42, 0.0, 0.595, 0.028, 0.028)
    for sx in (-1, 1):
        a.box((sx * 0.40, 0, 0.58), (0.026, 1.34, 0.026), "Brass", bevel=0.003)
    a.box((0, 0, 0.155), (0.76, 1.34, 0.024), "Walnut", bevel=0.003, grain="y")
    for s in (-1, 1):
        a.box((0, s * 0.68, 0.142), (0.80, 0.026, 0.020), "Brass", bevel=0.003)
    a.prism(rounded(0.40, 1.16, 0.02), 0.028, "Walnut", plane="xy", offset=0.896, bevel=0.004, grain="y", smooth=60)         # 上层
    for s in (-1, 1):
        bar_frame(a, "Brass", s * 0.50, -0.17, 0.17, 0.630, 0.882, 0.020, 0.020)
    cols = ["KnitCream", "KnitNavy", "CottonSage", "KnitRust", "CottonWhite", "KnitGrey", "LinenMustard", "CottonNavy", "KnitTeal", "CottonPink"]
    k = 0
    for side in (0, 180):                                      # 下层外圈两排，上层一排
        with a.at((0, 0, 0), (0, 0, side)):
            for i in range(4):
                m = cols[k % len(cols)]
                n = a.rnd.randrange(3, 7)
                for q in range(n):
                    folded(a, 0.31, -0.555 + i * 0.37, 0.630 + q * 0.034, m if q % 3 else cols[(k + 3) % len(cols)], a.rnd.uniform(-2, 2), 0.29, 0.25, 0.034, collar=q == n - 1 and not m.startswith("Knit"), trim=None)
                k += 1
            for i in range(4):
                for q in range(3):
                    folded(a, 0.15, -0.51 + i * 0.34, 0.167 + q * 0.045, cols[(k + i) % len(cols)], 0, 0.30, 0.34, 0.045)
    for i in range(3):
        m = ("CottonWhite", "LinenRust", "CottonBlue")[i]
        for q in range(3 + i % 2):
            folded(a, 0, -0.38 + i * 0.38, 0.910 + q * 0.034, m, a.rnd.uniform(-2, 2), 0.28, 0.33, 0.034, collar=q == 2 + i % 2)
    a.hit(-0.45, 0.45, -0.75, 0.75, 0.56, 0.83)
    a.hit(-0.20, 0.20, -0.58, 0.58, 0.83, 1.03)
    a.hit(-0.38, 0.38, -0.69, 0.69, 0.13, 0.30)
    for s in (-1, 1):
        a.hit(-0.42, 0.42, s * 0.68 - 0.02, s * 0.68 + 0.02, 0.0, 0.56)


@asset("FittingRoom", (1.10, 1.10, 2.20))
def fitting_room(a):
    """试衣间：三面墙，+X面布帘拉开一半，里面镜子、挂钩、小凳。"""
    for s in (-1, 1):                                          # 侧墙：外护墙板分格
        a.span(-0.52, 0.50, s * 0.525 - 0.016, s * 0.525 + 0.016, 0.04, 2.12, "LacCream", bevel=0.002)
        for x0, x1 in ((-0.50, -0.01), (0.01, 0.48)):
            for z0, z1 in ((0.14, 0.90), (0.98, 2.04)):
                for k in (-1, 1):
                    y = s * 0.525 + k * 0.0175
                    for p in ((x0, x1, z0, z0 + 0.022), (x0, x1, z1 - 0.022, z1), (x0, x0 + 0.022, z0, z1), (x1 - 0.022, x1, z0, z1)):
                        a.span(p[0], p[1], y - 0.005, y + 0.005, p[2], p[3], "LacCream", bevel=0.003, seg=1)
    a.span(-0.55, -0.518, -0.541, 0.541, 0.04, 2.12, "LacCream", bevel=0.002)
    a.span(-0.546, 0.50, -0.545, -0.505, 0.0, 0.10, "Walnut", bevel=0.003)                               # 踢脚
    a.span(-0.546, 0.50, 0.505, 0.545, 0.0, 0.10, "Walnut", bevel=0.003)
    a.span(-0.554, -0.512, -0.505, 0.505, 0.0, 0.10, "Walnut", bevel=0.003)
    for s in (-1, 1):                                          # 前门柱+门楣
        a.box((0.515, s * 0.522, 1.08), (0.055, 0.056, 2.16), "Walnut", bevel=0.004, grain="z")
    a.box((0.515, 0, 2.145), (0.065, 1.10, 0.11), "Walnut", bevel=0.005)
    for s in (-1, 1):
        a.box((-0.02, s * 0.525, 2.14), (1.06, 0.045, 0.04), "Walnut", bevel=0.004)
    a.box((-0.532, 0, 2.14), (0.036, 1.09, 0.04), "Walnut", bevel=0.004)
    a.box((0.485, 0, 2.085), (0.012, 0.92, 0.014), "LightPanel", bevel=0.003)                            # 楣下灯带
    a.rod((0.515, -0.495, 2.055), (0.515, 0.495, 2.055), 0.011, "Brass", seg=16)                          # 帘杆+环
    n = 7
    for i in range(n):
        y = -0.465 + i * 0.080
        a.tube([(0.515 + 0.020 * math.cos(t * math.pi / 8), y, 2.048 + 0.020 * math.sin(t * math.pi / 8)) for t in range(16)], 0.0022, "Brass", seg=6, closed=True)

    def curtain(u, v):
        g = u * (n - 1)
        amp = 0.018 + 0.028 * v ** 0.6
        y = -0.480 + u * (0.50 + 0.035 * math.sin(v * 2.4)) + 0.010 * math.sin(2 * math.pi * g * 2 + 0.8) * v
        return 0.515 + amp * math.sin(2 * math.pi * g) + 0.010 * wob(u * 6, v * 3), y, 2.028 - v * 1.955 - 0.012 * (0.5 - 0.5 * math.cos(2 * math.pi * g)) * (1 - v)
    sheet(a, curtain, 84, 14, "VelvetGreen", 0.004)
    a.box((-0.508, 0.0, 1.12), (0.018, 0.56, 1.70), "Walnut", bevel=0.005, grain="z")                     # 镜子
    a.box((-0.4985, 0.0, 1.12), (0.004, 0.50, 1.64), "Mirror", bevel=0.001)
    for x in (-0.25, -0.05, 0.15):                              # 右墙挂钩，挂一件衬衫和包
        a.cyl((x, 0.509, 1.72), (x, 0.502, 1.72), 0.020, "Brass", seg=18)
        a.tube([(x, 0.505, 1.72), (x, 0.455, 1.71), (x, 0.445, 1.745)], 0.005, "Brass", seg=10, fillet=0.015)
    with a.at((-0.05, 0.447, 1.735), (0, 0, 0)):
        hanger(a, 0.40)
        garment(a, "shirt", "CottonBlue", w=0.41, L=0.70)
    a.cushion((-0.16, -0.36, 0.43), (0.50, 0.26, 0.07), "VelvetGreen", puff=0.012, round_=0.028, wrinkle=0.002, piping="VelvetGreen")        # 靠左墙小凳
    a.box((-0.16, -0.36, 0.385), (0.47, 0.23, 0.030), "Walnut", bevel=0.004)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((-0.16 + sx * 0.21, -0.36 + s * 0.095, 0.0), (-0.16 + sx * 0.20, -0.36 + s * 0.085, 0.375), 0.011, "Walnut", r2=0.017, seg=14)
    a.box((0.0, 0.0, 0.006), (0.86, 0.84, 0.012), "CarpetGrey", bevel=0.005)
    for s in (-1, 1):
        a.hit(-0.55, 0.545, s * 0.525 - 0.022, s * 0.525 + 0.022, 0.0, 2.16)
    a.hit(-0.55, -0.495, -0.50, 0.50, 0.0, 2.16)
    a.hit(0.48, 0.55, -0.50, 0.04, 0.05, 2.04)
    a.hit(0.48, 0.55, -0.55, 0.55, 2.09, 2.20)
    a.hit(-0.41, 0.09, -0.49, -0.23, 0.0, 0.47)


# ---- 假人
def key_at(keys, z):
    """(cx,rx,ry,z)关键环按高度取值，跟smooth_keys放样出来的表面一致。"""
    dense = _dense.setdefault(id(keys), smooth_keys(keys, 120))
    for p, q in zip(dense, dense[1:]):
        if z <= q[3]:
            t = min(1.0, max(0.0, (z - p[3]) / max(1e-6, q[3] - p[3])))
            return tuple(p[i] + (q[i] - p[i]) * t for i in range(3))
    return dense[-1][:3]


_dense = {}


def limb(a, keys, mat, n=20, seg=20, smooth=180):
    """四肢：keys=[(x,y,z,半径x,半径y)]，水平截面放样。"""
    loft(a, [ering(x, y, z, rx, ry, seg) for x, y, z, rx, ry in smooth_keys(keys, n)], mat, smooth=smooth)


def shoe(a, x, y, z, rot, mat, heel=False, worn=False):
    """一只鞋，鞋尖朝+X，长0.27。heel=高跟，worn=穿在假人脚上(不画鞋口)。"""
    with a.at((x, y, z), (0, 0, rot)):
        lift = 0.062 if heel else 0.0
        #       沿长度: (x, 半宽, 底高, 顶高)
        keys = [(-0.125, 0.010, 0.030, 0.060), (-0.118, 0.026, 0.016, 0.082), (-0.085, 0.032, 0.012, 0.086), (-0.035, 0.030, 0.012, 0.070), (0.015, 0.035, 0.012, 0.062), (0.065, 0.044, 0.012, 0.050), (0.105, 0.040, 0.012, 0.040), (0.130, 0.026, 0.014, 0.032), (0.140, 0.008, 0.018, 0.026)]
        if heel:
            keys = [(k[0], k[1] * 0.82, k[2], k[2] + (k[3] - k[2]) * (0.80 if k[0] < -0.05 else 0.62)) for k in keys]
        rows = []
        for px, hw, z0, z1 in smooth_keys(keys, 20):
            up = lift * (1 / (1 + math.exp((px + 0.010) / 0.022)))          # 高跟：后半截抬起
            rows.append([Vector((px, max(hw, 0.004) * math.copysign(abs(math.cos(t)) ** 0.8, math.cos(t)), up + (z0 + z1) / 2 + (z1 - z0) / 2 * math.copysign(abs(math.sin(t)) ** 0.75, math.sin(t)))) for t in (2 * math.pi * k / 16 for k in range(16))])
        loft(a, rows, mat, smooth=120)
        if heel:
            a.cyl((-0.108, 0, 0), (-0.100, 0, lift + 0.018), 0.0055, mat, r2=0.015, seg=12)
        else:                                                  # 鞋底
            a.prism([(p[0], p[1] * 1.05) for p in keys] + [(p[0], -p[1] * 1.05) for p in keys[::-1]], 0.013, "Rubber", plane="xy", offset=0.0065, bevel=0.002, seg=1, smooth=60)
        if worn:
            return
        mouth = []                                             # 鞋口：沿鞋面挖出来的深色内里+一圈滚边
        for t in range(20):
            q = 2 * math.pi * t / 20
            px = -0.058 + 0.050 * math.cos(q)
            k = next(m for m in zip(keys, keys[1:]) if px <= m[1][0])
            f = (px - k[0][0]) / (k[1][0] - k[0][0])
            hw, z1 = (k[0][n] + (k[1][n] - k[0][n]) * f for n in (1, 3))
            hy = hw * 0.74 * math.sin(q)
            mouth.append(Vector((px, hy, lift / (1 + math.exp((px + 0.010) / 0.022)) + z1 + 0.0015 - 0.006 * (hy / hw) ** 2)))
        c = sum(mouth, Vector()) / len(mouth)
        loft(a, [mouth, [c + (m - c) * 0.35 + Vector((0, 0, 0.001)) for m in mouth]], "LeatherCream" if mat in ("LeatherBlack", "LeatherRed") else "Black", False, True, smooth=90)
        a.tube(mouth, 0.0022, mat, seg=6, closed=True)


def handbag(a, x, y, z, rot=0.0, kind="tote", mat="LeatherTan", metal="Gold", s=1.0):
    """手袋，正面朝+X。kind: tote(敞口手提) / flap(翻盖链条) / bucket(水桶)。"""
    with a.at((x, y, z), (0, 0, rot), s):
        if kind == "bucket":
            a.lathe([(0, 0), (0.070, 0), (0.078, 0.008), (0.088, 0.10), (0.092, 0.185), (0.086, 0.205), (0.083, 0.205), (0.084, 0.15), (0, 0.13)], mat, seg=32, smooth=60)
            a.lathe([(0.0895, 0.150), (0.0925, 0.156), (0.0925, 0.168), (0.0905, 0.174)], "LeatherBrown" if mat != "LeatherBrown" else "LeatherTan", seg=32)
            a.tube([(0, 0.086, 0.195), (0, 0.075, 0.30), (0, 0, 0.345), (0, -0.075, 0.30), (0, -0.086, 0.195)], None, mat, flat=(0.016, 0.004), fillet=0.07)
            a.tube([(0.092, -0.015, 0.16), (0.103, -0.020, 0.12), (0.100, -0.018, 0.08)], 0.003, "LeatherBrown", seg=6, fillet=0.02)
            a.sphere((0.101, -0.018, 0.075), 0.007, metal, seg=10)
            return
        d, w, h, d1, w1 = (0.115, 0.27, 0.215, 0.085, 0.31) if kind == "tote" else (0.072, 0.235, 0.150, 0.060, 0.230)
        rows = []
        for t in (0, 0.04, 0.35, 0.7, 1.0):
            dd, ww = d + (d1 - d) * t, w + (w1 - w) * t
            k = 0.93 if t == 0 else 1.0
            rows.append([Vector((p, q, h * t)) for p, q in rounded(dd * k, ww * k, dd * 0.24)])
        if kind == "tote":
            rows.append([Vector((p, q, h)) for p, q in rounded(d1 - 0.008, w1 - 0.008, d1 * 0.22)])
            rows.append([Vector((p, q, h * 0.55)) for p, q in rounded(d1 - 0.012, w1 - 0.020, d1 * 0.22)])
        loft(a, rows, mat, smooth=50)
        if kind == "tote":
            for sx in (-1, 1):
                a.tube([(sx * 0.044, -0.065, h * 0.72), (sx * 0.044, -0.062, h + 0.03), (sx * 0.030, 0, h + 0.135), (sx * 0.044, 0.062, h + 0.03), (sx * 0.044, 0.065, h * 0.72)], 0.0052, mat, seg=10, fillet=0.07)
                for q in (-1, 1):
                    a.box((sx * (d + (d1 - d) * 0.7) / 2, q * 0.065, h * 0.70), (0.005, 0.022, 0.030), metal, bevel=0.002)
            a.box((d * 0.40 + 0.004, 0, h * 0.86), (0.006, 0.030, 0.060), mat, bevel=0.002)
            a.box((d * 0.40 + 0.008, 0, h * 0.80), (0.004, 0.018, 0.012), metal, bevel=0.0015)
            for k in (-1, 1):
                a.sphere((0.03 * k, k * 0.09, 0.002), 0.005, metal, seg=8)
        else:
            def flap(u, v):                                    # 翻盖：从背上沿包过顶
                q = (u - 0.5) * 2
                yy = q * 0.114
                if v < 0.35:
                    return -0.031 + 0.062 * v / 0.35, yy, h + 0.004 + 0.006 * math.sin(math.pi * v / 0.35)
                t = (v - 0.35) / 0.65
                return 0.0335 + 0.004 * t + 0.002 * math.sin(3 * t), yy * (1 - 0.10 * t ** 4), h + 0.002 - t * (0.098 - 0.030 * q ** 4)
            sheet(a, flap, 12, 12, mat, 0.004)
            a.box((0.0420, 0, h - 0.080), (0.006, 0.034, 0.024), metal, bevel=0.003)
            a.box((0.0460, 0, h - 0.080), (0.003, 0.010, 0.014), metal, bevel=0.001)
            for k in (-1, 1):
                a.box((0, k * 0.1165, h * 0.82), (0.018, 0.005, 0.018), metal, bevel=0.002)
            m = 34                                             # 链条搭在包前
            P = []
            for i in range(m):
                t = i / (m - 1)
                P.append(Vector((0.010 + 0.050 * math.sin(math.pi * t) ** 0.6, -0.119 + 0.238 * t, h * 0.82 + 0.02 * math.sin(math.pi * t) - 0.085 * math.sin(math.pi * t) ** 0.5 * 0 + 0.17 * math.sin(math.pi * t))))
            for i in range(m - 1):
                p, q = P[i], P[i + 1]
                a.rod(p.lerp(q, -0.12), p.lerp(q, 1.12), 0.0032 if i % 2 else 0.0022, metal, seg=6)


WOMAN = [(0.0, 0.055, 0.085, 0.82), (-0.008, 0.105, 0.155, 0.88), (-0.014, 0.112, 0.168, 0.95), (-0.004, 0.092, 0.140, 1.05), (0.0, 0.078, 0.112, 1.13), (0.006, 0.090, 0.126, 1.23), (0.018, 0.112, 0.140, 1.32), (0.004, 0.094, 0.148, 1.41), (-0.008, 0.066, 0.146, 1.465), (-0.012, 0.047, 0.090, 1.495), (-0.010, 0.043, 0.046, 1.525), (-0.002, 0.041, 0.042, 1.59)]
MAN = [(0.0, 0.07, 0.10, 0.84), (-0.008, 0.110, 0.160, 0.91), (-0.008, 0.115, 0.165, 1.00), (0.0, 0.100, 0.148, 1.12), (0.004, 0.106, 0.160, 1.24), (0.008, 0.120, 0.180, 1.36), (0.0, 0.104, 0.190, 1.45), (-0.010, 0.072, 0.186, 1.505), (-0.014, 0.055, 0.105, 1.54), (-0.012, 0.052, 0.054, 1.57), (-0.002, 0.048, 0.050, 1.64)]


def mannequin_body(a, keys, skin, man=False):
    """抽象假人：躯干、无脸蛋形头、四肢、玻璃底盘+撑杆。"""
    dz = 0.045 if man else 0.0
    loft(a, [ering(cx, 0, z, rx, ry, 36, 2.15) for cx, rx, ry, z in smooth_keys(keys, 40)], skin, smooth=180)
    head = smooth_keys([(0.018, 0.030, 0.026, 1.565), (0.026, 0.060, 0.052, 1.585), (0.020, 0.082, 0.066, 1.63), (0.008, 0.094, 0.074, 1.69), (0.000, 0.092, 0.072, 1.74), (-0.004, 0.066, 0.052, 1.783), (-0.004, 0.015, 0.012, 1.800)], 22)
    loft(a, [ering(cx, 0, z + dz, rx, ry, 30) for cx, rx, ry, z in head], skin, smooth=180)
    k = 1.10 if man else 1.0
    for s in (-1, 1):
        y = 0.095 if man else 0.082
        step = 0.035 * s
        limb(a, [(0.0, s * y, 0.90 + dz, 0.082 * k, 0.078 * k), (0.008 + step * 0.4, s * y, 0.74 + dz, 0.074 * k, 0.068 * k), (0.012 + step, s * y * 0.96, 0.50 + dz, 0.050 * k, 0.047 * k), (0.0 + step, s * y * 0.96, 0.37 + dz, 0.053 * k, 0.047 * k), (-0.016 + step, s * y * 0.94, 0.16, 0.032 * k, 0.029 * k), (-0.018 + step, s * y * 0.94, 0.075, 0.034, 0.028)], skin, 26, 22)
        w = (0.212 if man else 0.172)
        zs = (1.475 if man else 1.435)
        limb(a, [(-0.008, s * (w - 0.034), zs + 0.018, 0.030, 0.030), (-0.010, s * (w - 0.010), zs - 0.010, 0.046 * k, 0.042 * k), (-0.016, s * (w + 0.012), zs - 0.11, 0.043 * k, 0.038 * k), (-0.012, s * (w + 0.030), zs - 0.28, 0.036 * k, 0.032 * k), (0.018, s * (w + 0.036), zs - 0.40, 0.033 * k, 0.029 * k),
                 (0.050, s * (w + 0.034), zs - 0.53, 0.022 * k, 0.019 * k), (0.062, s * (w + 0.032), zs - 0.58, 0.032 * k, 0.015 * k), (0.074, s * (w + 0.026), zs - 0.64, 0.028 * k, 0.013), (0.082, s * (w + 0.018), zs - 0.70, 0.010, 0.007)], skin, 30, 18)
    a.prism(rounded(0.43, 0.40, 0.07), 0.0115, "Glass", plane="xy", offset=0.0125, bevel=0.003, smooth=60)
    a.prism(rounded(0.43, 0.40, 0.07), 0.006, "Steel", plane="xy", offset=0.003, bevel=0.001, smooth=60)


@asset("Mannequin_A", (0.45, 0.55, 1.80))
def mannequin_a(a):
    """女模：收腰连衣裙+手袋+高跟鞋。"""
    mannequin_body(a, WOMAN, "LacWhite")
    for s in (-1, 1):
        shoe(a, 0.066 + 0.035 * s, s * 0.078, 0.018, s * 4, "LeatherRed", heel=True, worn=True)
    a.rod((-0.075, -0.077, 0.018), (-0.075, -0.077, 0.26), 0.006, "Chrome")
    a.rod((-0.075, -0.077, 0.26), (-0.035, -0.077, 0.28), 0.005, "Chrome")

    def ring(z, grow, dip=0.0):                                 # 上身贴着身体，dip=前胸领口往下挖
        out = []
        for i in range(66):
            t = 2 * math.pi * i / 66
            zz = z - dip * max(0, math.cos(t)) ** 1.5
            cx, rx, ry = key_at(WOMAN, zz)
            out.append(Vector((cx + (rx + grow) * math.copysign(abs(math.cos(t)) ** 0.93, math.cos(t)), (ry + grow) * math.copysign(abs(math.sin(t)) ** 0.93, math.sin(t)), zz)))
        return out

    def skirt(z, inset=0.0):
        t = (1.10 - z) / (1.10 - 0.53)                         # 腰到下摆
        cx, rx, ry = key_at(WOMAN, 1.10)
        gx, gy, f = 0.085 * t ** 0.75 + 0.026 * t, 0.110 * t ** 0.7 + 0.018 * t, 0.017 * t ** 0.8
        out = []
        for i in range(66):
            q = 2 * math.pi * i / 66
            r = f * (math.cos(11 * q + 0.4) + 0.4 * math.cos(5 * q + 1.2))
            x, y = cx * (1 - t) + (rx + 0.008 - inset + gx + r) * math.cos(q), (ry + 0.008 - inset + gy + r) * math.sin(q)
            bx, brx, bry = key_at(WOMAN, z)                    # 胯部比裙子宽的地方把裙子撑出去，别穿模
            e = abs((x - bx) / (brx + 0.013 - inset)) ** 2 + abs(y / (bry + 0.013 - inset)) ** 2
            if e < 1.0:
                k = max(e, 1e-6) ** -0.5
                x, y = bx + (x - bx) * k, y * k
            out.append(Vector((x, y, z - 0.006 * math.cos(11 * q + 0.4) * t)))
        return out
    inner = [skirt(1.02 - (1.02 - 0.53) * i / 4, 0.005) for i in range(5)]
    outer = [skirt(0.53 + (1.10 - 0.53) * i / 14) for i in range(15)]
    top = [ring(1.12 + (1.400 - 1.12) * i / 14, 0.008, 0.020 * (i / 14) ** 2) for i in range(15)]
    loft(a, inner + outer + top + [ring(1.401, 0.001, 0.020), ring(1.39, -0.004, 0.020)], "VelvetRed", False, False, smooth=120)
    for s in (-1, 1):                                          # 肩带：贴着身体从前胸绕到后背
        y, P = 0.098, []
        zt = max(z for z in (1.40 + 0.002 * k for k in range(60)) if key_at(WOMAN, z)[2] > y + 0.003)
        steps = [(1, 1.372 + (zt - 1.372) * k / 8) for k in range(9)] + [(0, zt + 0.004)] + [(-1, zt - (zt - 1.385) * k / 8) for k in range(9)]
        for k, (f, z) in enumerate(steps):
            cx, rx, ry = key_at(WOMAN, min(z, zt))
            x = rx * max(0.0, 1 - (y / max(ry, y)) ** 2.15) ** (1 / 2.15)
            P.append((cx + f * (x + (0.005 if 0 < k < len(steps) - 1 else -0.004)), s * y, z + 0.003))
        a.tube(P, None, "VelvetRed", flat=(0.034, 0.006))
    cx, rx, ry = key_at(WOMAN, 1.11)
    loft(a, [ering(cx, 0, 1.11 + z, rx + g, ry + g, 44) for z, g in ((-0.018, 0.010), (-0.016, 0.014), (0.016, 0.014), (0.018, 0.010))], "LeatherBlack", False, False, smooth=40)
    a.box((cx + rx + 0.014, 0, 1.11), (0.006, 0.046, 0.040), "Gold", bevel=0.003)
    P = []                                                     # 项链
    for k in range(36):
        t = 2 * math.pi * k / 36
        z = 1.508 - 0.052 * max(0, math.cos(t)) ** 2
        cx, rx, ry = key_at(WOMAN, z)
        P.append((cx + (rx + 0.002) * math.cos(t), (ry + 0.002) * math.sin(t) * 0.98, z))
    a.tube(P, 0.0022, "Gold", seg=6, closed=True)
    with a.at((0.070, 0.197, 0.515), (0, 0, 84), 0.80):           # 手提袋挂在手上
        handbag(a, 0, 0, 0, 0, "tote", "LeatherBlack")
    a.hit_capsule((0, 0, 0.95), (0, 0, 1.62), 0.17)
    a.hit_capsule((0, 0, 0.25), (0, 0, 0.85), 0.20)
    a.hit(-0.21, 0.21, -0.20, 0.20, 0.0, 0.02)


@asset("Mannequin_B", (0.45, 0.60, 1.85))
def mannequin_b(a):
    """男模：西装外套、衬衫领带、长裤皮鞋。"""
    mannequin_body(a, MAN, "PlasticDark", man=True)
    suit, pants = "TweedBlue", "CottonNavy"
    for s in (-1, 1):
        step = 0.035 * s
        shoe(a, 0.055 + step, s * 0.092, 0.018, s * 5, "LeatherBrown", worn=True)
        rows = []                                              # 裤腿：前后熨线
        for x, y, z, rx, ry in smooth_keys([(0.000, s * 0.080, 0.96, 0.096, 0.080), (0.004 + step * 0.2, s * 0.092, 0.78, 0.094, 0.085), (0.010 + step, s * 0.095, 0.52, 0.078, 0.072), (0.000 + step, s * 0.092, 0.30, 0.074, 0.066), (-0.002 + step, s * 0.090, 0.090, 0.076, 0.062)], 18):
            r = ering(x, y, z, rx, ry, 28)
            r[0].x += 0.007
            r[14].x -= 0.007
            for p in r:
                p += (p - Vector((x, y, z))) * 0.05 * wob(p.x * 12, z * 11, s)
            rows.append(r)
        loft(a, rows, pants, smooth=100)
    a.rod((-0.085, 0.092, 0.018), (-0.085, 0.092, 0.22), 0.006, "Chrome")
    a.rod((-0.085, 0.092, 0.22), (-0.035, 0.092, 0.24), 0.005, "Chrome")
    JK = [(0.0, 0.128, 0.198, 0.80), (0.0, 0.130, 0.196, 0.92), (0.002, 0.122, 0.178, 1.08), (0.004, 0.122, 0.174, 1.16), (0.008, 0.132, 0.186, 1.28), (0.008, 0.138, 0.202, 1.38), (0.0, 0.118, 0.212, 1.46), (-0.010, 0.080, 0.196, 1.525), (-0.014, 0.066, 0.106, 1.556), (-0.014, 0.064, 0.074, 1.572)]

    def on(t, z, g=0.0):                                        # 外套表面上的点
        cx, rx, ry = key_at(JK, z)
        c, s = math.cos(t), math.sin(t)
        return Vector((cx + (rx + g) * math.copysign(abs(c) ** (2 / 2.3), c), (ry + g) * math.copysign(abs(s) ** (2 / 2.3), s), z))
    rows = [[on(2 * math.pi * k / 44, 1.0 - 0.20 * i / 3, -0.006) for k in range(44)] for i in range(4)]
    for z in [0.80 + (1.572 - 0.80) * i / 26 for i in range(27)]:
        rows.append([on(2 * math.pi * k / 44, z, 0.003 * wob(math.cos(k / 7.0) * 2, z * 9, math.sin(k / 7.0) * 2)) for k in range(44)])
    loft(a, rows, suit, False, True, smooth=100)
    # V区衬衫、领带、驳头：贴着外套表面往外错开
    V0, V1 = 1.17, 1.548
    sheet(a, lambda u, v: on((u - 0.5) * 2 * (0.02 + 0.60 * v ** 1.1), V0 + (V1 - V0) * v, 0.0045), 8, 12, "CottonWhite", 0.002)
    sheet(a, lambda u, v: on((u - 0.5) * 2 * min(0.18 - 0.11 * v, 0.6 * (0.02 + 0.60 * v ** 1.1)), V0 + 0.02 + (1.530 - V0 - 0.02) * v, 0.0085), 4, 12, "VelvetRed", 0.003)
    a.box(on(0, 1.542, 0.010), (0.018, 0.034, 0.032), "VelvetRed", bevel=0.007, seg=3, rot=(0, -35, 0))
    loft(a, [ering(-0.012 + dx, 0, z, rx, ry, 32) for dx, z, rx, ry in ((0, 1.552, 0.066, 0.068), (0, 1.598, 0.0575, 0.0595), (0, 1.601, 0.0555, 0.0575), (0, 1.596, 0.0535, 0.0555), (0, 1.56, 0.052, 0.054))], "CottonWhite", False, False, smooth=60)        # 衬衫领座
    loft(a, [[p + Vector((0, 0, -0.030 * max(0, p.x / 0.07) ** 1.0)) for p in ering(-0.016, 0, z, rx, ry, 32)] for z, rx, ry in ((1.545, 0.082, 0.092), (1.586, 0.070, 0.074), (1.590, 0.066, 0.070), (1.575, 0.064, 0.068))], suit, False, False, smooth=60)      # 西装后领
    for s in (-1, 1):
        def lapel(u, v):
            e = 0.02 + 0.60 * v ** 1.1                          # 内边=V区边
            wd = 0.05 + 0.34 * math.sin(min(1.0, v * 1.22) * math.pi * 0.62) * (1.0 if v < 0.80 else 0.72 + 0.28 * (1 - v) / 0.2)
            return on(s * (e - 0.02 + u * wd), V0 + (V1 - V0) * v, 0.010 + 0.004 * math.sin(math.pi * u))
        sheet(a, lapel, 6, 16, suit, 0.004)
        a.prism([(s * 0.004, 1.585), (s * 0.052, 1.578), (s * 0.058, 1.530), (s * 0.018, 1.548)], 0.005, "CottonWhite", plane="yz", bevel=0.0015, rot=(0, -20, 0), loc=(0.050 + 0.545, 0, 0.095))          # 衬衫领尖
        sheet(a, lambda u, v: on(s * (0.62 + 0.46 * u), 0.955 + 0.050 * v - 0.012 * u, 0.0115), 8, 2, suit, 0.006)                                                          # 袋盖
        zs = 1.475                                             # 袖子套在手臂外
        limb(a, [(-0.012, s * 0.155, zs + 0.046, 0.044, 0.030), (-0.010, s * 0.195, zs + 0.016, 0.066, 0.054), (-0.016, s * 0.224, zs - 0.11, 0.066, 0.054), (-0.012, s * 0.242, zs - 0.28, 0.056, 0.047), (0.018, s * 0.248, zs - 0.40, 0.051, 0.043), (0.046, s * 0.246, zs - 0.515, 0.043, 0.036)], suit, 24, 22, 100)
        limb(a, [(0.044, s * 0.246, zs - 0.50, 0.038, 0.031), (0.049, s * 0.2455, zs - 0.535, 0.036, 0.029)], "CottonWhite", 2, 20, 60)
        for k in range(3):
            a.cyl((0.004 + k * 0.004, s * 0.280, zs - 0.47 + k * 0.018), (0.004 + k * 0.004, s * 0.287, zs - 0.47 + k * 0.018), 0.005, "PlasticBlack", seg=10)
    for z in (1.145, 1.045):                                   # 扣子、门襟线、胸袋巾
        p = on(0.04, z, 0.003)
        a.cyl(p, p + Vector((0.005, 0, 0)), 0.010, "PlasticBlack", seg=14)
    a.tube([on(0.0, 0.805 + i * 0.04, 0.003) for i in range(10)], None, suit, flat=(0.006, 0.004))
    sheet(a, lambda u, v: on(0.62 + 0.20 * u, 1.345 + 0.028 * v + 0.010 * math.sin(u * 6) * v, 0.006), 4, 2, "CottonWhite", 0.004)
    a.hit_capsule((0, 0, 0.95), (0, 0, 1.66), 0.20)
    a.hit(-0.11, 0.12, -0.17, 0.17, 0.02, 0.90)
    a.hit(-0.21, 0.21, -0.20, 0.20, 0.0, 0.02)


@asset("FloorMirror", (0.40, 0.65, None))
def floor_mirror(a):
    """落地穿衣镜：圆角木框略后仰，背后支架。"""
    with a.at((0.145, 0, 0.0), (0, -6, 0)):
        ring = [(0, p, q + 0.94) for p, q in rounded(0.585, 1.78, 0.10)]
        a.tube(ring, None, "Walnut", closed=True, flat=(0.036, 0.048))
        a.prism([(p, q + 0.94) for p, q in rounded(0.560, 1.755, 0.09)], 0.006, "Walnut", plane="yz", offset=-0.008, bevel=0.001, smooth=30)
        a.prism([(p, q + 0.94) for p, q in rounded(0.550, 1.745, 0.085)], 0.004, "Mirror", plane="yz", offset=0.000, bevel=0.0012, seg=1, smooth=30)
        for z in (0.40, 1.45):
            a.box((-0.018, 0, z), (0.018, 0.54, 0.05), "Walnut", bevel=0.003)
        for s in (-1, 1):
            a.box((0.0, s * 0.295, 1.47), (0.030, 0.014, 0.05), "Brass", bevel=0.003)
    for s in (-1, 1):                                          # 后支架+拉链
        a.tube([(-0.038, s * 0.16, 1.45), (-0.222, s * 0.22, 0.0022)], None, "Walnut", flat=(0.030, 0.022))
        a.rod((-0.165, s * 0.205, 0.42), (0.085, s * 0.205, 0.40), 0.0022, "Brass", seg=6)
    a.box((-0.165, 0, 0.45), (0.018, 0.41, 0.035), "Walnut", bevel=0.003, rot=(0, 7, 0))
    for s in (-1, 1):
        a.box((0.142, s * 0.150, 0.020), (0.075, 0.055, 0.040), "Walnut", bevel=0.006)
    a.hit(0.02, 0.09, -0.32, 0.32, 0.0, 1.85, rot=(0, -6, 0))
    a.hit(-0.15, -0.10, -0.22, 0.22, 0.0, 1.40, rot=(0, 9, 0))


# ------------------------------------------------------------------ 精品店
@asset("BagShelf", (0.40, 1.40, 2.10))
def bag_shelf(a):
    """带灯壁龛陈列柜：手袋和鞋，下面两个抽屉。"""
    w = 1.40
    for s in (-1, 1):
        a.box((0, s * (w / 2 - 0.020), 1.05), (0.40, 0.040, 2.10), "LacTaupe", bevel=0.003, grain="z")
        a.box((0.2005, s * (w / 2 - 0.020), 1.05), (0.003, 0.012, 2.02), "Brass", bevel=0.001)
    a.span(-0.20, 0.20, -w / 2 + 0.04, w / 2 - 0.04, 2.04, 2.10, "LacTaupe", bevel=0.003, grain="y")
    a.span(-0.20, 0.17, -w / 2 + 0.04, w / 2 - 0.04, 0.0, 0.07, "LacCharcoal", bevel=0.002)
    a.span(-0.20, -0.185, -w / 2 + 0.04, w / 2 - 0.04, 0.07, 2.04, "VelvetGrey", bevel=0.001)
    a.span(-0.185, 0.175, -w / 2 + 0.04, w / 2 - 0.04, 0.07, 0.42, "LacTaupe", bevel=0.002)
    for i in (0, 1):
        a.door(0.1755, -w / 2 + 0.04 + i * 0.66, -w / 2 + 0.70 + i * 0.66, 0.072, 0.418, "LacTaupe", handle="bar", hmat="Brass", style="flat")
    a.span(-0.185, 0.195, -0.015, 0.015, 0.45, 2.04, "LacTaupe", bevel=0.002, grain="z")
    a.box((0.1955, 0, 1.245), (0.003, 0.010, 1.58), "Brass", bevel=0.001)
    L = [0.42, 0.825, 1.23, 1.635]
    for k, z in enumerate(L):
        a.span(-0.185, 0.185, -w / 2 + 0.04, w / 2 - 0.04, z, z + 0.028, "Marble" if k == 0 else "LacTaupe", bevel=0.002, grain="y")
        a.span(0.185, 0.192, -w / 2 + 0.04, w / 2 - 0.04, z, z + 0.028, "Brass", bevel=0.001)
        top = L[k + 1] if k < 3 else 2.04
        for c in (-1, 1):
            a.box((-0.165, c * 0.3375, top - 0.007), (0.020, 0.62, 0.010), "LightPanel", bevel=0.003)                # 后沿灯条打亮背板
            a.box((0.165, c * 0.3375, top - 0.006), (0.014, 0.62, 0.008), "LightPanel", bevel=0.003)
    z = L[0] + 0.0285
    handbag(a, 0.02, -0.50, z, 6, "tote", "LeatherTan")
    handbag(a, 0.04, -0.17, z, -8, "bucket", "LeatherGreen", s=0.92)
    for s in (-1, 1):
        shoe(a, 0.04, 0.16 + s * 0.045, z, 4, "LeatherBlack", heel=True)
        shoe(a, 0.02, 0.33 + s * 0.048, z, -4, "LeatherBrown")
    handbag(a, 0.0, 0.54, z, -6, "flap", "LeatherRed", s=0.92)
    z = L[1] + 0.0285
    handbag(a, 0.03, -0.46, z, 5, "flap", "LeatherBlack")
    for s in (-1, 1):
        shoe(a, 0.04, -0.17 + s * 0.045, z, 5, "LeatherRed", heel=True)
    handbag(a, 0.0, 0.34, z, -5, "tote", "LeatherCream")
    z = L[2] + 0.0285
    a.box((0.0, -0.50, z + 0.030), (0.24, 0.24, 0.060), "Marble", bevel=0.003)                            # 展台
    handbag(a, 0.0, -0.50, z + 0.060, 8, "flap", "LeatherWhite", s=0.95)
    for s in (-1, 1):
        shoe(a, 0.03, -0.20 + s * 0.045, z, -5, "LeatherTan", heel=True)
    handbag(a, 0.03, 0.20, z, 4, "bucket", "LeatherBrown")
    handbag(a, 0.0, 0.48, z, -10, "tote", "LeatherRed", s=0.86)
    z = L[3] + 0.0285
    handbag(a, 0.0, -0.36, z, 0, "tote", "LeatherBlack", s=0.95)
    for i in range(3):                                         # 帽盒
        a.cyl((0.0, 0.22, z + i * 0.085), (0.0, 0.22, z + 0.082 + i * 0.085), 0.130 - i * 0.015, ("LacCream", "LacNavy", "LacCream")[i], seg=40, bevel=0.003)
        a.lathe([(0.1305 - i * 0.015, 0.055), (0.1325 - i * 0.015, 0.056), (0.1325 - i * 0.015, 0.083), (0, 0.0835)], ("LacCream", "LacNavy", "LacCream")[i], seg=40, center=(0, 0.22, z + i * 0.085))
    handbag(a, 0.04, 0.51, z, -6, "flap", "LeatherGreen", s=0.95)
    a.hit(-0.20, 0.20, -0.70, 0.70, 0.0, 0.45)
    a.hit(-0.20, -0.17, -0.70, 0.70, 0.45, 2.04)
    for s in (-1, 1):
        a.hit(-0.20, 0.20, s * 0.68 - 0.02, s * 0.68 + 0.02, 0.45, 2.10)
    for z in L[1:]:
        a.hit(-0.17, 0.19, -0.66, 0.66, z, z + 0.03)


@asset("LuxIsland", (0.80, 1.60, None))
def lux_island(a):
    """珠宝腕表中岛柜：大理石座、黄铜框、玻璃罩里绒面托盘。"""
    a.span(-0.36, 0.36, -0.76, 0.76, 0.0, 0.05, "Brass", bevel=0.003)
    a.span(-0.385, 0.385, -0.785, 0.785, 0.05, 0.62, "MarbleDark", bevel=0.004, grain="y")
    for s in (-1, 1):                                          # 竖向黄铜嵌条
        for y in (-0.52, -0.26, 0.0, 0.26, 0.52):
            a.box((s * 0.3855, y, 0.335), (0.004, 0.008, 0.55), "Brass", bevel=0.001)
        for x in (-0.19, 0.0, 0.19):
            a.box((x, s * 0.7855, 0.335), (0.008, 0.004, 0.55), "Brass", bevel=0.001)
    a.span(-0.40, 0.40, -0.80, 0.80, 0.62, 0.65, "Marble", bevel=0.004)
    a.span(-0.375, 0.375, -0.775, 0.775, 0.650, 0.658, "VelvetNavy", bevel=0.002)
    for sx in (-1, 1):                                         # 玻璃罩框
        for s in (-1, 1):
            a.box((sx * 0.391, s * 0.791, 0.795), (0.016, 0.016, 0.29), "Brass", bevel=0.002)
        a.box((sx * 0.391, 0, 0.935), (0.016, 1.57, 0.016), "Brass", bevel=0.002)
        a.box((sx * 0.391, 0, 0.657), (0.016, 1.57, 0.014), "Brass", bevel=0.002)
        a.box((sx * 0.372, 0, 0.930), (0.014, 1.55, 0.009), "LightPanel", bevel=0.003)
        a.span(sx * 0.391 - 0.003, sx * 0.391 + 0.003, -0.783, 0.783, 0.664, 0.927, "Glass", bevel=0.0005)
    for s in (-1, 1):
        a.box((0, s * 0.791, 0.935), (0.77, 0.016, 0.016), "Brass", bevel=0.002)
        a.box((0, s * 0.791, 0.657), (0.77, 0.016, 0.014), "Brass", bevel=0.002)
        a.span(-0.383, 0.383, s * 0.791 - 0.003, s * 0.791 + 0.003, 0.664, 0.927, "Glass", bevel=0.0005)
    a.span(-0.398, 0.398, -0.798, 0.798, 0.943, 0.951, "Glass", bevel=0.002)
    for side in (0, 180):
        with a.at((0, 0, 0), (0, 0, side)):
            for i in range(3):                                 # 三个斜面绒托盘
                y = -0.52 + i * 0.52
                with a.at((0.20, y, 0.660), (0, 6, 0)):
                    a.box((0, 0, 0.012), (0.28, 0.44, 0.022), "LeatherCream", bevel=0.005)
                    a.box((0, 0, 0.024), (0.255, 0.415, 0.004), "VelvetGrey", bevel=0.001)
                    if (i + side // 180) % 3 == 0:
                        for k in range(4):
                            watch(a, 0.03, -0.15 + k * 0.10, 0.026, 0, ("LeatherBrown", "Gold", "LeatherBlack", "Chrome")[k], ("Gold", "Gold", "Chrome", "Chrome")[k], "LeatherCream")
                    elif (i + side // 180) % 3 == 1:
                        for k in range(2):
                            necklace(a, -0.02, -0.11 + k * 0.22, 0.026, 0.155, "VelvetNavy", "Gold" if k else "Chrome")
                        for k in range(3):
                            ring_box(a, 0.085, -0.14 + k * 0.14, 0.026, a.rnd.uniform(-8, 8), "LeatherGreen")
                    else:
                        for r in range(3):                     # 戒指条
                            a.cyl((-0.07 + r * 0.075, -0.17, 0.036), (-0.07 + r * 0.075, 0.17, 0.036), 0.016, "VelvetNavy", seg=16)
                            for k in range(7):
                                y2 = -0.145 + k * 0.048
                                a.tube([(-0.07 + r * 0.075 + 0.0105 * math.cos(t * math.pi / 7), y2, 0.051 + 0.0105 * math.sin(t * math.pi / 7)) for t in range(14)], 0.0013, "Gold" if (r + k) % 3 else "Chrome", seg=5, closed=True)
                                a.sphere((-0.07 + r * 0.075 + 0.004, y2, 0.0635), 0.0032, ("GlassBlue", "GlossRed", "GlossGreen", "GlossWhite")[(r * 2 + k) % 4], seg=8)
    a.hit(-0.40, 0.40, -0.80, 0.80, 0.0, 0.95)


@asset("ShopBench", (0.55, 1.50, 0.45))
def shop_bench(a):
    """试鞋凳：竖向绗缝丝绒+黄铜底座。"""
    a.prism(rounded(0.55, 1.50, 0.20), 0.016, "Walnut", plane="xy", offset=0.130, bevel=0.003, smooth=60)
    ring = [(p, q, 0.012) for p, q in rounded(0.43, 1.36, 0.15)]
    a.tube(ring, None, "Brass", closed=True, flat=(0.024, 0.022))
    for sx in (-1, 1):
        for y in (-0.45, 0.0, 0.45):
            a.box((sx * 0.215, y, 0.072), (0.020, 0.024, 0.104), "Brass", bevel=0.002)
    for s in (-1, 1):
        a.box((0, s * 0.68, 0.072), (0.024, 0.020, 0.104), "Brass", bevel=0.002)
    # 侧面一圈竖泡：截面沿圆角矩形走一圈，每泡外鼓
    base = rounded(0.505, 1.455, 0.18)
    P = [Vector((p, q, 0)) for p, q in base]
    per = [0.0]
    for i in range(len(P)):
        per.append(per[-1] + (P[(i + 1) % len(P)] - P[i]).length)
    n = 28 * 8

    def at(d):
        d %= per[-1]
        for i in range(len(P)):
            if d <= per[i + 1]:
                return P[i].lerp(P[(i + 1) % len(P)], (d - per[i]) / (per[i + 1] - per[i]))
    rows = []
    for z, g in ((0.140, -0.012), (0.148, 0.000), (0.200, 0.006), (0.270, 0.007), (0.325, 0.003), (0.345, -0.012)):
        r = []
        for k in range(n):
            d = per[-1] * k / n
            p, q = at(d), at(d + 0.004) - at(d - 0.004)
            nrm = Vector((q.y, -q.x, 0)).normalized()
            b = abs(math.sin(math.pi * k / 8)) ** 0.55
            r.append(Vector((p.x, p.y, z)) + nrm * (g - 0.010 + 0.024 * b))
        rows.append(r)
    loft(a, rows, "VelvetPink", smooth=100)
    top = []                                                   # 坐垫：大圆角、上沿鼓边
    for inset, z in ((0.030, 0.342), (0.006, 0.350), (0.000, 0.372), (0.002, 0.402), (0.014, 0.426), (0.036, 0.438), (0.085, 0.444), (0.16, 0.448), (0.22, 0.449)):
        top.append([Vector((p, q, z)) for p, q in rounded_rect(0.55 - 2 * inset, 1.50 - 2 * inset, max(0.02, 0.20 - inset), 10)])
    loft(a, top, "VelvetPink", smooth=100)
    for z in (0.366, 0.408):
        a.tube([(p, q, z) for p, q in rounded_rect(0.549, 1.499, 0.20, 10)], 0.004, "VelvetPink", seg=6, closed=True)
    a.hit(-0.27, 0.27, -0.74, 0.74, 0.12, 0.45)
    a.hit(-0.22, 0.22, -0.68, 0.68, 0.0, 0.12)
