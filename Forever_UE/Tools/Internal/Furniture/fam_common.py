# 各类公共房间都能用的小件：垃圾桶、空调、饮水机、挂钟挂画、消防箱、大盆栽、会议椅、培训桌、窗帘。
# 坐标约定见flib.py：+X正面、-X靠墙、原点底面中心。上半截是通用小工具，别的家族也可以import。
import math

import bmesh
from mathutils import Matrix, Vector, noise

from flib import PRINTS, asset, frame, dirvec, rounded_rect
from fam_home import rounded


# ------------------------------------------------------------------ 工具
def crop(name, src, x0, x1, y0, y1):
    """从图集里已有的一块再裁一小块，登记成新名字(只在内存里)。x0..x1、y0..y1是0~1的比例，y向下。"""
    atlas, u0, v0, u1, v1 = PRINTS[src]
    PRINTS[name] = (atlas, u0 + (u1 - u0) * x0, v0 + (v1 - v0) * y0, u0 + (u1 - u0) * x1, v0 + (v1 - v0) * y1)
    return name


BARCODE = crop("_barcode", "Goods/label", 0.04, 0.96, 0.42, 0.92)
LINES = crop("_lines", "Books/paper", 0.04, 0.96, 0.22, 0.95)


def sheet(a, fn, nu, nv, mat, thick=0.004, closed=False, smooth=180.0, uvf=None, us=None, vs=None):
    """参数曲面做成有厚度的薄壳：fn(u,v)->(x,y,z)，u、v都是0~1。closed=u方向首尾相接。us/vs可以给不均匀的取样点。"""
    us = us or [i / nu for i in range(nu + (0 if closed else 1))]
    vs = vs or [j / nv for j in range(nv + 1)]
    nu, nv = len(us) - (0 if closed else 1), len(vs) - 1
    cnt = len(us)
    P = [[Vector(fn(u, v)) for v in vs] for u in us]

    def step(i, j, di, dj):
        i0, i1 = (i - di, i + di) if closed else (max(0, i - di), min(cnt - 1, i + di))
        return P[i1 % cnt][min(nv, j + dj)] - P[i0 % cnt][max(0, j - dj)]
    N = []
    for i in range(cnt):
        row = []
        for j in range(nv + 1):
            n = step(i, j, 1, 0).cross(step(i, j, 0, 1))
            row.append(n.normalized() if n.length > 1e-12 else Vector((0, 0, 1)))
        N.append(row)
    lu, lv = [0.0], [0.0]
    mid_j, mid_i = nv // 2, cnt // 2
    for i in range(1, cnt + 1):
        lu.append(lu[-1] + (P[i % cnt][mid_j] - P[i - 1][mid_j]).length)
    for j in range(1, nv + 1):
        lv.append(lv[-1] + (P[mid_i][j] - P[mid_i][j - 1]).length)
    o = (a.rnd.uniform(0, 7), a.rnd.uniform(0, 7))

    def uvat(i, j):
        if uvf:
            return uvf(us[i % cnt] if i < cnt else 1.0, vs[j])
        return (lu[i] + o[0], lv[j] + o[1])
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    G = [[[bm.verts.new(P[i][j] + N[i][j] * s * thick / 2) for j in range(nv + 1)] for i in range(cnt)] for s in (1, -1)]

    def quad(q, uvs):
        f = bm.faces.new(q)
        for l, c in zip(f.loops, uvs):
            l[uv].uv = c
    for k, g in enumerate(G):
        for i in range(nu):
            for j in range(nv):
                q = [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]
                if k:
                    q = q[::-1]
                quad([g[x % cnt][y] for x, y in q], [uvat(x, y) for x, y in q])
    F, B = G
    for i in range(nu):                                         # 边上封口
        n = (i + 1) % cnt
        quad([F[i][0], B[i][0], B[n][0], F[n][0]], [uvat(i, 0), uvat(i, 0), uvat(i + 1, 0), uvat(i + 1, 0)])
        quad([F[i][nv], F[n][nv], B[n][nv], B[i][nv]], [uvat(i, nv), uvat(i + 1, nv), uvat(i + 1, nv), uvat(i, nv)])
    if not closed:
        for j in range(nv):
            quad([F[0][j], F[0][j + 1], B[0][j + 1], B[0][j]], [uvat(0, j), uvat(0, j + 1), uvat(0, j + 1), uvat(0, j)])
            quad([F[nu][j], B[nu][j], B[nu][j + 1], F[nu][j + 1]], [uvat(nu, j), uvat(nu, j), uvat(nu, j + 1), uvat(nu, j + 1)])
    bm.normal_update()
    a.merge(bm, mat, smooth)


def panel_hole(a, x, t, y0, y1, z0, z1, cy, cz, r, mat, seg=56):
    """朝+X的薄板，中间开一个圆孔(孔边有厚度)。"""
    ang = sorted([2 * math.pi * k / seg for k in range(seg)] + [math.atan2(q - cz, p - cy) % (2 * math.pi) for p in (y0, y1) for q in (z0, z1)])
    ang = [v for i, v in enumerate(ang) if i == 0 or v - ang[i - 1] > 1e-4]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rows = []
    for v in ang:
        c, s = math.cos(v), math.sin(v)
        k = min([((y1 if c > 0 else y0) - cy) / c if abs(c) > 1e-6 else 9, ((z1 if s > 0 else z0) - cz) / s if abs(s) > 1e-6 else 9])
        ring = []
        for d in (x + t / 2, x - t / 2):
            ring += [bm.verts.new((d, cy + c * k, cz + s * k)), bm.verts.new((d, cy + c * (r + k) / 2, cz + s * (r + k) / 2)), bm.verts.new((d, cy + c * r, cz + s * r))]
        rows.append(ring)
    n = len(rows)
    for i in range(n):
        A, B = rows[i], rows[(i + 1) % n]
        for p, q in ((0, 1), (1, 2), (2, 5), (5, 4), (4, 3), (3, 0)):
            bm.faces.new([A[p], B[p], B[q], A[q]])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        for l in f.loops:
            l[uv].uv = (l.vert.co.y, l.vert.co.z)
    a.merge(bm, mat, 30.0)


def sweep_frame(a, w, h, profile, mat, center=(0, 0, 0)):
    """画框：profile=[(离外沿的内缩, x)]首尾相接，四角45度对接，木纹顺着每条边。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    cs = [(1, 1), (-1, 1), (-1, -1), (1, -1)]
    for k in range(4):
        p, q = cs[k], cs[(k + 1) % 4]
        A = [bm.verts.new((x, p[0] * (w / 2 - i), p[1] * (h / 2 - i))) for i, x in profile]
        B = [bm.verts.new((x, q[0] * (w / 2 - i), q[1] * (h / 2 - i))) for i, x in profile]
        d, o = 0.0, a.rnd.uniform(0, 5)
        n = len(profile)
        for i in range(n):
            j = (i + 1) % n
            e = math.hypot(profile[j][0] - profile[i][0], profile[j][1] - profile[i][1])
            f = bm.faces.new([A[i], B[i], B[j], A[j]])
            for l, dd in zip(f.loops, (d, d, d + e, d + e)):
                l[uv].uv = ((l.vert.co.y if k % 2 == 0 else l.vert.co.z) + o, dd + o)
            d += e
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, 32.0, Matrix.Translation(center))


def wrap_label(a, tile, base, r, h, arc=130.0, mid=0.0):
    """圆柱面上的标签：base=标签底边所在的轴心点，arc=包住的角度，mid=正中朝向(度，0=+X)。"""
    atlas, u0, v0, u1, v1 = PRINTS[tile]
    x, y, z = base
    k, m = math.radians(arc), math.radians(mid)

    def f(u, v):
        t = m + (u - 0.5) * k
        return (x + r * math.cos(t), y + r * math.sin(t), z + h * (1 - v))
    # 外法线朝外：u沿+Y、v向下时叉积朝里，所以u反着走
    sheet(a, lambda u, v: f(1 - u, v), 14, 1, "Print" + atlas, thick=0.0005, uvf=lambda u, v: (u1 + (u0 - u1) * u, v0 + (v1 - v0) * v))


SEG7 = {"0": "abcdef", "1": "bc", "2": "abged", "3": "abgcd", "4": "fgbc", "5": "afgcd", "6": "afgedc", "7": "abc", "8": "abcdefg", "9": "abcdfg"}


def seg7(a, text, x, y, z, h, mat="LightCool"):
    """朝+X的数码管数字，(y,z)=中心。"""
    w, t = h * 0.5, h * 0.11
    step = w * 1.5
    for i, ch in enumerate(text):
        c = y + (i - (len(text) - 1) / 2) * step
        bars = {"a": (0, h / 2, w, t), "d": (0, -h / 2, w, t), "g": (0, 0, w, t), "b": (w / 2, h / 4, t, h / 2), "c": (w / 2, -h / 4, t, h / 2), "f": (-w / 2, h / 4, t, h / 2), "e": (-w / 2, -h / 4, t, h / 2)}
        for s in SEG7.get(ch, ""):
            dy, dz, sy, sz = bars[s]
            a.box((x, c + dy, z + dz), (0.001, max(sy - t * 0.3, t), max(sz - t * 0.3, t)), mat, bevel=0, seg=1)


def screw(a, p, normal="+x", r=0.0045, mat="Steel"):
    m = frame(p, dirvec(normal))
    a.lathe([(0, 0), (r, 0), (r, r * 0.25), (r * 0.6, r * 0.55), (0, r * 0.6)], mat, seg=12, matrix=m, smooth=60)
    a.xf.append(a.xf[-1] @ m)
    a.box((0, 0, r * 0.6), (r * 1.1, r * 0.22, r * 0.12), "Black", bevel=0, seg=1, rot=(0, 0, a.rnd.uniform(0, 180)))
    a.xf.pop()


def vents(a, x, y0, y1, z0, z1, n, mat, axis="y", lip=0.006):
    """朝+X的百叶：黑底+斜片。axis=片的走向。"""
    a.span(x - 0.002, x + 0.0006, y0, y1, z0, z1, "Black", bevel=0, seg=1)
    for i in range(n):
        if axis == "y":
            z = z0 + (z1 - z0) * (i + 0.5) / n
            a.box((x + lip * 0.4, (y0 + y1) / 2, z), (lip * 1.5, y1 - y0, (z1 - z0) / n * 0.42), mat, bevel=0.0006, seg=1, rot=(0, 28, 0))
        else:
            y = y0 + (y1 - y0) * (i + 0.5) / n
            a.box((x + lip * 0.4, y, (z0 + z1) / 2), (lip * 1.2, (y1 - y0) / n * 0.45, z1 - z0), mat, bevel=0.0006, seg=1)


def glass_door(a, x, y0, y1, z0, z1, mat, f=0.045, t=0.02, glass="Glass", hinge=-1, handle=None, hmat="Chrome"):
    """朝+X的框门：四条框、胶条、玻璃、合页。x=门的背面。hinge=合页在-Y(-1)还是+Y(1)侧。"""
    g = 0.0015
    y0, y1, z0, z1 = y0 + g, y1 - g, z0 + g, z1 - g
    for p, q, r, s in ((y0, y0 + f, z0, z1), (y1 - f, y1, z0, z1), (y0 + f, y1 - f, z0, z0 + f), (y0 + f, y1 - f, z1 - f, z1)):
        a.span(x, x + t, p, q, r, s, mat, bevel=0.002)
    for p, q, r, s in ((y0 + f, y0 + f + 0.005, z0 + f, z1 - f), (y1 - f - 0.005, y1 - f, z0 + f, z1 - f), (y0 + f, y1 - f, z0 + f, z0 + f + 0.005), (y0 + f, y1 - f, z1 - f - 0.005, z1 - f)):
        a.span(x + 0.004, x + t - 0.004, p, q, r, s, "Rubber", bevel=0.0008, seg=1)
    if glass:
        a.span(x + t * 0.4, x + t * 0.4 + 0.004, y0 + f - 0.002, y1 - f + 0.002, z0 + f - 0.002, z1 - f + 0.002, glass, bevel=0, seg=1)
    hy = y0 - g if hinge < 0 else y1 + g
    for z in (z0 + (z1 - z0) * 0.14, z1 - (z1 - z0) * 0.14):
        a.cyl((x + t * 0.6, hy, z - 0.03), (x + t * 0.6, hy, z + 0.03), 0.006, hmat, seg=12)
    if handle:
        a.handle((x + t, (y1 - f / 2) if hinge < 0 else (y0 + f / 2), (z0 + z1) / 2), handle, hmat, "z")


# ------------------------------------------------------------------ 垃圾桶
@asset("TrashBin_A", (0.30, 0.30, None))
def trash_bin_a(a):
    """脚踏桶：拉丝钢桶身、黑底圈、翻盖、露出一圈垃圾袋。"""
    a.lathe([(0, 0), (0.126, 0), (0.130, 0.004), (0.130, 0.035), (0, 0.035)], "PlasticBlack", seg=48)
    a.lathe([(0.128, 0.035), (0.141, 0.037), (0.143, 0.042), (0.143, 0.555), (0.140, 0.558), (0.136, 0.558)], "Steel", seg=64, smooth=35)
    a.lathe([(0.1436, 0.046), (0.1446, 0.048), (0.1446, 0.053), (0.1436, 0.055)], "SteelDark", seg=64)

    def bag(u, v):                                              # 翻到桶沿外的袋口
        t = u * 2 * math.pi
        w = noise.noise(Vector((math.cos(t) * 5, math.sin(t) * 5, v * 2)))
        r = 0.1445 + 0.0022 * math.sin(v * math.pi) + 0.0022 * w
        return (r * math.cos(t), r * math.sin(t), 0.565 - 0.030 * v - 0.010 * v * noise.noise(Vector((math.cos(t) * 3, math.sin(t) * 3, 4))))
    sheet(a, bag, 72, 6, "PlasticBlack", thick=0.001, closed=True)
    a.lathe([(0.138, 0.560), (0.147, 0.561), (0.149, 0.566), (0.149, 0.585), (0.146, 0.590)], "PlasticBlack", seg=64)       # 盖的黑圈
    a.lathe([(0.1465 * math.cos(t) ** 0.55, 0.588 + 0.062 * math.sin(t)) for t in [math.pi / 2 * k / 16 for k in range(16)]] + [(0, 0.650)], "Steel", seg=64, smooth=70)
    a.box((-0.146, 0, 0.565), (0.022, 0.085, 0.055), "PlasticBlack", bevel=0.006)                                        # 合页座
    a.rod((-0.155, -0.035, 0.590), (-0.155, 0.035, 0.590), 0.005, "Steel")
    a.prism([(0.10, -0.048), (0.146, -0.042), (0.160, -0.026), (0.160, 0.026), (0.146, 0.042), (0.10, 0.048)], 0.008, "Steel", plane="xy", offset=0.020, bevel=0.003)
    a.box((0.142, 0, 0.0250), (0.022, 0.056, 0.003), "Rubber", bevel=0.001)
    for i in range(4):
        a.box((0.135 + i * 0.005, 0, 0.0268), (0.002, 0.05, 0.0012), "PlasticDark", bevel=0, seg=1)
    a.tube([(-0.02, -0.143, 0.40), (-0.02, -0.150, 0.385), (0.02, -0.150, 0.385), (0.02, -0.143, 0.40)], 0.003, "SteelDark", seg=8, fillet=0.008)
    a.hit_capsule((0, 0, 0.13), (0, 0, 0.52), 0.14)


@asset("TrashBin_B", (0.45, 0.95, None))
def trash_bin_b(a):
    """两分类垃圾亭：钢框、左蓝可回收右灰其他，上面投放口带推板。"""
    d, w = 0.225, 0.475
    a.span(-d + 0.03, d - 0.035, -w + 0.03, w - 0.03, 0.0, 0.05, "MetalBlack", bevel=0.003)
    a.span(-d, d - 0.022, -w, w, 0.05, 0.075, "MetalDark", bevel=0.004)
    for s in (-1, 1):                                           # 侧板
        a.span(-d, d - 0.022, s * w - (0.022 if s > 0 else 0), s * w + (0.022 if s < 0 else 0), 0.075, 1.0, "Steel", bevel=0.004, grain="z")
    a.span(-d, -d + 0.015, -w + 0.022, w - 0.022, 0.075, 1.0, "MetalDark", bevel=0.001)
    a.span(-d + 0.015, d - 0.03, -0.011, 0.011, 0.075, 1.0, "MetalDark", bevel=0.002)
    a.prism([(-d, 0.998), (d - 0.005, 0.998), (d, 1.004), (d, 1.022), (d - 0.02, 1.030), (-d, 1.050)], 2 * w, "MetalDark", plane="xz", bevel=0.005)
    for s, m, tile, sign in ((-1, "MetalBlue", "Signs/recycle", "Signs/recycle"), (1, "MetalGrey", "Signs/trash", "Signs/trash")):
        y0, y1 = sorted((s * 0.013, s * (w - 0.024)))
        c = (y0 + y1) / 2
        a.span(-d + 0.015, d - 0.05, y0, y1, 0.075, 0.69, "Black", bevel=0, seg=1)
        a.door(d - 0.045, y0, y1, 0.078, 0.700, m, thick=0.022)                                                     # 下门
        a.span(d - 0.0235, d - 0.0215, y0 + 0.03, y1 - 0.03, 0.11, 0.14, m, bevel=0.0008)
        a.cyl((d - 0.023, y1 - 0.035 if s < 0 else y0 + 0.035, 0.62), (d - 0.014, y1 - 0.035 if s < 0 else y0 + 0.035, 0.62), 0.012, "Chrome", seg=20)   # 锁
        a.box((d - 0.0137, y1 - 0.035 if s < 0 else y0 + 0.035, 0.62), (0.001, 0.0025, 0.010), "Black", bevel=0, seg=1)
        a.picture(sign, (d - 0.0206, c, 0.46), 0.30, 0.118)
        a.box((d - 0.0222, c, 0.46), (0.0024, 0.312, 0.130), "LacWhite", bevel=0.0006)
        for q in (-1, 1):                                       # 四颗铆钉
            for z in (0.405, 0.515):
                a.sphere((d - 0.0212, c + q * 0.149, z), 0.0035, "Steel", seg=8)
        # 投放口：框+黑洞+斜推板
        for p, q, r, t in ((y0, y0 + 0.05, 0.70, 0.995), (y1 - 0.05, y1, 0.70, 0.995), (y0 + 0.05, y1 - 0.05, 0.70, 0.755), (y0 + 0.05, y1 - 0.05, 0.935, 0.995)):
            a.span(d - 0.045, d - 0.024, p, q, r, t, m, bevel=0.002)
        a.span(-d + 0.02, d - 0.12, y0, y1, 0.70, 0.99, "Black", bevel=0, seg=1)
        a.span(-d + 0.10, d - 0.045, y0 + 0.02, y1 - 0.02, 0.70, 0.745, "MetalBlack", bevel=0.001)
        a.tube([(d - 0.0235, y0 + 0.05, 0.755), (d - 0.0235, y1 - 0.05, 0.755), (d - 0.0235, y1 - 0.05, 0.935), (d - 0.0235, y0 + 0.05, 0.935)], 0.005, "Chrome", seg=8, closed=True, fillet=0.012)
        with a.at((d - 0.055, c, 0.932), (0, 17, 0)):
            a.box((0, 0, -0.072), (0.004, y1 - y0 - 0.112, 0.142), "Steel", bevel=0.0012, grain="y")
            a.rod((0, -(y1 - y0) / 2 + 0.05, 0), (0, (y1 - y0) / 2 - 0.05, 0), 0.005, "SteelDark")
            a.box((0.004, 0, -0.130), (0.010, 0.12, 0.012), "SteelDark", bevel=0.002)
    for sx in (-1, 1):
        for s in (-1, 1):
            a.cyl((sx * 0.15, s * 0.41, 0), (sx * 0.15, s * 0.41, 0.03), 0.02, "Rubber", seg=16)
    a.lathe([(0, 0), (0.055, 0), (0.06, 0.004), (0.06, 0.018), (0.055, 0.018), (0.052, 0.008), (0, 0.007)], "Steel", seg=32, center=(-0.02, 0, 1.036))   # 顶上烟灰碟
    a.hit(-d, d, -w, w, 0.0, 1.03)


# ------------------------------------------------------------------ 空调
@asset("AcWall", (0.24, 0.90, None))
def ac_wall(a):
    a.wall, a.ground = True, False
    y0, y1 = -0.45, 0.408                                        # 右侧留给冷媒管
    yc, w = (y0 + y1) / 2, y1 - y0
    front = [(0.080, 0.299), (0.103, 0.289), (0.116, 0.268), (0.120, 0.22), (0.120, 0.15), (0.117, 0.105), (0.112, 0.092)]
    a.prism([(-0.12, 0.002), (-0.12, 0.294), (0.06, 0.294), (0.076, 0.27), (0.076, 0.10), (0.0, 0.062), (-0.03, 0.002)], w - 0.03, "PlasticWhite", plane="xz", offset=yc, bevel=0.002, grain="y")
    a.prism(front + [(0.078, 0.092), (0.078, 0.287), (0.02, 0.290), (0.02, 0.2995)], w - 0.034, "GlossWhite", plane="xz", offset=yc, bevel=0.002, grain="y", smooth=50)
    for s in (-1, 1):                                            # 两头端盖
        a.prism([(-0.12, 0.0), (-0.12, 0.298), (0.02, 0.298)] + front[0:6] + [(0.104, 0.066), (0.078, 0.034), (0.035, 0.008), (0.0, 0.0)], 0.0155, "GlossWhite", plane="xz", offset=yc + s * (w / 2 - 0.008), bevel=0.003, smooth=50)
    yy0, yy1 = y0 + 0.017, y1 - 0.017
    a.prism([(0.0765, 0.099), (0.0, 0.061), (-0.030, 0.002), (-0.026, 0.002), (0.003, 0.057), (0.0765, 0.094)], yy1 - yy0, "Black", plane="xz", offset=yc, bevel=0)
    for i in range(26):                                          # 出风口里的竖摆叶
        y = yy0 + (yy1 - yy0) * (i + 0.5) / 26
        a.prism([(0.074, 0.092), (0.02, 0.064), (0.012, 0.045), (0.055, 0.045), (0.082, 0.072)], 0.0016, "PlasticGrey", plane="xz", offset=y, bevel=0, rot=(0, 0, 0))
    a.rod((0.045, yy0, 0.062), (0.045, yy1, 0.062), 0.002, "PlasticGrey", seg=6)

    def flap(u, v):                                              # 横导风板(微弯，半开)
        t = v
        x, z = 0.006 + 0.100 * t, 0.004 + 0.024 * t + 0.022 * t * t
        return (x, yy0 + 0.004 + (yy1 - yy0 - 0.008) * u, z)
    sheet(a, flap, 8, 8, "GlossWhite", thick=0.005, smooth=50)
    a.span(-0.10, 0.05, yy0 + 0.02, yy1 - 0.02, 0.2935, 0.2955, "Black", bevel=0, seg=1)                                     # 顶部进风格栅
    for i in range(9):
        a.box((-0.092 + i * 0.0165, yc, 0.2965), (0.0055, yy1 - yy0 - 0.03, 0.004), "PlasticWhite", bevel=0.001, seg=1)
    for i in range(7):
        a.box((-0.025, yy0 + 0.03 + (yy1 - yy0 - 0.06) * i / 6, 0.2965), (0.15, 0.005, 0.0045), "PlasticWhite", bevel=0.001, seg=1)
    seg7(a, "26", 0.1204, y1 - 0.13, 0.175, 0.026)
    a.sphere((0.1200, y1 - 0.175, 0.163), 0.0022, "LedGreen", seg=8)
    a.box((0.1200, y0 + 0.085, 0.165), (0.0012, 0.066, 0.010), "Chrome", bevel=0.0004, seg=1)                             # 无字铭牌
    a.picture(BARCODE, (-0.02, y1 + 0.0006, 0.15), 0.07, 0.03, face="+y")
    a.tube([(-0.07, y1 - 0.02, 0.055), (-0.07, 0.428, 0.055), (-0.116, 0.428, 0.055)], 0.017, "PlasticWhite", seg=18, fillet=0.016)    # 冷媒管拐进墙
    a.cyl((-0.120, 0.428, 0.055), (-0.114, 0.428, 0.055), 0.023, "PlasticWhite", seg=24)
    for k in range(3):
        a.lathe([(0.0172, 0), (0.0182, 0.002), (0.0172, 0.004)], "PlasticGrey", seg=18, matrix=frame((-0.085 - k * 0.008, 0.428, 0.055), (-1, 0, 0)))
    a.hit(-0.12, 0.12, -0.45, 0.45, 0.0, 0.30)


def cabinet_outline(x0, x1, hw, r, notch=None):
    """柜机截面：后角直、前角大圆。notch=(半宽,底x)时正面开槽。"""
    arc = [(x1 - r + r * math.cos(t), hw - r + r * math.sin(t)) for t in [math.pi / 2 * k / 10 for k in range(11)]]
    pts = [(x0, -hw)] + [(x, -y) for x, y in reversed(arc)]
    if notch:
        pts += [(x1, -notch[0]), (notch[1], -notch[0]), (notch[1], notch[0]), (x1, notch[0])]
    return pts + arc + [(x0, hw)]


@asset("AcCabinet", (0.40, 0.50, None))
def ac_cabinet(a):
    """立柜空调：圆角机身，上出风口、黑玻显示屏、下进风格栅。"""
    x0, x1, hw, r, n = -0.20, 0.20, 0.232, 0.06, 0.165
    full, slot = cabinet_outline(x0, x1, hw, r), cabinet_outline(x0, x1, hw, r, (n, 0.10))
    a.prism(cabinet_outline(x0 + 0.02, x1 - 0.015, hw - 0.012, r - 0.01), 0.055, "PlasticDark", plane="xy", offset=0.0275, bevel=0.003)
    for p, z0, z1, m in ((full, 0.055, 0.10, "GlossWhite"), (slot, 0.10, 0.52, "GlossWhite"), (full, 0.52, 1.30, "GlossWhite"), (slot, 1.30, 1.735, "GlossWhite"), (full, 1.735, 1.85, "GlossWhite")):
        a.prism(p, z1 - z0 - 0.0015, m, plane="xy", offset=(z0 + z1) / 2, bevel=0.0035, grain="z", smooth=50)
    for z0, z1 in ((0.10, 0.52), (1.30, 1.735)):                 # 风口内壁
        a.span(0.095, 0.104, -n + 0.001, n - 0.001, z0, z1, "Black", bevel=0, seg=1)
    for i in range(13):                                          # 出风竖摆叶+横导风板
        y = -n + 2 * n * (i + 0.5) / 13
        a.box((0.140, y, 1.5175), (0.05, 0.0022, 0.43), "PlasticGrey", bevel=0, seg=1, rot=(0, 0, 18))
    for i in range(8):
        z = 1.325 + 0.385 * i / 7
        a.box((0.181, 0, z), (0.034, 2 * n - 0.004, 0.006), "GlossWhite", bevel=0.002, rot=(0, -16, 0))
    for i in range(21):                                          # 进风格栅
        a.box((0.188, 0, 0.112 + 0.396 * i / 20), (0.016, 2 * n - 0.002, 0.008), "PlasticWhite", bevel=0.002, seg=1, rot=(0, 30, 0))
    for y in (-0.055, 0.055):
        a.box((0.176, y, 0.31), (0.010, 0.006, 0.415), "PlasticWhite", bevel=0.001, seg=1)
    a.span(0.2, 0.2045, -n, n, 0.535, 1.285, "GlossWhite", bevel=0.002)                                               # 面板+金属饰条
    for s in (-1, 1):
        a.box((0.2035, s * (n + 0.0045), 0.91), (0.006, 0.006, 0.752), "Brass", bevel=0.0015, seg=1)
    a.box((0.2052, 0, 1.16), (0.0025, 0.15, 0.19), "GlossBlack", bevel=0.001)
    seg7(a, "26", 0.2070, 0, 1.195, 0.055)
    a.tube([(0.2068, 0.052, 1.222), (0.2068, 0.056, 1.226), (0.2068, 0.060, 1.222), (0.2068, 0.056, 1.218)], 0.0010, "LightCool", seg=5, closed=True)
    for i in range(5):
        a.cyl((0.2060, -0.05 + i * 0.025, 1.100), (0.2070, -0.05 + i * 0.025, 1.100), 0.0065, "PlasticGrey", seg=16, bevel=0.0003)
        a.box((0.2072, -0.05 + i * 0.025, 1.100), (0.0006, 0.005, 0.0014), "LacWhite", bevel=0, seg=1)
    a.sphere((0.2068, 0, 1.078), 0.002, "LedGreen", seg=8)
    a.box((0.2048, 0, 0.62), (0.0012, 0.10, 0.016), "Brass", bevel=0.0004, seg=1)                                        # 铭牌条
    a.picture(BARCODE, (-0.06, hw + 0.0008, 0.95), 0.09, 0.05, face="+y")
    a.tube([(-0.14, hw - 0.01, 0.16), (-0.14, 0.247, 0.16), (-0.198, 0.247, 0.16)], 0.016, "PlasticWhite", seg=16, fillet=0.014)           # 冷媒管
    a.lathe([(0, 0), (0.024, 0), (0.022, 0.004), (0, 0.004)], "PlasticGrey", seg=20, matrix=frame((-0.14, hw - 0.001, 0.16), (0, 1, 0)))
    a.hit(x0, x1, -hw, hw, 0.0, 1.85)


@asset("AcOutdoor", (0.36, 0.92, None))
def ac_outdoor(a):
    """空调外机：圆风口钢丝网罩里真有扇叶，左侧和背面是翅片，右侧阀门盖。"""
    x0, x1, w, z0, z1 = -0.155, 0.150, 0.455, 0.045, 0.70
    body, cy, cz, R = "MetalWhite", -0.125, 0.375, 0.262
    ys = 0.195                                                    # 风机仓和压缩机仓的分界
    a.span(x0 + 0.01, x1 - 0.005, -w + 0.004, w - 0.004, z0, z0 + 0.03, body, bevel=0.003)                                  # 底盘
    a.span(x0, x1 + 0.004, -w, w, z1 - 0.028, z1, body, bevel=0.007, seg=3)                                                # 顶盖(带翻边)
    panel_hole(a, x1 - 0.004, 0.008, -w + 0.004, ys, z0 + 0.012, z1 - 0.028, cy, cz, R, body)
    a.lathe([(R + 0.012, 0.004), (R + 0.006, 0.010), (R - 0.002, 0.006), (R - 0.008, -0.05), (R - 0.004, -0.05), (R + 0.002, 0.0)], body, seg=64, matrix=frame((x1 - 0.004, cy, cz), (1, 0, 0)), smooth=50)
    a.span(x0 + 0.028, x1 - 0.02, ys - 0.004, ys + 0.002, z0 + 0.03, z1 - 0.03, "Galvanized", bevel=0)                         # 隔板
    a.span(x0 + 0.028, x0 + 0.034, -w + 0.03, ys, z0 + 0.03, z1 - 0.03, "SteelDark", bevel=0)
    # 右半正面：凸筋压型板
    a.span(x1 - 0.008, x1, ys + 0.002, w - 0.004, z0 + 0.012, z1 - 0.030, body, bevel=0.002)
    for i in range(5):
        a.box((x1 + 0.0005, (ys + w) / 2, 0.36 + i * 0.045), (0.006, 0.17, 0.016), body, bevel=0.0028, seg=3)
    a.picture("Signs/shock", (x1 + 0.0008, (ys + w) / 2, 0.275), 0.10, 0.048)
    a.picture(BARCODE, (x1 + 0.0008, (ys + w) / 2, 0.15), 0.12, 0.075)
    a.box((x1 + 0.0007, (ys + w) / 2, 0.622), (0.0015, 0.13, 0.018), "MetalBlue", bevel=0.0005, seg=1)
    a.span(x0 + 0.10, x1 - 0.004, w - 0.010, w - 0.002, z0 + 0.012, z1 - 0.028, body, bevel=0.002)                           # 右侧板
    a.span(x0, x0 + 0.03, 0.22, w - 0.002, z0 + 0.012, z1 - 0.028, body, bevel=0.002)
    for s, y in ((-1, -w + 0.004), (1, w - 0.004)):              # 后角立柱
        a.span(x0, x0 + 0.022, *sorted((y, y - s * 0.03)), z0 + 0.012, z1 - 0.028, body, bevel=0.002)
    a.span(x1 - 0.03, x1 - 0.006, -w + 0.0045, -w + 0.010, z0 + 0.012, z1 - 0.028, body, bevel=0.002)
    n = 74                                                       # 冷凝器翅片：背面和左侧
    for i in range(n):
        a.box((x0 + 0.014, -w + 0.04 + (0.215 + w - 0.045) * i / (n - 1), 0.36), (0.022, 0.0012, 0.59), "Alu", bevel=0, seg=1)
    for i in range(32):
        a.box((x0 + 0.03 + (x1 - x0 - 0.066) * i / 31, -w + 0.016, 0.36), (0.0012, 0.020, 0.59), "Alu", bevel=0, seg=1)
    a.span(x0 + 0.024, x1 - 0.03, -w + 0.026, -w + 0.03, z0 + 0.03, z1 - 0.03, "Black", bevel=0, seg=1)
    for k in range(9):                                           # 铜管(翅片间露一点)和护网
        z = 0.10 + k * 0.066
        a.tube([(x1 - 0.034, -w + 0.016, z), (x0 + 0.014, -w + 0.016, z), (x0 + 0.014, 0.21, z)], 0.0042, "Copper", seg=6, fillet=0.02, caps=False)
    for k in range(7):
        a.rod((x0 + 0.02, -w + 0.0035, 0.12 + k * 0.085), (x1 - 0.02, -w + 0.0035, 0.12 + k * 0.085), 0.0016, body, seg=6)
    # 扇叶、电机
    fx = x1 - 0.055
    with a.at((fx, cy, cz), (a.rnd.uniform(0, 120), 0, 0)):
        for b in range(3):
            base = b * 2 * math.pi / 3

            def blade(u, v, base=base):
                r = 0.045 + (R - 0.030 - 0.045) * u
                sweep = 0.55 * u ** 1.5
                half = 0.50 + 0.10 * u
                t = base + sweep + (v - 0.5) * 2 * half
                return (0.030 * math.cos(v * math.pi) * (1 - 0.35 * u), r * math.cos(t), r * math.sin(t))
            sheet(a, blade, 8, 10, "PlasticGrey", thick=0.003, smooth=60)
        a.lathe([(0, -0.035), (0.05, -0.035), (0.052, 0.015), (0.046, 0.026), (0.02, 0.031), (0, 0.032)], "PlasticGrey", seg=28, matrix=frame((0, 0, 0), (1, 0, 0)), smooth=50)
    a.cyl((x0 + 0.04, cy, cz), (fx - 0.03, cy, cz), 0.055, "CastIron", seg=28)
    a.box((x0 + 0.05, cy, 0.36), (0.02, 0.05, 0.59), "Galvanized", bevel=0.001)
    # 网罩：同心钢丝圈+放射筋，中间微鼓
    def dome(r):
        return x1 + 0.006 + 0.014 * (1 - (r / R) ** 2)
    k, r = 0, 0.045
    while r < R - 0.004:
        a.tube([(dome(r), cy + r * math.cos(t), cz + r * math.sin(t)) for t in [2 * math.pi * i / 44 for i in range(44)]], 0.0017, "MetalBlack", seg=5, closed=True, caps=False)
        r += 0.0155
    for i in range(8):
        t = math.pi / 8 + i * math.pi / 4
        a.tube([(dome(q) - 0.002, cy + q * math.cos(t), cz + q * math.sin(t)) for q in (0.03, 0.10, 0.18, R + 0.006)], 0.0026, "MetalBlack", seg=6)
        screw(a, (x1 + 0.0005, cy + (R + 0.016) * math.cos(t), cz + (R + 0.016) * math.sin(t)), mat="Steel") if i % 2 == 0 else None
    a.lathe([(0.048, 0), (0.048, 0.004), (0.04, 0.008), (0, 0.010)], "MetalBlack", seg=28, matrix=frame((dome(0) - 0.004, cy, cz), (1, 0, 0)))
    # 阀门盖、阀门、管子
    a.prism([(-0.02, 0.13), (-0.02, 0.36), (0.10, 0.36), (0.10, 0.13)], 0.012, body, plane="xz", offset=w + 0.003, bevel=0.005)
    a.tube([(0.015, w + 0.007, 0.30), (0.065, w + 0.007, 0.30)], 0.004, "PlasticGrey", seg=8)
    for x, z, rr in ((0.02, 0.105, 0.007), (0.07, 0.105, 0.010)):
        a.cyl((x, w - 0.008, z), (x, w + 0.006, z), rr + 0.004, "Brass", seg=6, bevel=0.001)
    for z in (0.08, 0.62):
        for y in (ys + 0.02, w - 0.02):
            screw(a, (x1, y, z))
    for y in (-w + 0.02, ys - 0.02):
        for z in (0.075, 0.655):
            screw(a, (x1, y, z))
    for y in (-0.30, 0.30):                                      # 地脚：槽钢+减震垫
        a.span(-0.18, 0.18, y - 0.028, y + 0.028, 0.012, 0.047, "Galvanized", bevel=0.004)
        for x in (-0.155, 0.155):
            a.box((x, y, 0.007), (0.045, 0.07, 0.014), "Rubber", bevel=0.003)
        for x in (-0.168, 0.168):
            a.cyl((x, y, 0.045), (x, y, 0.053), 0.008, "Steel", seg=6, bevel=0.001)
    a.hit(-0.155, 0.16, -0.455, 0.455, 0.0, 0.70)


# ------------------------------------------------------------------ 饮水机
@asset("WaterDispenser", (0.36, 0.34, None))
def water_dispenser(a):
    d0, d1, w = -0.18, 0.165, 0.17
    a.span(d0 + 0.02, d1 - 0.02, -w + 0.015, w - 0.015, 0.0, 0.03, "PlasticDark", bevel=0.003)
    a.span(d0, d1, -w, w, 0.03, 0.60, "PlasticWhite", bevel=0.014, seg=4)                                                # 下柜
    a.door(d1 - 0.002, -w + 0.018, w - 0.018, 0.055, 0.575, "GlossWhite", thick=0.012)
    a.box((d1 + 0.0095, -w + 0.045, 0.40), (0.004, 0.022, 0.12), "PlasticGrey", bevel=0.0018)
    a.span(d0 + 0.001, 0.03, -w + 0.001, w - 0.001, 0.598, 0.90, "PlasticWhite", bevel=0.010, seg=3)                                              # 取水凹槽：后体+两侧颊
    for s in (-1, 1):
        a.prism([(0.0, 0.598), (d1 - 0.001, 0.598), (d1 - 0.012, 0.70), (d1 - 0.012, 0.90), (0.0, 0.90)], 0.026, "PlasticWhite", plane="xz", offset=s * (w - 0.0155), bevel=0.007, seg=3)
    a.span(0.029, 0.0325, -w + 0.028, w - 0.028, 0.602, 0.80, "Steel", bevel=0.0005, grain="y")
    a.span(d0, d1, -w, w, 0.80, 0.985, "PlasticWhite", bevel=0.018, seg=4)                                               # 机头
    a.span(d1 - 0.002, d1 + 0.005, -w + 0.02, w - 0.02, 0.822, 0.962, "GlossBlack", bevel=0.003)                           # 面板
    for i, (y, m) in enumerate(((-0.10, "LedRed"), (0.0, "LightPanel"), (0.10, "LedGreen"))):
        a.sphere((d1 + 0.005, y, 0.935), 0.004, m, seg=10)
    seg7(a, "95", d1 + 0.0056, 0.0, 0.888, 0.030, "LedRed")
    for y, m in ((-0.07, "GlossRed"), (0.07, "GlossBlue")):      # 冷热水龙头
        a.cyl((0.095, y, 0.76), (0.095, y, 0.802), 0.017, "PlasticWhite", seg=20, bevel=0.003)
        a.lathe([(0.0105, 0), (0.0125, 0.0), (0.0135, 0.025), (0.0105, 0.025)], m, seg=20, center=(0.095, y, 0.735))
        a.cyl((0.095, y, 0.738), (0.095, y, 0.760), 0.0115, m, seg=20)
        a.box((0.128, y, 0.772), (0.034, 0.024, 0.008), m, bevel=0.003, rot=(0, 20, 0))
        a.sphere((d1 + 0.004, y, 0.852), 0.0055, m, seg=12, scale=(0.5, 1, 1))
    a.span(0.034, d1 + 0.010, -w + 0.032, w - 0.032, 0.600, 0.620, "PlasticDark", bevel=0.004)                              # 接水盘
    for i in range(11):
        a.box((0.10, -0.115 + i * 0.023, 0.6215), (0.115, 0.010, 0.003), "Steel", bevel=0.0008, seg=1, grain="x")
    a.lathe([(0, 0), (0.024, 0), (0.033, 0.085), (0.0345, 0.087), (0.0325, 0.087), (0.023, 0.002), (0, 0.002)], "PlasticWhite", seg=24, center=(0.10, -0.07, 0.6235))    # 纸杯
    for k in range(5):                                          # 侧面散热缝
        a.box((-0.08, w - 0.0004, 0.32 + k * 0.022), (0.12, 0.002, 0.008), "Black", bevel=0, seg=1)
    # 水桶倒扣
    cx = -0.012
    a.lathe([(0.142, 0.983), (0.142, 0.992), (0.130, 0.999), (0.06, 0.999), (0.048, 0.986)], "PlasticGrey", seg=48, center=(cx, 0, 0), smooth=50)
    prof = [(0.028, 0.985), (0.030, 1.005), (0.060, 1.022), (0.115, 1.040), (0.132, 1.056)]
    z = 1.056
    for k in range(4):                                          # 加强筋
        prof += [(0.134, z + 0.010), (0.134, z + 0.042), (0.127, z + 0.048), (0.127, z + 0.054)]
        z += 0.058
    prof += [(0.134, z + 0.008), (0.134, z + 0.020), (0.122, z + 0.034), (0.10, z + 0.036), (0.07, z + 0.026), (0, z + 0.024)]
    a.lathe(prof, "GlassBlue", seg=56, center=(cx, 0, 0), smooth=60)
    level = 1.225
    a.lathe([(r - 0.004, q) for r, q in prof if q < level] + [(0.126, level), (0, level)], "Water", seg=48, center=(cx, 0, 0), smooth=60)
    a.hit(d0, d1 + 0.01, -w, w, 0.0, 0.985)
    a.hit_capsule((cx, 0, 1.08), (cx, 0, 1.19), 0.125)


# ------------------------------------------------------------------ 挂钟、挂画、公告栏
@asset("WallClock", (0.05, 0.36, None))
def wall_clock(a):
    a.wall, a.ground = True, False
    a.no_hit()
    with a.at((0, 0, 0.18)):
        X = Matrix.Rotation(math.pi / 2, 4, "Y")                  # 局部Z朝+X
        a.lathe([(0, -0.025), (0.168, -0.025), (0.176, -0.020), (0.180, -0.006), (0.180, 0.008), (0.176, 0.018), (0.168, 0.0225), (0.160, 0.021), (0.156, 0.012), (0.156, -0.004), (0.0, -0.004)], "MetalBlack", seg=72, matrix=X, smooth=40)
        a.lathe([(0.1555, -0.0045), (0.1555, 0.0), (0, 0.0)], "LacWhite", seg=64, matrix=X, smooth=30)
        for i in range(60):
            t = i * math.pi / 30
            big = i % 5 == 0
            r, l, b = (0.130, 0.026, 0.0075 if i % 15 == 0 else 0.005) if big else (0.140, 0.008, 0.0014)
            a.box((0.0006, r * math.sin(t), r * math.cos(t)), (0.0012, b, l), "Black", bevel=0, seg=1, rot=(-math.degrees(t), 0, 0))
        for deg, l, b, x, m in ((10 * 30 + 4.5, 0.080, 0.0085, 0.004, "Black"), (9 * 6, 0.118, 0.006, 0.0065, "Black"), (34 * 6, 0.126, 0.0016, 0.009, "GlossRed")):
            with a.at((x, 0, 0), (-deg, 0, 0)):
                a.prism([(-b / 2, -0.024), (b / 2, -0.024), (b * 0.3, l), (-b * 0.3, l)], 0.0012, m, plane="yz", bevel=0)
        a.cyl((0, 0, 0), (0.0115, 0, 0), 0.0065, "Black", seg=20, bevel=0.001)
        a.cyl((0.0115, 0, 0), (0.0125, 0, 0), 0.003, "GlossRed", seg=16, bevel=0.0003)


FRAMES = {                                                       # 画框截面：(离外沿内缩, x)
    "slim": [(0, -0.018), (0, 0.016), (0.003, 0.020), (0.015, 0.020), (0.018, 0.017), (0.018, -0.006), (0.004, -0.018)],
    "wide": [(0, -0.020), (0, 0.010), (0.006, 0.018), (0.030, 0.018), (0.042, 0.010), (0.045, 0.004), (0.045, -0.008), (0.010, -0.020)],
    "gold": [(0, -0.020), (0, 0.004), (0.004, 0.010), (0.010, 0.012), (0.014, 0.018), (0.022, 0.020), (0.030, 0.017), (0.036, 0.009), (0.046, 0.005), (0.052, 0.008), (0.057, 0.008), (0.060, 0.004), (0.062, -0.008), (0.010, -0.020)],
    "shadow": [(0, -0.020), (0, 0.018), (0.002, 0.020), (0.010, 0.020), (0.012, 0.018), (0.012, -0.002), (0.030, -0.002), (0.030, -0.010), (0.004, -0.020)],
}


@asset("WallArt_A", (0.04, 0.80, None), art=0, style="slim", mat="MetalBlack", board="LacWhite", m=0.115)
@asset("WallArt_B", (0.04, 0.80, None), art=1, style="wide", mat="Oak", board="LinenWhite", m=0.10)
@asset("WallArt_C", (0.04, 0.80, None), art=2, style="shadow", mat="WalnutDark", board="LacCream", m=0.09)
@asset("WallArt_D", (0.04, 0.80, None), art=3, style="gold", mat="Gold", board="LacSage", m=0.085)
def wall_art(a, art, style, mat, board, m):
    """画框+卡纸(45度开窗)+画芯。"""
    a.wall, a.ground = True, False
    a.no_hit()
    W, H = 0.80, 1.00
    prof = FRAMES[style]
    e = max(i for i, _ in prof)
    with a.at((0, 0, H / 2)):
        sweep_frame(a, W, H, prof, mat)
        a.box((-0.017, 0, 0), (0.004, W - 0.02, H - 0.02), "Cardboard", bevel=0, seg=1)
        o = e + m
        for p, q, r, s in ((-W / 2 + e - 0.002, -W / 2 + o, -H / 2 + e - 0.002, H / 2 - e + 0.002), (W / 2 - o, W / 2 - e + 0.002, -H / 2 + e - 0.002, H / 2 - e + 0.002),
                           (-W / 2 + o, W / 2 - o, -H / 2 + e - 0.002, -H / 2 + o), (-W / 2 + o, W / 2 - o, H / 2 - o, H / 2 - e + 0.002)):
            a.span(-0.0105, -0.0055, p, q, r, s, board, bevel=0, seg=1)
        sweep_frame(a, W - 2 * o + 0.0002, H - 2 * o + 0.0002, [(0, -0.0052), (0.004, -0.0100), (0, -0.0100)], "LacWhite")        # 开窗斜边
        if style in ("shadow", "gold"):                          # 双层卡纸的内线
            sweep_frame(a, W - 2 * o - 0.02, H - 2 * o - 0.02, [(0, -0.0088), (0.005, -0.0088), (0.005, -0.0104), (0, -0.0104)], "LacCharcoal" if style == "shadow" else "Gold")
        a.picture("Posters/art%d" % art, (-0.0102, 0, 0), W - 2 * o, H - 2 * o)


@asset("NoticeBoard", (0.05, 1.50, None))
def notice_board(a):
    """铝框软木公告栏：印着的通知外再钉几张翘角的纸，下沿笔托。"""
    a.wall, a.ground = True, False
    a.no_hit()
    W, H = 1.50, 1.0
    with a.at((-0.005, 0, H / 2)):
        sweep_frame(a, W, H, [(0, -0.020), (0, 0.006), (0.004, 0.010), (0.016, 0.010), (0.024, 0.004), (0.024, -0.006), (0.006, -0.020)], "Alu")
        a.box((-0.012, 0, 0), (0.008, W - 0.03, H - 0.03), "Plywood", bevel=0, seg=1)
        a.picture("Posters/notice", (-0.0075, 0, 0), W - 0.044, H - 0.044)
        for sy in (-1, 1):                                       # 塑料包角
            for sz in (-1, 1):
                a.box((-0.004, sy * (W / 2 - 0.012), sz * (H / 2 - 0.012)), (0.033, 0.034, 0.034), "PlasticGrey", bevel=0.006, seg=3)

        def paper(cy, cz, w, h, rot, tile, curl):
            atlas, u0, v0, u1, v1 = PRINTS[tile]
            with a.at((-0.0055, cy, cz), (rot, 0, 0)):
                sheet(a, lambda u, v: (0.0012 + curl * (v ** 3) * (0.5 + u) + 0.002 * math.sin(v * 3), (u - 0.5) * w, (0.5 - v) * h), 6, 8, "Print" + atlas, thick=0.0006,
                      uvf=lambda u, v: (u0 + (u1 - u0) * u, v0 + (v1 - v0) * v))
                a.sphere((0.006, 0, h / 2 - 0.018), 0.0065, a.rnd.choice(["GlossRed", "GlossBlue", "GlossYellow", "GlossGreen"]), seg=12)
                a.cyl((0, 0, h / 2 - 0.018), (0.005, 0, h / 2 - 0.018), 0.003, "GlossRed", seg=8)
        paper(-0.02, -0.06, 0.21, 0.297, -4, "Books/paper", 0.020)
        paper(0.60, -0.04, 0.21, 0.297, 5, "Books/paper", 0.012)
        paper(0.33, 0.05, 0.17, 0.23, 3, "Posters/sale", 0.016)
        paper(-0.60, -0.01, 0.24, 0.18, -3, "Signs/map", 0.012)
    a.prism([(-0.02, 0.004), (0.020, 0.0), (0.022, 0.010), (0.018, 0.006), (-0.02, 0.009)], 0.60, "Alu", plane="xz", offset=0.0, bevel=0)                       # 笔托
    a.rod((0.010, -0.12, 0.0135), (0.010, 0.0, 0.0135), 0.006, "GlossBlue", seg=12)
    a.rod((0.008, 0.06, 0.0135), (0.012, 0.18, 0.0135), 0.006, "GlossRed", seg=12)


# ------------------------------------------------------------------ 消防
def extinguisher(a, x, y, z, h=0.48, r=0.062, rot=0.0):
    """手提干粉灭火器，喷管在+Y侧，压力表朝+X。"""
    with a.at((x, y, z), (0, 0, rot)):
        b = h - 0.10
        a.lathe([(0, 0), (r * 0.94, 0), (r, 0.004), (r, 0.022), (r * 0.97, 0.024)], "PlasticBlack", seg=36)
        a.lathe([(r * 0.97, 0.020), (r * 0.97, b - 0.05), (r * 0.88, b - 0.022), (r * 0.6, b - 0.004), (0.020, b + 0.004), (0.018, b + 0.014), (0, b + 0.014)], "GlossRed", seg=40, smooth=60)
        wrap_label(a, "Signs/extinguisher", (0, 0, b * 0.46), r * 0.977, r * 0.80, 118, mid=-rot)
        a.cyl((0, 0, b + 0.010), (0, 0, b + 0.045), 0.014, "Brass", seg=20)
        a.box((0, 0, b + 0.052), (0.026, 0.040, 0.022), "Chrome", bevel=0.004)
        a.cyl((0.012, 0, b + 0.030), (0.026, 0, b + 0.030), 0.013, "Chrome", seg=20)
        a.cyl((0.0255, 0, b + 0.030), (0.0265, 0, b + 0.030), 0.0105, "LacWhite", seg=20, bevel=0)
        a.box((0.0268, 0.003, b + 0.032), (0.0006, 0.009, 0.002), "GlossRed", bevel=0, seg=1, rot=(35, 0, 0))
        a.tube([(0, 0.010, b + 0.058), (0, -0.015, b + 0.062), (0, -0.085, b + 0.058)], None, "MetalBlack", flat=(0.018, 0.004), fillet=0.02)                # 提把
        a.tube([(0, 0.018, b + 0.066), (0, -0.012, b + 0.082), (0, -0.080, b + 0.098)], None, "MetalBlack", flat=(0.018, 0.004), fillet=0.02)                # 压把
        a.tube([(0.012, 0.012, b + 0.074), (0.016, 0.018, b + 0.088), (0.0, 0.022, b + 0.094), (-0.012, 0.016, b + 0.084)], 0.0014, "Steel", seg=6, closed=True)      # 保险销环
        a.tube([(0, 0.018, b + 0.050), (0, 0.045, b + 0.052), (0.0, r + 0.014, b - 0.01), (0.0, r + 0.012, b - 0.16)], 0.0075, "Rubber", seg=12, fillet=0.03)
        a.cyl((0, r + 0.012, b - 0.155), (0, r + 0.012, b - 0.215), 0.008, "PlasticBlack", r2=0.013, seg=16)
        a.box((0, r + 0.004, b - 0.12), (0.022, 0.022, 0.012), "PlasticBlack", bevel=0.002)


@asset("ExtinguisherBox", (0.20, 0.60, None))
def extinguisher_box(a):
    d, w, h = 0.10, 0.30, 0.65
    red = "MetalRed"
    for s in (-1, 1):
        a.box((-0.01, s * 0.23, 0.0125), (0.14, 0.05, 0.025), "MetalBlack", bevel=0.003)
        a.span(-d, d - 0.022, *sorted((s * w, s * (w - 0.012))), 0.025, h, red, bevel=0.003)
    a.span(-d, -d + 0.008, -w + 0.011, w - 0.011, 0.03, h - 0.004, red, bevel=0)
    a.span(-d, d - 0.022, -w + 0.011, w - 0.011, 0.025, 0.04, red, bevel=0.002)
    a.span(-d, d - 0.012, -w, w, h - 0.018, h, red, bevel=0.005)
    glass_door(a, d - 0.021, -w, w, 0.14, h - 0.018, red, f=0.038, t=0.019, hinge=-1)
    a.span(d - 0.022, d - 0.004, -w + 0.0015, w - 0.0015, 0.026, 0.1385, red, bevel=0.003)
    a.picture("Signs/extinguisher", (d - 0.0032, 0, 0.083), 0.24, 0.094)
    a.box((d + 0.001, w - 0.020, 0.385), (0.007, 0.018, 0.075), "Chrome", bevel=0.003)                                        # 扣手
    a.cyl((d - 0.002, w - 0.020, 0.315), (d + 0.002, w - 0.020, 0.315), 0.007, "Chrome", seg=16)
    a.span(-0.07, 0.06, -w + 0.02, w - 0.02, 0.040, 0.046, "Rubber", bevel=0.002)
    extinguisher(a, -0.012, -0.135, 0.046, h=0.50, rot=6)
    extinguisher(a, -0.012, 0.120, 0.046, h=0.50, rot=-8)
    for s in (-1, 1):                                            # 侧面散气孔
        for k in range(4):
            a.box((-0.01, s * (w + 0.0002), 0.50 + k * 0.018), (0.07, 0.0012, 0.006), "Black", bevel=0, seg=1)


@asset("HydrantCabinet", (0.24, 0.75, None))
def hydrant_cabinet(a):
    """组合式消火栓箱：上格水带卷盘和阀门，下格两具灭火器。"""
    d, w, h, zm = 0.12, 0.375, 1.60, 0.62
    red = "MetalRed"
    for s in (-1, 1):
        a.span(-d, d - 0.024, *sorted((s * w, s * (w - 0.014))), 0.0, h, red, bevel=0.003)
    a.span(-d, -d + 0.008, -w + 0.013, w - 0.013, 0.02, h - 0.01, "MetalWhite", bevel=0)
    for z0, z1 in ((0.0, 0.05), (zm, zm + 0.02), (h - 0.02, h)):
        a.span(-d + 0.001, d - 0.024, -w + 0.013, w - 0.013, z0, z1, red, bevel=0.002)
    a.span(d - 0.024, d - 0.004, -w + 0.001, w - 0.001, 0.0, 0.056, red, bevel=0.003)
    glass_door(a, d - 0.023, -w, w, 0.058, zm + 0.008, red, f=0.05, t=0.020)
    # 上门：玻璃上沿留一条字牌
    f, x = 0.05, d - 0.023
    glass_door(a, x, -w, w, zm + 0.011, h, red, f=f, t=0.020)
    a.span(x, x + 0.018, -w + f, w - f, 1.385, h - f, red, bevel=0.002)
    a.picture("Signs/hydrant", (x + 0.0188, 0, 1.4675), 0.36, 0.135)
    a.picture("Signs/extinguisher", (x + 0.0206, 0, 0.0865), 0.14, 0.036)
    for z, l in ((1.05, 0.12), (0.35, 0.09)):
        a.box((d - 0.001, w - 0.026, z), (0.009, 0.022, l), "Chrome", bevel=0.004)
        a.cyl((d - 0.004, w - 0.026, z - l / 2 - 0.02), (d + 0.001, w - 0.026, z - l / 2 - 0.02), 0.008, "Chrome", seg=16)
    # 水带盘：红色轮盘+盘起来的白水带
    cy, cz = -0.075, 1.105
    turns, n = 8, 44
    sp = []
    for i in range(turns * n + 1):
        t = -math.pi / 2 + 2 * math.pi * i / n
        r = 0.062 + 0.0125 * i / n + 0.0012 * noise.noise(Vector((i * 0.21, 3, 1)))
        sp.append((0.018, cy + r * math.cos(t), cz + r * math.sin(t)))
    a.tube(sp, None, "LinenWhite", flat=(0.062, 0.0075), smooth=60)
    for x in (-0.022, 0.056):
        a.lathe([(0.168, -0.003), (0.185, -0.003), (0.188, 0), (0.185, 0.003), (0.168, 0.003), (0.168, -0.003)], red, seg=56, matrix=frame((x, cy, cz), (1, 0, 0)))
        for k in range(4):
            t = math.pi / 4 + k * math.pi / 2
            a.tube([(x, cy + 0.03 * math.cos(t), cz + 0.03 * math.sin(t)), (x, cy + 0.175 * math.cos(t), cz + 0.175 * math.sin(t))], None, red, flat=(0.018, 0.004))
    a.cyl((-0.11, cy, cz), (0.062, cy, cz), 0.034, red, seg=28)
    a.cyl((0.060, cy, cz), (0.068, cy, cz), 0.018, "Chrome", seg=20)
    a.tube([(0.018, cy + 0.165, cz - 0.02), (0.02, cy + 0.185, cz - 0.16), (0.01, cy + 0.20, cz - 0.30), (0.0, cy + 0.17, 0.70)], None, "LinenWhite", flat=(0.05, 0.007), fillet=0.1)
    a.lathe([(0, 0), (0.033, 0), (0.033, 0.014), (0.027, 0.018), (0.027, 0.045), (0.021, 0.060), (0, 0.062)], "Alu", seg=24, center=(0.0, cy + 0.17, 0.6405))
    # 栓阀：立管、红阀体、手轮、铜接口
    vy = 0.225
    a.cyl((-0.045, vy, 0.64), (-0.045, vy, 0.86), 0.030, red, seg=24)
    a.cyl((-0.045, vy, 0.735), (-0.045, vy, 0.752), 0.045, red, seg=24)
    a.lathe([(0.030, 0.85), (0.045, 0.87), (0.047, 0.91), (0.036, 0.945), (0.018, 0.955), (0.016, 0.985), (0, 0.985)], red, seg=28, center=(-0.045, vy, 0), smooth=60)
    a.cyl((-0.02, vy, 0.895), (0.040, vy, 0.895), 0.030, red, seg=24)
    a.lathe([(0.026, 0), (0.037, 0), (0.037, 0.012), (0.031, 0.016), (0.031, 0.030), (0.024, 0.030), (0.024, 0.01), (0, 0.01)], "Alu", seg=24, matrix=frame((0.038, vy, 0.895), (1, 0, 0)))
    a.rod((-0.045, vy, 0.98), (-0.045, vy, 1.03), 0.006, "Steel")
    a.tube([(-0.045 + 0.048 * math.cos(t), vy + 0.048 * math.sin(t), 1.022) for t in [2 * math.pi * i / 28 for i in range(28)]], 0.006, "MetalBlack", seg=10, closed=True)
    for k in range(3):
        t = k * 2 * math.pi / 3 + 0.4
        a.rod((-0.045, vy, 1.022), (-0.045 + 0.046 * math.cos(t), vy + 0.046 * math.sin(t), 1.022), 0.0045, "MetalBlack")
    # 水枪
    a.lathe([(0, 0), (0.030, 0), (0.031, 0.03), (0.024, 0.045), (0.014, 0.25), (0.016, 0.262), (0.011, 0.262), (0.010, 0.24), (0, 0.24)], "Alu", seg=24, matrix=frame((-0.02, 0.305, 0.645), (0, -0.02, 1)), smooth=50)
    a.box((-0.02, 0.30, 0.80), (0.05, 0.05, 0.012), red, bevel=0.002)
    # 报警按钮
    a.box((-0.105, 0.22, 1.25), (0.02, 0.085, 0.085), "GlossRed", bevel=0.006)
    a.cyl((-0.095, 0.22, 1.25), (-0.088, 0.22, 1.25), 0.022, "LacWhite", seg=24)
    extinguisher(a, -0.005, -0.155, 0.052, h=0.50, rot=5)
    extinguisher(a, -0.005, 0.115, 0.052, h=0.50, rot=-10)


# ------------------------------------------------------------------ 大盆栽
def paddle_leaf(a, base, direction, L, W, mat, droop=0.8, roll=0.0, tears=2, fold=0.22):
    """芭蕉/天堂鸟的大桨叶：中脉弯垂，两侧微卷，边上有几道裂口。"""
    d = Vector(direction).normalized()
    side = d.cross(Vector((0, 0, 1)))
    side = side.normalized() if side.length > 1e-3 else Vector((1, 0, 0))
    side = Matrix.Rotation(roll, 3, d) @ side
    cuts = [(a.rnd.choice((0, 1)), a.rnd.uniform(0.28, 0.8)) for _ in range(tears)]
    ts = sorted({k / 18 for k in range(19)} | {min(0.98, max(0.02, t + e)) for _, t in cuts for e in (-0.012, 0.0, 0.012)})
    P, p, last = [], Vector(base), 0.0
    for t in ts:
        dt = t - last
        d = (d + Vector((0, 0, -droop * dt * (0.3 + 1.5 * t)))).normalized()
        p = p + d * (L * dt)
        P.append((p.copy(), side.cross(d).normalized()))
        last = t
    sd = a.rnd.uniform(0, 50)
    ku = max(1, round(L / 0.3))

    def f(u, v):
        i = min(range(len(ts)), key=lambda k: abs(ts[k] - v))
        c, up = P[i]
        s = 2 * u - 1
        w = W / 2 * max(0.012, math.sin(math.pi * min(1.0, v ** 0.72)) ** 0.62 if v < 1 else 0.0)
        for sgn, t in cuts:
            if (s > 0) == (sgn == 1) and abs(v - t) < 0.001:
                w = w * (1 - 0.62 * abs(s))
        wave = 0.10 * noise.noise(Vector((v * 7, s * 1.5, sd))) * abs(s)
        return c + side * (w * s) + up * (w * (abs(s) * fold - 0.30 * s * s + wave))
    sheet(a, f, 8, 0, mat, thick=0.0012, vs=ts, uvf=lambda u, v: (v * 0.25 * ku, 0.25 * u))


@asset("PlantBig_A", (0.70, 0.70, None))
def plant_big_a(a):
    """天堂鸟：圆陶盆架在木腿上，一丛长柄大叶。"""
    z0 = 0.14
    a.lathe([(0, z0), (0.135, z0), (0.150, z0 + 0.006), (0.178, z0 + 0.10), (0.188, z0 + 0.28), (0.184, z0 + 0.288), (0.172, z0 + 0.286), (0.170, z0 + 0.25), (0, z0 + 0.24)], "Ceramic", seg=56, smooth=50)
    a.lathe([(0.171, z0 + 0.252), (0.09, z0 + 0.268), (0, z0 + 0.272)], "Soil", seg=32, smooth=80)
    for k in range(4):                                           # 木架
        t = math.pi / 4 + k * math.pi / 2
        c, s = math.cos(t), math.sin(t)
        a.cyl((c * 0.215, s * 0.215, 0), (c * 0.200, s * 0.200, z0 + 0.16), 0.011, "Walnut", r2=0.014, seg=16)
    for k in range(2):
        t = math.pi / 4 + k * math.pi / 2
        a.box((0, 0, z0 - 0.018 - k * 0.0005), (0.40, 0.024, 0.034), "Walnut", bevel=0.004, rot=(0, 0, math.degrees(t)))
    for i in range(16):                                          # 盆面碎石
        t, r = i * 2.4, 0.15 * math.sqrt((i + 0.5) / 16)
        a.sphere((r * math.cos(t), r * math.sin(t), z0 + 0.268), a.rnd.uniform(0.010, 0.018), a.rnd.choice(["QuartzGrey", "Quartz"]), seg=10, scale=(1, 0.8, 0.6))
    n = 13
    for i in range(n):
        t = i * 2.399 + 0.4
        c, s = math.cos(t), math.sin(t)
        k = i / (n - 1)                                           # 0=外圈老叶 1=中心新叶
        h = 0.48 + 0.62 * k + a.rnd.uniform(-0.04, 0.04)
        out = 0.085 * (1 - k) + 0.03
        b = Vector((0.045 * c * (1 - 0.6 * k), 0.045 * s * (1 - 0.6 * k), z0 + 0.25))
        mid = b + Vector((out * 0.35 * c, out * 0.35 * s, h * 0.55))
        top = b + Vector((out * c, out * s, h))
        a.tube([b, mid, top], 0.0085 - 0.002 * k, "LeafLight" if i % 3 else "Leaf", seg=10, fillet=0.25)
        dr = (top - mid).normalized() + Vector((c, s, 0)) * (0.20 * (1 - k) + 0.03)
        L = a.rnd.uniform(0.40, 0.46) * (0.80 + 0.30 * k)
        paddle_leaf(a, top - Vector((0, 0, 0.005)), dr, L, L * 0.50, "Leaf" if i % 3 else "LeafDark", droop=1.35 - 0.6 * k, roll=a.rnd.uniform(-0.5, 0.5), tears=a.rnd.choice((0, 1, 2)))
        a.tube([b, b + (mid - b) * 0.35], 0.0125, "LeafLight", seg=10)
    a.tube([(0, 0, z0 + 0.25), (0.01, 0, 1.0), (0.0, 0.02, 1.55)], 0.006, "LeafLight", seg=8, fillet=0.3)                              # 卷着的新叶
    a.cyl((0.0, 0.02, 1.50), (0.01, 0.035, 1.80), 0.011, "LeafLight", r2=0.002, seg=12)
    a.hit_capsule((0, 0, 0.19), (0, 0, 0.25), 0.19)
    a.hit_capsule((0, 0, 0.50), (0, 0, 1.70), 0.11)


def leaf_batch(a, items, mat):
    """一次并入很多小叶：items=[(根, 方向, 长, 宽, 滚转)]。每片两面、5段，比逐片a.leaf快得多。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for base, direction, L, W, roll in items:
        d = Vector(direction).normalized()
        side = d.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 1e-3 else Vector((1, 0, 0))
        side = Matrix.Rotation(roll, 3, d) @ side
        rows, p = [], Vector(base)
        for i, w in enumerate((0.10, 0.70, 0.98, 0.90, 0.52, 0.02)):
            rows.append((p.copy(), side.cross(d).normalized(), w * W / 2))
            d = (d + Vector((0, 0, -0.064 * (i + 1)))).normalized()
            p = p + d * (L / 5)
        for flip in (0, 1):
            g = [[bm.verts.new(c + side * w * k + u * (abs(k) * w * 0.35) - u * flip * 0.0008) for k in (-1, 0, 1)] for c, u, w in rows]
            for i in range(5):
                for k in range(2):
                    q = [(i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)]
                    if flip:
                        q = q[::-1]
                    f = bm.faces.new([g[x][y] for x, y in q])
                    for l, (x, y) in zip(f.loops, q):
                        l[uv].uv = (x / 5 * 0.25, 0.25 * y / 2)
    bm.normal_update()
    a.merge(bm, mat, 180.0)


@asset("PlantBig_B", (0.70, 0.70, None))
def plant_big_b(a):
    """编辫榕树：方锥水泥盆，三股干编在一起，蓬松树冠。"""
    a.prism([(x, y) for x, y in rounded_rect(0.30, 0.30, 0.02)], 0.03, "MetalBlack", plane="xy", offset=0.015, bevel=0.002)
    for z0, z1, s0, s1, m in ((0.03, 0.40, 0.31, 0.38, "QuartzDark"),):
        bm = bmesh.new()                                          # 方锥盆：外壁、盆沿、内壁
        uv = bm.loops.layers.uv.new("UVMap")
        rings = []
        for s, z in ((s0, z0), (s0 + (s1 - s0) * 0.33, z0 + 0.12), (s0 + (s1 - s0) * 0.66, z0 + 0.25), (s1, z1 - 0.004), (s1 - 0.006, z1), (s1 - 0.034, z1), (s1 - 0.040, z1 - 0.004), (s1 - 0.044, z1 - 0.06)):
            rings.append([bm.verts.new((x, y, z)) for x, y in rounded_rect(s, s, 0.022)])
        cnt = len(rings[0])
        bm.faces.new(rings[0][::-1])
        for A, B in zip(rings, rings[1:]):
            for i in range(cnt):
                j = (i + 1) % cnt
                bm.faces.new([A[i], A[j], B[j], B[i]])
        bm.normal_update()
        a.box_uv(bm, "y")
        a.merge(bm, m, 40.0)
    a.box((0, 0, 0.350), (0.345, 0.345, 0.03), "Soil", bevel=0.01)
    for i in range(34):                                          # 苔藓团
        t, r = i * 2.4, 0.155 * math.sqrt((i + 0.5) / 34)
        a.sphere((r * math.cos(t), r * math.sin(t), 0.362), a.rnd.uniform(0.022, 0.034), a.rnd.choice(["LeafDark", "Leaf", "LeafDry"]), seg=10, scale=(1, 1, 0.45))
    top = 1.10
    for k in range(3):                                           # 编辫树干
        pts = []
        for i in range(34):
            t = i / 33
            ang = 2 * math.pi * k / 3 + t * 8.5
            r = 0.034 * (1 - 0.25 * t)
            pts.append((r * math.cos(ang), r * math.sin(ang) * 1.1, 0.35 + (top - 0.35) * t))
        a.tube(pts, 0.019, "PlankGrey", seg=12)
    batches = {"Leaf": [], "LeafDark": [], "LeafLight": []}
    nb = 44
    for i in range(nb):                                          # 枝：从干顶散开到球冠
        t = i * 2.399
        k = (i + 0.5) / nb
        el = math.radians(-18 + 105 * k ** 0.8)
        rr = 0.325 * a.rnd.uniform(0.90, 1.04)
        tip = Vector((math.cos(t) * math.cos(el) * rr, math.sin(t) * math.cos(el) * rr, 1.47 + math.sin(el) * 0.44))
        st = Vector((0.015 * math.cos(t), 0.015 * math.sin(t), top - 0.03 + 0.22 * max(0, k - 0.2)))
        mid = st.lerp(tip, 0.5) + Vector((0, 0, 0.05))
        a.tube([st, mid, tip], 0.0058, "PlankDark", seg=6, fillet=0.2)
        for j in range(30):
            q = 0.40 + 0.60 * j / 29
            p = (st.lerp(mid, q * 2) if q < 0.5 else mid.lerp(tip, q * 2 - 1))
            off = Vector((a.rnd.uniform(-1, 1), a.rnd.uniform(-1, 1), a.rnd.uniform(-0.7, 1)))
            dr = (tip - st).normalized() * 0.5 + off.normalized() * 0.95 + Vector((0, 0, 0.15))
            p = p + off * 0.022
            L = a.rnd.uniform(0.066, 0.096)
            batches[a.rnd.choice(["Leaf", "Leaf", "LeafDark", "LeafDark", "LeafLight"])].append((p, dr, L, L * 0.52, a.rnd.uniform(-0.9, 0.9)))
    for m, items in batches.items():
        leaf_batch(a, items, m)
    a.hit(-0.18, 0.18, -0.18, 0.18, 0.0, 0.40)
    a.hit_capsule((0, 0, 0.45), (0, 0, 1.05), 0.05)
    a.hit_capsule((0, 0, 1.40), (0, 0, 1.62), 0.26)


# ------------------------------------------------------------------ 会议椅、折叠椅、培训桌
def tube_foot(a, x, y, r=0.015, mat="Rubber"):
    a.cyl((x, y, 0), (x, y, 0.014), r, mat, seg=16)


@asset("ConfChair", (0.56, 0.54, None), fabric="TweedBlue")
def conf_chair(a, fabric):
    """软包会议椅：镀铬圆管架一体弯出扶手，背和座分开两块厚垫。"""
    w = 0.255
    for s in (-1, 1):                                            # 每侧一根管：后脚-上到扶手-前脚
        y = s * w
        a.tube([(0.265, y, 0.008), (0.235, y, 0.655), (-0.195, y, 0.655), (-0.262, y, 0.008)], 0.0115, "Chrome", seg=16, fillet=0.06)
        for x in (0.265, -0.262):
            tube_foot(a, x, y)
        a.cushion((0.035, y, 0.678), (0.29, 0.046, 0.032), "PlasticBlack", puff=0.004, round_=0.014, wrinkle=0)                    # 扶手垫
        for x in (-0.05, 0.12):
            a.cyl((x, y, 0.655), (x, y, 0.668), 0.006, "Chrome", seg=10)
        a.tube([(-0.160, y * 0.97, 0.655), (-0.175, s * 0.165, 0.62), (-0.185, s * 0.165, 0.55)], 0.009, "Chrome", seg=12, fillet=0.03)   # 背管
        a.tube([(-0.150, s * 0.165, 0.400), (-0.175, s * 0.165, 0.58), (-0.212, s * 0.165, 0.80)], 0.010, "Chrome", seg=12, fillet=0.1)
    for s in (-1, 1):                                            # 座下侧撑焊在前后腿上，横撑托座板
        a.rod((0.246, s * w, 0.392), (-0.232, s * w, 0.392), 0.009, "Chrome", seg=14)
    for x in (0.15, -0.14):
        a.rod((x, -w, 0.392), (x, w, 0.392), 0.009, "Chrome", seg=14)
    a.box((0.012, 0, 0.408), (0.42, 0.42, 0.016), "PlasticBlack", bevel=0.005)
    a.cushion((0.018, 0, 0.452), (0.475, 0.465, 0.092), fabric, puff=0.020, round_=0.038, piping=fabric, dent=0.012)
    with a.at((-0.178, 0, 0.500), (0, -10, 0)):
        a.box((-0.030, 0, 0.215), (0.012, 0.40, 0.33), "PlasticBlack", bevel=0.005)
        a.cushion((0.005, 0, 0.205), (0.385, 0.455, 0.064), fabric, puff=0.016, round_=0.030, rot=(0, 90, 0), piping=fabric)
        for z in (0.10, 0.33):
            for s in (-1, 1):
                screw(a, (-0.0362, s * 0.165, z), "-x", r=0.006)
    a.hit(-0.24, 0.26, -0.235, 0.235, 0.0, 0.49)
    a.hit(-0.25, -0.15, -0.23, 0.23, 0.49, 0.88)
    for s in (-1, 1):
        a.hit(-0.20, 0.24, s * w - 0.02, s * w + 0.02, 0.49, 0.69)


@asset("FoldingChair", (0.50, 0.46, None))
def folding_chair(a):
    """钢折椅：前腿连靠背一根管，后腿交叉，软座垫、冲压弧背。"""
    m, w = "MetalGrey", 0.205
    front = lambda z: 0.235 - 0.405 * (z / 0.84)                  # 前腿管在xz面里的直线
    top = 0.83
    a.tube([(front(0.01), -w, 0.01), (front(top - 0.02), -w, top - 0.02), (front(top - 0.02) - 0.004, -w * 0.55, top), (front(top - 0.02) - 0.004, w * 0.55, top), (front(top - 0.02), w, top - 0.02), (front(0.01), w, 0.01)], 0.0115, m, seg=16, fillet=0.05)
    w2 = w - 0.028
    rear = lambda z: -0.235 + 0.375 * (z / 0.43)
    a.tube([(rear(0.01), -w2, 0.01), (rear(0.425), -w2, 0.425), (rear(0.425), w2, 0.425), (rear(0.01), w2, 0.01)], 0.0105, m, seg=16, fillet=0.03)
    a.rod((front(0.16), -w, 0.16), (front(0.16), w, 0.16), 0.007, m)
    a.rod((rear(0.13), -w2, 0.13), (rear(0.13), w2, 0.13), 0.007, m)
    for s in (-1, 1):
        for x, y in ((front(0.01), s * w), (rear(0.01), s * w2)):
            a.cyl((x, y, 0.0035), (x - 0.004 if y == s * w else x + 0.006, y, 0.030), 0.0155, "Rubber", seg=16)
        z = 0.43 * (0.235 + 0.235) / (0.375 + 0.405 * 0.43 / 0.84)     # 两管交点：铆钉
        a.cyl((front(z), s * (w + 0.014), z), (front(z), s * (w2 - 0.013), z), 0.006, "Steel", seg=14)
        a.prism([(-0.17, 0.425), (0.17, 0.418), (0.17, 0.440), (-0.17, 0.447)], 0.005, m, plane="xz", offset=s * (w2 + 0.0135), bevel=0.0015)          # 座侧铁
        a.cyl((front(0.432), s * (w + 0.013), 0.432), (front(0.432), s * (w2 + 0.008), 0.432), 0.0055, "Steel", seg=12)
    a.box((0.015, 0, 0.440), (0.385, 0.365, 0.010), m, bevel=0.004)
    a.cushion((0.015, 0, 0.463), (0.385, 0.365, 0.044), "LeatherBlack", puff=0.012, round_=0.018, piping="LeatherBlack", wrinkle=0.002)

    def back(u, v):                                              # 弧形靠背板，包住两侧立管
        z = 0.615 + 0.185 * v
        y = (u - 0.5) * 2 * (w + 0.004)
        return (front(z) + 0.013 - 0.030 * (1 - (2 * u - 1) ** 2), y, z)
    sheet(a, back, 18, 6, m, thick=0.004, smooth=60)

    def pad(u, v):
        z = 0.632 + 0.15 * v
        e = min(1, 6 * min(u, 1 - u, v * 0.6, (1 - v) * 0.6)) ** 0.5
        return (front(z) + 0.012 - 0.030 * (1 - (0.8 * (2 * u - 1)) ** 2) + 0.016 * e, (u - 0.5) * 2 * 0.155, z)
    sheet(a, pad, 18, 12, "LeatherBlack", thick=0.003, smooth=180)
    a.hit(-0.18, 0.21, -0.19, 0.19, 0.0, 0.485)
    a.hit(-0.125, -0.070, -0.21, 0.21, 0.545, 0.850, rot=(0, -25.7, 0))


@asset("LongTable", (0.60, 1.80, None))
def long_table(a):
    """培训条桌：防火板桌面黑封边，折叠钢脚带脚轮式调节脚，挡板，桌上放着学员的东西。"""
    top = 0.75
    a.span(-0.297, 0.297, -0.897, 0.897, top - 0.026, top - 0.001, "OakPale", bevel=0.001, grain="y")
    a.prism(rounded(0.60, 1.80, 0.018), 0.021, "PlasticBlack", plane="xy", offset=top - 0.0135, bevel=0.003, smooth=60)
    m = "MetalDark"
    for s in (-1, 1):
        y = s * 0.70
        a.box((0.0, y, top - 0.036), (0.46, 0.055, 0.022), m, bevel=0.004)                                                 # 桌面下支座
        for x in (-0.11, 0.11):
            a.box((x, y, 0.385), (0.030, 0.050, 0.67), m, bevel=0.006, seg=3, grain="z")
        a.tube([(-0.27, y, 0.045), (-0.21, y, 0.060), (0.21, y, 0.060), (0.27, y, 0.045)], None, m, flat=(0.052, 0.032), fillet=0.05)
        for x in (-0.262, 0.262):
            a.cyl((x, y, 0.0), (x, y, 0.012), 0.022, "Rubber", seg=20)
            a.rod((x, y, 0.010), (x, y, 0.040), 0.006, "Steel")
        a.box((0, y, 0.40), (0.19, 0.030, 0.030), m, bevel=0.003)
        for x in (-0.17, 0.17):                                  # 折叠撑杆+锁扣
            a.tube([(x * 0.75, y - s * 0.028, 0.52), (x * 0.75, y - s * 0.22, top - 0.035)], None, "Steel", flat=(0.018, 0.004))
            a.cyl((x * 0.75 - 0.012, y - s * 0.028, 0.52), (x * 0.75 + 0.012, y - s * 0.028, 0.52), 0.007, "Steel", seg=12)
            a.box((x * 0.75, y - s * 0.225, top - 0.032), (0.035, 0.05, 0.012), "Steel", bevel=0.002)
        a.box((0.0, y - s * 0.06, top - 0.045), (0.05, 0.09, 0.012), "GlossRed", bevel=0.003)                                # 折叠扳手
    a.box((-0.20, 0, 0.555), (0.014, 1.30, 0.28), "MetalGrey", bevel=0.004)                                                  # 前挡板(冲孔)
    a.box((-0.2085, 0, 0.555), (0.0015, 1.18, 0.18), "Grille", bevel=0, seg=1, uvscale=2.2)
    a.box((-0.1915, 0, 0.555), (0.0015, 1.18, 0.18), "Grille", bevel=0, seg=1, uvscale=2.2)
    for s in (-1, 1):
        a.box((-0.165, s * 0.655, 0.60), (0.075, 0.012, 0.06), m, bevel=0.002)
    a.box((-0.04, 0, top - 0.075), (0.28, 1.28, 0.008), "Grille", bevel=0.002, uvscale=2.2)                                        # 书网搁板
    for x in (-0.17, 0.09):
        a.rod((x, -0.69, top - 0.070), (x, 0.69, top - 0.070), 0.005, m)
    for s, r in ((-0.45, 6), (0.42, -5)):                          # 两个座位：笔记本、笔、水
        with a.at((0.08, s, top), (0, 0, r)):
            for q in range(3):
                a.box((0.0015 * q, 0.001 * q, 0.0025 + q * 0.004), (0.297 * 0.8, 0.21 * 0.9, 0.0038), "Wax" if q else "LacNavy", bevel=0.0005, seg=1)
            a.picture("Books/paper", (0.003, 0.002, 0.0130), 0.185, 0.23, face="+z")
            a.cyl((-0.07, 0.125, 0.0055), (0.07, 0.140, 0.0055), 0.005, "GlossBlack", seg=12)
            a.cyl((0.07, 0.140, 0.0055), (0.085, 0.1416, 0.0055), 0.004, "Chrome", r2=0.001, seg=12)
        water_bottle(a, -0.13, s + 0.20, top)
    a.hit(-0.30, 0.30, -0.90, 0.90, 0.70, 0.75)
    a.hit(-0.215, -0.19, -0.66, 0.66, 0.41, 0.70)
    for s in (-1, 1):
        a.hit(-0.13, 0.13, s * 0.70 - 0.03, s * 0.70 + 0.03, 0.07, 0.70)
        a.hit(-0.28, 0.28, s * 0.70 - 0.03, s * 0.70 + 0.03, 0.0, 0.07)


def water_bottle(a, x, y, z):
    """矿泉水瓶。"""
    a.lathe([(0, 0.003), (0.024, 0), (0.031, 0.006), (0.032, 0.05), (0.030, 0.056), (0.032, 0.062), (0.032, 0.135), (0.026, 0.160), (0.014, 0.178), (0.0135, 0.190), (0, 0.190)], "GlassBlue", seg=24, center=(x, y, z), smooth=60)
    wrap_label(a, "Goods/pack10", (x, y, z + 0.066), 0.0325, 0.058, 120)
    a.cyl((x, y, z + 0.066), (x, y, z + 0.124), 0.0322, "PlasticWhite", seg=24, bevel=0)
    a.cyl((x, y, z + 0.188), (x, y, z + 0.206), 0.0155, "PlasticBlue", seg=20)


# ------------------------------------------------------------------ 窗帘
@asset("Curtain_A", (0.14, 0.32, None), side=-1, fabric="LinenTeal", metal="Brass", style="eyelet")
@asset("Curtain_B", (0.14, 0.32, None), side=1, fabric="LinenBeige", metal="MetalBlack", style="ring")
def curtain(a, side, fabric, metal, style):
    """一幅收拢的窗帘：深褶，腰间绑带收到外侧(side)，挂在带装饰头的短杆上。"""
    a.wall, a.ground = True, False
    a.no_hit()
    top, rod, zt, n = 2.25, 2.205, 0.98, 6
    head = rod + 0.030 if style == "eyelet" else rod - 0.048
    with a.at((0.0, 0, 0)):
        def smooth(t):
            t = max(0.0, min(1.0, t))
            return t * t * (3 - 2 * t)

        def width(z):
            if z > zt:
                k = smooth((z - zt) / (head - zt) * 1.25)
                return 0.115 + (0.262 - 0.115) * k ** 0.8
            return 0.115 + (0.275 - 0.115) * smooth((zt - z) / zt * 1.5) ** 0.8

        def center(z):
            k = 1 - smooth((z - zt) / (head - zt) * 1.15) if z > zt else 1 - 0.55 * smooth((zt - z) / zt * 1.2)
            return side * 0.075 * k
        sd = 3.0 if side > 0 else 11.0

        def f(u, v):
            z = head - v * (head - 0.012)
            near = math.exp(-((z - zt) / 0.10) ** 2)               # 绑带处捏成一束
            amp = 0.040 + 0.010 * smooth((head - z) / 1.2)
            low = smooth((head - z) / 0.7)
            ph = 1.5 * noise.noise(Vector((u * 2.6, z * 0.9, sd))) * low
            amp *= 1 + low * (0.55 * noise.noise(Vector((u * 7, z * 0.8, sd + 4))) - 0.05)
            t = u * n * 2 * math.pi
            x = amp * math.sin(t + ph * 2) * (1 - 0.25 * near)
            x += 0.026 * noise.noise(Vector((u * 4, z * 1.4, sd + 9))) * smooth((head - z) / 0.3)
            bow = 0.65 * near + 0.05                               # 束起来时中间鼓两边薄
            x *= 1 - bow * (2 * u - 1) ** 2
            y = center(z) + (u - 0.5) * width(z) + 0.008 * math.sin(2 * t + 2 * ph) * smooth((head - z) / 0.3)
            x += 0.016 * math.exp(-((z - zt - 0.16) / 0.12) ** 2) * (1 - (2 * u - 1) ** 2)                                      # 绑带上方的鼓包
            return (max(-0.062, min(0.066, x)), y, z)
        vs = [0, 0.004, 0.02] + [0.02 + 0.96 * k / 44 for k in range(1, 45)] + [0.993, 1.0]
        sheet(a, f, n * 14, 0, fabric, thick=0.0035, vs=vs, smooth=180)
        # 绑带：扁环套在束腰上，连到墙钩
        c, hw = center(zt), width(zt) / 2 + 0.008

        def tie(u, v):
            t = u * 2 * math.pi
            z = zt + 0.020 - 0.040 * v + 0.016 * math.sin(t) * side
            return (0.002 + 0.053 * math.cos(t), c + hw * math.sin(t), z)
        sheet(a, tie, 36, 3, fabric if style == "ring" else "LinenMustard", thick=0.005, closed=True, smooth=60)
        a.tube([(-0.066, c + side * (hw - 0.02), zt + 0.030), (-0.045, c + side * (hw + 0.004), zt + 0.026), (-0.020, c + side * (hw + 0.002), zt + 0.020)], 0.004, metal, seg=8, fillet=0.01)
        a.cyl((-0.070, c + side * (hw - 0.02), zt + 0.030), (-0.064, c + side * (hw - 0.02), zt + 0.030), 0.016, metal, seg=20)
        # 杆、装饰头、托架
        y0, y1 = -side * 0.150, side * 0.128
        a.cyl((0, y0, rod), (0, y1, rod), 0.0105, metal, seg=20)
        a.lathe([(0, 0), (0.0135, 0), (0.0135, 0.006), (0.009, 0.009), (0.018, 0.016), (0.021, 0.022), (0.018, 0.029), (0.008, 0.034), (0, 0.035)] if style == "ring" else [(0, 0), (0.016, 0), (0.016, 0.005), (0.011, 0.008), (0.020, 0.016), (0.0225, 0.022), (0.020, 0.028), (0.011, 0.032), (0, 0.033)],
                metal, seg=24, matrix=frame((0, y1 - side * 0.004, rod), (0, side, 0)), smooth=60)
        a.cyl((0, y0 - side * 0.004, rod), (0, y0 + side * 0.002, rod), 0.0125, metal, seg=20)
        by = y1 - side * 0.010
        a.tube([(-0.066, by, rod - 0.004), (-0.030, by, rod - 0.022), (0.0, by, rod - 0.014)], 0.0055, metal, seg=10, fillet=0.02)
        a.cyl((-0.070, by, rod - 0.004), (-0.064, by, rod - 0.004), 0.020, metal, seg=24)
        w = width(head)
        if style == "eyelet":                                    # 打孔帘：杆穿过每个过零点的金属圈
            for k in range(2 * n + 1):
                u = k / (2 * n)
                if u in (0, 1):
                    continue
                p = Vector((0, (u - 0.5) * w, rod))
                a.tube([p + Vector((0.021 * math.cos(t) * 0.98, 0.021 * math.cos(t) * 0.08 * (1 if k % 2 else -1), 0.021 * math.sin(t))) for t in [2 * math.pi * i / 22 for i in range(22)]], 0.0042, metal, seg=8, closed=True)
        else:                                                     # 挂环+夹
            for k in range(n):
                y = ((k + 0.25) / n - 0.5) * w
                a.tube([(0.0185 * math.cos(t), y, rod - 0.006 + 0.0185 * math.sin(t)) for t in [2 * math.pi * i / 22 for i in range(22)]], 0.0024, metal, seg=8, closed=True)
                a.box((0.010, y, rod - 0.035), (0.008, 0.010, 0.028), metal, bevel=0.002)
                a.box((0.026, y, rod - 0.046), (0.034, 0.010, 0.006), metal, bevel=0.0015)
