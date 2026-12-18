# 植物：行道树/观赏树 6 种、农场作物 6 种、牧场草 4 种(/Game/Asset/Vegetation)。
# 游戏里用实例化网格成片种，三角形预算很紧；全部开 Nanite，叶片都是几何体(不用透明贴图)。
# 原点在树根/草根的地面中心(z=0)，材质按"顶点高度÷树高"加风摆。根部往地下多埋一小截(ROOT)，坡地上不露缝。
# 每件是单棵/单丛，四周看都饱满(实例会随机旋转)。树只给树干一个胶囊碰撞，草和作物不挡人。
# 省面的办法：叶片是 2 个三角形的折叶(正反各一层)，树冠每个叶团里垫一个低面数的深色内芯挡住叶缝，
# 枝干主干 8~10 边、细枝 4~5 边、末端收成尖。
import math

import bmesh
import bpy
import numpy as np
from mathutils import Vector, noise

from props import prop

UP = Vector((0, 0, 1))
TAU = 2 * math.pi
GOLD = 2.39996          # 黄金角
BACK = True             # 叶片背面另出一层(主材质是单面的)。主材质改成双面后可以关掉，三角形减半
ROOT_TREE = -0.15       # 树干埋进地下的深度
ROOT = -0.02            # 草/作物根部埋进地下的深度


# ------------------------------------------------------------------ 几何公用件
def norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)


def catmull(P, steps=3):
    """过点的光滑曲线。"""
    P = [Vector(p) for p in P]
    Q = [P[0] * 2 - P[1]] + P + [P[-1] * 2 - P[-2]]
    out = []
    for i in range(1, len(Q) - 2):
        a, b, c, d = Q[i - 1:i + 3]
        for k in range(steps):
            t = k / steps
            out.append(0.5 * ((2 * b) + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3))
    return out + [P[-1]]


def bulk(a, V, F, uvs, mat, smooth=180.0):
    """V顶点(n,3)，F三角形(m,3)，uvs(m,3,2)，一次并进去。"""
    me = bpy.data.meshes.new("bulk")
    me.from_pydata(np.asarray(V, float).tolist(), [], np.asarray(F, int).tolist())
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", np.asarray(uvs, np.float32).reshape(-1))
    bm = bmesh.new()
    bm.from_mesh(me)
    bpy.data.meshes.remove(me)
    a.merge(bm, mat, smooth)


class Soup:
    """攒三角形，最后一次成网(同一种材质的枝干、果子)。"""

    def __init__(self):
        self.V, self.F, self.U, self.n = [], [], [], 0

    def add(self, V, F, U):
        self.V += [tuple(v) for v in V]
        self.F += [tuple(i + self.n for i in f) for f in F]
        self.U += U
        self.n += len(V)

    def flush(self, a, mat, smooth=180.0):
        if self.F:
            bulk(a, self.V, self.F, self.U, mat, smooth)


def tube(S, R, pts, r0, r1, seg=6, steps=2, flare=0.0, rough=0.0, tip=True):
    """渐细的圆管(树干/枝条/茎)：根部不封口(埋在地里或母枝里)，末端收成尖。返回(中心点, 切向, 半径)。"""
    P = catmull(pts, steps)
    n = len(P)
    side, T, rad, Ls, V, F, U = None, [], [], [], [], [], []
    ou, ov = R.uniform(0, 7), R.uniform(0, 7)
    circ = TAU * max(r0, r1)
    L = 0.0
    for i in range(n):
        t = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
        side = (side - t * side.dot(t)).normalized() if side else t.orthogonal().normalized()
        w = t.cross(side)
        u = i / (n - 1)
        r = (r0 + (r1 - r0) * u) * (1 + flare * max(0, 1 - u * 5) ** 2)
        if i:
            L += (P[i] - P[i - 1]).length
        Ls.append(L)
        T.append(t)
        rad.append(r)
        for k in range(seg):
            q = TAU * k / seg
            d = side * math.cos(q) + w * math.sin(q)
            V.append(P[i] + d * r * (1 + rough * noise.noise(P[i] * 6 + d * 2.0)))
    for i in range(n - 1):
        for k in range(seg):
            k2 = (k + 1) % seg
            q = (i * seg + k, i * seg + k2, (i + 1) * seg + k2, (i + 1) * seg + k)
            c = ((Ls[i] + ou, k / seg * circ + ov), (Ls[i] + ou, (k + 1) / seg * circ + ov), (Ls[i + 1] + ou, (k + 1) / seg * circ + ov), (Ls[i + 1] + ou, k / seg * circ + ov))
            F += [(q[0], q[1], q[2]), (q[0], q[2], q[3])]
            U += [(c[0], c[1], c[2]), (c[0], c[2], c[3])]
    if tip:
        V.append(P[-1] + T[-1] * rad[-1] * 1.5)
        b = (n - 1) * seg
        for k in range(seg):
            F.append((b + k, b + (k + 1) % seg, n * seg))
            U.append(((L + ou, k / seg * circ + ov), (L + ou, (k + 1) / seg * circ + ov), (L + rad[-1] + ou, (k + .5) / seg * circ + ov)))
    S.add(V, F, U)
    return P, T, rad


def spindle(S, p0, p1, r, seg=4, at=(0.4,)):
    """两头尖的纺锤(麦穗、玉米棒、花苞)：at=中间各圈在长度上的位置。"""
    p0, p1 = Vector(p0), Vector(p1)
    t = (p1 - p0).normalized()
    x = t.orthogonal().normalized()
    y = t.cross(x)
    V = [p0]
    for i, f in enumerate(at):
        k = r * (1.0 if len(at) == 1 else (1.0 if i < len(at) - 1 else 0.8))
        V += [p0.lerp(p1, f) + (x * math.cos(TAU * j / seg) + y * math.sin(TAU * j / seg)) * k for j in range(seg)]
    V.append(p1)
    F, U = [], []
    top = len(V) - 1
    for j in range(seg):
        j2 = (j + 1) % seg
        F.append((0, 1 + j2, 1 + j))
        for i in range(len(at) - 1):
            b = 1 + i * seg
            F += [(b + j, b + j2, b + seg + j2), (b + j, b + seg + j2, b + seg + j)]
        b = 1 + (len(at) - 1) * seg
        F.append((b + j, b + j2, top))
    L = (p1 - p0).length
    for f in F:
        U.append(tuple(((V[i] - p0).dot(t) / max(L, 1e-6) * 0.25, 0.04 + 0.17 * ((i * 7) % seg) / seg) for i in f))
    S.add(V, F, U)


def orb(S, c, r, seg=6, rings=3, squash=1.0):
    """低面数的球(果子、菜心)。"""
    c = Vector(c)
    V = [c + Vector((0, 0, -r * squash))]
    for i in range(1, rings):
        z, q = -math.cos(math.pi * i / rings), math.sin(math.pi * i / rings)
        V += [c + Vector((r * q * math.cos(TAU * (j + 0.5 * i) / seg), r * q * math.sin(TAU * (j + 0.5 * i) / seg), r * z * squash)) for j in range(seg)]
    V.append(c + Vector((0, 0, r * squash)))
    F = []
    top = len(V) - 1
    for j in range(seg):
        j2 = (j + 1) % seg
        F.append((0, 1 + j2, 1 + j))
        for i in range(rings - 2):
            b = 1 + i * seg
            F += [(b + j, b + j2, b + seg + j2), (b + j, b + seg + j2, b + seg + j)]
        b = 1 + (rings - 2) * seg
        F.append((b + j, b + j2, top))
    U = [tuple(((V[i].x - c.x) * 0.5 + 0.1, (V[i].y - c.y + V[i].z - c.z) * 0.5 + 0.1) for i in f) for f in F]
    S.add(V, F, U)


def blob(a, c, r, mat="LeafDark", sub=1, amp=0.18, freq=2.5, flat=None):
    """带起伏的球：叶团内芯，挡住叶缝，从树下往上看不透光。r=(rx,ry,rz)，flat=底面不低于这个高度。"""
    bm = bmesh.new()
    bmesh.ops.create_icosphere(bm, subdivisions=sub, radius=1.0)
    s = Vector((a.rnd.uniform(0, 50), a.rnd.uniform(0, 50), 0))
    for v in bm.verts:
        k = 1 + amp * noise.noise(v.co * freq + s)
        v.co = Vector((c[0] + v.co.x * r[0] * k, c[1] + v.co.y * r[1] * k, c[2] + v.co.z * r[2] * k))
        if flat is not None:
            v.co.z = max(v.co.z, flat)
    bm.normal_update()
    a.box_uv(bm, "z")
    a.merge(bm, mat, 180.0)


# ------------------------------------------------------------------ 叶片(纯numpy，一种材质一次成网)
def shape(pts, tris):
    """叶片外形：pts=[(沿长度0~1, 横向-1~1)]，tris=三角形。统一成正面朝叶面法线。"""
    out = []
    for i, j, k in tris:
        (t0, s0), (t1, s1), (t2, s2) = pts[i], pts[j], pts[k]
        out.append((i, j, k) if (t1 - t0) * (s2 - s0) - (s1 - s0) * (t2 - t0) < 0 else (i, k, j))
    return pts, out


def ribbon(rows):
    """带中脉的宽叶(玉米叶、菜叶)：rows=[(位置, 半宽比)]，根点 + 每排(左,中,右) + 叶尖。"""
    pts = [(0.0, 0.0)]
    for t, w in rows:
        pts += [(t, w), (t, 0.0), (t, -w)]
    pts.append((1.0, 0.0))
    tris = [(0, 1, 2), (0, 2, 3)]
    for i in range(len(rows) - 1):
        b = 1 + 3 * i
        tris += [(b, b + 3, b + 4), (b, b + 4, b + 1), (b + 1, b + 4, b + 5), (b + 1, b + 5, b + 2)]
    b = 1 + 3 * (len(rows) - 1)
    tris += [(b, len(pts) - 1, b + 1), (b + 1, len(pts) - 1, b + 2)]
    return shape(pts, tris)


KITE = shape([(0, 0), (0.42, 1), (0.42, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                 # 普通阔叶：2个三角形，沿中脉折
BROAD = shape([(0, 0), (0.55, 1), (0.55, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                # 花瓣/圆叶
OBOVATE = shape([(0, 0), (0.68, 1), (0.68, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])              # 倒卵形(苜蓿小叶)
FAN = shape([(0, 0), (1, 1), (1, -1), (0.70, 0)], [(0, 1, 3), (0, 3, 2)])                     # 银杏：扇形、顶上一个缺口
SLIVER = shape([(0, 0), (0.28, 1), (0.28, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])               # 棕榈小叶
NEEDLE = shape([(0, 1), (0, -1), (1, 0)], [(0, 1, 2)])                                         # 松针束/麦芒：1个三角形


def cards(a, items, mat, shp=KITE, fold=0.25, droop=0.2, roll=0.4):
    """items=[(根点, 方向, 长, 宽[, 叶面朝向[, 下垂]])]。每片按shp出形，中脉两侧翘起fold，向叶背弯droop(负=往上卷)。"""
    if not items:
        return
    rs = np.random.RandomState(a.rnd.randrange(1 << 30))
    n = len(items)
    p = np.array([tuple(i[0]) for i in items], float)
    d = norm(np.array([tuple(i[1]) for i in items], float))
    L = np.array([i[2] for i in items], float)[:, None]
    W = np.array([i[3] for i in items], float)[:, None] / 2
    up = np.array([tuple(i[4]) if len(i) > 4 and i[4] is not None else (0.0, 0.0, 1.0) for i in items], float)
    D = np.array([i[5] if len(i) > 5 else droop for i in items], float)[:, None]
    up = up + rs.uniform(-roll, roll, up.shape)
    s = norm(np.cross(d, up) + 1e-6)
    u = np.cross(s, d)
    pts, tris = shp
    k = len(pts)
    front = np.stack([p + d * L * t - u * L * D * t * t + s * W * x + u * W * abs(x) * fold for t, x in pts], 1)
    layers = [front, front - u[:, None, :] * 0.0006] if BACK else [front]
    V = np.concatenate(layers, 1).reshape(-1, 3)
    faces, uv = [], []
    for back in range(len(layers)):
        for q in tris:
            q = q[::-1] if back else q
            faces.append([i + back * k for i in q])
            uv.append([(pts[i][0] * 0.25, 0.125 + pts[i][1] * 0.115) for i in q])
    F = (np.array(faces)[None] + (np.arange(n) * k * len(layers))[:, None, None]).reshape(-1, 3)
    U = np.broadcast_to(np.array(uv)[None], (n, len(faces), 3, 2)).reshape(-1, 3, 2)
    bulk(a, V, F, U, mat)


def blade_path(root, d, L, droop, seg):
    """草叶中线(和blades同一条公式)：返回seg+1个点。"""
    c, d = Vector(root), Vector(d).normalized()
    out = []
    for i in range(seg + 1):
        out.append(c.copy())
        c = c + d * L / seg
        d = (d + Vector((0, 0, -1)) * droop * (i / seg + 0.35) / seg * 2).normalized()
    return out


def blades(a, items, mat, seg=3):
    """细长草叶：items=[(根点, 方向, 长, 宽, 下垂)]。seg段的窄三角带，根部收拢、中下部最宽、叶尖收成一点。"""
    if not items:
        return
    rs = np.random.RandomState(a.rnd.randrange(1 << 30))
    n = len(items)
    p = np.array([tuple(i[0]) for i in items], float)
    d = norm(np.array([tuple(i[1]) for i in items], float))
    L, W, D = (np.array([i[k] for i in items], float)[:, None] for k in (2, 3, 4))
    s = norm(np.cross(d, np.array([[0.0, 0.0, 1.0]]) + rs.uniform(-0.45, 0.45, (n, 3))) + 1e-6)
    u0 = np.cross(s, d)
    pts, c = [], p
    for i in range(seg):
        t = i / seg
        w = W / 2 * (1 - t ** 2.2) * (0.6 + 0.6 * min(1, t * 3))
        pts += [c - s * w, c + s * w]
        c = c + d * L / seg
        d = norm(d + np.array([[0, 0, -1.0]]) * D * (t + 0.35) / seg * 2)
    pts.append(c)
    k = len(pts)
    front = np.stack(pts, 1)
    layers = [front, front - u0[:, None, :] * 0.0005] if BACK else [front]
    V = np.concatenate(layers, 1).reshape(-1, 3)
    tri = []
    for i in range(seg - 1):
        b = 2 * i
        tri += [(b, b + 1, b + 3), (b, b + 3, b + 2)]
    tri.append((2 * seg - 2, 2 * seg - 1, 2 * seg))
    uvp = [(t / seg * .25, .06 + .13 * o) for t in range(seg) for o in (0, 1)] + [(.25, .125)]
    faces = [list(t) for t in tri] + ([[i + k for i in t[::-1]] for t in tri] if BACK else [])
    uv = [[uvp[i % k] for i in f] for f in faces]
    F = (np.array(faces)[None] + (np.arange(n) * k * len(layers))[:, None, None]).reshape(-1, 3)
    U = np.broadcast_to(np.array(uv)[None], (n, len(faces), 3, 2)).reshape(-1, 3, 2)
    bulk(a, V, F, U, mat)


def ball(R, out, c, r, n, leaf, w, mats, low=-0.85, depth=0.35, lift=0.0, amp=0.15, freq=2.2, stand=0.6, skip=None, spread=0.75):
    """一团叶加进out[材质]：按斐波那契球面撒在起伏的椭球壳上。low=最低到球面哪里(-1~1)，depth=往里散多深，
    stand=叶子往外立的程度，lift=往上翘(负=下垂)，skip(p)->bool 不要的点。"""
    c = Vector(c)
    r = Vector(r if isinstance(r, (tuple, list)) else (r, r, r))
    seed = Vector((R.uniform(0, 50), R.uniform(0, 50), 0))
    for i in range(n):
        z = 1 - (1 - low) * (i + 0.5) / n
        t = i * GOLD + R.uniform(-0.2, 0.2)
        q = math.sqrt(max(0, 1 - z * z))
        d = Vector((q * math.cos(t), q * math.sin(t), z))
        k = (1 + amp * noise.noise(d * freq + seed)) * (1 - depth * R.random() ** 2)
        l = leaf * R.uniform(0.75, 1.2)
        p = c + Vector((d.x * r.x, d.y * r.y, d.z * r.z)) * k
        nrm = Vector((d.x / r.x, d.y / r.y, d.z / r.z)).normalized()
        p -= nrm * l * 0.6
        if skip and skip(p):
            continue
        tan = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-1, 1)))
        out.setdefault(R.choice(mats), []).append((p, nrm * stand + tan * spread + UP * lift, l, l * w, nrm + UP * 0.5))


def shell(R, c, r, n, low=-0.5, high=1.0, size=(0.7, 0.9), jitter=0.06, phase=0.4):
    """在椭球壳上排n个叶团：返回[(中心, 半径)]，叶团外缘贴着椭球面。"""
    out = []
    for i in range(n):
        z = high - (high - low) * (i + 0.5) / n
        t = i * GOLD + phase
        q = math.sqrt(max(0, 1 - z * z))
        s = R.uniform(*size)
        k = R.uniform(1 - jitter, 1 + jitter * 0.5)
        out.append((Vector(c) + Vector((q * math.cos(t) * (r[0] - s * 0.85), q * math.sin(t) * (r[1] - s * 0.85), z * (r[2] - s * 0.85))) * k, s))
    return out


def canopy(a, C, n, leaf, w, mats, core="LeafDark", shp=KITE, core_k=0.62, sub=1, squash=0.85, low=-0.9, depth=0.35, lift=-0.05, stand=0.6, fold=0.28, droop=0.25, spread=0.75):
    """给每个叶团配内芯和叶片。C=[(中心, 半径)]，n=总叶数(埋在别的叶团内芯里的不做，实际会少一些)。"""
    R = a.rnd
    out = {}
    area = sum(s * s for _, s in C)
    for i, (c, s) in enumerate(C):
        def hidden(p, i=i):
            return any(j != i and (p - o).length < q * core_k for j, (o, q) in enumerate(C))
        ball(R, out, c, (s, s, s * squash), int(n * s * s / area), leaf, w, mats, low=low, depth=depth, lift=lift, amp=0.20, stand=stand, skip=hidden, spread=spread)
        if core:
            blob(a, c, (s * core_k, s * core_k, s * core_k * squash), core, sub, amp=0.22, freq=2.0)
    for m, it in out.items():
        cards(a, it, m, shp, fold=fold, droop=droop)


# ------------------------------------------------------------------ 枝干
class Tree:
    def __init__(self, a, bark="Bark"):
        self.a, self.R, self.bark = a, a.rnd, bark
        self.S = Soup()
        self.nodes = []             # 细枝沿途的点(撒花用)：(点, 切向)

    def limb(self, pts, r0, r1, seg=6, steps=2, flare=0.0, rough=0.0, tip=True, note=False):
        P, T, rad = tube(self.S, self.R, pts, r0, r1, seg, steps, flare, rough, tip)
        if note:
            self.nodes += list(zip(P[1:], T[1:]))
        return P, T, rad

    def route(self, forks, C, K, r=(0.085, 0.040, 0.020), seg=(7, 5, 4), reach=(0.55, 0.60), group=2, phase=0.3, bow=0.10):
        """从分叉点forks往叶团C=[(中心,半径)]布枝：按方位分K股，每股 主枝 -> 二级枝(group个叶团一组) -> 通到每团的小枝。
        主枝先往外斜出再向上弯，低处的叶团先分出去，最后一组接在主枝末端。"""
        R = self.R
        sect = {}
        for c, s in C:
            sect.setdefault(int(((math.atan2(c.y, c.x) - phase) % TAU) / (TAU / K)), []).append((c, s))
        for k, S in sorted(sect.items()):
            f = Vector(forks[k % len(forks)])
            G = sum((c for c, _ in S), Vector()) / len(S)
            E = f + (G - f) * reach[0]
            out = Vector((G.x - f.x, G.y - f.y, 0))
            out = out.normalized() if out.length > 1e-3 else Vector((math.cos(k), math.sin(k), 0))
            L = (E - f).length
            mid = f.lerp(E, 0.45) + out * L * bow - UP * L * bow * 0.6 + Vector((R.uniform(-1, 1), R.uniform(-1, 1), 0)) * L * 0.04
            P, T, rad = self.limb([f, mid, E], r[0], r[0] * 0.5, seg[0], 3, rough=0.10)
            S.sort(key=lambda x: x[0].z)
            groups = [S[i:i + group] for i in range(0, len(S), group)]
            for j, g in enumerate(groups):
                i = min(len(P) - 1, round((0.45 + 0.55 * (j + 1) / len(groups)) * (len(P) - 1)))
                p0 = P[i]
                g0 = sum((c for c, _ in g), Vector()) / len(g)
                e = p0 + (g0 - p0) * (reach[1] if len(g) > 1 else 0.5)
                L2 = (e - p0).length
                m2 = p0.lerp(e, 0.5) + (T[i] * 0.14 - UP * 0.05) * L2
                r2 = min(r[1], rad[i] * 0.85)
                P2, T2, rad2 = self.limb([p0, m2, e], r2, r2 * 0.55, seg[1], 2, note=True)
                for q, (c, s) in enumerate(g):
                    i2 = len(P2) - 1 if q == len(g) - 1 else len(P2) - 2
                    p1 = P2[i2]
                    end = c + (c - p1).normalized() * s * 0.35
                    m3 = p1.lerp(end, 0.5) + (T2[i2] * 0.15 - UP * 0.04) * (end - p1).length
                    self.limb([p1, m3, end], min(r[2], rad2[i2] * 0.9), r[2] * 0.3, seg[2], 2, note=True)

    def flush(self):
        self.S.flush(self.a, self.bark, 80.0)


# ------------------------------------------------------------------ 树
@prop("SM_Tree_Street", "plant", keep_origin=True, dims=(5.5, 5.5, 8.0))
def tree_street(a):
    """行道树(悬铃木/香樟)：直干到2.5~3米分出四股主枝向外上方伸展，十一团大小不一的叶簇叠成扁伞形树冠，下缘高低不齐。"""
    R = a.rnd
    T = Tree(a)
    T.limb([(0, 0, ROOT_TREE), (0.03, -0.02, 0.9), (-0.03, 0.02, 1.8), (0.01, 0.02, 2.5), (0.03, 0.0, 3.0)], 0.175, 0.110, seg=10, steps=3, flare=0.45, rough=0.10)
    K = 1.09
    # 大叶簇：(方位°, 离树心, 中心高, 水平半径, 接在哪根枝上)。前四团各在一股主枝的顶上；-1=接在中央往上的领导枝上
    big = [(20, 1.50, 5.65, 1.20, -2), (112, 1.62, 5.30, 1.02, -2), (203, 1.42, 5.85, 1.24, -2), (291, 1.66, 5.45, 1.06, -2),
           (66, 1.05, 6.60, 1.15, 0), (247, 1.05, 6.70, 1.10, 2), (158, 1.95, 5.00, 0.68, 1), (338, 1.88, 5.10, 0.72, 3),
           (0, 0.25, 5.85, 1.05, -1), (150, 0.15, 7.22, 1.10, -1), (72, 1.60, 5.50, 0.86, 0)]
    cen = [Vector((math.cos(math.radians(az)) * r * K, math.sin(math.radians(az)) * r * K, z)) for az, r, z, _, _ in big]
    hubs, scaf = [None] * len(big), []
    for k, zf in enumerate((2.55, 2.86, 2.45, 2.72)):          # 主枝：先斜着往外，再往上弯进叶簇
        f, end = Vector((0, 0, zf)), cen[k] - UP * big[k][3] * 0.25
        out = Vector((cen[k].x, cen[k].y, 0)).normalized()
        side = Vector((-out.y, out.x, 0))
        L = (end - f).length
        pts = [f, f.lerp(end, 0.30) + out * L * 0.10 - UP * L * 0.07 + side * L * R.uniform(-0.06, 0.06), f.lerp(end, 0.68) + out * L * 0.06 - UP * L * 0.02 + side * L * R.uniform(-0.07, 0.07), end]
        scaf.append(T.limb(pts, 0.092, 0.042, 8, 3, rough=0.10))
        hubs[k] = end
    lead = T.limb([(0.03, 0.0, 2.92), (0.14, -0.10, 4.2), cen[8] - UP * 0.2, (0.02, 0.12, 6.45), cen[9]], 0.082, 0.020, 7, 2, rough=0.08)[0]
    hubs[8], hubs[9] = lead[4], lead[-1]
    for i in (4, 5, 6, 7, 10):                                    # 二级枝：从主枝中段分出去，托起偏上和垂在边上的叶簇
        P, Tn, rad = scaf[big[i][4]]
        j = 5 if i < 6 else 6
        end = cen[i] - UP * big[i][3] * 0.2
        T.limb([P[j], P[j].lerp(end, 0.5) + (Tn[j] * 0.16 - UP * 0.05) * (end - P[j]).length, end], min(0.048, rad[j] * 0.8), 0.020, 5, 2)
        hubs[i] = end
    C = []
    for i, (az, r, z, Rh, _) in enumerate(big):                 # 每簇里再分几小团：中间一团大的，周围几团小的，顶上鼓、底下平
        Rh, c = Rh * K, cen[i]
        rz = Rh * 0.66
        sub = [(c + Vector((R.uniform(-0.1, 0.1), R.uniform(-0.1, 0.1), 0)) * Rh, Rh * 0.60)]
        m = round(1.5 + 2.6 * (Rh / 1.14) ** 2)
        o = R.uniform(0, TAU)
        for j in range(m):
            t = o + j * GOLD
            zz = 0.75 - 1.05 * (j + 0.5) / m
            q = math.sqrt(1 - zz * zz)
            s = Rh * R.uniform(0.42, 0.56)
            sub.append((c + Vector((q * math.cos(t) * (Rh - s * 0.9), q * math.sin(t) * (Rh - s * 0.9), zz * (rz - s * 0.6))), s))
        for p, s in sub[1:]:
            tip = p + (p - hubs[i]).normalized() * s * 0.3
            T.limb([hubs[i], hubs[i].lerp(tip, 0.5) - UP * 0.05 * (tip - hubs[i]).length, tip], 0.014, 0.005, 4, 1)     # 比来枝的末端细一圈：往回长的小枝根部藏在来枝里面，不和它叠层
        C += sub
    T.flush()
    canopy(a, C, 4900, 0.32, 0.74, ("Leaf", "Leaf", "LeafLight", "LeafDark"), core="LeafDark", lift=-0.12)
    a.hit_capsule((0, 0, 0.20), (0, 0, 2.6), 0.20)


@prop("SM_Tree_Cherry", "plant", keep_origin=True, dims=(4.5, 4.5, 5.0))
def tree_cherry(a):
    """樱花：1米出头就分成四股，枝条横向展开，满树粉白花团。"""
    R = a.rnd
    T = Tree(a, "PlantBarkDark")
    T.limb([(0, 0, ROOT_TREE), (0.04, 0.02, 0.45), (-0.01, -0.03, 0.95), (0.02, 0.0, 1.45)], 0.135, 0.085, seg=9, steps=3, flare=0.5, rough=0.14)
    C = shell(R, (0, 0, 3.25), (2.08, 2.08, 1.62), 24, low=-0.55, size=(0.52, 0.68), phase=1.1)
    C += [(Vector((0.5 * math.cos(k * 2.1), 0.5 * math.sin(k * 2.1), 2.75 + 0.12 * k)), 0.55) for k in range(3)]
    T.route([(0.02 * math.cos(k * 2.4), 0.02 * math.sin(k * 2.4), 0.95 + 0.13 * k) for k in range(4)], C, 4, r=(0.068, 0.034, 0.017), reach=(0.50, 0.60), bow=0.16)
    T.flush()
    canopy(a, C, 2500, 0.15, 0.86, ("PlantCherryPale", "PlantCherryPale", "PlantCherryPink", "PlantCherryPink", "PlantCherryDeep"), core="PlantCherryDeep", shp=BROAD,
           lift=0.05, stand=0.75, fold=0.18, droop=0.12, depth=0.45)
    it = {}
    for p, t in T.nodes[::2]:                                   # 枝条上零星的花
        for _ in range(2):
            d = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-0.3, 1))).normalized()
            it.setdefault(R.choice(("PlantCherryPale", "PlantCherryPink")), []).append((p + d * 0.03, d, R.uniform(0.09, 0.13), 0.10, None))
    for m, i in it.items():
        cards(a, i, m, BROAD, fold=0.18, droop=0.12)
    a.hit_capsule((0, 0, 0.15), (0, 0, 1.3), 0.15)


@prop("SM_Tree_Ginkgo", "plant", keep_origin=True, dims=(3.5, 3.5, 7.0))
def tree_ginkgo(a):
    """银杏：一根主干直通到顶，侧枝斜向上，树形瘦高，满树金黄扇形叶。"""
    R = a.rnd
    T = Tree(a)
    P, _, rad = T.limb([(0, 0, ROOT_TREE), (0.02, 0.02, 1.2), (-0.03, 0.0, 2.6), (0.02, -0.02, 4.0), (0.0, 0.02, 5.4), (0.0, 0.0, 6.5)], 0.150, 0.022, seg=9, steps=3, flare=0.45, rough=0.10)
    C = []
    n = 25
    for i in range(n):
        u = (i + 0.5) / n
        h = 2.0 + 4.55 * u
        rho = 1.62 * math.sin(math.pi * (0.20 + 0.78 * u ** 1.15)) ** 0.75           # 冠形：下部三分之一处最宽，往上收尖
        s = R.uniform(0.46, 0.60) * (1 - 0.25 * u)
        t = i * GOLD + 0.7
        q = max(rho - s * 0.8, 0.12)
        c = Vector((q * math.cos(t), q * math.sin(t), h))
        C.append((c, s))
        z0 = max(1.75, h - q * 0.75 - 0.15)                                           # 侧枝从主干上低一些的地方斜向上长
        k = min(len(P) - 1, max(0, round((z0 - ROOT_TREE) / (6.5 - ROOT_TREE) * (len(P) - 1))))
        p0 = P[k]
        end = c + (c - p0).normalized() * s * 0.3
        T.limb([p0, p0.lerp(end, 0.5) + Vector((math.cos(t), math.sin(t), -0.5)) * 0.10 * (end - p0).length, end], min(0.034, rad[k] * 0.7), 0.007, 5, 2)
    C.append((Vector((0, 0, 6.52)), 0.42))
    T.flush()
    canopy(a, C, 2600, 0.20, 1.05, ("PlantGinkgo", "PlantGinkgo", "PlantGinkgoLight"), core="PlantGinkgoDeep", shp=FAN, lift=-0.10, stand=0.55, fold=0.12, droop=0.20)
    a.hit_capsule((0, 0, 0.17), (0, 0, 2.2), 0.17)


@prop("SM_Tree_Palm", "plant", keep_origin=True, dims=(4.0, 4.0, 7.0))
def tree_palm(a):
    """棕榈：一圈圈叶痕的直干，顶上放射状的羽状大叶，最下面几片枯黄下垂。"""
    R = a.rnd
    H0 = 5.25
    prof = [(0.25, ROOT_TREE), (0.235, 0.0), (0.195, 0.22), (0.172, 0.46)]
    z, nr = 0.60, 25
    for j in range(nr):                                         # 每道叶痕：上沿凸出，往上慢慢收
        r = 0.168 - 0.040 * j / nr
        prof += [(r * 1.07, z), (r * 0.95, z + 0.045)]
        z += (H0 - 0.65) / nr
    prof += [(0.128, H0)]
    a.lathe(prof, "Bark", seg=8, smooth=50.0, rings=False)
    a.lathe([(0.125, H0 - 0.05), (0.165, H0 + 0.08), (0.185, H0 + 0.26), (0.150, H0 + 0.45), (0.06, H0 + 0.60), (0.0, H0 + 0.64)], "WickerDark", seg=8, smooth=80.0, rings=False)   # 叶鞘纤维
    top = Vector((0, 0, H0 + 0.42))
    S, it = Soup(), {}
    nf = 23
    for i in range(nf):
        u = (i + 0.5) / nf                                      # 0=最嫩最直立，1=最老最下垂
        az = i * GOLD
        el = math.radians(80 - 112 * u ** 1.1 + R.uniform(-5, 5))
        dead = i >= nf - 3
        Lf = (1.35 + 1.0 * min(1, u * 2.2)) * R.uniform(0.93, 1.05) * (0.85 if dead else 1)
        out = Vector((math.cos(az), math.sin(az), 0))
        tang = Vector((-math.sin(az), math.cos(az), 0))
        d = out * math.cos(el) + UP * math.sin(el)
        m = 6
        pts = [top + out * 0.10 - UP * 0.25 * u]
        for k in range(m):
            pts.append(pts[-1] + d * Lf / m)
            d = (d - UP * (0.06 + 0.20 * u + (0.25 if dead else 0)) * (0.5 + k / m)).normalized()
        mat = "LeafDry" if dead else ("LeafDark" if i % 3 == 0 else "Leaf")
        P, Tn, _ = tube(S, R, pts, 0.022, 0.004, 3, 1)
        nl = 15 if dead else 29
        for j in range(nl):                                     # 小叶：叶轴两侧成V形排开，中段最长
            t = 0.10 + 0.90 * (j + 0.5) / nl
            x = t * (len(P) - 1)
            k = min(len(P) - 2, int(x))
            p = P[k].lerp(P[k + 1], x - k)
            tn = (P[k + 1] - P[k]).normalized()
            nrm = tn.cross(tang).normalized()                    # 叶面朝上(直立的嫩叶朝树心)
            ll = Lf * 0.30 * math.sin(math.pi * (0.12 + 0.86 * t) ** 0.8) ** 0.7 * R.uniform(0.85, 1.1)
            for sgn in (-1, 1):
                dl = tang * sgn * 0.85 + tn * 0.55 + nrm * 0.28
                it.setdefault(mat, []).append((p, dl, ll, 0.058, nrm, 0.75 if dead else 0.45))
    S.flush(a, "Leaf", 80.0)
    for m, i in it.items():
        cards(a, i, m, SLIVER, fold=0.35, roll=0.12)
    a.hit_capsule((0, 0, 0.19), (0, 0, H0), 0.19)


@prop("SM_Tree_Pine", "plant", keep_origin=True, dims=(3.0, 3.0, 4.0))
def tree_pine(a):
    """景观小松(造型松)：弯曲的主干，几层横向伸出的针叶云片。"""
    R = a.rnd
    T = Tree(a, "PlantBarkDark")
    P, Tn, rad = T.limb([(0, 0, ROOT_TREE), (0.20, 0.05, 0.60), (0.14, -0.13, 1.30), (-0.26, -0.04, 2.00), (-0.14, 0.12, 2.70), (0.05, 0.05, 3.30)], 0.130, 0.040, seg=9, steps=3, flare=0.55, rough=0.22)
    pads = []
    for t, az, reach, rr in ((0.40, 15, 1.02, 0.50), (0.52, 205, 0.86, 0.50), (0.63, 100, 0.90, 0.47), (0.74, 300, 0.84, 0.44), (0.85, 175, 0.62, 0.40)):
        k = round(t * (len(P) - 1))
        p0 = P[k]
        out = Vector((math.cos(math.radians(az)), math.sin(math.radians(az)), 0))
        end = p0 + out * reach + UP * 0.10
        Q, Tq, rq = T.limb([p0, p0 + out * reach * 0.45 - UP * 0.06, end - out * 0.1 - UP * 0.03, end], min(0.045, rad[k] * 0.7), 0.012, 5, 2)
        c = end - out * rr * 0.30 + UP * 0.10
        pads.append((c, rr, out))
        for j in (-1, 0, 1):                                    # 云片底下托着的小枝
            side = Vector((-out.y, out.x, 0)) * j
            T.limb([Q[len(Q) // 2], c + (side * 0.45 - out * 0.1) * rr - UP * 0.03, c + (side * 0.8 + out * (0.55 - 0.3 * abs(j))) * rr + UP * 0.02], 0.014, 0.004, 4, 1)
    pads.append((P[-1] + UP * 0.22, 0.56, Vector((1, 0, 0))))
    T.flush()
    it = {}
    for c, rr, out in pads:
        th = 0.20 * rr / 0.5
        blob(a, c, (rr * 0.90, rr * 0.90, th), "PlantPine", 2, amp=0.22, freq=2.4, flat=c.z - th * 0.45)
        n = int(520 * rr * rr)
        for i in range(n):                                      # 针叶束：云片上面和边上一撮撮往外张开
            rho = math.sqrt((i + 0.5) / n)
            t = i * GOLD
            e = Vector((math.cos(t), math.sin(t), 0))
            p = c + e * rr * 0.86 * rho + UP * th * (0.75 * math.sqrt(max(0, 1 - rho * rho)) - 0.15 * rho ** 3)
            ax = (UP * (1.0 - 0.35 * rho) + e * (0.25 + 1.0 * rho ** 2) + Vector((R.uniform(-1, 1), R.uniform(-1, 1), 0)) * 0.25).normalized()
            x = ax.orthogonal().normalized()
            y = ax.cross(x)
            o = R.uniform(0, TAU)
            m = "PlantPineLight" if R.random() < 0.30 + 0.25 * rho else "PlantPine"
            for j in range(6):
                q = o + TAU * j / 6
                dn = ax * R.uniform(0.75, 1.1) + (x * math.cos(q) + y * math.sin(q)) * 0.80
                it.setdefault(m, []).append((p, dn, R.uniform(0.13, 0.19), 0.026, ax))
    for m, i in it.items():
        cards(a, i, m, NEEDLE, fold=0.0, droop=0.0, roll=0.6)
    a.hit_capsule((0.05, 0, 0.16), (0.14, -0.05, 1.3), 0.16)


@prop("SM_Tree_Round", "plant", keep_origin=True, dims=(3.0, 3.0, 4.5))
def tree_round(a):
    """圆冠景观树：修剪成球的常绿树，直干。"""
    R = a.rnd
    T = Tree(a)
    T.limb([(0, 0, ROOT_TREE), (0.01, 0.01, 0.8), (-0.01, 0.0, 1.6), (0.0, 0.0, 2.5)], 0.105, 0.060, seg=9, steps=3, flare=0.5, rough=0.10)
    c, r = Vector((0, 0, 3.02)), 1.40
    for k in range(5):                                          # 伸进球里的几股枝(从下面看得到分叉)
        t = k * 1.3 + 0.4
        e = c + Vector((math.cos(t) * 0.75, math.sin(t) * 0.75, -0.10 + 0.12 * k)) * r * 0.8
        f = Vector((0, 0, 1.75 + 0.14 * k))
        T.limb([f, f.lerp(e, 0.5) + Vector((math.cos(t), math.sin(t), -0.8)) * 0.14, e], 0.040, 0.012, 5, 2)
    T.flush()
    blob(a, c, (r * 0.905, r * 0.905, r * 0.905), "LeafDark", 3, amp=0.035, freq=3.0)
    out = {}
    ball(R, out, c, r, 2750, 0.165, 0.62, ("Leaf", "Leaf", "LeafDark", "LeafLight"), low=-0.985, depth=0.05, lift=0.05, amp=0.03, freq=3.0, stand=0.42, spread=0.85)
    for m, it in out.items():
        cards(a, it, m, KITE, fold=0.25, droop=0.25)
    a.hit_capsule((0, 0, 0.12), (0, 0, 1.6), 0.12)


# ------------------------------------------------------------------ 作物
def ring_root(R, i, n, r, jitter=0.3):
    """第i株在丛里的位置：(方位, 0~1的离心程度, 根点)。"""
    t = i * GOLD + R.uniform(-jitter, jitter)
    e = math.sqrt((i + 0.5) / n)
    return t, e, Vector((r * e * math.cos(t), r * e * math.sin(t), ROOT))


def polar(t, lean):
    return Vector((math.sin(lean) * math.cos(t), math.sin(lean) * math.sin(t), math.cos(lean)))


@prop("SM_Crop_Wheat", "plant", keep_origin=True, dims=(0.5, 0.5, 0.9))
def crop_wheat(a):
    """一丛成熟的小麦：麦秆、带芒的麦穗、枯黄的叶。"""
    a.no_hit()
    R = a.rnd
    stalk, ear, awn, lv = Soup(), Soup(), [], []
    n = 20
    for i in range(n):
        t, e, root = ring_root(R, i, n, 0.11)
        d = polar(t, 0.03 + 0.19 * e * R.uniform(0.6, 1.2))
        h = R.uniform(0.62, 0.76)
        neck = root + d * h
        tube(stalk, R, [root, neck], 0.0045, 0.0028, 3, 1, tip=False)
        d2 = (d + Vector((math.cos(t), math.sin(t), 0)) * R.uniform(0.0, 0.35)).normalized()      # 麦穗略微低头
        spindle(ear, neck - d * 0.004, neck + d2 * 0.095, 0.0125, 4, (0.35,))
        x = d2.orthogonal().normalized()
        for k in range(3):
            q = TAU * k / 3 + i
            awn.append((neck + d2 * 0.055, d2 + (x * math.cos(q) + d2.cross(x) * math.sin(q)) * 0.22, R.uniform(0.11, 0.14), 0.009, None))
        for k in range(2 if i % 5 == 0 else 1):
            q = t + R.uniform(-1.6, 1.6)
            lv.append((root + d * h * R.uniform(0.18, 0.55), d + Vector((math.cos(q), math.sin(q), 0)) * R.uniform(0.35, 0.7), R.uniform(0.22, 0.34), 0.016, R.uniform(0.7, 1.3)))
    stalk.flush(a, "PlantWheat", 80.0)
    blades(a, lv, "PlantWheat", 3)
    ear.flush(a, "PlantWheatEar", 60.0)
    cards(a, awn, "PlantWheatEar", NEEDLE, fold=0.0, droop=0.10)


@prop("SM_Crop_Corn", "plant", keep_origin=True, dims=(0.6, 0.6, 2.2))
def crop_corn(a):
    """一株玉米：茎、弓起的长叶、顶上的雄穗、两个带须的玉米棒。"""
    a.no_hit()
    R = a.rnd
    S = Soup()
    P, T, _ = tube(S, R, [(0, 0, ROOT), (0.012, 0.0, 0.60), (-0.010, 0.012, 1.20), (0.0, 0.0, 1.84)], 0.021, 0.008, 5, 2)
    lv = []
    n = 13
    for i in range(n):                                          # 叶：螺旋着生，先斜向上再弯下来
        u = i / (n - 1)
        z = 0.22 + 1.50 * u
        t = i * GOLD + 0.3
        el = math.radians(R.uniform(62, 72) - 8 * u)
        L = (0.50 + 0.16 * math.sin(math.pi * u)) * R.uniform(0.9, 1.05)
        out = Vector((math.cos(t), math.sin(t), 0))
        lv.append((Vector((0, 0, z)) + out * 0.012, out * math.cos(el) + UP * math.sin(el), L, 0.095 * (1 - 0.3 * u), None, R.uniform(0.42, 0.60)))
    cards(a, lv, "Leaf", ribbon([(0.10, 0.55), (0.34, 1.0), (0.62, 0.86), (0.85, 0.48)]), fold=0.38, roll=0.15)
    top = Vector((0, 0, 1.82))
    tas = [(top, (0.02, 0.01, 1), 0.34, 0.014, 0.15)]
    for k in range(7):                                          # 雄穗
        q = k * GOLD
        tas.append((top + UP * R.uniform(0.0, 0.10), polar(q, R.uniform(0.55, 0.85)), R.uniform(0.20, 0.27), 0.012, R.uniform(0.3, 0.6)))
    blades(a, tas, "PlantWheat", 2)
    ear, silk = Soup(), []
    for z, q in ((0.92, 1.0), (1.18, 4.0)):                     # 玉米棒：包着苞叶，顶上一撮须
        out = Vector((math.cos(q), math.sin(q), 0))
        p0 = Vector((0, 0, z)) + out * 0.012
        d = (out * 0.42 + UP).normalized()
        spindle(ear, p0, p0 + d * 0.26, 0.034, 6, (0.22, 0.62))
        for k in range(4):
            silk.append((p0 + d * 0.245, d + out * 0.5 + Vector((R.uniform(-1, 1), R.uniform(-1, 1), 0)) * 0.45, R.uniform(0.07, 0.10), 0.012, None, 0.9))
    S.flush(a, "LeafLight", 80.0)
    ear.flush(a, "LeafLight", 80.0)
    cards(a, silk, "LeafDry", NEEDLE, fold=0.0)


@prop("SM_Crop_Cabbage", "plant", keep_origin=True, dims=(0.5, 0.5, 0.35))
def crop_cabbage(a):
    """一棵卷心菜：包紧的菜心，外面三层张开的大叶。"""
    a.no_hit()
    R = a.rnd
    S = Soup()
    orb(S, (0, 0, 0.165), 0.118, 8, 4, 0.92)
    S.flush(a, "PlantCabbage")
    shp = ribbon([(0.22, 0.78), (0.58, 1.0), (0.86, 0.62)])
    for n, el, L, W, droop, r0, z0, mat, o in ((6, 56, 0.235, 0.21, -0.42, 0.070, 0.035, "PlantCabbage", 0.0), (7, 34, 0.235, 0.22, -0.20, 0.060, 0.02, "Lettuce", 0.5), (9, 13, 0.215, 0.20, 0.22, 0.050, 0.012, "PlantCabbageLeaf", 0.2)):
        it = []
        for i in range(n):
            t = TAU * (i + o) / n + R.uniform(-0.15, 0.15)
            e = math.radians(el + R.uniform(-5, 5))
            out = Vector((math.cos(t), math.sin(t), 0))
            it.append((out * r0 + UP * z0, out * math.cos(e) + UP * math.sin(e), L * R.uniform(0.92, 1.08), W, None, droop * R.uniform(0.8, 1.2)))
        cards(a, it, mat, shp, fold=0.34, roll=0.10)


@prop("SM_Crop_Tomato", "plant", keep_origin=True, dims=(0.6, 0.6, 1.6))
def crop_tomato(a):
    """番茄架：三根竹竿扎成的架子，藤蔓顺着竿往上爬，下红上青的果子。"""
    a.no_hit()
    R = a.rnd
    cane, vine, red, green = Soup(), Soup(), Soup(), Soup()
    lv, base = {}, []
    apex = Vector((0, 0, 1.40))
    for k in range(3):
        t = TAU * k / 3 + 0.5
        b = Vector((0.25 * math.cos(t), 0.25 * math.sin(t), ROOT))
        d = (apex - b).normalized()
        tube(cane, R, [b, apex + d * 0.19], 0.012, 0.009, 5, 1)
        base.append((b, d, t))
    for k in range(3):                                          # 半腰一圈横杆
        (b0, d0, _), (b1, d1, _) = base[k], base[(k + 1) % 3]
        p0, p1 = b0 + d0 * 0.62, b1 + d1 * 0.62
        tube(cane, R, [p0 - (p1 - p0) * 0.12, p1 + (p1 - p0) * 0.12], 0.007, 0.006, 4, 1)
    tube(cane, R, [apex - UP * 0.03, apex + UP * 0.025], 0.034, 0.034, 6, 1, tip=False)          # 顶上的绑绳
    for k, (b, d, t) in enumerate(base):                        # 藤：绕着竹竿往上
        out = Vector((math.cos(t), math.sin(t), 0))
        tang = Vector((-out.y, out.x, 0))
        pts = [b - out * 0.07]
        m = 6
        for j in range(1, m + 1):
            q = j * 1.9 + k
            pts.append(b + d * (1.42 * j / m) + (out * math.cos(q) + tang * math.sin(q)) * 0.030)
        P, T, _ = tube(vine, R, pts, 0.010, 0.004, 4, 2)
        for j in range(22):                                     # 叶：从藤上往四周伸
            x = R.uniform(0.08, 1.0) * (len(P) - 1)
            i = min(len(P) - 2, int(x))
            p = P[i].lerp(P[i + 1], x - i)
            q = t + R.uniform(-2.3, 2.3)
            dl = Vector((math.cos(q), math.sin(q), R.uniform(-0.1, 0.6)))
            lv.setdefault(R.choice(("Leaf", "Leaf", "LeafDark")), []).append((p, dl, R.uniform(0.13, 0.20), 0.105, None))
        for j in range(4):                                      # 果：下面两串各两个红的，上面的小、还青
            h = 0.24 + 0.25 * j + R.uniform(-0.04, 0.04)
            i = min(len(P) - 1, round(h / 1.42 * (len(P) - 1)))
            q = t + R.uniform(-1.3, 1.3)
            o = Vector((math.cos(q), math.sin(q), 0))
            for f in range(2 if j < 2 else 1):
                r = R.uniform(0.028, 0.036) * (1 if j < 3 else 0.8)
                orb(red if j < 2 or (j == 2 and k == 0) else green, P[i] + o * (0.045 + 0.02 * f) + Vector((-o.y, o.x, 0)) * (f - 0.5) * 0.065 - UP * (0.02 + 0.03 * f), r, 6, 3, 0.9)
    cane.flush(a, "PlantBamboo", 60.0)
    vine.flush(a, "Leaf", 80.0)
    red.flush(a, "Tomato")
    green.flush(a, "FruitGreen")
    for m, it in lv.items():
        cards(a, it, m, KITE, fold=0.25, droop=0.45)


@prop("SM_Crop_Sunflower", "plant", keep_origin=True, dims=(0.5, 0.5, 1.8))
def crop_sunflower(a):
    """一株向日葵：粗茎、心形大叶、朝+X微微仰起的花盘。"""
    a.no_hit()
    R = a.rnd
    S = Soup()
    tube(S, R, [(0, 0, ROOT), (0.012, 0.0, 0.55), (-0.012, 0.010, 1.10), (0.015, 0.0, 1.50), (0.075, 0.0, 1.635)], 0.019, 0.012, 5, 2, tip=False)
    lv, stem = [], []
    n = 14
    for i in range(n):
        u = i / (n - 1)
        z = 0.20 + 1.22 * u
        t = i * GOLD + 1.0
        el = math.radians(R.uniform(18, 34))
        out = Vector((math.cos(t), math.sin(t), 0))
        d = out * math.cos(el) + UP * math.sin(el)
        p = Vector((0, 0, z)) + d * 0.055
        stem.append((Vector((0, 0, z)), d, 0.07, 0.010, None))
        lv.append((p, out * math.cos(el * 0.5) + UP * math.sin(el * 0.5), (0.20 - 0.05 * u) * R.uniform(0.9, 1.1), 0.165 - 0.04 * u, None, R.uniform(0.35, 0.6)))
    cards(a, lv, "Leaf", ribbon([(0.16, 0.92), (0.46, 0.95), (0.78, 0.52)]), fold=0.22, roll=0.15)
    cards(a, stem, "LeafLight", NEEDLE, fold=0.0, droop=0.0)
    nrm = Vector((math.cos(math.radians(22)), 0, math.sin(math.radians(22))))
    c = Vector((0.092, 0.0, 1.655))
    x = nrm.orthogonal().normalized()
    y = nrm.cross(x)
    rd, k = 0.074, 10
    ring = [c + (x * math.cos(TAU * j / k) + y * math.sin(TAU * j / k)) * rd for j in range(k)]
    disc = Soup()
    disc.add(ring + [c + nrm * 0.020], [(j, (j + 1) % k, k) for j in range(k)], [((0.1, 0.1), (0.13, 0.1), (0.115, 0.13))] * k)
    disc.flush(a, "PlantSunflowerDisc")
    S.add(ring + [c - nrm * 0.040], [((j + 1) % k, j, k) for j in range(k)], [((0.0, 0.0), (0.03, 0.0), (0.015, 0.06))] * k)     # 花盘背面的花托
    S.flush(a, "LeafLight", 80.0)
    pet = []
    for row, (m, L, fwd) in enumerate(((19, 0.088, 0.16), (15, 0.074, 0.34))):
        for j in range(m):
            q = TAU * (j + 0.5 * row) / m
            e = x * math.cos(q) + y * math.sin(q)
            pet.append((c + e * rd * 0.90 + nrm * (0.004 + 0.004 * row), e + nrm * fwd, L * R.uniform(0.9, 1.1), 0.036, nrm))
    cards(a, pet, "FlowerYellow", KITE, fold=0.15, droop=0.10, roll=0.05)


@prop("SM_Crop_Rice", "plant", keep_origin=True, dims=(0.4, 0.4, 0.8))
def crop_rice(a):
    """一丛水稻：青绿的叶，沉甸甸弯下来的稻穗。"""
    a.no_hit()
    R = a.rnd
    lv, grain = [], []
    n = 26
    for i in range(n):
        t, e, root = ring_root(R, i, n, 0.045)
        lv.append((root, polar(t, 0.04 + 0.34 * e * R.uniform(0.7, 1.15)), R.uniform(0.52, 0.80), R.uniform(0.014, 0.019), R.uniform(0.35, 0.8)))
    blades(a, lv, "PlantRice", 4)
    st = []
    for i in range(7):                                          # 稻穗：细茎顶上弯下来，挂着谷粒
        t = i * GOLD + 0.9
        root = Vector((0.03 * math.cos(t), 0.03 * math.sin(t), ROOT))
        d, L, droop = polar(t, R.uniform(0.10, 0.26)), R.uniform(0.80, 0.90), R.uniform(1.0, 1.3)
        st.append((root, d, L, 0.008, droop))
        P = blade_path(root, d, L, droop, 3)
        for j in range(6):
            x = 2.0 + (j + 0.5) / 6
            k = min(2, int(x))
            p = P[k].lerp(P[k + 1], x - k)
            tn = (P[k + 1] - P[k]).normalized()
            grain.append((p, tn * 0.7 + Vector((R.uniform(-1, 1), R.uniform(-1, 1), -0.5)) * 0.6, R.uniform(0.040, 0.052), 0.019, None))
    blades(a, st, "PlantRice", 3)
    cards(a, grain, "PlantRiceEar", KITE, fold=0.3, droop=0.3)


# ------------------------------------------------------------------ 牧场草
def tufts(R, n, centers, h, w, lean=(0.15, 0.75), droop=(0.5, 1.0), r=0.03):
    """几小簇草叶：每簇根部聚拢，往外披散；簇心偏外的整簇也往外倒一点。"""
    out = []
    for i in range(n):
        cx, cy = centers[i % len(centers)]
        t = i * GOLD + R.uniform(-0.4, 0.4)
        e = R.uniform(0.15, 1.0)
        d = polar(t, lean[0] + (lean[1] - lean[0]) * e) + Vector((cx, cy, 0)) * 0.9
        out.append((Vector((cx + r * e * math.cos(t), cy + r * e * math.sin(t), ROOT)), d, R.uniform(*h), R.uniform(*w), R.uniform(*droop)))
    return out


def tuft_centers(R, n, r):
    return [(0.0, 0.0)] + [(r * R.uniform(0.75, 1.0) * math.cos(TAU * k / (n - 1) + 0.6), r * R.uniform(0.75, 1.0) * math.sin(TAU * k / (n - 1) + 0.6)) for k in range(n - 1)]


@prop("SM_Grass_Short", "plant", keep_origin=True, dims=(0.7, 0.7, 0.25))
def grass_short(a):
    """牧场短草丛。"""
    a.no_hit()
    R = a.rnd
    g = tufts(R, 34, tuft_centers(R, 6, 0.20), (0.15, 0.29), (0.020, 0.028), lean=(0.15, 0.85), droop=(0.5, 1.0))
    blades(a, g[::4], "LeafLight", 3)
    blades(a, [x for i, x in enumerate(g) if i % 4], "GrassBlade", 3)


@prop("SM_Grass_Tall", "plant", keep_origin=True, dims=(0.7, 0.7, 0.7))
def grass_tall(a):
    """长草丛：披散的长叶，中间抽出几根草穗。"""
    a.no_hit()
    R = a.rnd
    C = tuft_centers(R, 5, 0.13)
    blades(a, tufts(R, 24, C, (0.40, 0.72), (0.022, 0.030), lean=(0.12, 0.62), droop=(0.6, 1.1)), "GrassBlade", 4)
    st, spike, awn = [], Soup(), []
    for i in range(6):
        cx, cy = C[i % len(C)]
        t = i * GOLD + 0.2
        root = Vector((cx, cy, ROOT))
        d, L = polar(t, R.uniform(0.05, 0.22)), R.uniform(0.52, 0.64)
        st.append((root, d, L, 0.008, 0.12))
        P = blade_path(root, d, L, 0.12, 3)
        tn = (P[-1] - P[-2]).normalized()
        spindle(spike, P[-1] - tn * 0.02, P[-1] + tn * 0.085, 0.011, 3, (0.4,))
        x = tn.orthogonal().normalized()
        for k in range(3):
            q = TAU * k / 3 + i
            awn.append((P[-1] + tn * 0.02, tn + (x * math.cos(q) + tn.cross(x) * math.sin(q)) * 0.45, 0.07, 0.010, None))
    blades(a, st, "LeafDry", 3)
    spike.flush(a, "LeafDry", 60.0)
    cards(a, awn, "LeafDry", NEEDLE, fold=0.0, droop=0.0)


@prop("SM_Grass_Clover", "plant", keep_origin=True, dims=(0.7, 0.7, 0.2))
def grass_clover(a):
    """苜蓿/三叶草丛：一根根细柄顶着三片小叶，几个白花球。"""
    a.no_hit()
    R = a.rnd
    C = tuft_centers(R, 6, 0.19)
    stem, lf, head = [], {}, Soup()
    n = 25
    for i in range(n):
        cx, cy = C[i % len(C)]
        t = i * GOLD + R.uniform(-0.4, 0.4)
        root = Vector((cx, cy, ROOT))
        d = (polar(t, R.uniform(0.25, 0.95)) + Vector((cx, cy, 0)) * 1.2).normalized()
        L = R.uniform(0.09, 0.19)
        top = root + d * L
        top.z = min(top.z, 0.165)
        stem.append((root, top - root, (top - root).length, 0.009, None))
        o = R.uniform(0, TAU)
        m = "LeafLight" if i % 3 == 0 else "Leaf"
        for k in range(3):
            q = o + TAU * k / 3
            lf.setdefault(m, []).append((top, Vector((math.cos(q), math.sin(q), 0.22)), R.uniform(0.058, 0.070), 0.058, UP))
    for i in range(4):                                          # 花球
        cx, cy = C[(i * 2 + 1) % len(C)]
        root = Vector((cx * 0.8, cy * 0.8, ROOT))
        d = polar(i * 1.7, R.uniform(0.05, 0.3))
        top = root + d * R.uniform(0.15, 0.19)
        stem.append((root, d, (top - root).length, 0.009, None))
        spindle(head, top - d * 0.012, top + d * 0.030, 0.019, 4, (0.5,))
    cards(a, stem, "Leaf", NEEDLE, fold=0.0, droop=0.0)
    for m, it in lf.items():
        cards(a, it, m, OBOVATE, fold=0.22, droop=0.10, roll=0.12)
    head.flush(a, "FlowerWhite", 60.0)
    blades(a, tufts(R, 5, C[1:], (0.10, 0.18), (0.016, 0.022), lean=(0.2, 0.7)), "GrassBlade", 3)


@prop("SM_Grass_Flower", "plant", keep_origin=True, dims=(0.7, 0.7, 0.45))
def grass_flower(a):
    """带野花的草丛：白色小雏菊和黄色小花。"""
    a.no_hit()
    R = a.rnd
    C = tuft_centers(R, 5, 0.17)
    blades(a, tufts(R, 20, C, (0.18, 0.36), (0.020, 0.027), lean=(0.15, 0.80), droop=(0.5, 1.0)), "GrassBlade", 3)
    st, pet, eye = [], {}, Soup()
    for i in range(7):
        cx, cy = C[i % len(C)]
        t = i * GOLD + 0.5
        root = Vector((cx + 0.03 * math.cos(t), cy + 0.03 * math.sin(t), ROOT))
        d, L, droop = (polar(t, R.uniform(0.10, 0.40)) + Vector((cx, cy, 0)) * 0.5).normalized(), R.uniform(0.28, 0.44), 0.15
        st.append((root, d, L, 0.008, droop))
        P = blade_path(root, d, L, droop, 2)
        top = P[-1]
        nrm = ((P[-1] - P[-2]).normalized() + UP * 0.8).normalized()
        x = nrm.orthogonal().normalized()
        y = nrm.cross(x)
        m, r = ("FlowerWhite", 0.040) if i % 2 == 0 else ("FlowerYellow", 0.032)
        o = R.uniform(0, TAU)
        for k in range(5):
            q = o + TAU * k / 5
            pet.setdefault(m, []).append((top, x * math.cos(q) + y * math.sin(q) + nrm * 0.25, r, r * 0.72, nrm))
        spindle(eye, top - nrm * 0.004, top + nrm * 0.012, 0.010, 4, (0.3,))
    blades(a, st, "GrassBlade", 2)
    for m, it in pet.items():
        cards(a, it, m, BROAD, fold=0.12, droop=0.10, roll=0.05)
    eye.flush(a, "FlowerYellow", 60.0)
