# 基础设施：铁轨(4 种，/Game/Asset/Basic/Roadnet/Track)、路灯(/Game/Asset/Core/Roadnet/Lamp)、园区步道/车行道/门卫亭/道闸(/Game/Asset/Basic/Zone/Mesh)。
# 全部静态网格、keep_origin=True(原点自己摆)。坐标：+X 朝前，+Z 朝上，+Y 是面朝 +X 时的左手边(导入 UE 后 Y 取反)。
#
# 铁轨：一段长 2.5 米沿 X，原点在段正中、z=0 是轨道基准面(地面/桥面/隧道地面)。游戏里把这一段首尾相接地实例化平铺，
#   每段沿 X 拉伸 0.75~1.5 倍。四种轨道的轨顶都在 z=RAIL_TOP(0.57)，线路中心单线在 y=0、双线在 y=±2.5。
#   两端(x=±1.25)的断面完全一样：枕木/承轨台按 0.625 间距排、端面落在两根正中；贯通的部件(道砟、钢轨、道床、梁、栏杆)
#   用 strip()/sheet() 沿 X 拉出来，贴图 U 沿 X 且一段正好是整数圈，段与段之间贴图也接得上。
#   烘顶点遮蔽时在前后各放一段"邻居"一起挡光(见 _bake_tiled)，不然两端因为旁边是空的会比中间亮，平铺后每 2.5 米一道亮纹。
# 园区步道/车行道：一段长 2.0 米沿 X，同样的做法。
import math

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise

import flib
import materials
from flib import frame
from props import prop

SEG = 2.5                # 铁轨一段长
HALF = SEG / 2
TIE = 0.625              # 枕木/承轨台间距
TIES = [-0.9375, -0.3125, 0.3125, 0.9375]
GAUGE = 1.435
RAIL_H = 0.176           # 60 轨：高 176、底宽 150、头宽 73
RAIL_HEAD = 0.073
RAIL_Y = (GAUGE + RAIL_HEAD) / 2      # 钢轨中心到线路中心
RAIL_BASE = 0.394        # 轨底
RAIL_TOP = RAIL_BASE + RAIL_H         # 0.570，四种轨道一样
LINE = 2.5               # 双线：线路中心 y=±2.5
RUST = "TrackRust"
ZONE = 2.0               # 园区步道/车行道一段长


# ------------------------------------------------------------------ 平铺件的遮蔽：烘的时候前后各摆一段邻居
_bake = flib.bake_vertex_colors


def _bake_tiled(ob, a, samples):
    tile = getattr(a, "tile", None)
    ghosts = []
    for s in ((-1, 1) if tile else ()):
        g = bpy.data.objects.new("neighbour", ob.data)
        g.location = (s * tile, 0, 0)
        bpy.context.scene.collection.objects.link(g)
        ghosts.append(g)
    try:
        if tile:
            _match_ends(ob, tile, normals=True)
        _bake(ob, a, samples)
    finally:
        for g in ghosts:
            bpy.data.objects.remove(g, do_unlink=True)
    if tile:
        _match_ends(ob, tile, normals=False)


def _match_ends(ob, tile, normals):
    """让两端面(x=±tile/2)上同一位置的角完全一样，平铺后接缝处没有明暗跳变。
    normals=True 配法线：加权法线按相邻三角形的面积算，两端三角形的走向不同，同一条棱两端的法线会差十几度；
    normals=False 配顶点色(遮蔽、磨损)：采样点是往三角形里收过的，两端采到的值也会差一点。
    做法：同一位置上，-端和+端各自按法线分组(硬边两侧是不同的组)，组数相同就按法线最接近的一一配对，取平均。"""
    me = ob.data
    n = len(me.loops)
    li = np.empty(n, np.int32)
    me.loops.foreach_get("vertex_index", li)
    co = flib.vertices(ob)[li]
    nr = np.empty(n * 3, np.float32)
    me.corner_normals.foreach_get("vector", nr)
    nr = nr.reshape(-1, 3).copy()
    col = None if normals else me.color_attributes["Col"]
    c = None
    if col:
        c = np.empty(n * 4, np.float32)
        col.data.foreach_get("color", c)
        c = c.reshape(-1, 4)
    spots = {}
    for i in np.nonzero(np.abs(np.abs(co[:, 0]) - tile / 2) < 1e-5)[0]:
        if abs(nr[i, 0]) > 0.7:
            continue                                     # 封口面
        spots.setdefault((round(float(co[i, 1]) * 2000), round(float(co[i, 2]) * 2000)), ([], []))[0 if co[i, 0] < 0 else 1].append(int(i))

    def groups(loops):
        out = []
        for i in loops:
            for g in out:
                if float(np.dot(nr[g[0]], nr[i])) > 0.9995:
                    g.append(i)
                    break
            else:
                out.append([i])
        return out
    for lo, hi in spots.values():
        A, B = groups(lo), groups(hi)
        if len(A) != len(B):
            continue
        while A:
            ga, gb = max(((x, y) for x in A for y in B), key=lambda q: float(nr[q[0][0], 1:] @ nr[q[1][0], 1:]))
            A.remove(ga)
            B.remove(gb)
            if normals:
                m = nr[ga[0]] * (-1, 1, 1) + nr[gb[0]]   # -端的法线按端面镜像过去再平均
                m /= max(float(np.linalg.norm(m)), 1e-9)
                nr[ga] = m * (-1, 1, 1)
                nr[gb] = m
            else:
                both = ga + gb
                c[both, 0] = c[both, 0].mean()
                c[both, 1] = c[both, 1].mean()
    if normals:
        me.normals_split_custom_set([tuple(float(v) for v in x) for x in nr])
        me.update()
    else:
        col.data.foreach_set("color", c.reshape(-1))


if getattr(flib.bake_vertex_colors, "__name__", "") != "_bake_tiled":
    flib.bake_vertex_colors = _bake_tiled


# ------------------------------------------------------------------ 几何公用件
def ufit(mat, length, want=1.0):
    """贴图坐标的缩放：让 length 米正好铺整数圈贴图(want=希望的大致缩放)。"""
    size = flib.TEX_INFO[materials.M[mat]["tex"]]["size"]
    return max(1, round(length * want / size)) * size / length


def bx(a, x0, x1, y0, y1, z0, z1, mat, b=0.004, seg=1, **kw):
    """省面的倒角盒(一道斜边)。"""
    a.span(min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), z0, z1, mat, bevel=b, seg=seg, **kw)


def ngon(r, n, c=(0.0, 0.0), flat=False):
    """正多边形断面(逆时针)。"""
    o = math.pi / n if flat else 0.0
    return [(c[0] + r * math.cos(o + 2 * math.pi * k / n), c[1] + r * math.sin(o + 2 * math.pi * k / n)) for k in range(n)]


def strip(a, prof, x0, x1, mat, nx=1, closed=False, caps="", want=1.0, smooth=30.0, step=None, tile=SEG, v0=None):
    """断面 prof=[(y,z)] 沿 X 从 x0 拉到 x1。从 +X 往回看(Y 朝右、Z 朝上)逆时针走，面朝外(开口的断面：顶面要从 +y 往 -y 走)。
    caps 里有 "-"/"+" 就封 x0/x1 端。v0=贴图 V 的偏移(同一条东西分几截拉时给同一个值，默认随机)。贴图 U 沿 X，tile 米正好整数圈。step=断面上的长边按这个间距加点(给顶点遮蔽留采样)。"""
    P = [tuple(p) for p in prof]
    if step:
        Q = []
        n = len(P)
        for i in range(n if closed else n - 1):
            p, q = P[i], P[(i + 1) % n]
            k = max(1, int(math.hypot(q[0] - p[0], q[1] - p[1]) / step + 0.5))
            Q += [(p[0] + (q[0] - p[0]) * j / k, p[1] + (q[1] - p[1]) * j / k) for j in range(k)]
        P = Q if closed else Q + [P[-1]]
    n = len(P)
    us = ufit(mat, tile, want)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    xs = [x0 + (x1 - x0) * i / nx for i in range(nx + 1)]
    rows = [[bm.verts.new((x, y, z)) for y, z in P] for x in xs]
    d = [0.0]
    for i in range(n if closed else n - 1):
        p, q = P[i], P[(i + 1) % n]
        d.append(d[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
    ov = a.rnd.uniform(0, 7) if v0 is None else v0
    for i in range(nx):
        for k in range(n if closed else n - 1):
            k2 = (k + 1) % n
            f = bm.faces.new([rows[i][k], rows[i][k2], rows[i + 1][k2], rows[i + 1][k]])
            for l, (x, v) in zip(f.loops, [(xs[i], d[k]), (xs[i], d[k + 1]), (xs[i + 1], d[k + 1]), (xs[i + 1], d[k])]):
                l[uv].uv = (x * us, (v + ov) * us)
    for sign, row in (("-", rows[0][::-1]), ("+", rows[-1])):
        if sign in caps:
            f = bm.faces.new(row)
            for l in f.loops:
                l[uv].uv = ((l.vert.co.y + ov) * us, l.vert.co.z * us)
    bm.normal_update()
    a.merge(bm, mat, smooth)


def cap(a, prof, x, mat, sign, want=1.0, tile=SEG):
    """只封一个端面。"""
    us = ufit(mat, tile, want)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    vs = [bm.verts.new((x, y, z)) for y, z in prof]
    f = bm.faces.new(vs if sign == "+" else vs[::-1])
    for l in f.loops:
        l[uv].uv = (l.vert.co.y * us, l.vert.co.z * us)
    bm.normal_update()
    a.merge(bm, mat, 30.0)


def sheet(a, xs, ys, zf, mat, want=1.0, tile=SEG, smooth=180.0, skirt=True):
    """一张朝上的网格面：z=zf(i, j, x, y)。贴图按俯视平铺。skirt=两端封到 z=0(线路尽头不露空)。"""
    us = ufit(mat, tile, want)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    g = [[bm.verts.new((x, y, zf(i, j, x, y))) for j, y in enumerate(ys)] for i, x in enumerate(xs)]
    for i in range(len(xs) - 1):
        for j in range(len(ys) - 1):
            f = bm.faces.new([g[i][j], g[i + 1][j], g[i + 1][j + 1], g[i][j + 1]])
            for l in f.loops:
                l[uv].uv = (l.vert.co.x * us, l.vert.co.y * us)
    bm.normal_update()
    a.merge(bm, mat, smooth)
    if skirt:
        for i, sign in ((0, "-"), (-1, "+")):
            ring = [(y, zf(i % len(xs), j, xs[i], y)) for j, y in enumerate(ys)]
            if ring[-1][1] > 1e-6:
                ring.append((ys[-1], 0.0))
            if ring[0][1] > 1e-6:
                ring.append((ys[0], 0.0))
            cap(a, ring[::-1], xs[i], mat, sign, want=want, tile=tile)


def loft(a, rings, mat, caps=True, smooth=30.0):
    """一串等点数的开口环连成皮(环不闭合：底下不封)，两头封口。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    R = [[Vector(p) for p in r] for r in rings]
    rows = [[bm.verts.new(p) for p in r] for r in R]
    n = len(R[0])
    c = [sum(r, Vector()) / n for r in R]
    L = [0.0]
    for p, q in zip(c, c[1:]):
        L.append(L[-1] + (q - p).length)
    W = [0.0]
    for k in range(n - 1):
        W.append(W[-1] + max((r[k + 1] - r[k]).length for r in R))
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    for i in range(len(R) - 1):
        for k in range(n - 1):
            q = [(i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)]
            f = bm.faces.new([rows[s][t] for s, t in q])
            for l, (s, t) in zip(f.loops, q):
                l[uv].uv = (L[s] + ou, W[t] + ov)
    ends = []
    if caps:
        for row in (rows[0], rows[-1]):
            f = bm.faces.new(row)
            for l, t in zip(f.loops, range(n)):
                l[uv].uv = (W[t] + ou, l.vert.co.z + ov)
            ends.append(f)
    bm.normal_update()
    along = c[-1] - c[0]
    if caps:
        if ends[0].normal.dot(along) > 0:
            ends[0].normal_flip()
        if ends[1].normal.dot(along) < 0:
            ends[1].normal_flip()
    bm.faces.ensure_lookup_table()
    mid = bm.faces[0]
    if mid.normal.dot(mid.calc_center_median() - c[0]) < 0:      # 皮朝外
        for f in bm.faces:
            if f not in ends:
                f.normal_flip()
    bm.normal_update()
    a.merge(bm, mat, smooth)


def nut(a, pos, r, h, mat="SteelDark", axis=(0, 0, 1), seg=6):
    """六角螺母/螺栓头(只有侧面和略鼓的顶)。"""
    a.lathe([(r, 0), (r, h), (0, h + r * 0.3)], mat, seg=seg, matrix=frame(pos, axis), smooth=40.0, rings=False)


def disc(a, pos, r, h, mat, axis=(0, 0, 1), seg=12, r2=None):
    """没有底面的矮圆柱/圆台。"""
    a.lathe([(r, 0), (r if r2 is None else r2, h), (0, h)], mat, seg=seg, matrix=frame(pos, axis), smooth=40.0, rings=False)


# ------------------------------------------------------------------ 钢轨、扣件、枕木、道床
RAIL_PROF = [(0.075, 0.0), (0.075, 0.011), (0.022, 0.030), (0.009, 0.046), (0.009, 0.122), (0.036, 0.138), (0.0365, 0.164), (0.027, 0.176),
             (-0.027, 0.176), (-0.0365, 0.164), (-0.036, 0.138), (-0.009, 0.122), (-0.009, 0.046), (-0.022, 0.030), (-0.075, 0.011), (-0.075, 0.0)]


def rail(a, yc, x0=-HALF, x1=HALF, z0=RAIL_BASE, tile=SEG):
    """一根工字钢轨：轨头顶面磨亮(Steel)，其余锈色。两端封口。"""
    P = [(yc + y, z0 + z) for y, z in RAIL_PROF]
    strip(a, P[6:10], x0, x1, "Steel", nx=4, smooth=60.0, tile=tile)
    strip(a, P[9:] + P[:7], x0, x1, RUST, nx=4, smooth=25.0, tile=tile)
    cap(a, P, x0, RUST, "-", tile=tile)
    cap(a, P, x1, RUST, "+", tile=tile)


def fastening(a, x, yr, z=RAIL_BASE):
    """一个承轨点的扣件：铁垫板 + 钢轨两侧各一套(绝缘轨距块、ω 弹条、螺母)。yr=钢轨中心。"""
    a.span(x - 0.095, x + 0.095, yr - 0.19, yr + 0.19, z - 0.016, z - 0.001, RUST, bevel=0)
    for s in (-1, 1):
        def p(dx, ds, dz):
            return (x + dx, yr + s * ds, z + dz)
        y0, y1 = sorted((yr + s * 0.077, yr + s * 0.136))
        a.span(x - 0.05, x + 0.05, y0, y1, z - 0.004, z + 0.021, "PlasticBlack", bevel=0)
        a.tube([p(-0.040, 0.056, 0.0245), p(-0.052, 0.120, 0.030), p(-0.030, 0.168, 0.008), p(-0.014, 0.090, 0.027),
                p(0.014, 0.090, 0.027), p(0.030, 0.168, 0.008), p(0.052, 0.120, 0.030), p(0.040, 0.056, 0.0245)], 0.0065, RUST, seg=4)
        nut(a, p(0, 0.112, 0.019), 0.019, 0.030)


def sleeper(a, x, yc):
    """混凝土轨枕(长 2.6)：两头承轨处高，中间收腰；底埋在道砟里不封。"""
    rings = []
    for y, zt, w in ((-1.30, 0.364, 0.100), (-1.27, 0.379, 0.108), (-1.02, 0.379, 0.110), (-0.50, 0.379, 0.110), (-0.27, 0.360, 0.098),
                     (0.27, 0.360, 0.098), (0.50, 0.379, 0.110), (1.02, 0.379, 0.110), (1.27, 0.379, 0.108), (1.30, 0.364, 0.100)):
        rings.append([(x - 0.150, yc + y, 0.20), (x - w - 0.012, yc + y, zt - 0.014), (x - w, yc + y, zt), (x + w, yc + y, zt), (x + w + 0.012, yc + y, zt - 0.014), (x + 0.150, yc + y, 0.20)])
    loft(a, rings, "Concrete")


def ballast_line(a, yc):
    """有砟轨道的一条线：4 根轨枕 + 扣件 + 两根钢轨。"""
    for x in TIES:
        sleeper(a, x, yc)
        for s in (-1, 1):
            fastening(a, x, yc + s * RAIL_Y)
    for s in (-1, 1):
        rail(a, yc + s * RAIL_Y)


def ballast(a, half_top, half_base, h=0.336):
    """碎石道砟：梯形断面，顶面带一点起伏(沿 X 周期=一段长，两端各有一小截不起伏，法线才接得上)。"""
    nx = 10
    xs = [-HALF + SEG * i / nx for i in range(nx + 1)]
    flat = half_top - 0.14
    n = max(4, int(round(2 * flat / 0.30)))
    ys = [-half_base, -half_top - 0.05] + [-flat + 2 * flat * k / n for k in range(n + 1)] + [half_top + 0.05, half_base]

    def z(i, j, x, y):
        if j in (0, len(ys) - 1):
            return 0.0
        if j in (1, len(ys) - 2):
            return h - 0.085
        t = 2 * math.pi * (xs[0] if i in (0, 1, nx - 1, nx) else x) / SEG
        return h + 0.016 * noise.noise(Vector((math.cos(t) * 1.4, math.sin(t) * 1.4, y * 2.1 + 7.3)))
    sheet(a, xs, ys, z, "TrackBallast", want=0.4)


def slab_line(a, yc, half_base=1.475):
    """无砟轨道的一条线：底座 + 轨道板(中间一道假缝) + 承轨台和挡肩 + 扣件 + 钢轨。"""
    hb, hs = half_base, 1.275
    strip(a, [(yc + hb, 0), (yc + hb, 0.135), (yc + hb - 0.015, 0.15), (yc - hb + 0.015, 0.15), (yc - hb, 0.135), (yc - hb, 0)], -HALF, HALF, "Concrete", nx=2, step=0.5)
    top = [(yc + hs, 0.145), (yc + hs, 0.325), (yc + hs - 0.015, 0.34), (yc - hs + 0.015, 0.34), (yc - hs, 0.325), (yc - hs, 0.145)]
    v0 = a.rnd.uniform(0, 7)
    strip(a, top, -HALF, -0.012, "StoneGrey", nx=2, step=0.32, caps="+", v0=v0)
    strip(a, top, 0.012, HALF, "StoneGrey", nx=2, step=0.32, caps="-", v0=v0)
    for x in TIES:
        for s in (-1, 1):
            yr = yc + s * RAIL_Y
            bx(a, x - 0.15, x + 0.15, yr - 0.25, yr + 0.25, 0.33, RAIL_BASE - 0.015, "StoneGrey", b=0.008)       # 承轨台
            for t in (-1, 1):                                                                                     # 挡肩
                a.span(x - 0.13, x + 0.13, yr + t * 0.215 - 0.025, yr + t * 0.215 + 0.025, RAIL_BASE - 0.02, RAIL_BASE + 0.012, "StoneGrey", bevel=0)
            fastening(a, x, yr)
    for s in (-1, 1):
        rail(a, yc + s * RAIL_Y)


def covers(a, y0, y1, z0, z1, mat, n=5, gap=0.004, slots=0, x0=-HALF, x1=HALF):
    """一排沟盖板(每块 (x1-x0)/n 长，块间留缝；两端各半条缝，和邻段拼起来还是一条缝)。
    slots=每块上几道通长泄水槽：盖板拆成 slots+1 条并排，槽里露出下面 14 毫米处的暗色槽底(不是贴片)。"""
    w = (x1 - x0) / n
    m, sw = slots + 1, 0.026
    if slots:
        strip(a, [(y1 - 0.012, z1 - 0.014), (y0 + 0.012, z1 - 0.014)], x0, x1, "GrilleDark", tile=x1 - x0)     # 槽底只要顶面，两端不封
    for i in range(n):
        xa, xb = x0 + i * w + gap, x0 + (i + 1) * w - gap
        for k in range(m):
            ya = y0 + gap + (y1 - y0 - 2 * gap) * k / m + (sw / 2 if k else 0)
            yb = y0 + gap + (y1 - y0 - 2 * gap) * (k + 1) / m - (sw / 2 if k < m - 1 else 0)
            bx(a, xa, xb, ya, yb, z0, z1, mat, b=0.006)


# ------------------------------------------------------------------ 铁轨
# 碰撞(用户定的规则)：都是不旋转的盒子，沿 X 正好铺满一段(±1.25)，平铺后连成一条；钢轨、轨枕/承轨台露出来的部分都不包。
#   平地：只有路基盒，每条线路正下方一个(到道砟面)。
#   桥：整宽的桥面板盒 + 桥下窄梁盒(到梁底) + 两侧外墙连栏杆(单线桥没有栏杆，只到外墙顶)各一个 + 每条线路的道床盒 + 两侧防护墙连检修道各一个。
#   隧道：整宽的底板盒 + 两侧检修道各一个 + 每条线路的道床盒 + 两侧墙各一个 + 顶板一个(顶角的斜面不算)。
BALLAST_TOP = 0.33        # 道砟面(轨枕露出道砟的底边)
SLAB_TOP = 0.34           # 无砟轨道板顶
GIRDER_BOTTOM = -1.60     # 单线桥、双线桥的梁底(桥墩顶放到这里)
GIRDER_NECK = -0.40       # 桥面板(连翼缘)的底，往下是窄的梁身


def roadbed_hit(a, yc, half, top):
    a.hit(-HALF, HALF, yc - half, yc + half, 0.0, top)


def bridge_sides(a, wall, edge, half, web, railing=True, low=False):
    """桥面两侧(镜像各一份)：防护墙(内侧在 y=wall，厚 0.20，顶 0.62) + 电缆槽盖板检修道(到 y=edge，顶 0.455) + 外墙(顶 0.52)和栏杆(顶 1.595)。
    railing=False 不要栏杆(单线桥，2026-12-21：单线桥只用来把车站口接到手绘铁轨上，几条在站外交汇、叠在一起，栏杆会横穿另一条线挡路)。
    low=True 两侧整体压到轨道板顶(SLAB_TOP 0.34)以下：防护墙顶 0.30、外墙顶 0.28、盖板顶 0.255(单线桥，同一原因：交汇处两侧会盖住另一条线的轨道)。
    half=桥面半宽，web=梁身的半宽(取腹板上下口的中间)。碰撞见上面的规则；道床盒由调用的地方加。"""
    hw, ho, cb = (0.30, 0.28, 0.20) if low else (0.62, 0.52, 0.40)  # 防护墙顶、外墙顶、盖板底
    for s in (-1, 1):
        with a.at(scale=(1, s, 1)):
            strip(a, [(wall + 0.20, 0), (wall + 0.20, hw - 0.02), (wall + 0.18, hw), (wall + 0.02, hw), (wall, hw - 0.02), (wall, 0)], -HALF, HALF, "Concrete", nx=2, step=0.35)     # 防护墙
            strip(a, [(edge + 0.14, 0), (edge + 0.14, ho - 0.02), (edge + 0.125, ho), (edge + 0.015, ho), (edge, ho - 0.015), (edge, cb)], -HALF, HALF, "Concrete", nx=2, step=0.3)  # 电缆槽外墙
            covers(a, wall + 0.20, edge, cb, cb + 0.055, "StoneGrey")                                                # 盖板=检修道
            mid = (wall + 0.20 + edge) / 2
            for i in range(5):
                x = -HALF + (i + 0.5) * 0.5
                a.span(x - 0.04, x + 0.04, mid - 0.0125, mid + 0.0125, cb + 0.05, cb + 0.061, "MetalDark", bevel=0)
            yr = edge + 0.07
            for x in ((-TIE, TIE) if railing else ()):                                                                                 # 栏杆立柱
                bx(a, x - 0.06, x + 0.06, yr - 0.06, yr + 0.06, 0.515, 0.527, "Galvanized", b=0.002)
                bx(a, x - 0.028, x + 0.028, yr - 0.028, yr + 0.028, 0.52, 1.55, "Galvanized", b=0.004)
                for dx in (-0.042, 0.042):
                    nut(a, (x + dx, yr, 0.527), 0.011, 0.012, "SteelDark")
            if railing:
                strip(a, ngon(0.030, 8, (yr, 1.565)), -HALF, HALF, "Galvanized", closed=True, smooth=60.0)        # 扶手
            for z in ((0.83, 1.19) if railing else ()):
                strip(a, ngon(0.017, 6, (yr, z)), -HALF, HALF, "Galvanized", closed=True, smooth=70.0)
    a.hit(-HALF, HALF, -half, half, GIRDER_NECK, 0.0)                                                             # 桥面板
    a.hit(-HALF, HALF, -web, web, GIRDER_BOTTOM, GIRDER_NECK)                                                     # 梁身
    for s in (-1, 1):
        a.hit(-HALF, HALF, min(s * edge, s * (edge + 0.14)), max(s * edge, s * (edge + 0.14)), 0.0, 1.595 if railing else ho)  # 外墙连栏杆
        a.hit(-HALF, HALF, min(s * wall, s * edge), max(s * wall, s * edge), 0.0, cb + 0.055)                          # 防护墙连检修道(到盖板顶)


@prop("SM_Track_Single", "track", keep_origin=True)
def track_single(a):
    """单线有砟轨道：道砟路基(顶宽 3.4、底宽 4.2、高 0.35) + 混凝土轨枕 + 钢轨。"""
    a.cut, a.tile = 9.0, SEG
    ballast(a, 1.70, 2.10)
    ballast_line(a, 0.0)
    roadbed_hit(a, 0.0, 1.70, BALLAST_TOP)


@prop("SM_Track_Double", "track", keep_origin=True)
def track_double(a):
    """双线有砟轨道：线间距 5.0，共用道砟路基(顶宽 8.4、底宽 9.6)，线间一条带盖板的电缆槽。"""
    a.cut, a.tile = 9.0, SEG
    ballast(a, 4.20, 4.80)
    for s in (-1, 1):
        roadbed_hit(a, s * LINE, 1.70, BALLAST_TOP)
    for s in (-1, 1):
        ballast_line(a, s * LINE)
    strip(a, [(0.23, 0.22), (0.23, 0.385), (-0.23, 0.385), (-0.23, 0.22)], -HALF, HALF, "Concrete", nx=2)      # 电缆槽身
    covers(a, -0.21, 0.21, 0.375, 0.425, "StoneGrey", slots=0)
    for i in range(5):                                                                                          # 盖板上的提手凹口
        x = -HALF + (i + 0.5) * 0.5
        for s in (-1, 1):
            a.span(x - 0.035, x + 0.035, s * 0.12 - 0.012, s * 0.12 + 0.012, 0.42, 0.431, "MetalDark", bevel=0)


@prop("SM_Track_Double_Bridge", "track", keep_origin=True)
def track_bridge(a):
    """双线桥：混凝土箱梁(梁高 1.6，桥面顶 z=0，梁体在 z<0) + 无砟轨道 + 防护墙 + 两侧电缆槽盖板检修道和栏杆。"""
    a.cut, a.tile = 9.0, SEG
    a.ground = False                                             # 桥下是空的
    girder = [(2.60, GIRDER_BOTTOM), (3.02, -0.56), (3.30, -0.40), (5.75, -0.22), (5.75, 0.0), (-5.75, 0.0), (-5.75, -0.22), (-3.30, -0.40), (-3.02, -0.56), (-2.60, GIRDER_BOTTOM)]
    strip(a, girder, -HALF, HALF, "Concrete", nx=2, closed=True, caps="-+", step=0.62, smooth=20.0)
    for s in (-1, 1):
        slab_line(a, s * LINE)
        roadbed_hit(a, s * LINE, 1.375, SLAB_TOP)
    bridge_sides(a, 4.30, 5.46, 5.75, 2.81)
    for x in (-TIE, TIE):                                                                                         # 线间的泄水孔篦子
        bx(a, x - 0.13, x + 0.13, -0.13, 0.13, -0.01, 0.012, "GrilleDark", b=0.004)


@prop("SM_Track_Single_Bridge", "track", keep_origin=True)
def track_single_bridge(a):
    """单线桥(车站两端收成单线的那几段、手绘线路的站口连线，都是架空的)：双线桥的截面缩成一条线，桥面宽 6.0，梁底 z=-1.6。没有栏杆，两侧防护墙、检修道、外墙都压到轨道板顶以下(几条在站外交汇、叠在一起时，高出轨道的部分会横穿、盖住另一条线)。"""
    a.cut, a.tile = 9.0, SEG
    a.ground = False
    girder = [(1.30, GIRDER_BOTTOM), (1.66, -0.56), (1.92, -0.40), (3.00, -0.22), (3.00, 0.0), (-3.00, 0.0), (-3.00, -0.22), (-1.92, -0.40), (-1.66, -0.56), (-1.30, GIRDER_BOTTOM)]
    strip(a, girder, -HALF, HALF, "Concrete", nx=2, closed=True, caps="-+", step=0.62, smooth=20.0)
    slab_line(a, 0.0)
    roadbed_hit(a, 0.0, 1.375, SLAB_TOP)
    bridge_sides(a, 1.85, 2.71, 3.00, 1.48, railing=False, low=True)
    for x, y in ((-TIE, 1.66), (TIE, -1.66)):                                                                     # 道床和防护墙之间的泄水孔篦子
        bx(a, x - 0.13, x + 0.13, y - 0.12, y + 0.12, -0.01, 0.012, "GrilleDark", b=0.004)


# 隧道衬砌：内宽 10 米(墙内面在 y=±5.0，和隧道口开洞的侧壁内面对齐)，顶板顶面 10 米(route_train.cpp 的 TUNNEL_ROOF_CLEARANCE，端墙从这里往上封)
TUNNEL_HALF = 5.0
TUNNEL_TOP = 10.0
TUNNEL_THICK = 0.30       # 墙和顶板厚
TUNNEL_HAUNCH = 0.90      # 墙和顶板之间的斜角
TUNNEL_LAMP = [(0.0, 4.86, 0.386), (0.0, -4.86, 0.386)]     # 隧道壁灯发光面中心(建模坐标)


@prop("SM_Track_Double_Tunnel", "track", keep_origin=True)
def track_tunnel(a):
    """双线隧道段：无砟轨道、中间和两侧水沟盖板、两侧贴地检修道(高 0.3)、检修道外沿每侧一盏朝上的小灯；混凝土侧墙和顶棚，墙上扶手和电缆。"""
    a.cut, a.tile = 9.0, SEG
    floor = [(5.0, 0), (5.0, 0.30), (4.50, 0.30), (4.50, 0.262), (4.02, 0.262), (4.02, 0.30), (3.93, 0.30), (3.93, 0.02), (0.31, 0.02), (0.31, -0.0), (-0.31, 0.0), (-0.31, 0.02),
             (-3.93, 0.02), (-3.93, 0.30), (-4.02, 0.30), (-4.02, 0.262), (-4.50, 0.262), (-4.50, 0.30), (-5.0, 0.30), (-5.0, 0)]
    strip(a, floor, -HALF, HALF, "Concrete", nx=2, step=0.55, caps="-+")
    covers(a, -0.31, 0.31, 0.004, 0.062, "StoneGrey", slots=1)                                                    # 中心水沟
    for s in (-1, 1):
        slab_line(a, s * LINE, half_base=1.40)
        with a.at(scale=(1, s, 1)):
            covers(a, 4.02, 4.50, 0.262, 0.304, "StoneGrey")                                             # 侧沟
            strip(a, ngon(0.016, 6, (4.955, 0.325)), -HALF, HALF, "Galvanized", closed=True, smooth=70.0)         # 沿墙脚的线管
            for x in (-TIE, TIE):
                bx(a, x - 0.02, x + 0.02, 4.93, 4.98, 0.298, 0.349, "Galvanized", b=0.003)                        # 管卡
            bx(a, -0.13, 0.13, 4.79, 4.93, 0.296, 0.378, "MetalDark", b=0.012)                                    # 灯壳
            bx(a, -0.105, 0.105, 4.815, 4.905, 0.372, 0.386, "TrackTunnelGlow", b=0.003)                          # 朝上的发光面
            bx(a, -0.035, 0.035, 4.925, 4.985, 0.298, 0.353, "MetalDark", b=0.004)                                      # 接线盒
    # 衬砌分两层：看得见的内壁每段两头各留 1 厘米(拼起来是一道施工缝)；后面 6 厘米是实心的外壳，每头多伸 0.2 米和邻段搭接，
    # 弯道外侧两段之间张开的缝后面是外壳，不会漏光。
    h, c, t, g = TUNNEL_HALF, TUNNEL_TOP - TUNNEL_THICK, TUNNEL_HAUNCH, 0.06
    inner = [(-h, 0.0), (-h, c - t), (-h + t, c), (h - t, c), (h, c - t), (h, 0.0)]
    strip(a, inner, -HALF + 0.01, HALF - 0.01, "Concrete", nx=2, step=0.9)
    o, r = h + TUNNEL_THICK, TUNNEL_TOP
    shell = [(o, 0.0), (o, r), (-o, r), (-o, 0.0), (-h - g, 0.0), (-h - g, c - t + g * 0.41), (-h + t - g * 0.41, c + g), (h - t + g * 0.41, c + g), (h + g, c - t + g * 0.41), (h + g, 0.0)]
    strip(a, shell, -HALF - 0.2, HALF + 0.2, "Concrete", nx=1, step=3.0, closed=True, caps="-+")
    for s in (-1, 1):
        with a.at(scale=(1, s, 1)):
            strip(a, ngon(0.022, 8, (h - 0.09, 1.25)), -HALF, HALF, "Galvanized", closed=True, smooth=60.0)          # 检修道扶手
            for z in (2.36, 2.46, 2.56):
                strip(a, ngon(0.026, 6, (h - 0.075, z)), -HALF, HALF, "PlasticBlack", closed=True, smooth=70.0)        # 电缆
            for x in (-TIE, TIE):
                bx(a, x - 0.02, x + 0.02, h - 0.10, h - 0.0, 1.21, 1.232, "Galvanized", b=0.003)                         # 扶手托
                bx(a, x - 0.02, x + 0.02, h - 0.035, h - 0.0, 2.28, 2.62, "Galvanized", b=0.003)                         # 电缆架立板
                for z in (2.36, 2.46, 2.56):
                    bx(a, x - 0.02, x + 0.02, h - 0.12, h - 0.03, z - 0.038, z - 0.024, "Galvanized", b=0.002)           # 托臂
    for s in (-1, 1):
        a.hit(-HALF, HALF, min(s * h, s * o), max(s * h, s * o), 0.0, r)                                          # 侧墙
    a.hit(-HALF, HALF, -o, o, c, r)                                                                               # 顶板
    a.hit(-HALF, HALF, -5.0, 5.0, 0.0, 0.02)                                                                      # 底板(整宽，薄)
    for s in (-1, 1):
        a.hit(-HALF, HALF, min(s * 3.93, s * 5.0), max(s * 3.93, s * 5.0), 0.0, 0.30)                             # 检修道
        roadbed_hit(a, s * LINE, 1.34, SLAB_TOP)                                                                  # 道床


# ------------------------------------------------------------------ 路灯
LAMP_ARM_END = (1.42, 0.0, 8.20)
LAMP_TILT = 10.0          # 灯头随灯臂上翘的角度
LAMP_GLOW_LOCAL = (0.50, 0.0, -0.052)


def lamp_glow_center():
    """灯头发光面板底面中心(建模坐标)。"""
    t = math.radians(LAMP_TILT)
    x, _, z = LAMP_GLOW_LOCAL
    return (LAMP_ARM_END[0] + x * math.cos(t) - z * math.sin(t), 0.0, LAMP_ARM_END[2] + x * math.sin(t) + z * math.cos(t))


@prop("SM_Lamp_Street", "lamp", keep_origin=True)
def lamp_street(a):
    """单臂市政路灯：锥形钢杆 + 检修门 + 法兰 + 弯臂(伸向 +X) + 扁平 LED 灯头。原点=灯杆底部中心。"""
    a.cut = 0.4
    pole = "Galvanized"
    bx(a, -0.21, 0.21, -0.21, 0.21, 0.0, 0.024, pole, b=0.005)                                                   # 法兰
    for sx in (-1, 1):
        for sy in (-1, 1):
            p = (sx * 0.155, sy * 0.155)
            disc(a, (p[0], p[1], 0.024), 0.030, 0.005, "SteelDark", seg=10)
            nut(a, (p[0], p[1], 0.029), 0.021, 0.018, "SteelDark")
            disc(a, (p[0], p[1], 0.047), 0.011, 0.030, "Steel", seg=8)
    for k in range(4):                                                                                            # 加劲肋
        with a.at(rot=(0, 0, 45 + 90 * k)):
            a.prism([(0.085, 0.024), (0.20, 0.024), (0.20, 0.04), (0.10, 0.20), (0.085, 0.20)], 0.012, pole, plane="xz", bevel=0.002, seg=1)
    # 下段粗管(装检修门)，上段锥形杆
    a.lathe([(0.100, 0.02), (0.100, 1.24), (0.094, 1.275), (0.080, 1.30)], pole, seg=32)
    a.lathe([(0.078, 1.28), (0.045, 7.62)], pole, seg=32)
    a.lathe([(0.084, 1.292), (0.086, 1.30), (0.086, 1.335), (0.080, 1.345)], "SteelDark", seg=24)                 # 变径处的箍
    # 检修门：贴着杆身的弧形盖板，朝 -X(背着马路)
    door = [(-0.106 * math.cos(math.radians(t)), 0.106 * math.sin(math.radians(t))) for t in range(-36, 37, 12)]
    inner = [(-0.094 * math.cos(math.radians(t)), 0.094 * math.sin(math.radians(t))) for t in range(36, -37, -12)]
    a.prism(door + inner, 0.42, pole, plane="xy", offset=0.74, bevel=0.003, seg=1, grain="z")
    disc(a, (-0.105, 0, 0.74), 0.013, 0.008, "SteelDark", axis=(-1, 0, 0), seg=10)                                # 门锁
    for z in (0.58, 0.90):
        nut(a, (-0.105, 0.0, z), 0.007, 0.004, "SteelDark", axis=(-1, 0, 0))
    bx(a, 0.045, 0.083, -0.05, 0.05, 1.80, 1.95, "MetalYellow", b=0.002)                                       # 杆号牌
    # 杆顶 + 弯臂
    a.lathe([(0.052, 7.56), (0.056, 7.57), (0.056, 7.64), (0.050, 7.655)], "SteelDark", seg=24)
    a.tube([(0, 0, 7.50), (0, 0, 7.98), LAMP_ARM_END], 0.038, pole, seg=18, fillet=0.62, smooth=70.0)
    # 灯头(局部 +x 沿灯臂)
    with a.at(LAMP_ARM_END, rot=(0, -LAMP_TILT, 0)):
        a.cyl((-0.10, 0, 0), (0.13, 0, 0), 0.050, "MetalDark", seg=16, bevel=0.006)                               # 接头套筒
        for x in (-0.05, 0.06):
            nut(a, (x, 0, 0.048), 0.010, 0.010, "Steel")
        body = [(0.09, -0.075), (0.26, -0.165), (0.70, -0.165), (0.775, -0.13), (0.80, -0.06), (0.80, 0.06), (0.775, 0.13), (0.70, 0.165), (0.26, 0.165), (0.09, 0.075)]
        a.prism(body, 0.075, "MetalDark", plane="xy", offset=-0.008, bevel=0.014, seg=2, grain="x")               # 灯体 z -0.0455..0.0295
        for i in range(7):                                                                                        # 散热鳍片
            y = -0.12 + 0.04 * i
            a.span(0.30, 0.72, y - 0.004, y + 0.004, 0.025, 0.048, "MetalDark", bevel=0)
        a.cyl((0.18, 0, 0.027), (0.18, 0, 0.062), 0.026, "PlasticDark", seg=12, bevel=0.005)                      # 光控探头
        a.span(0.245, 0.755, -0.142, -0.130, -0.052, -0.044, "MetalBlack", bevel=0)                               # 面板边框
        a.span(0.245, 0.755, 0.130, 0.142, -0.052, -0.044, "MetalBlack", bevel=0)
        a.span(0.245, 0.257, -0.130, 0.130, -0.052, -0.044, "MetalBlack", bevel=0)
        a.span(0.743, 0.755, -0.130, 0.130, -0.052, -0.044, "MetalBlack", bevel=0)
        x, y, z = LAMP_GLOW_LOCAL
        bx(a, 0.257, 0.743, -0.130, 0.130, z, -0.040, "StreetLampGlow", b=0.0015)                                 # 发光面板(唯一用这个材质的部分)
        a.socket("Light", LAMP_GLOW_LOCAL, (0, 90, 0))
    a.hit_capsule((0, 0, 0.10), (0, 0, 7.95), 0.10)


# ------------------------------------------------------------------ 园区步道/车行道
def paver(a, x0, x1, y0, y1, zt, zg, ch, mat, open0=False, open1=False):
    """一块铺面石：顶面 + 四边斜到缝底(相邻两块的斜边在缝底碰上)。open0/open1=这一头在段的端面上被切开，不做斜边。"""
    us = ufit(mat, ZONE)
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    ix0, ix1 = (x0 if open0 else x0 + ch), (x1 if open1 else x1 - ch)
    top = [bm.verts.new(p) for p in ((ix0, y0 + ch, zt), (ix1, y0 + ch, zt), (ix1, y1 - ch, zt), (ix0, y1 - ch, zt))]
    out = [bm.verts.new(p) for p in ((x0, y0, zg), (x1, y0, zg), (x1, y1, zg), (x0, y1, zg))]
    bm.faces.new(top)
    for k in range(4):
        if (k == 1 and open1) or (k == 3 and open0):
            continue
        bm.faces.new([out[k], out[(k + 1) % 4], top[(k + 1) % 4], top[k]])
    for f in bm.faces:
        for l in f.loops:
            l[uv].uv = (l.vert.co.x * us, l.vert.co.y * us)
    bm.normal_update()
    a.merge(bm, mat, 20.0)


def kerbs(a, y0, y1, z1, mat, n=4, b=0.012, seg=1):
    """一排路缘石(每块 0.5 长，块间留缝)。"""
    w = ZONE / n
    for i in range(n):
        bx(a, -ZONE / 2 + i * w + 0.003, -ZONE / 2 + (i + 1) * w - 0.003, y0, y1, 0.0, z1, mat, b=b, seg=seg, grain="x")


@prop("SM_Zone_Path", "fence", keep_origin=True)
def zone_path(a):
    """园区人行步道一段(2.0×3.0)：错缝石板铺面 + 两侧矮路缘石。铺面顶 z=0.06。"""
    a.no_hit()
    a.cut, a.tile = 9.0, ZONE
    h = ZONE / 2
    edge, rows, length = 1.38, 14, 0.4
    w = 2 * edge / rows
    mats = ["Granite"] * 7 + ["StoneGrey"] * 3
    for r in range(rows):
        y0 = -edge + r * w
        off = (r % 2) * length / 2
        k = 0
        x = -h - off
        while x < h - 1e-6:
            xa, xb = max(x, -h), min(x + length, h)
            m = mats[(r * 7 + (k % 5) * 3 + (r * r) % 4) % len(mats)]      # 被端面切开的两半(k=0 和 k=5)取同一种
            paver(a, xa, xb, y0, y0 + w, 0.06, 0.052, 0.006, m, open0=x < -h - 1e-6, open1=x + length > h + 1e-6)
            x += length
            k += 1
    for s in (-1, 1):
        cap(a, [(-edge, 0), (edge, 0), (edge, 0.052), (-edge, 0.052)], s * h, "StoneGrey", "+" if s > 0 else "-", tile=ZONE)
        with a.at(scale=(1, s, 1)):
            kerbs(a, edge, 1.5, 0.08, "StoneGrey")


@prop("SM_Zone_Road", "fence", keep_origin=True)
def zone_road(a):
    """园区车行道一段(2.0×6.0)：沥青面(中间略拱) + 两侧窄边沟(线性篦子) + 路缘石。路面顶 z=0.06。"""
    a.no_hit()
    a.cut, a.tile = 9.0, ZONE
    h = ZONE / 2
    xs = [-h + ZONE * i / 8 for i in range(9)]
    ys = [-2.60 + 5.2 * j / 14 for j in range(15)]
    sheet(a, xs, ys, lambda i, j, x, y: 0.06 - 0.010 * (y / 2.6) ** 2, "ZoneAsphalt", want=0.5, tile=ZONE)
    for s in (-1, 1):
        with a.at(scale=(1, s, 1)):
            strip(a, [(2.85, 0.050), (2.775, 0.041)], -h, h, "Concrete", nx=4, tile=ZONE)
            strip(a, [(2.685, 0.041), (2.60, 0.050)], -h, h, "Concrete", nx=4, tile=ZONE)
            for x, sign in ((h, "+"), (-h, "-")):                                                               # 端面(篦子那一截留给篦子自己)
                cap(a, [(2.60, 0), (2.685, 0), (2.685, 0.041), (2.60, 0.050)], x, "Concrete", sign, tile=ZONE)
                cap(a, [(2.775, 0), (2.85, 0), (2.85, 0.050), (2.775, 0.041)], x, "Concrete", sign, tile=ZONE)
            for i in range(4):
                bx(a, -h + i * 0.5 + 0.004, -h + (i + 1) * 0.5 - 0.004, 2.685, 2.775, 0.0, 0.043, "GrilleDark", b=0.002)
            kerbs(a, 2.85, 3.0, 0.10, "StoneGrey", b=0.016, seg=2)


# ------------------------------------------------------------------ 门卫亭
GH_B, GH_T, GH_F = 1.05, 0.06, 0.12       # 外墙面到中心、墙厚、室内地面高
GH_PANEL, GH_FRAME, GH_ACCENT = "MetalWhite", "MetalDark", "MetalBlue"


def gh_wall(a, y0, y1, mullion=None):
    """门卫亭的一面墙(局部 +x 朝外)：窗下墙板 + 色带 + 窗台 + 窗 + 窗上墙板。"""
    B, T = GH_B, GH_T
    bx(a, B - T, B, y0, y1, GH_F, 0.93, GH_PANEL)
    bx(a, B, B + 0.008, y0 + 0.03, y1 - 0.03, 0.72, 0.82, GH_ACCENT, b=0.002)
    bx(a, B - T - 0.02, B + 0.035, y0, y1, 0.93, 0.97, GH_FRAME, b=0.006)
    bx(a, B - 0.052, B - 0.004, y0, y1, 2.13, 2.19, GH_FRAME)
    for y in (y0 + 0.014, y1 - 0.014):
        bx(a, B - 0.052, B - 0.004, y - 0.014, y + 0.014, 0.97, 2.13, GH_FRAME, b=0.003)
    if mullion is not None:
        bx(a, B - 0.052, B - 0.004, mullion - 0.022, mullion + 0.022, 0.97, 2.13, GH_FRAME)
    a.span(B - 0.033, B - 0.023, y0 + 0.028, y1 - 0.028, 0.97, 2.13, "GlassDark", bevel=0)
    bx(a, B - T, B, y0, y1, 2.19, 2.60, GH_PANEL)


@prop("SM_Zone_GateHouse", "fence", keep_origin=True)
def zone_gatehouse(a):
    """门卫亭：四面窗、门朝 +X、挑檐平顶，里面一桌一椅，外墙一盏壁灯和一块空白门牌。原点=底面中心。"""
    a.cut = 0.5
    B, T, F = GH_B, GH_T, GH_F
    bx(a, -1.15, 1.15, -1.15, 1.15, 0.0, F, "StoneDark", b=0.012)                                                # 基座
    a.span(-0.99, 0.99, -0.99, 0.99, F - 0.01, F + 0.008, "PlasticGrey", bevel=0)                                 # 地胶
    for sx in (-1, 1):
        for sy in (-1, 1):
            bx(a, sx * 1.005 - 0.045, sx * 1.005 + 0.045, sy * 1.005 - 0.045, sy * 1.005 + 0.045, F, 2.60, GH_FRAME, b=0.006)   # 角柱
    for k in (1, 2, 3):
        with a.at(rot=(0, 0, 90 * k)):
            gh_wall(a, -0.96, 0.96, mullion=0.0)
    # 正面(+X)：左边(-y)是门，右边是窗
    gh_wall(a, -0.04, 0.96)
    bx(a, B - 0.075, B + 0.004, -0.10, -0.04, F, 2.19, GH_FRAME, b=0.005)                                         # 门边立柱
    bx(a, B - T, B, -0.96, -0.10, 2.19, 2.60, GH_PANEL)                                                           # 门上墙板
    bx(a, B - 0.06, B, -0.96, -0.10, 2.10, 2.19, GH_FRAME)                                                        # 门上框
    bx(a, B - 0.07, B + 0.03, -0.96, -0.10, F - 0.006, F + 0.014, "Alu", b=0.004)                                 # 门槛
    x0, x1 = B - 0.048, B - 0.008                                                                                 # 门扇
    bx(a, x0, x1, -0.955, -0.885, F + 0.016, 2.095, GH_FRAME, b=0.003)
    bx(a, x0, x1, -0.175, -0.105, F + 0.016, 2.095, GH_FRAME, b=0.003)
    for z0, z1 in ((F + 0.016, 0.27), (1.02, 1.10), (2.015, 2.095)):
        bx(a, x0, x1, -0.885, -0.175, z0, z1, GH_FRAME, b=0.003)
    bx(a, x0 + 0.010, x1 - 0.010, -0.885, -0.175, 0.27, 1.02, GH_PANEL, b=0.002)
    a.span(x0 + 0.014, x1 - 0.014, -0.885, -0.175, 1.10, 2.015, "GlassDark", bevel=0)
    a.handle((x1, -0.14, 1.12), 0.24, "Steel", axis="z", out=0.045, r=0.008, normal="+x")
    bx(a, x1 - 0.004, x1 + 0.007, -0.165, -0.115, 0.95, 1.00, "Steel", b=0.002)                                           # 锁面
    for z in (0.35, 1.10, 1.85):
        a.cyl((B - 0.002, -0.957, z - 0.045), (B - 0.002, -0.957, z + 0.045), 0.011, "Steel", seg=8)              # 合页
    # 门牌(空白)和壁灯
    bx(a, B, B + 0.012, -0.80, -0.26, 2.30, 2.50, GH_ACCENT, b=0.003)
    bx(a, B + 0.008, B + 0.018, -0.78, -0.28, 2.32, 2.48, "PlasticWhite", b=0.002)
    bx(a, B, B + 0.022, 0.37, 0.53, 2.28, 2.47, "MetalBlack", b=0.004)
    bx(a, B + 0.022, B + 0.078, 0.39, 0.51, 2.295, 2.445, "LightPanel", b=0.018, seg=2)
    bx(a, B, B + 0.105, 0.36, 0.54, 2.468, 2.484, "MetalBlack", b=0.003)
    # 屋顶：挑檐板 + 四周封檐板 + 屋面
    bx(a, -1.21, 1.21, -1.21, 1.21, 2.60, 2.70, GH_PANEL, b=0.004)
    for s in (-1, 1):
        bx(a, s * 1.25, s * 1.205, -1.25, 1.25, 2.63, 2.90, GH_FRAME, b=0.008)
        bx(a, -1.205, 1.205, s * 1.25, s * 1.205, 2.63, 2.90, GH_FRAME, b=0.008)
    a.span(-1.206, 1.206, -1.206, 1.206, 2.70, 2.84, "RoofTile", bevel=0)
    a.cyl((-0.85, 0.85, 2.84), (-0.85, 0.85, 2.875), 0.05, "MetalDark", seg=10)                                   # 屋面落水口
    a.cyl((-1.12, 1.12, 0.02), (-1.12, 1.12, 2.61), 0.028, GH_FRAME, seg=10)                                      # 落水管
    for z in (0.5, 1.6):
        bx(a, -1.155, -1.05, 1.095, 1.145, z, z + 0.03, "MetalBlack", b=0.002)
    with a.at(rot=(0, 0, 180)):                                                                                   # 背面的配电箱
        bx(a, B, B + 0.11, 0.35, 0.67, 0.22, 0.66, "MetalGrey", b=0.006)
        bx(a, B + 0.11, B + 0.116, 0.37, 0.65, 0.24, 0.64, "MetalGrey", b=0.002)
        disc(a, (B + 0.116, 0.62, 0.44), 0.012, 0.008, "SteelDark", axis=(1, 0, 0), seg=8)
        a.cyl((B + 0.05, 0.51, 0.66), (B + 0.05, 0.51, 0.93), 0.014, "Galvanized", seg=8)
    # 室内：顶灯、靠 +Y 窗的小桌、椅子
    bx(a, -0.22, 0.22, -0.22, 0.22, 2.572, 2.61, "LightPanel", b=0.006)
    zt = F + 0.74
    bx(a, -0.55, 0.45, 0.42, 0.985, zt - 0.03, zt, "Oak", b=0.005)                                                # 桌面
    bx(a, -0.55, -0.528, 0.45, 0.975, F, zt - 0.03, "Oak", b=0.002)
    bx(a, 0.428, 0.45, 0.45, 0.975, F, zt - 0.03, "Oak", b=0.002)
    bx(a, -0.528, 0.428, 0.955, 0.975, F + 0.25, zt - 0.03, "Oak", b=0.002)                                       # 挡板
    bx(a, 0.03, 0.428, 0.47, 0.955, F + 0.10, zt - 0.03, "LacGrey", b=0.003)                                      # 抽屉柜
    for z0, z1 in ((F + 0.115, F + 0.39), (F + 0.40, F + 0.695)):
        bx(a, 0.045, 0.413, 0.455, 0.47, z0, z1, "LacGrey", b=0.003)
        bx(a, 0.17, 0.29, 0.445, 0.455, (z0 + z1) / 2 + 0.07, (z0 + z1) / 2 + 0.085, "Steel", b=0.002)
    bx(a, -0.40, -0.22, 0.62, 0.84, zt, zt + 0.045, "PlasticBlack", b=0.008)                                      # 电话
    bx(a, -0.385, -0.345, 0.63, 0.83, zt + 0.045, zt + 0.075, "PlasticBlack", b=0.01)
    bx(a, -0.15, 0.07, 0.52, 0.82, zt, zt + 0.022, "LacNavy", b=0.002)                                            # 登记簿
    a.cyl((0.24, 0.80, zt), (0.24, 0.80, zt + 0.09), 0.036, "Ceramic", seg=12)                                    # 水杯
    cx, cy, sz = -0.08, 0.10, F + 0.45                                                                            # 椅子(朝 +Y)
    bx(a, cx - 0.21, cx + 0.21, cy - 0.21, cy + 0.21, sz, sz + 0.055, "LeatherBlack", b=0.018, seg=2)
    bx(a, cx - 0.20, cx + 0.20, cy - 0.245, cy - 0.205, sz + 0.16, sz + 0.50, "LeatherBlack", b=0.016, seg=2)
    for sx in (-1, 1):
        a.cyl((cx + sx * 0.17, cy - 0.225, F), (cx + sx * 0.17, cy - 0.225, sz + 0.30), 0.013, "Chrome", seg=8)
        a.cyl((cx + sx * 0.17, cy + 0.17, F), (cx + sx * 0.17, cy + 0.17, sz + 0.005), 0.013, "Chrome", seg=8)
    a.hit(-1.15, 1.15, -1.15, 1.15, 0.0, 2.90)


# ------------------------------------------------------------------ 道闸
@prop("SM_Zone_Barrier", "fence", keep_origin=True)
def zone_barrier(a):
    """道闸：立柱箱体 + 红白相间栏杆(放下状态，沿 +Y 伸出约 3.5 米)。原点=箱体底面中心。"""
    a.cut = 0.6
    body = "MetalYellow"
    bx(a, -0.22, 0.22, -0.22, 0.22, 0.0, 0.016, "Galvanized", b=0.004)                                            # 底板
    for sx in (-1, 1):
        for sy in (-1, 1):
            nut(a, (sx * 0.185, sy * 0.185, 0.016), 0.015, 0.014, "SteelDark")
    bx(a, -0.17, 0.17, -0.17, 0.17, 0.016, 1.02, body, b=0.012, seg=2)                                            # 箱体
    bx(a, -0.185, 0.185, -0.185, 0.185, 1.015, 1.06, "MetalBlack", b=0.012, seg=2)                                # 顶盖
    bx(a, -0.178, -0.17, -0.13, 0.13, 0.10, 0.66, body, b=0.003)                                                  # 检修门(背面)
    disc(a, (-0.178, 0.09, 0.40), 0.012, 0.008, "SteelDark", axis=(-1, 0, 0), seg=8)
    for i in range(5):                                                                                            # 侧面百叶
        z = 0.16 + i * 0.035
        a.span(-0.09, 0.09, -0.176, -0.169, z, z + 0.016, "MetalBlack", bevel=0)
    for z in (0.30, 0.42):                                                                                        # 正面黑色警示带
        a.span(0.16, 0.176, -0.176, 0.176, z, z + 0.06, "MetalBlack", bevel=0)
    a.cyl((0, 0, 1.06), (0, 0, 1.085), 0.045, "MetalBlack", seg=14)                                               # 顶上的警示灯
    a.cyl((0, 0, 1.085), (0, 0, 1.15), 0.038, "LedRed", seg=14, bevel=0.012)
    zc, xc = 0.86, 0.255                                                                                          # 栏杆轴心高、栏杆中心的 x
    a.cyl((0.17, 0, zc), (0.215, 0, zc), 0.085, "MetalBlack", seg=18, bevel=0.006)                                # 转轴盘
    bx(a, 0.212, 0.298, -0.30, 0.16, zc - 0.068, zc + 0.068, "MetalBlack", b=0.008)                               # 栏杆夹座
    for y in (-0.22, 0.08):
        nut(a, (0.298, y, zc), 0.013, 0.010, "Steel", axis=(1, 0, 0))
    arm = [(0.021, -0.050), (0.021, 0.050), (0.013, 0.058), (-0.013, 0.058), (-0.021, 0.050), (-0.021, -0.050), (-0.013, -0.058), (0.013, -0.058)]
    y0, y1, n = -0.35, 3.25, 8
    with a.at((xc, 0, zc), rot=(0, 0, 90)):                                                                       # 局部 x 沿栏杆(世界 +Y)
        w = (y1 - y0) / n
        for i in range(n):
            strip(a, arm, y0 + i * w, y0 + (i + 1) * w, "MetalRed" if i % 2 == 0 else "MetalWhite", nx=1, closed=True,
                  caps=("-" if i == 0 else "") + ("+" if i == n - 1 else ""), tile=w)
        bx(a, y1 - 0.01, y1 + 0.035, -0.026, 0.026, -0.064, 0.064, "Rubber", b=0.008)                             # 端头胶套
    a.hit(-0.185, 0.185, -0.185, 0.185, 0.0, 1.06)
