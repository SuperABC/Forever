# 室外院子摆件：绿化(花坛、绿篱、树池、草坪)、休息(长椅、石桌、花架、凉亭)、景观(喷泉、雕塑、灯、标牌)、生活(自行车架、快递柜、垃圾站、儿童和健身器材)、工业堆放物。
# 坐标约定见flib.py：+X正面，原点底面中心。室外大量常驻，单件三角形尽量5万以内，绿植不超过8万。
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector, noise

import flib
from flib import asset, rounded_rect
from fam_station import bolt, caster, crop, louvers, rim, slope
from fam_roof import coarse
from fam_storage import pallet

UP = Vector((0, 0, 1))
TAU = 2 * math.pi


# ------------------------------------------------------------------ 几何公用件
def loft(a, rings, mat, closed=False, caps=True, smooth=40.0, steps=1):
    """一串等点数的环(逆时针与否都行)连成皮。closed=首尾相接；caps=两头封口。"""
    rows = []
    for A, B in zip(rings, rings[1:]):
        for k in range(steps):
            rows.append([Vector(p).lerp(Vector(q), k / steps) for p, q in zip(A, B)])
    rows.append([Vector(p) for p in rings[-1]])
    if closed:
        rows.append(rows[0])
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    n, m = len(rows[0]), len(rows)
    vs = [[bm.verts.new(p) for p in r] for r in (rows[:-1] if closed else rows)]
    if closed:
        vs.append(vs[0])
    L = [0.0]
    for A, B in zip(rows, rows[1:]):
        L.append(L[-1] + sum((q - p).length for p, q in zip(A, B)) / n)
    W = [0.0]
    for i in range(n):
        W.append(W[-1] + max((r[(i + 1) % n] - r[i]).length for r in rows))
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    for k in range(m - 1):
        for i in range(n):
            j = (i + 1) % n
            q = [(vs[k][i], (L[k], W[i])), (vs[k][j], (L[k], W[i + 1])), (vs[k + 1][j], (L[k + 1], W[i + 1])), (vs[k + 1][i], (L[k + 1], W[i]))]
            f = bm.faces.new([x[0] for x in q])
            for l, x in zip(f.loops, q):
                l[uv].uv = (x[1][0] + ou, x[1][1] + ov)
    if caps and not closed:
        for ring in (vs[0], vs[-1]):
            f = bm.faces.new(ring)
            o = ring[0].co
            e = (ring[1].co - o).normalized()
            g = (ring[len(ring) // 2].co - o)
            g = (g - e * g.dot(e))
            g = g.normalized() if g.length > 1e-6 else e
            for l in f.loops:
                d = l.vert.co - o
                l[uv].uv = (d.dot(e) + ou, d.dot(g) + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if not closed and not caps:                                 # 敞口的皮recalc不一定朝外：看第一圈面是否背离中心
        f = bm.faces[0] if bm.faces.ensure_lookup_table() is None else None
        c = sum((v.co for v in vs[0]), Vector()) / n
        if f.normal.dot(f.calc_center_median() - c) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
    a.merge(bm, mat, smooth)


def catmull(P, steps=5):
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


def limb(a, pts, r0, r1, mat="Bark", seg=8, steps=4, flare=0.0, rough=0.0):
    """渐细的树干/枝条/水柱。flare=根部外张倍数。"""
    P = catmull(pts, steps)
    n = len(P)
    side = None
    rings = []
    for i in range(n):
        t = (P[min(i + 1, n - 1)] - P[max(i - 1, 0)]).normalized()
        side = (side - t * side.dot(t)).normalized() if side else t.orthogonal().normalized()
        w = t.cross(side)
        u = i / (n - 1)
        r = r0 + (r1 - r0) * u
        r *= 1 + flare * max(0, 1 - u * 5) ** 2
        ring = []
        for k in range(seg):
            q = TAU * k / seg
            d = side * math.cos(q) + w * math.sin(q)
            ring.append(P[i] + d * r * (1 + rough * noise.noise(P[i] * 6 + d * 2.0)))
        rings.append(ring)
    loft(a, rings, mat, smooth=80.0)


def sweep_yz(a, path, prof, mat, smooth=30.0):
    """断面沿yz平面里的折线走：prof=[(x, 法向高)]闭合断面。"""
    P = [Vector((0, y, z)) for y, z in path]
    rings = []
    for i, p in enumerate(P):
        t = (P[min(i + 1, len(P) - 1)] - P[max(i - 1, 0)]).normalized()
        n = Vector((0, -t.z, t.y))
        if n.z < 0:
            n = -n
        rings.append([p + Vector((x, 0, 0)) + n * h for x, h in prof])
    loft(a, rings, mat, smooth=smooth)


def ring_pts(r, n, z=0.0, c=(0, 0), a0=0.0):
    return [Vector((c[0] + r * math.cos(a0 + TAU * k / n), c[1] + r * math.sin(a0 + TAU * k / n), z)) for k in range(n)]


def rect_ring(x0, x1, y0, y1, z):
    return [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)]


# ------------------------------------------------------------------ 植物：大量叶片一次成网(纯numpy)
def bulk(a, V, F, uvs, mat):
    """V顶点(n,3)，F等边数的面(m,k)，uvs(m,k,2)。"""
    me = bpy.data.meshes.new("bulk")
    me.from_pydata(V.tolist(), [], F.tolist())
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", uvs.reshape(-1).astype(np.float32))
    bm = bmesh.new()
    bm.from_mesh(me)
    bpy.data.meshes.remove(me)
    a.merge(bm, mat, 180.0)


def norm(v):
    return v / np.maximum(np.linalg.norm(v, axis=1, keepdims=True), 1e-9)


def foliage(a, items, mat, fine=True, fold=0.28, droop=0.22, roll=0.5):
    """items=[(根点, 方向, 长, 宽[, 叶面朝向])]，每片双面，中脉折起。fine=8个三角形，否则4个(细小的叶子用)。"""
    if not items:
        return
    rs = np.random.RandomState(a.rnd.randrange(1 << 30))
    p = np.array([tuple(i[0]) for i in items], float)
    d = norm(np.array([tuple(i[1]) for i in items], float))
    L = np.array([i[2] for i in items], float)[:, None]
    W = np.array([i[3] for i in items], float)[:, None] / 2
    up = np.array([tuple(i[4]) if len(i) > 4 else (0.0, 0.0, 1.0) for i in items], float)
    up = up + rs.uniform(-roll, roll, up.shape)
    s = norm(np.cross(d, up) + 1e-6)
    u = np.cross(s, d)
    if fine:
        prof = ((0, 0.0), (0.30, 1.0), (0.70, 0.74), (1, 0.0))
        tip = p + (d - u * droop) * L
        pts = [p]
        for t, w in prof[1:3]:
            for o in (1, -1):
                pts.append(p + d * L * t - u * L * droop * t * t + s * W * w * o + u * W * w * fold)
        pts.append(tip)                                         # 0根 1右前 2左前 3右后 4左后 5尖
        quads = ((0, 1, 3, 5), (0, 5, 4, 2))
        uvp = [(0, .5)] + [(t, .5 + o * w * .5) for t, w in prof[1:3] for o in (1, -1)] + [(1, .5)]
    else:
        pts = [p] + [p + d * L * 0.42 + s * W * o + u * W * fold for o in (1, -1)] + [p + (d - u * droop) * L]
        quads = ((0, 1, 3), (0, 3, 2))
        uvp = [(0, .5), (.42, 1), (.42, 0), (1, .5)]
    k, n = len(pts), len(items)
    front = np.stack(pts, 1)
    V = np.concatenate([front, front - u[:, None, :] * 0.0006], 1).reshape(-1, 3)
    faces, uv = [], []
    for back in (0, 1):
        for q in quads:
            q = q[::-1] if back else q
            faces.append([i + back * k for i in q])
            uv.append([(uvp[i][0] * 0.25, uvp[i][1] * 0.25) for i in q])
    F = (np.array(faces)[None] + (np.arange(n) * 2 * k)[:, None, None]).reshape(-1, len(quads[0]))
    U = np.broadcast_to(np.array(uv)[None], (n, len(faces), len(quads[0]), 2)).reshape(-1, 2)
    bulk(a, V, F, U, mat)


def grass(a, items, mat, seg=3):
    """细长草叶：items=[(根点, 方向, 长, 宽, 下垂)]，双面。"""
    if not items:
        return
    p = np.array([tuple(i[0]) for i in items], float)
    d = norm(np.array([tuple(i[1]) for i in items], float))
    L, W, D = (np.array([i[k] for i in items], float)[:, None] for k in (2, 3, 4))
    s = norm(np.cross(d, np.array([[0.01, 0.02, 1.0]])) + 1e-6)
    rows, c = [], p
    for i in range(seg + 1):
        t = i / seg
        w = W / 2 * (1 - t ** 2.2) * (0.75 + 0.5 * min(1, t * 3))
        rows.append((c, w, np.cross(s, d)))
        c = c + d * L / seg
        d = norm(d + np.array([[0, 0, -1.0]]) * D * (t + 0.35) / seg * 2)
    pts = []
    for c, w, u in rows[:-1]:
        pts += [c - s * w, c + s * w]
    pts.append(rows[-1][0])
    k, n = len(pts), len(items)
    front = np.stack(pts, 1)
    V = np.concatenate([front, front - rows[0][2][:, None, :] * 0.0005], 1).reshape(-1, 3)
    tri = []
    for i in range(seg - 1):
        b = 2 * i
        tri += [(b, b + 1, b + 3), (b, b + 3, b + 2)]
    tri.append((2 * seg - 2, 2 * seg - 1, 2 * seg))
    uvp = [(t / seg * .25, .06 + .13 * o) for t in range(seg) for o in (0, 1)] + [(.25, .125)]
    faces = [list(t) for t in tri] + [[i + k for i in t[::-1]] for t in tri]
    uv = [[uvp[i % k] for i in f] for f in faces]
    F = (np.array(faces)[None] + (np.arange(n) * 2 * k)[:, None, None]).reshape(-1, 3)
    U = np.broadcast_to(np.array(uv)[None], (n, len(faces), 3, 2)).reshape(-1, 2)
    bulk(a, V, F, U, mat)


def dots(a, items, mat, seg=5, h=0.7):
    """一堆小圆锥(花心、果子)：items=[(位置, 朝向, 半径)]。"""
    V, F, U = [], [], []
    for p, n, r in items:
        n = Vector(n).normalized()
        x = n.orthogonal().normalized()
        y = n.cross(x)
        b = len(V)
        V += [tuple(Vector(p) + (x * math.cos(TAU * k / seg) + y * math.sin(TAU * k / seg)) * r) for k in range(seg)] + [tuple(Vector(p) + n * r * h)]
        for k in range(seg):
            F.append((b + k, b + (k + 1) % seg, b + seg))
            U.append(((0, 0), (0.02, 0), (0.01, 0.02)))
    if V:
        bulk(a, np.array(V), np.array(F), np.array(U), mat)


def blob(a, c, r, mat="LeafDark", sub=2, amp=0.15, freq=2.5, flat=None):
    """带起伏的球(灌木内芯，挡住叶缝)。r=(rx,ry,rz)，flat=底面不低于这个高度。"""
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


class Greens:
    """攒叶子和花，最后按材质一次成网。"""

    def __init__(self, a, fine=True, droop=0.22):
        self.a, self.fine, self.droop = a, fine, droop
        self.leaves, self.petals, self.eyes = {}, {}, {}

    def add(self, mat, *item):
        self.leaves.setdefault(mat, []).append(item)

    def ball(self, c, r, n, leaf, w=0.6, mats=("Leaf",), low=-0.35, depth=0.35, lift=0.35, amp=0.14, freq=2.2, floor=None, skip=None, core=0.0, stand=0.75):
        """一团叶：按斐波那契球面撒在起伏的椭球壳上。low=最低到球面哪里(-1~1)，depth=往里散多深，stand=叶子往外立的程度。skip(p)->bool 不要的点。"""
        R = self.a.rnd
        c = Vector(c)
        r = Vector(r if isinstance(r, (tuple, list)) else (r, r, r))
        seed = Vector((R.uniform(0, 50), R.uniform(0, 50), 0))
        for i in range(n):
            z = 1 - (1 - low) * (i + 0.5) / n
            t = i * 2.39996 + R.uniform(-0.2, 0.2)
            q = math.sqrt(max(0, 1 - z * z))
            d = Vector((q * math.cos(t), q * math.sin(t), z))
            k = (1 + amp * noise.noise(d * freq + seed)) * (1 - depth * R.random() ** 2)
            l = leaf * R.uniform(0.75, 1.2)
            p = c + Vector((d.x * r.x, d.y * r.y, d.z * r.z)) * k
            nrm = Vector((d.x / r.x, d.y / r.y, d.z / r.z)).normalized()
            p -= nrm * l * 0.6
            if skip and skip(p):
                continue
            if floor is not None and p.z < floor + 0.004:
                p.z = floor + R.uniform(0.004, 0.03)
            tan = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-1, 1)))
            di = nrm * stand + tan * 0.75 + UP * lift
            if floor is not None and p.z + di.normalized().z * l < floor:
                di.z = abs(di.z)
            self.add(R.choice(mats), p, di, l, l * w, nrm + UP * 0.5)
        if core:
            blob(self.a, c, (r.x * core, r.y * core, r.z * core), flat=floor)

    def flower(self, mat, p, n, r, eye="FlowerYellow", petals=5):
        R = self.a.rnd
        n = Vector(n).normalized()
        x = n.orthogonal().normalized()
        y = n.cross(x)
        o = R.uniform(0, 6)
        for k in range(petals):
            t = o + TAU * k / petals
            self.petals.setdefault(mat, []).append((Vector(p), x * math.cos(t) + y * math.sin(t) + n * 0.30, r, r * 1.05, n))
        if eye:
            self.eyes.setdefault(eye, []).append((Vector(p) + n * r * 0.06, n, r * 0.24))

    def bloom(self, c, r, n, size, mat, top=0.1, out=1.0, eye="FlowerYellow"):
        """在椭球上半面上撒花。"""
        R = self.a.rnd
        r = Vector(r if isinstance(r, (tuple, list)) else (r, r, r))
        for i in range(n):
            z = 1 - (1 - top) * (i + R.random()) / n
            t = i * 2.39996 + R.uniform(-0.5, 0.5)
            q = math.sqrt(max(0, 1 - z * z))
            d = Vector((q * math.cos(t), q * math.sin(t), z))
            self.flower(mat, Vector(c) + Vector((d.x * r.x, d.y * r.y, d.z * r.z)) * out * R.uniform(0.94, 1.05), d + UP * 0.35, size * R.uniform(0.8, 1.15), eye)

    def flush(self):
        for m, it in self.leaves.items():
            foliage(self.a, it, m, self.fine, droop=self.droop)
        for m, it in self.petals.items():
            foliage(self.a, it, m, False, fold=0.10, droop=0.12, roll=0.05)
        for m, it in self.eyes.items():
            dots(self.a, it, m)


def tuft(a, out, x, y, z, n, h, w=0.008, spread=0.5, droop=0.5, r=0.02):
    """一丛观赏草，加进out列表(grass用)。"""
    R = a.rnd
    for i in range(n):
        t = i * 2.39996 + R.uniform(-0.3, 0.3)
        e = spread * math.sqrt((i + 0.5) / n)
        out.append((Vector((x + r * e * 2 * math.cos(t), y + r * e * 2 * math.sin(t), z)), (math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)), h * R.uniform(0.7, 1.05), w * R.uniform(0.8, 1.2), droop * R.uniform(0.6, 1.4)))


def crown(a, G, trunk, c, r, clumps, n, leaf, w, mats, wood="Bark", size=0.46, low=-0.75, bloom=None, start=0.45, rb=0.020, stand=0.6):
    """树冠：一圈叶团+通到每团的枝。c中心、r椭球半轴；trunk=主干折线；start=从主干多高开始分枝；bloom=(材质, 每团朵数, 半径)。"""
    R = a.rnd
    c, r = Vector(c), Vector(r)
    P = catmull(trunk, 6)
    balls = []
    for i in range(clumps):
        z = 1 - (1 - low) * (i + 0.5) / clumps
        t = i * 2.39996 + 0.4
        q = math.sqrt(max(0, 1 - z * z))
        s = size * R.uniform(0.78, 1.18)
        v = Vector((q * math.cos(t), q * math.sin(t), z))
        balls.append((c + Vector((v.x * r.x, v.y * r.y, v.z * r.z)) * (1 - s * 0.92) * R.uniform(0.90, 1.06), Vector((r.x, r.y, (r.x + r.y + r.z) / 3)) * s))
    balls.append((c, r * 0.5))
    for i, (b, s) in enumerate(balls[:-1]):                     # 枝：从主干弯上去
        k = min(len(P) - 1, int((start + (1 - start) * min(1, max(0, (b.z - c.z) / r.z * 0.5 + 0.45))) * (len(P) - 1)))
        p = P[k]
        mid = p.lerp(b, 0.5) + Vector((0, 0, -0.06 * (b - p).length))
        limb(a, [p, mid, b], rb * (1.15 - 0.5 * k / len(P)), rb * 0.28, wood, seg=6, steps=3)
        for j in range(3):
            d = Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-0.3, 1))).normalized()
            e = b + Vector((d.x * s.x, d.y * s.y, d.z * s.z)) * 0.8
            limb(a, [mid.lerp(b, 0.6), b.lerp(e, 0.4), e], rb * 0.30, rb * 0.12, wood, seg=4, steps=2)
    area = sum(s.x * s.z for _, s in balls)
    for i, (b, s) in enumerate(balls):
        def hidden(p, i=i):                                     # 埋在别的叶团里面的不做
            return any(j != i and sum(((p[k] - o[k]) / q[k]) ** 2 for k in range(3)) < 0.55 for j, (o, q) in enumerate(balls))
        G.ball(b, tuple(s), int(n * s.x * s.z / area), leaf, w, mats, low=-0.85, depth=0.45, lift=-0.05, amp=0.22, skip=hidden, stand=stand)
        if bloom and i < len(balls) - 1:
            for j in range(len(bloom[0])):
                G.bloom(b, tuple(s * 0.98), bloom[1], bloom[2], bloom[0][(i + j) % len(bloom[0])] if j else bloom[0][i % len(bloom[0])], top=-0.6)


# ------------------------------------------------------------------ 砌体
def masonry(a, poly, z0, rows, rh, t, unit, mats, gap=0.008, bevel=0.005, jitter=0.002, out=0.0, mortar="Concrete", seg=1):
    """沿直角多边形(逆时针，边数为偶数)砌一圈：外皮在poly外扩out处，厚t，rows皮，每皮高rh(含缝)，块长约unit。转角隔皮咬合。"""
    R = a.rnd
    n = len(poly)
    P = [Vector((*p, 0)) for p in poly]
    with coarse(a):
        for i in range(n):
            A, B = P[i], P[(i + 1) % n]
            d = (B - A).normalized()
            inn = Vector((-d.y, d.x, 0))

            def turn(k):                                        # k处是凸角(>0)还是凹角
                u, v = P[k % n] - P[(k - 1) % n], P[(k + 1) % n] - P[k % n]
                return 1 if u.cross(v).z > 0 else -1
            A = A - d * out * turn(i) - inn * out
            B = B + d * out * turn(i + 1) - inn * out
            L = (B - A).length
            ends = [turn(i), turn(i + 1)]
            yaw = math.degrees(math.atan2(d.y, d.x))
            if mortar:
                q0 = (0.008 if ends[0] > 0 else -t + 0.010)
                q1 = L - (0.008 if ends[1] > 0 else -t + 0.010)
                c = A + d * (q0 + q1) / 2 + inn * (t / 2)
                a.box((c.x, c.y, z0 + rows * rh / 2 - 0.005), (q1 - q0, t - 0.015, rows * rh - 0.012), mortar, bevel=0.0, rot=(0, 0, yaw))
            for k in range(rows):
                own = (i + k) % 2 == 0
                s = (0.0 if own else t + gap) if ends[0] > 0 else (-t if own else gap)
                e = L - ((0.0 if own else t + gap) if ends[1] > 0 else (-t if own else gap))
                m = max(1, round((e - s) / unit))
                cuts = [s] + [s + (e - s) * (j + R.uniform(-0.10, 0.10)) / m for j in range(1, m)] + [e]
                for j in range(m):
                    g0, g1 = cuts[j] + (gap / 2 if j else 0), cuts[j + 1] - (gap / 2 if j < m - 1 else 0)
                    c = A + d * (g0 + g1) / 2 + inn * (t / 2 + R.uniform(-jitter, jitter))
                    a.box((c.x, c.y, z0 + (k + 0.5) * rh), (g1 - g0, t, rh - gap), R.choice(mats), bevel=bevel, seg=seg, rot=(0, 0, yaw), grain="x", smooth=60)


def ring_wall(a, r, t, z0, rows, rh, n, mats, gap=0.008, bevel=0.006, mortar="Concrete", seg=1, sub=2):
    """圆形砌体：外半径r、厚t，每皮n块，隔皮错半块。"""
    R = a.rnd
    if mortar:
        H = rows * rh - 0.011
        a.lathe([(r - t + 0.008, z0), (r - 0.008, z0), (r - 0.008, z0 + H), (r - t + 0.008, z0 + H)], mortar, seg=48, smooth=40)
    with coarse(a):
        for k in range(rows):
            for j in range(n):
                a0 = TAU * (j + 0.5 * (k % 2)) / n + gap / 2 / r
                a1 = TAU * (j + 1 + 0.5 * (k % 2)) / n - gap / 2 / r
                o = R.uniform(-0.002, 0.002)
                pts = [((r + o) * math.cos(a0 + (a1 - a0) * i / sub), (r + o) * math.sin(a0 + (a1 - a0) * i / sub)) for i in range(sub + 1)]
                pts += [((r - t) * math.cos(a1 + (a0 - a1) * i / sub), (r - t) * math.sin(a1 + (a0 - a1) * i / sub)) for i in range(sub + 1)]
                a.prism(pts, rh - gap, R.choice(mats), plane="xy", offset=z0 + (k + 0.5) * rh, bevel=bevel, seg=seg, smooth=40)


def soil(a, pts, z, amp=0.02, step=0.12, mat="Soil"):
    """种植土面：多边形内的起伏面。pts=范围盒列表(x0,x1,y0,y1)。"""
    for x0, x1, y0, y1 in pts:
        nx, ny = max(2, int((x1 - x0) / step)), max(2, int((y1 - y0) / step))
        bm = bmesh.new()
        g = [[bm.verts.new((x0 + (x1 - x0) * i / nx, y0 + (y1 - y0) * j / ny, z + amp * noise.noise(Vector((i * 0.7 + x0 * 3, j * 0.7 + y0 * 3, 0))))) for i in range(nx + 1)] for j in range(ny + 1)]
        for j in range(ny):
            for i in range(nx):
                bm.faces.new([g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]])
        bm.normal_update()
        a.box_uv(bm, "x")
        a.merge(bm, mat, 180.0)


def pebbles(a, n, pick, size=(0.012, 0.024), mats=("QuartzGrey", "Quartz", "StoneGrey")):
    for _ in range(n):
        p = pick()
        a.sphere(p, a.rnd.uniform(*size), a.rnd.choice(mats), seg=8, scale=(1, a.rnd.uniform(0.65, 1), 0.6))


# ------------------------------------------------------------------ 绿化
BOX4 = lambda hx, hy: [(-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)]


@asset("PlanterLong", (0.60, 2.40, 0.90))
def planter_long(a):
    """清水砖花坛，花岗岩压顶，里面一排花灌木。"""
    R = a.rnd
    masonry(a, BOX4(0.275, 1.175), 0.0, 5, 0.064, 0.115, 0.245, ("Brick", "Brick", "BrickDark"), gap=0.010, bevel=0.004)
    masonry(a, BOX4(0.275, 1.175), 0.320, 1, 0.052, 0.150, 0.60, ("Granite",), gap=0.004, bevel=0.008, out=0.025, mortar=None, seg=2)
    soil(a, [(-0.17, 0.17, -1.07, 1.07)], 0.325)
    G = Greens(a, fine=False)
    kinds = [("FlowerPink", ("Leaf", "LeafLight")), ("FlowerWhite", ("Leaf", "LeafDark")), ("FlowerRed", ("LeafDark", "Leaf"))]
    for i in range(6):                                          # 一排圆蓬灌木，高低错落
        y = -0.93 + i * 0.372
        h = 0.40 + (0.07 if i % 2 else 0.0) + R.uniform(-0.02, 0.02)
        m, g = kinds[(i * 2) % 3]
        c = (R.uniform(-0.02, 0.02), y, 0.36 + h * 0.42)
        r = (0.265, 0.225, h * 0.60)
        G.ball(c, r, 620, 0.060, 0.62, g, low=-0.75, floor=0.34, core=0.72)
        G.bloom(c, r, 40, 0.030, m, top=-0.1, out=1.02)
    for s in (-1, 1):                                           # 沿边的矮草花
        for i in range(13):
            p = (s * 0.135, -1.0 + i * 0.167 + R.uniform(-0.03, 0.03), 0.375)
            G.ball(p, (0.085, 0.085, 0.060), 46, 0.040, 0.55, ("LeafLight", "Leaf"), low=-0.2, floor=0.335)
            G.bloom(p, (0.085, 0.085, 0.065), 5, 0.017, "FlowerYellow" if i % 2 else "FlowerPurple", top=0.2, eye="LeatherBrown")
    G.flush()
    a.hit(-0.30, 0.30, -1.20, 1.20, 0.0, 0.375)
    a.hit(-0.20, 0.20, -1.12, 1.12, 0.375, 0.80)


@asset("PlanterSquare", (1.40, 1.40, 1.30))
def planter_square(a):
    """方石花坛：中间一颗修剪的大黄杨球，四角小球，铺草花。"""
    R = a.rnd
    masonry(a, BOX4(0.67, 0.67), 0.0, 3, 0.135, 0.14, 0.40, ("StoneWarm", "StoneGrey", "StoneWarm"), bevel=0.012, jitter=0.004, seg=2)
    masonry(a, BOX4(0.67, 0.67), 0.405, 1, 0.060, 0.20, 0.70, ("StoneGrey",), gap=0.004, bevel=0.012, out=0.030, mortar=None, seg=3)
    soil(a, [(-0.54, 0.54, -0.54, 0.54)], 0.415)
    G = Greens(a, fine=False)
    G.ball((0, 0, 0.86), (0.43, 0.43, 0.44), 4200, 0.038, 0.62, ("Leaf", "Leaf", "LeafDark", "LeafLight"), low=-0.93, depth=0.16, amp=0.035, floor=0.43, core=0.88, stand=1.1)
    for sx in (-1, 1):
        for sy in (-1, 1):
            G.ball((sx * 0.37, sy * 0.37, 0.545), (0.155, 0.155, 0.150), 700, 0.028, 0.65, ("LeafLight", "LeafLight", "Leaf"), low=-0.8, depth=0.2, amp=0.04, floor=0.43, core=0.84, stand=1.1)
    for yaw in range(4):                                        # 四边草花带
        with a.at(rot=(0, 0, yaw * 90)):
            g = Greens(a, fine=False)
            for i in range(6):
                p = (0.455 + R.uniform(-0.02, 0.02), -0.20 + i * 0.08, 0.455)
                g.ball(p, (0.075, 0.070, 0.060), 42, 0.036, 0.55, ("Leaf", "LeafLight"), low=-0.1, floor=0.42)
                g.bloom(p, (0.075, 0.070, 0.075), 7, 0.018, ("FlowerWhite", "FlowerPurple")[(i + yaw) % 2], top=0.25)
            g.flush()
    G.flush()
    a.hit(-0.70, 0.70, -0.70, 0.70, 0.0, 0.465)
    a.hit(-0.36, 0.36, -0.36, 0.36, 0.465, 1.22)


@asset("PlanterRound", (2.00, 2.00, 1.25))
def planter_round(a):
    """圆形石砌花坛：中心观赏草，外面几圈草花。"""
    R = a.rnd
    ring_wall(a, 0.955, 0.16, 0.0, 3, 0.125, 17, ("StoneGrey", "StoneWarm", "StoneDark", "StoneGrey"), bevel=0.012, seg=2)
    ring_wall(a, 1.000, 0.24, 0.375, 1, 0.060, 16, ("Granite",), gap=0.004, bevel=0.012, mortar=None, seg=3, sub=3)
    a.lathe([(0.80, 0.375), (0.55, 0.40), (0.0, 0.42)], "Soil", seg=32, smooth=180)
    g1, g2 = [], []
    tuft(a, g1, 0, 0, 0.40, 170, 0.86, 0.011, 0.55, 0.55, r=0.10)
    for i in range(6):
        t = TAU * i / 6 + 0.3
        tuft(a, g2, 0.28 * math.cos(t), 0.28 * math.sin(t), 0.40, 55, 0.46, 0.008, 0.75, 0.8, r=0.04)
    grass(a, g1, "LeafLight", 5)
    grass(a, g2, "GrassBlade", 4)
    for i in range(15):                                         # 草穗
        t, e = i * 2.39996, 0.10 + 0.30 * math.sqrt(i / 15)
        d = Vector((math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)))
        p = Vector((0, 0, 0.42)) + d * R.uniform(0.60, 0.70)
        a.tube([(0.02 * math.cos(t), 0.02 * math.sin(t), 0.41), p], 0.0025, "LeafDry", seg=5, caps=False)
        limb(a, [p, p + d * 0.07, p + d * 0.14 + Vector((d.x, d.y, 0)) * 0.03], 0.013, 0.004, "FlowerWhite", seg=7, steps=2)
    G = Greens(a, fine=False)
    for q, n, m, g, h in ((0.47, 14, "FlowerRed", ("LeafDark", "Leaf"), 0.17), (0.655, 19, "FlowerYellow", ("Leaf", "LeafLight"), 0.11)):
        for i in range(n):
            t = TAU * i / n + q
            p = (q * math.cos(t), q * math.sin(t), 0.42 + h * 0.35)
            r = (0.105, 0.105, h * 0.72)
            G.ball(p, r, 88, 0.048, 0.58, g, low=-0.3, floor=0.385, core=0.6)
            G.bloom(p, r, 13, 0.024, m, top=0.05, out=1.06, eye="FlowerYellow" if m != "FlowerYellow" else "LeatherBrown")
    G.flush()
    s = 0.383                                                   # 内切八边形用两个转45度的盒子近似
    a.hit(-0.925, 0.925, -s, s, 0.0, 0.435)
    a.hit(-s, s, -0.925, 0.925, 0.0, 0.435)
    a.hit(-0.70, 0.70, -0.70, 0.70, 0.0, 0.435)
    a.hit_capsule((0, 0, 0.5), (0, 0, 0.75), 0.22)


@asset("PlanterCorner", (2.40, 2.40, 1.05))
def planter_corner(a):
    """L形花坛：角在-X -Y，两臂沿+X、+Y伸出，内弯朝+X +Y。"""
    R = a.rnd
    o, i_ = 1.17, -0.50
    L = [(-o, -o), (o, -o), (o, i_), (i_, i_), (i_, o), (-o, o)]
    masonry(a, L, 0.0, 3, 0.130, 0.13, 0.38, ("StoneGrey", "StoneDark", "StoneGrey", "StoneWarm"), bevel=0.010, jitter=0.004)
    masonry(a, L, 0.390, 1, 0.055, 0.18, 0.62, ("GraniteDark",), gap=0.004, bevel=0.008, out=0.030, mortar=None, seg=2)
    soil(a, [(-1.05, -0.62, -1.05, 1.05), (-0.62, 1.05, -1.05, -0.62)], 0.395)
    G = Greens(a, fine=False)
    # 转角一丛高的，往两头渐低
    cx = -0.835
    G.ball((cx, cx, 0.70), (0.31, 0.31, 0.33), 1300, 0.070, 0.60, ("LeafDark", "Leaf"), low=-0.85, floor=0.41, core=0.75)
    G.bloom((cx, cx, 0.70), (0.31, 0.31, 0.33), 34, 0.038, "FlowerWhite", top=-0.1, out=1.02)
    g = []
    for arm in (0, 1):
        def at(q, side=0.0):
            return (cx + side, q) if arm else (q, cx + side)
        for k, (q, h, m, gr) in enumerate(((-0.36, 0.22, None, ("LeafLight", "Leaf")), (0.10, 0.27, "FlowerPink", ("Leaf", "LeafDark")), (0.55, 0.20, None, ("LeafLight",)), (0.91, 0.17, "FlowerPurple", ("Leaf", "LeafLight")))):
            x, y = at(q, R.uniform(-0.02, 0.02))
            r = (0.205, 0.205, h)
            G.ball((x, y, 0.42 + h * 0.75), r, int(520 + 700 * (h - 0.17)), 0.050, 0.58, gr, low=-0.75, floor=0.41, core=0.72)
            if m:
                G.bloom((x, y, 0.42 + h * 0.75), r, 26, 0.028, m, top=0.0, out=1.03)
        for q in (-0.14, 0.33, 0.74):
            x, y = at(q)
            tuft(a, g, x, y, 0.40, 34, 0.34, 0.008, 0.7, 0.7, r=0.03)
        for k in range(12):                                     # 内沿垂蔓
            q = -0.42 + k * 0.125
            s = R.uniform(0.07, 0.17)
            p = [Vector((*at(q, 0.20), 0.43)), Vector((*at(q, 0.31), 0.470)), Vector((*at(q, 0.378), 0.44)), Vector((*at(q + R.uniform(-0.03, 0.03), 0.374), 0.44 - s))]
            a.tube(p, 0.002, "Leaf", seg=4, fillet=0.03, caps=False)
            for j in range(int(s / 0.014) + 4):
                w = p[2].lerp(p[3], max(0, j - 3) / (s / 0.014)) if j > 3 else p[0].lerp(p[1], j / 4)
                f, v = (Vector((1, 0, 0)), Vector((0, 1, 0))) if arm else (Vector((0, 1, 0)), Vector((1, 0, 0)))
                G.add("LeafLight", w, v * (1 if j % 2 else -1) + f * 0.3 + UP * 0.2, 0.042, 0.032, f + UP)
    grass(a, g, "GrassBlade", 4)
    G.flush()
    a.hit(-1.20, -0.47, -1.20, 1.20, 0.0, 0.445)
    a.hit(-0.47, 1.20, -1.20, -0.47, 0.0, 0.445)
    a.hit(cx - 0.25, cx + 0.25, cx - 0.25, cx + 0.25, 0.445, 0.98)


@asset("Hedge", (0.60, 2.00, 0.90))
def hedge(a):
    """修剪成方的绿篱，首尾相接可以拼长。"""
    R = a.rnd
    hx, hy, H = 0.285, 0.985, 0.885
    a.box((0, 0, H / 2 - 0.01), (2 * hx - 0.07, 2 * hy - 0.07, H - 0.07), "LeafDark", bevel=0.03, seg=2)
    it = {}
    seed = Vector((R.uniform(0, 50), 3, 1))
    area = [2 * hy * H, 2 * hy * H, 2 * hx * H, 2 * hx * H, 4 * hx * hy]
    n = 9800
    for k, (nx, ny, nz) in enumerate(((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1))):
        nrm = Vector((nx, ny, nz))
        for _ in range(int(n * area[k] / sum(area))):
            p = Vector((nx * hx if nx else R.uniform(-hx, hx), ny * hy if ny else R.uniform(-hy, hy), nz * H if nz else R.uniform(0.015, H)))
            b = noise.noise(p * 5 + seed) * 0.5 + noise.noise(p * 13 + seed) * 0.5
            p -= nrm * (0.030 + 0.016 * b + 0.018 * R.random() ** 2)
            e = sum(max(0, abs(p[i]) - (hx, hy)[i] + 0.05) for i in (0, 1)) + max(0, p.z - H + 0.05)     # 棱角略圆
            p -= Vector((math.copysign(1, p.x), math.copysign(1, p.y), 1)) * max(0, e - 0.05) * 0.4
            l = R.uniform(0.032, 0.046)
            d = nrm * 0.9 + Vector((R.uniform(-1, 1), R.uniform(-1, 1), R.uniform(-0.7, 1))) * 0.75
            if p.z + d.normalized().z * l < 0.004:
                d.z = abs(d.z)
            m = "LeafLight" if R.random() < 0.16 + 0.25 * nz else "LeafDark" if R.random() < 0.25 else "Leaf"
            it.setdefault(m, []).append((p, d, l, l * 0.62, nrm + UP * 0.4))
    for m, i in it.items():
        foliage(a, i, m, False)
    for i in range(7):                                          # 根茎
        y = -0.85 + i * 0.283
        limb(a, [(0.0, y, 0.0), (R.uniform(-0.1, 0.1), y + 0.03, 0.12)], 0.014, 0.010, seg=6, steps=1)
    a.hit(-0.29, 0.29, -1.0, 1.0, 0.0, 0.88)


@asset("ShrubCluster", (1.20, 1.80, 1.05))
def shrub_cluster(a):
    """自然灌木丛：高矮几种混栽，脚下观赏草和石块，直接长在地上。"""
    with a.at(scale=(0.84, 0.885, 0.97)):
        shrub_parts(a)


def shrub_parts(a):
    R = a.rnd
    G = Greens(a, fine=False)
    specs = [((-0.14, -0.36, 0.52), (0.40, 0.42, 0.50), 1750, 0.072, ("Leaf", "LeafDark", "Leaf"), None),
             ((-0.18, 0.42, 0.42), (0.36, 0.40, 0.42), 1350, 0.060, ("LeafLight", "Leaf"), "FlowerWhite"),
             ((0.27, 0.10, 0.26), (0.27, 0.31, 0.27), 820, 0.048, ("Leaf", "LeafLight"), "FlowerPink"),
             ((0.24, -0.58, 0.22), (0.26, 0.26, 0.23), 640, 0.045, ("LeafDark", "Leaf"), "FlowerPurple"),
             ((0.20, 0.66, 0.18), (0.22, 0.20, 0.19), 460, 0.045, ("LeafLight",), None)]
    for c, r, n, leaf, g, fl in specs:
        G.ball(c, r, n, leaf, 0.58, g, low=-0.93, depth=0.30, amp=0.30, freq=2.6, floor=0.0, core=0.70)
        if fl:
            G.bloom(c, r, int(90 * r[0]) + 10, 0.030, fl, top=0.0, out=1.0)
        for i in range(5):                                      # 枝干
            t = i * 2.4
            limb(a, [(c[0], c[1], 0.0), (c[0] + r[0] * 0.3 * math.cos(t), c[1] + r[1] * 0.3 * math.sin(t), c[2] * 0.6), (c[0] + r[0] * 0.8 * math.cos(t), c[1] + r[1] * 0.8 * math.sin(t), c[2] * 1.2)], 0.012, 0.004, seg=5, steps=2)
    for i in range(26):                                         # 冒出来的嫩枝
        c, r = specs[i % 2][0], specs[i % 2][1]
        t, e = i * 2.4, R.uniform(0.1, 0.95)
        d = Vector((math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)))
        p = Vector(c) + Vector((d.x * r[0], d.y * r[1], d.z * r[2])) * 0.85
        q = p + (d + UP * 0.5).normalized() * R.uniform(0.10, 0.16)
        a.tube([p, q], 0.002, "LeafDark", seg=4, caps=False)
        for j in range(8):
            s = (q - p).normalized().cross(UP).normalized() * (1 if j % 2 else -1)
            G.add("LeafLight", p.lerp(q, (j + 1) / 8), s + UP * 0.5 + d * 0.5, 0.045, 0.026)
    G.flush()
    g = []
    for x, y, h in ((0.46, -0.24, 0.30), (0.44, 0.42, 0.32), (-0.42, 0.0, 0.34), (0.02, -0.80, 0.26), (-0.10, 0.80, 0.24)):
        tuft(a, g, x, y, 0.0, 46, h, 0.008, 0.8, 0.8, r=0.03)
    grass(a, g, "GrassBlade", 4)
    for x, y, s in ((0.49, 0.10, 0.085), (0.43, -0.10, 0.05), (0.40, -0.80, 0.07), (0.46, 0.74, 0.06), (0.50, 0.235, 0.04)):
        blob(a, (x, y, s * 0.42), (s * 1.1, s * 1.35, s * 0.8), "StoneGrey", 2, 0.45, 1.6, flat=0.0)
    a.hit(-0.50, 0.22, -0.74, 0.02, 0.0, 0.92)
    a.hit(-0.50, 0.14, 0.02, 0.78, 0.0, 0.76)
    a.hit(0.0, 0.50, -0.78, 0.70, 0.0, 0.36)


@asset("TreePit_A", (1.40, 1.40, 3.60))
def tree_pit_a(a):
    """花岗岩树池+铸铁篦子，椭圆冠的行道树。"""
    R = a.rnd
    masonry(a, BOX4(0.70, 0.70), 0.0, 1, 0.120, 0.12, 0.70, ("Granite",), gap=0.005, bevel=0.010, seg=3)
    zg = 0.088                                                  # 篦子面
    a.box((0, 0, 0.022), (1.15, 1.15, 0.044), "Soil", bevel=0.002)
    with coarse(a):
        I, h = 0.572, 0.215
        for s in (-1, 1):                                       # 外框、十字缝(四块拼)
            a.box((s * (I - 0.014), 0, zg - 0.016), (0.028, 2 * I, 0.032), "CastIron", bevel=0.004, seg=1)
            a.box((0, s * (I - 0.014), zg - 0.016), (2 * I - 0.056, 0.028, 0.032), "CastIron", bevel=0.004, seg=1)
            for k in (-1, 1):
                a.box((k * 0.013, s * (I + h) / 2, zg - 0.017), (0.020, I - h - 0.03, 0.030), "CastIron", bevel=0.003, seg=1)
        a.lathe([(h, zg - 0.034), (h + 0.030, zg - 0.034), (h + 0.030, zg - 0.003), (h + 0.027, zg), (h + 0.003, zg), (h, zg - 0.003)], "CastIron", seg=40, smooth=40)
        for i in range(27):                                     # 横条，遇圆孔断开
            y = -0.525 + i * 1.05 / 26
            c = math.sqrt(max(0, (h + 0.022) ** 2 - y * y))
            for s in (-1, 1):
                x0, x1 = max(c, 0.022), I - 0.026
                a.box((s * (x0 + x1) / 2, y, zg - 0.015), (x1 - x0, 0.016, 0.022), "CastIron", bevel=0.003, seg=1)
        for s in (-1, 1):
            a.box((s * 0.40, 0, zg - 0.030), (0.020, 1.10, 0.020), "CastIron", bevel=0.002, seg=1)
    pebbles(a, 26, lambda: (0.16 * R.uniform(-1, 1), 0.16 * R.uniform(-1, 1), 0.050), (0.012, 0.020))
    trunk = [(0, 0, 0.03), (0.012, -0.010, 0.65), (-0.012, 0.012, 1.35), (0.018, 0.010, 2.05), (0.0, 0.0, 2.85)]
    limb(a, trunk, 0.058, 0.016, seg=14, steps=6, flare=0.45, rough=0.22)
    G = Greens(a, fine=True, droop=0.30)
    crown(a, G, trunk, (0, 0, 2.42), (0.69, 0.69, 1.15), 17, 7400, 0.074, 0.56, ("Leaf", "Leaf", "LeafLight", "LeafDark"), size=0.43, start=0.40, rb=0.021)
    G.flush()
    a.hit(-0.70, 0.70, -0.70, 0.70, 0.0, 0.115)
    a.hit_capsule((0, 0, 0.12), (0, 0, 2.0), 0.065)


@asset("TreePit_B", (1.40, 1.40, 3.20))
def tree_pit_b(a):
    """矮砖沿树池+沿阶草，多杆海棠花树，三根木撑。"""
    R = a.rnd
    masonry(a, BOX4(0.70, 0.70), 0.0, 1, 0.115, 0.115, 0.066, ("Brick", "Brick", "BrickDark"), gap=0.008, bevel=0.005, jitter=0.004)
    a.box((0, 0, 0.035), (1.18, 1.18, 0.07), "Soil", bevel=0.01)
    g = []
    for i in range(44):                                         # 沿阶草
        x, y = R.uniform(-0.50, 0.50), R.uniform(-0.50, 0.50)
        if math.hypot(x, y) < 0.15:
            continue
        tuft(a, g, x, y, 0.062, 12, 0.17, 0.008, 0.95, 0.9, r=0.02)
    grass(a, g, "GrassBlade", 3)
    pebbles(a, 30, lambda: (0.14 * R.uniform(-1, 1), 0.14 * R.uniform(-1, 1), 0.072), (0.010, 0.018))
    trunks = [[(0.02, 0.0, 0.04), (0.04, 0.03, 0.45), (0.13, 0.05, 1.05), (0.24, 0.12, 1.75), (0.30, 0.16, 2.35)],
              [(-0.02, 0.03, 0.04), (-0.05, 0.06, 0.45), (-0.11, 0.15, 1.00), (-0.20, 0.22, 1.70), (-0.22, 0.28, 2.30)],
              [(0.0, -0.03, 0.04), (-0.02, -0.08, 0.50), (-0.02, -0.17, 1.10), (-0.07, -0.28, 1.80), (-0.05, -0.32, 2.45)]]
    for k, t in enumerate(trunks):
        limb(a, t, 0.034, 0.011, seg=10, steps=5, flare=0.35, rough=0.2)
    G = Greens(a, fine=False, droop=0.25)
    for k, t in enumerate(trunks):                              # 每杆一片伞形小冠
        c = Vector(t[-1])
        crown(a, G, t, (c.x * 1.1, c.y * 1.1, 2.26 + 0.10 * k), (0.42, 0.42, 0.78), 10, 1700, 0.055, 0.55, ("Leaf", "LeafLight", "LeafLight"), size=0.44, start=0.42, rb=0.013, low=-0.85,
              bloom=(("FlowerPink", "FlowerWhite", "FlowerPink"), 17, 0.025))
    G.flush()
    a.hit(-0.70, 0.70, -0.70, 0.70, 0.0, 0.11)
    a.hit(-0.09, 0.09, -0.13, 0.11, 0.11, 0.85)
    a.hit(-0.22, 0.22, -0.30, 0.22, 0.85, 1.80)


@asset("LawnPatch", (2.00, 3.00, None))
def lawn_patch(a):
    """草坪块：低矮石边，草叶，几朵小雏菊。"""
    R = a.rnd
    masonry(a, BOX4(1.0, 1.5), 0.0, 1, 0.070, 0.085, 0.50, ("StoneGrey", "StoneWarm", "StoneGrey"), gap=0.006, bevel=0.010, mortar=None, seg=2)

    def hgt(x, y):
        e = min(1, min(0.90 - abs(x), 1.40 - abs(y)) / 0.15)
        return 0.050 + 0.020 * max(0, e) + 0.014 * noise.noise(Vector((x * 1.6, y * 1.6, 3)))
    bm = bmesh.new()
    nx, ny = 20, 30
    g = [[bm.verts.new((-0.918 + 1.836 * i / nx, -1.418 + 2.836 * j / ny, hgt(-0.9 + 1.8 * i / nx, -1.4 + 2.8 * j / ny))) for i in range(nx + 1)] for j in range(ny + 1)]
    for j in range(ny):
        for i in range(nx):
            bm.faces.new([g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]])
    bm.normal_update()
    a.box_uv(bm, "x")
    a.merge(bm, "Grass", 180.0)
    it = {"GrassBlade": [], "Leaf": [], "LeafLight": []}
    for _ in range(9000):
        x, y = R.uniform(-0.905, 0.905), R.uniform(-1.405, 1.405)
        t, e = R.uniform(0, TAU), R.uniform(0.05, 0.65)
        k = noise.noise(Vector((x * 2, y * 2, 9)))
        m = "LeafLight" if R.random() < 0.10 + 0.15 * k else "Leaf" if R.random() < 0.25 else "GrassBlade"
        it[m].append((Vector((x, y, hgt(x, y) - 0.003)), (math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e)), R.uniform(0.030, 0.052) * (1 + 0.5 * k), 0.0075, 0.5))
    for m, i in it.items():
        grass(a, i, m, 1 if m != "GrassBlade" else 2)
    G = Greens(a, fine=False)
    for c in range(5):
        cx, cy = R.uniform(-0.7, 0.7), R.uniform(-1.2, 1.2)
        for _ in range(7):
            x, y = cx + R.uniform(-0.17, 0.17), cy + R.uniform(-0.17, 0.17)
            z = hgt(x, y)
            a.tube([(x, y, z), (x + 0.006, y, z + 0.055)], 0.0012, "Leaf", seg=3, caps=False)
            G.flower("FlowerWhite", (x + 0.006, y, z + 0.056), (R.uniform(-0.3, 0.3), R.uniform(-0.3, 0.3), 1), 0.013, petals=7)
    G.flush()
    a.no_hit()


# ------------------------------------------------------------------ 休息
@asset("BenchWood", (0.60, 1.80, 0.85))
def bench_wood(a):
    """铸铁脚木长椅：三副带卷的铸铁架，硬木条座面和靠背。"""
    back = (-0.165, 0.43), (-0.270, 0.835)                      # 靠背面下/上(x,z)
    for y in (-0.80, 0.0, 0.80):
        iron = [(0.245, y, 0.0), (0.225, y, 0.10), (0.175, y, 0.23), (0.215, y, 0.375), (0.10, y, 0.392), (-0.08, y, 0.375), (-0.170, y, 0.405), (-0.205, y, 0.53), (-0.287, y, 0.835)]
        a.tube(catmull(iron, 4), None, "CastIron", flat=(0.034, 0.022))                                  # 前腿-座托-背撑一条
        a.tube(catmull([(-0.275, y, 0.0), (-0.255, y, 0.12), (-0.195, y, 0.25), (-0.125, y, 0.372)], 4), None, "CastIron", flat=(0.034, 0.022))
        a.tube(catmull([(0.180, y, 0.215), (0.06, y, 0.175), (-0.06, y, 0.180), (-0.208, y, 0.225)], 4), None, "CastIron", flat=(0.026, 0.016))
        for x in (0.252, -0.275):
            a.box((x, y, 0.008), (0.085, 0.060, 0.016), "CastIron", bevel=0.004)
            bolt(a, (x + (0.024 if x > 0 else -0.024), y, 0.016), "+z", 0.007, "SteelDark")
        for s in (-1, 1):                                       # 卷花：上下顶住座托和拉条
            a.tube([(0.008 + s * (0.050 + 0.050 * (1 - k / 28) * math.cos(k * 0.45)), y, 0.281 + 0.098 * (1 - k / 28) * math.sin(k * 0.45)) for k in range(25)], 0.0065, "CastIron", seg=6)
        if y:                                                   # 扶手
            a.tube(catmull([(0.208, y, 0.385), (0.262, y, 0.47), (0.245, y, 0.585), (0.17, y, 0.618), (0.0, y, 0.612), (-0.16, y, 0.628), (-0.228, y, 0.638)], 4), None, "CastIron", flat=(0.040, 0.020))
            a.sphere((0.262, y, 0.575), 0.026, "CastIron", seg=12)
    xs = [0.190, 0.112, 0.034, -0.044, -0.122]                   # 座条，略微下凹
    for i, x in enumerate(xs):
        z = 0.4175 + (0.002, -0.006, -0.010, -0.008, 0.004)[i]
        a.box((x, 0, z), (0.070, 1.80, 0.030), "OakDark", bevel=0.007, seg=3, grain="y", rot=(0, (-4, -2, 0, 4, 10)[i] * -1, 0))
        for y in (-0.80, 0.0, 0.80):
            a.sphere((x, y, z + 0.0145), 0.0075, "Steel", seg=8, scale=(1, 1, 0.45))
    with slope(a, (back[0][0] + 0.010, back[0][1] + 0.06), (back[1][0] + 0.012, back[1][1])):
        L = math.hypot(back[0][0] - back[1][0], 0.345)
        for i in range(4):
            z = -L / 2 + 0.034 + i * (L - 0.062) / 3
            a.box((0.013, 0, z), (0.026, 1.80, 0.072), "OakDark", bevel=0.007, seg=3, grain="y")
            for y in (-0.80, 0.0, 0.80):
                a.sphere((0.0255, y, z), 0.0075, "Steel", seg=8, scale=(0.45, 1, 1))
        a.hit(-0.02, 0.03, -0.90, 0.90, -L / 2, L / 2)
    a.hit(-0.17, 0.23, -0.90, 0.90, 0.36, 0.435)
    for y in (-0.80, 0.0, 0.80):
        a.hit(-0.28, 0.27, y - 0.025, y + 0.025, 0.0, 0.36)


@asset("BenchStone", (0.50, 1.80, 0.45))
def bench_stone(a):
    """整石长凳：磨边石板座面，两个束腰石墩。"""
    a.prism(rounded_rect(0.50, 1.80, 0.03), 0.095, "Granite", plane="xy", offset=0.4025, bevel=0.014, seg=4, smooth=50, grain="y")
    a.box((0, 0, 0.345), (0.40, 1.62, 0.022), "Granite", bevel=0.004, grain="y")
    for s in (-1, 1):
        y = s * 0.58
        prof = [(-0.185, 0.0), (0.185, 0.0), (0.185, 0.055), (0.165, 0.075), (0.140, 0.105), (0.132, 0.17), (0.140, 0.235), (0.165, 0.268), (0.185, 0.285), (0.185, 0.334), (-0.185, 0.334),
                (-0.185, 0.285), (-0.165, 0.268), (-0.140, 0.235), (-0.132, 0.17), (-0.140, 0.105), (-0.165, 0.075), (-0.185, 0.055)]
        a.prism(prof, 0.26, "StoneGrey", plane="xz", offset=y, bevel=0.008, seg=2, smooth=50)
        for k in (-1, 1):                                       # 端面回纹框
            for p in ((-0.10, 0.10, 0.115, 0.125), (-0.10, 0.10, 0.215, 0.225), (-0.10, -0.09, 0.125, 0.215), (0.09, 0.10, 0.125, 0.215)):
                a.box(((p[0] + p[1]) / 2, y + k * 0.1305, (p[2] + p[3]) / 2), (p[1] - p[0], 0.008, p[3] - p[2]), "StoneGrey", bevel=0.002, seg=1)
    a.hit(-0.25, 0.25, -0.90, 0.90, 0.34, 0.45)
    for s in (-1, 1):
        a.hit(-0.18, 0.18, s * 0.58 - 0.13, s * 0.58 + 0.13, 0.0, 0.34)


@asset("BenchRound", (2.20, 2.20, 3.30))
def bench_round(a):
    """绕树圆凳：石砌树池外一圈木条座面，钢脚。"""
    R = a.rnd
    ring_wall(a, 0.60, 0.11, 0.0, 3, 0.128, 11, ("StoneGrey", "StoneWarm", "StoneGrey", "StoneDark"), bevel=0.010)
    ring_wall(a, 0.615, 0.15, 0.384, 1, 0.052, 10, ("Granite",), gap=0.004, bevel=0.010, mortar=None, seg=2, sub=3)
    a.lathe([(0.50, 0.375), (0.3, 0.395), (0.0, 0.40)], "Soil", seg=24, smooth=180)
    n = 60                                                      # 扇形木条
    with coarse(a):
        for k in range(n):
            t0, t1 = TAU * (k + 0.06) / n, TAU * (k + 0.94) / n
            g = 0.0
            a.prism([(0.640 * math.cos(t0 + g), 0.640 * math.sin(t0 + g)), (1.085 * math.cos(t0), 1.085 * math.sin(t0)), (1.085 * math.cos(t1), 1.085 * math.sin(t1)), (0.640 * math.cos(t1 - g), 0.640 * math.sin(t1 - g))],
                    0.034, "OakDark" if R.random() < 0.7 else "Oak", plane="xy", offset=0.433 + R.uniform(-0.0012, 0.0012), bevel=0.005, seg=2, grain="x" if abs(math.cos(t0)) > 0.707 else "y")
    for r in (0.71, 1.00):                                      # 座圈钢梁、外沿扁钢
        a.tube([tuple(p) for p in ring_pts(r, 48, 0.395)], None, "MetalBlack", closed=True, flat=(0.030, 0.040))
    a.tube([tuple(p) for p in ring_pts(1.094, 60, 0.430)], None, "MetalBlack", closed=True, flat=(0.010, 0.044))
    for k in range(10):
        with a.at(rot=(0, 0, 36 * k + 18)):
            a.box((0.855, 0, 0.385), (0.34, 0.030, 0.026), "MetalBlack", bevel=0.003)
            a.tube([(1.00, 0, 0.375), (1.00, 0, 0.0)], None, "MetalBlack", flat=(0.045, 0.030))
            a.tube([(0.71, 0, 0.375), (0.71, 0, 0.0)], None, "MetalBlack", flat=(0.045, 0.030))
            for x in (0.71, 1.00):
                a.box((x, 0, 0.005), (0.09, 0.09, 0.010), "MetalBlack", bevel=0.002, seg=1)
    trunk = [(0, 0, 0.36), (0.015, -0.015, 0.80), (-0.02, 0.01, 1.20), (0.01, 0.02, 1.70), (0.0, 0.0, 2.35)]
    limb(a, trunk, 0.072, 0.022, seg=14, steps=6, flare=0.40, rough=0.25)
    G = Greens(a, fine=True, droop=0.3)
    crown(a, G, trunk, (0, 0, 2.28), (1.07, 1.07, 1.00), 20, 7800, 0.096, 0.56, ("Leaf", "Leaf", "LeafLight", "LeafDark"), size=0.42, start=0.45, rb=0.026, low=-0.55)
    G.flush()
    G = Greens(a, fine=False)                                   # 树脚地被
    for k in range(11):
        t = TAU * k / 11
        p = (0.33 * math.cos(t), 0.33 * math.sin(t), 0.425)
        G.ball(p, (0.115, 0.115, 0.085), 60, 0.052, 0.55, ("Leaf", "LeafLight"), low=-0.2, floor=0.39)
        G.bloom(p, (0.115, 0.115, 0.09), 5, 0.018, "FlowerPurple", top=0.2)
    G.flush()
    s = 0.455                                                   # 两个十字盒+斜盒凑成圆
    for yaw in (0, 45, 90, 135):
        a.hit(-1.09, 1.09, -s, s, 0.0, 0.445, rot=(0, 0, yaw))
    a.hit_capsule((0, 0, 0.45), (0, 0, 1.7), 0.075)


@asset("StoneTable", (1.60, 1.60, 0.76))
def stone_table(a):
    """石桌配四个鼓凳，桌面嵌棋盘。"""
    a.lathe([(0, 0), (0.29, 0), (0.30, 0.012), (0.30, 0.055), (0.285, 0.07), (0.21, 0.10), (0.165, 0.16), (0.150, 0.28), (0.160, 0.40), (0.20, 0.50), (0.265, 0.575), (0.28, 0.60), (0.28, 0.645), (0, 0.645)], "StoneGrey", seg=48, smooth=35)
    for k in range(8):                                          # 柱身竖棱
        t = TAU * k / 8
        a.tube([(0.158 * math.cos(t), 0.158 * math.sin(t), 0.19), (0.148 * math.cos(t), 0.148 * math.sin(t), 0.28), (0.156 * math.cos(t), 0.156 * math.sin(t), 0.37)], 0.012, "StoneGrey", seg=8)
    a.lathe([(0, 0.642), (0.42, 0.642), (0.45, 0.655), (0.463, 0.675), (0.463, 0.725), (0.452, 0.745), (0.435, 0.752), (0, 0.752)], "Granite", seg=64, smooth=35)
    q = 0.052                                                   # 8x8棋盘：黑白石片
    with coarse(a):
        for i in range(8):
            for j in range(8):
                a.box(((i - 3.5) * q, (j - 3.5) * q, 0.7525), (q - 0.001, q - 0.001, 0.005), "GraniteDark" if (i + j) % 2 else "Marble", bevel=0.0006, seg=1)
        for s in (-1, 1):
            a.box((s * (4 * q + 0.007), 0, 0.7525), (0.012, 8 * q + 0.026, 0.006), "GraniteRed", bevel=0.001, seg=1)
            a.box((0, s * (4 * q + 0.007), 0.7525), (8 * q + 0.002, 0.012, 0.006), "GraniteRed", bevel=0.001, seg=1)
    for k in range(4):
        t = math.pi / 4 + k * math.pi / 2
        x, y = 0.880 * math.cos(t), 0.880 * math.sin(t)
        a.lathe([(0, 0), (0.135, 0), (0.142, 0.008), (0.146, 0.04), (0.168, 0.12), (0.177, 0.215), (0.168, 0.31), (0.146, 0.39), (0.142, 0.42), (0.134, 0.43), (0, 0.432)], "StoneGrey", seg=36, center=(x, y, 0), smooth=45)
        for z in (0.052, 0.378):                                # 鼓钉
            for j in range(18):
                u = TAU * j / 18
                a.sphere((x + 0.150 * math.cos(u), y + 0.150 * math.sin(u), z), 0.0085, "StoneGrey", seg=6)
        a.lathe([(0.0, 0.431), (0.085, 0.431), (0.090, 0.4345), (0.095, 0.431)], "StoneGrey", seg=32, center=(x, y, 0.0005), smooth=60)
        a.hit(x - 0.15, x + 0.15, y - 0.15, y + 0.15, 0.0, 0.43)
    a.hit(-0.40, 0.40, -0.40, 0.40, 0.64, 0.755)
    a.hit(-0.22, 0.22, -0.22, 0.22, 0.0, 0.64)


@asset("Pergola", (2.40, 4.00, 2.70))
def pergola(a):
    """花架廊：六根方木柱、双夹梁、挑头椽条，爬满紫藤，两侧各一条长凳。沿Y穿行，±X两面通透。"""
    R = a.rnd
    px, zb = 0.92, 2.16
    for sx in (-1, 1):
        for y in (-1.60, 0.0, 1.60):
            x = sx * px
            a.box((x, y, 0.10), (0.30, 0.30, 0.20), "StoneGrey", bevel=0.012, seg=2)
            a.box((x, y, 0.215), (0.24, 0.24, 0.03), "Granite", bevel=0.006, seg=2)
            a.box((x, y, 0.255), (0.165, 0.165, 0.05), "MetalBlack", bevel=0.003)
            a.box((x, y, 1.24), (0.140, 0.140, 2.02), "OakDark", bevel=0.010, seg=2, grain="z")
            for q in (-1, 1):
                bolt(a, (x + q * 0.0825, y, 0.255), "+x" if q > 0 else "-x", 0.010, "Steel", 0.008)
                if abs(y + q) < 1.7:                            # 斜撑(端柱只往里撑)
                    a.tube([(x, y + q * 0.06, 1.78), (x, y + q * 0.40, 2.13)], None, "OakDark", flat=(0.060, 0.060))
        for q in (-1, 1):                                       # 双夹梁，梁头斜切
            a.prism([(-1.93, zb + 0.07), (-1.86, zb - 0.07), (1.86, zb - 0.07), (1.93, zb + 0.07)], 0.045, "OakDark", plane="yz", offset=sx * px + q * 0.094, bevel=0.005, grain="y")
        for y in (-1.60, 0.0, 1.60):
            for q in (-1, 1):
                bolt(a, (sx * px + q * 0.1165, y, zb), "+x" if q > 0 else "-x", 0.013, "Steel", 0.008)
    zr = zb + 0.07 + 0.055
    for i in range(13):                                         # 椽条(沿X，头上收成弧)
        y = -1.80 + i * 0.30
        a.prism([(-1.20, zr + 0.055), (-1.20, zr + 0.015), (-1.17, zr - 0.020), (-1.10, zr - 0.055), (1.10, zr - 0.055), (1.17, zr - 0.020), (1.20, zr + 0.015), (1.20, zr + 0.055)], 0.050, "OakDark", plane="xz", offset=y, bevel=0.005, grain="x")
    for i in range(7):                                          # 顶上细木条(沿Y)
        a.box(((i - 3) * 0.33, 0, zr + 0.071), (0.034, 4.0, 0.030), "OakDark", bevel=0.004, grain="y")
    # 两侧长凳(坐着背朝外)
    for sx in (-1, 1):
        for y in (-0.80, 0.80):
            for i in range(4):
                a.box((sx * (px - 0.12 + i * 0.088 - 0.13), y, 0.44), (0.078, 1.45, 0.034), "Oak", bevel=0.006, seg=2, grain="y")
            for k in (-0.55, 0.55):
                a.box((sx * (px - 0.118), y + k, 0.21), (0.30, 0.07, 0.42), "StoneGrey", bevel=0.010, seg=2)
    # 紫藤：两根老藤绕柱上去，棚顶铺叶，花穗垂下来
    for sx, y, f in ((-1, -1.60, 0), (1, 1.60, 1.5), (-1, 1.60, 3)):
        pts = []
        for k in range(12):
            z = 0.02 + k * 0.215
            t = f + k * 0.85
            r = 0.16 if k == 0 else 0.118
            pts.append((sx * px + r * math.cos(t), y + r * math.sin(t), z))
        limb(a, pts, 0.026, 0.012, seg=7, steps=4, flare=0.3, rough=0.4)
    G = Greens(a, fine=False, droop=0.35)
    ztop = zr + 0.10
    for k in range(34):                                         # 棚顶的藤
        x, y = R.uniform(-1.05, 1.05), R.uniform(-1.85, 1.85)
        t = R.uniform(0, TAU)
        p = [(x, y, ztop - 0.010)]
        for _ in range(3):
            t += R.uniform(-0.6, 0.6)
            p.append((max(-1.12, min(1.12, p[-1][0] + 0.35 * math.cos(t))), max(-1.92, min(1.92, p[-1][1] + 0.35 * math.sin(t))), ztop + R.uniform(-0.008, 0.035)))
        limb(a, p, 0.009, 0.004, seg=5, steps=3)

    def dens(x, y):
        return noise.noise(Vector((x * 1.1 + 4, y * 1.1, 2))) + 0.55 * max(abs(x) / 1.15, abs(y) / 1.95) ** 2
    cnt = 0
    while cnt < 2500:
        x, y = R.uniform(-1.14, 1.14), R.uniform(-1.93, 1.93)
        if dens(x, y) < R.uniform(-0.35, 0.45):
            continue
        cnt += 1
        e, t = R.uniform(0.5, 1.5), R.uniform(0, TAU)
        l = R.uniform(0.075, 0.115)
        z = ztop + R.uniform(-0.03, 0.13)
        G.add(R.choice(("Leaf", "LeafLight", "Leaf", "LeafLight", "LeafDark")), (x * 0.97, y * 0.975, z), (math.sin(e) * math.cos(t), math.sin(e) * math.sin(t), math.cos(e) * 0.6), l, l * 0.48)
    for k in range(46):                                         # 花穗
        for _ in range(40):
            x, y = R.uniform(-1.05, 1.05), R.uniform(-1.85, 1.85)
            if dens(x, y) > 0.05 and abs((y + 1.80) / 0.30 - round((y + 1.80) / 0.30)) > 0.20 and abs(abs(x) - px) > 0.16:
                break
        if k < 24:                                              # 两侧檐外一排，从外面看得见
            x, y = (1 if k % 2 else -1) * R.uniform(1.07, 1.14), -1.95 + (k // 2) * 0.30 + 0.30 + R.uniform(-0.04, 0.04)
        L = R.uniform(0.24, 0.42)
        z0 = zr - 0.02
        a.tube([(x, y, ztop), (x, y, z0 - L * 0.95)], 0.0025, "Leaf", seg=4, caps=False)
        m = "FlowerPurple" if R.random() < 0.8 else "FlowerWhite"
        for j in range(int(L / 0.0075)):
            q = j / (L / 0.0075)
            t = j * 2.39996
            r = 0.050 * (1 - q) ** 0.7 + 0.004
            l = 0.036 * (1 - 0.5 * q)
            G.petals.setdefault(m, []).append((Vector((x + r * 0.5 * math.cos(t), y + r * 0.5 * math.sin(t), z0 - q * L)), Vector((math.cos(t), math.sin(t), -0.25)), l + r * 0.3, l, Vector((math.cos(t), math.sin(t), 1))))
        for j in range(6):                                      # 花穗根部的羽叶
            t = R.uniform(0, TAU)
            G.add("LeafLight", (x, y, z0 + 0.02), (math.cos(t), math.sin(t), -0.1), 0.10, 0.042)
    for sx, y in ((-1, -1.60), (1, 1.60), (-1, 1.60)):          # 柱上的叶
        for k in range(120):
            z, t = R.uniform(0.35, 2.15) ** 1.0, R.uniform(0, TAU)
            if R.random() > 0.25 + 0.35 * z:
                continue
            G.add(R.choice(("Leaf", "LeafLight")), (sx * px + 0.11 * math.cos(t), y + 0.11 * math.sin(t), z), (math.cos(t), math.sin(t), R.uniform(-0.5, 0.6)), R.uniform(0.06, 0.09), 0.042)
    G.flush()
    for sx in (-1, 1):
        a.hit(min(sx * 0.66, sx * 1.07), max(sx * 0.66, sx * 1.07), -1.75, 1.75, 0.0, 0.46)
        for y in (-1.60, 0.0, 1.60):
            a.hit(sx * px - 0.08, sx * px + 0.08, y - 0.08, y + 0.08, 0.46, 2.12)
    a.hit(-1.15, 1.15, -1.90, 1.90, 2.12, 2.40)
    # 盒子共9个：两条凳、六根柱、一个顶


@asset("Gazebo", (3.40, 3.40, 3.40))
def gazebo(a):
    """四角攒尖小凉亭：石台基、四根红柱、挂落、三面坐凳栏杆，+X面开口带踏步。"""
    zf, cx = 0.16, 1.16
    red, wood, tile = "LacRed", "OakDark", "RoofTile"
    a.box((0, 0, zf / 2 - 0.02), (2.86, 2.86, zf - 0.04), "StoneDark", bevel=0.008, grain="x")
    n = 4                                                       # 台面石板+压边石
    with coarse(a, 0.4):
        for i in range(n):
            for j in range(n):
                w = 2.50 / n
                a.box(((i - 1.5) * w, (j - 1.5) * w, zf - 0.020), (w - 0.006, w - 0.006, 0.040), a.rnd.choice(("StoneGrey", "StoneWarm", "StoneGrey")), bevel=0.004, seg=1)
    masonry(a, BOX4(1.45, 1.45), zf - 0.045, 1, 0.045, 0.198, 0.95, ("Granite",), gap=0.004, bevel=0.008, mortar=None, seg=2)
    a.box((1.565, 0, 0.040), (0.27, 1.50, 0.080), "Granite", bevel=0.008, seg=2)                         # 踏步
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.lathe([(0.0, 0), (0.135, 0), (0.135, 0.03), (0.155, 0.065), (0.150, 0.095), (0.115, 0.12), (0, 0.12)], "StoneGrey", seg=32, center=(sx * cx, sy * cx, zf), smooth=50)
            a.cyl((sx * cx, sy * cx, zf + 0.118), (sx * cx, sy * cx, 2.36), 0.085, red, seg=32, r2=0.080)
            for k in (-1, 1):                                   # 柱头雀替
                a.prism([(0, 0), (-0.24, 0), (-0.24, -0.03), (-0.17, -0.045), (-0.12, -0.085), (-0.06, -0.10), (0, -0.16)], 0.035, wood, plane="yz", loc=(sx * cx, sy * cx - sy * 0.075, 1.952), rot=(0, 0, 0 if sy > 0 else 180), bevel=0.004) if k > 0 else \
                    a.prism([(0, 0), (-0.24, 0), (-0.24, -0.03), (-0.17, -0.045), (-0.12, -0.085), (-0.06, -0.10), (0, -0.16)], 0.035, wood, plane="yz", loc=(sx * cx - sx * 0.075, sy * cx, 1.952), rot=(0, 0, -90 if sx > 0 else 90), bevel=0.004)
    Hw = 1.72                                                   # 屋面：檐口半宽、檐高、起坡
    ze, H, lift = 2.40, 0.80, 0.17

    def roof(u, t, dz=0.0):
        w = Hw * (1 - t) + 0.055 * t
        e = abs(u) ** 5 * (1 - t) ** 2
        w *= 1 - 0.035 + 0.035 * e
        return Vector((w, u * w, ze + H * (0.42 * t + 0.58 * t ** 2.2) + lift * e + dz))

    def patch(mat, dz, t0, t1, nu=20, nt=10, flip=False, k=1.0):
        bm = bmesh.new()
        g = [[bm.verts.new(roof(k * (2 * i / nu - 1), t0 + (t1 - t0) * j / nt, dz)) for i in range(nu + 1)] for j in range(nt + 1)]
        for j in range(nt):
            for i in range(nu):
                q = [g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]]
                bm.faces.new(q[::-1] if flip else q)
        bm.normal_update()
        a.box_uv(bm, "y")
        a.merge(bm, mat, 60.0)
    for yaw in (0, 90, 180, 270):
        with a.at(rot=(0, 0, yaw)):
            patch(tile, 0.0, 0.0, 1.0)
            patch(wood, -0.060, 0.0, 0.85, flip=True)
            bm = bmesh.new()                                    # 封檐板
            rows = [[bm.verts.new(roof(2 * i / 20 - 1, 0, d)) for i in range(21)] for d in (-0.060, 0.0)]
            for i in range(20):
                bm.faces.new([rows[0][i], rows[0][i + 1], rows[1][i + 1], rows[1][i]])
            bm.normal_update()
            a.box_uv(bm, "y")
            a.merge(bm, red, 60.0)
            m = 10                                              # 筒瓦垄+瓦当
            for i in range(-m, m + 1):
                y = i * 0.160
                pts = []
                for k in range(11):
                    t = k / 10 * 0.97
                    w = Hw * (1 - t) + 0.055 * t
                    if abs(y) > w * 0.985:
                        break
                    pts.append(roof(max(-1, min(1, y / (w * (0.965 + 0.035 * abs(y / w) ** 5 * (1 - t) ** 2)))), t, 0.010))
                if len(pts) < 2:
                    continue
                pts[0] = pts[0] + Vector((0.020, 0, -0.004))
                a.tube(pts, 0.029, tile, seg=6)
                a.cyl(pts[0] - Vector((0.004, 0, 0)), pts[0] + Vector((0.008, 0, 0)), 0.036, tile, seg=10)
            for i in range(-9, 10):                             # 椽头
                y = i * 0.168
                t1 = min(0.55, 1 - abs(y) / Hw - 0.03)
                if t1 < 0.06:
                    continue
                q = [roof(y / (Hw * (1 - t) + 0.055 * t) / 0.965, t, -0.083) for t in (0.012, t1 * 0.5, t1)]
                with coarse(a):
                    a.tube(q, None, wood, flat=(0.042, 0.042))
            hip = [roof(1, t, 0.035) for t in (0, 0.06, 0.15, 0.3, 0.5, 0.7, 0.88, 0.99)]                   # 垂脊，檐角翘头
            d = (hip[0] - hip[1]).normalized()
            hip = [hip[0] + d * 0.05 + Vector((0, 0, 0.085)), hip[0] + d * 0.01 + Vector((0, 0, 0.02))] + hip[1:]
            limb(a, hip, 0.036, 0.048, tile, seg=8, steps=3)
            b = [roof(1, t, -0.10) for t in (0.02, 0.3, 0.6, 0.86)]                                        # 角梁
            a.tube(b, None, wood, flat=(0.075, 0.085))
            # 梁枋、挂落(这一面)
            a.box((cx, 0, 2.275), (0.115, 2.62, 0.15), red, bevel=0.008, grain="y")
            a.box((cx, 0, 2.395 + 0.004 * (yaw % 180 > 0)), (0.085, 2.55, 0.08), wood, bevel=0.006, grain="y")
            a.box((cx, 0, 2.165), (0.050, 2.16, 0.030), wood, bevel=0.003, grain="y")
            a.box((cx, 0, 1.970), (0.050, 2.16, 0.030), wood, bevel=0.003, grain="y")
            with coarse(a):
                for i in range(15):
                    y = -0.98 + i * 0.14
                    a.box((cx, y, 2.0675), (0.026, 0.018, 0.167), wood, bevel=0.002, seg=1, grain="z")
                    if i < 14:
                        a.box((cx, y + 0.07, 2.105 if i % 2 else 2.03), (0.022, 0.123, 0.018), wood, bevel=0.002, seg=1, grain="y")
            if yaw == 0:
                continue
            # 坐凳栏杆
            a.box((cx, 0, zf + 0.445), (0.34, 2.14, 0.045), wood, bevel=0.008, seg=2, grain="y")
            a.box((cx, 0, zf + 0.385), (0.09, 2.14, 0.075), red, bevel=0.005, grain="y")
            a.box((cx, 0, zf + 0.075), (0.07, 2.14, 0.05), red, bevel=0.005, grain="y")
            for i in range(15):
                a.box((cx, -0.98 + i * 0.14, zf + 0.224), (0.030, 0.030, 0.250), red, bevel=0.003, seg=1, grain="z")
            for k in (-1, 1):
                a.box((cx, k * 0.52, zf + 0.025), (0.07, 0.07, 0.052), red, bevel=0.003)
            for i in range(11):                                 # 美人靠：外弯的立条
                y = -0.95 + i * 0.19
                a.tube(catmull([(cx + 0.135, y, zf + 0.46), (cx + 0.165, y, zf + 0.60), (cx + 0.215, y, zf + 0.72), (cx + 0.225, y, zf + 0.84)], 3), None, wood, flat=(0.026, 0.026))
            a.box((cx + 0.225, 0, zf + 0.855), (0.055, 2.10, 0.040), wood, bevel=0.010, seg=3, grain="y")
            a.box((cx + 0.163, 0, zf + 0.585), (0.020, 2.02, 0.030), wood, bevel=0.003, grain="y")
    for yaw in (0, 90):                                         # 顶棚里的抬梁
        with a.at(rot=(0, 0, yaw)):
            a.box((0, 0, 2.40 + 0.02 * (yaw > 0)), (2.36, 0.09, 0.09), wood, bevel=0.005, grain="x")
    a.cyl((0, 0, 2.40), (0, 0, 3.15), 0.055, red, seg=20)
    a.lathe([(0, 3.10), (0.115, 3.10), (0.130, 3.135), (0.105, 3.17), (0.070, 3.19), (0.062, 3.215), (0.100, 3.235), (0.118, 3.275), (0.098, 3.32), (0.050, 3.345), (0.032, 3.37), (0.018, 3.40), (0, 3.415)], "RoofTile", seg=32, smooth=50)      # 宝顶
    a.hit(-1.45, 1.45, -1.45, 1.45, 0.0, zf)
    a.hit(1.43, 1.70, -0.75, 0.75, 0.0, 0.08)
    a.hit(-cx - 0.17, -cx + 0.17, -cx, cx, zf, zf + 0.47)
    for s in (-1, 1):
        a.hit(-cx, cx, s * cx - 0.17, s * cx + 0.17, zf, zf + 0.47)
    for sx in (-1, 1):
        for sy in (-1, 1):
            a.hit_capsule((sx * cx, sy * cx, zf + 0.1), (sx * cx, sy * cx, 2.25), 0.085)
    a.hit(-1.60, 1.60, -1.60, 1.60, 2.22, 2.62)
    a.hit(-0.85, 0.85, -0.85, 0.85, 2.62, 3.05)


# ------------------------------------------------------------------ 景观设施
@asset("Fountain", (3.00, 3.00, 1.85))
def fountain(a):
    """两层石雕喷泉：圆水池、水盘、水帘细流。"""
    ring_wall(a, 1.44, 0.17, 0.0, 2, 0.170, 20, ("StoneWarm", "StoneGrey", "StoneWarm"), bevel=0.012, sub=3)
    ring_wall(a, 1.50, 0.28, 0.340, 1, 0.075, 16, ("Granite",), gap=0.004, bevel=0.018, mortar=None, seg=3, sub=4)
    a.lathe([(1.50, 0.0), (1.50, 0.035), (1.47, 0.05), (1.42, 0.05)], "Granite", seg=64, smooth=35)
    a.lathe([(1.275, 0.40), (1.275, 0.035), (0, 0.03)], "StoneDark", seg=48, smooth=40)                    # 池壁、池底

    def water(r, z, amp, seed, nr, n=56):                       # 带涟漪的水面
        bm = bmesh.new()
        rows = [[bm.verts.new((0, 0, z))]]
        for i in range(1, nr + 1):
            q = r * i / nr
            rows.append([bm.verts.new((q * math.cos(TAU * k / n), q * math.sin(TAU * k / n), z + amp * (math.sin(q * 38) * 0.5 * (1 - 0.6 * q / r) + noise.noise(Vector((q * math.cos(TAU * k / n) * 5, q * math.sin(TAU * k / n) * 5, seed)))))) for k in range(n)])
        for k in range(n):
            bm.faces.new([rows[0][0], rows[1][k], rows[1][(k + 1) % n]])
        for i in range(1, nr):
            for k in range(n):
                j = (k + 1) % n
                bm.faces.new([rows[i][k], rows[i + 1][k], rows[i + 1][j], rows[i][j]])
        bm.normal_update()
        a.box_uv(bm, "x")
        a.merge(bm, "PondWater", 180.0)
    water(1.276, 0.315, 0.006, 1, 16)
    s = "StoneWarm"
    a.lathe([(0, 0.03), (0.36, 0.03), (0.36, 0.36), (0.345, 0.385), (0.27, 0.40), (0.215, 0.43), (0.175, 0.49), (0.160, 0.56), (0.185, 0.64), (0.215, 0.70), (0.205, 0.76), (0.165, 0.80), (0.175, 0.835), (0.24, 0.865)], s, seg=40, smooth=40)
    for k in range(10):                                         # 柱身莲瓣
        t = TAU * k / 10
        a.sphere((0.172 * math.cos(t), 0.172 * math.sin(t), 0.69), 0.052, s, seg=12, scale=(1, 1, 1.7))
    a.lathe([(0.14, 0.850), (0.30, 0.865), (0.52, 0.905), (0.70, 0.965), (0.80, 1.030), (0.835, 1.040), (0.850, 1.060), (0.838, 1.082), (0.800, 1.085), (0.775, 1.065), (0.68, 1.010), (0.48, 0.965), (0.10, 0.945)], s, seg=64, smooth=45)
    for k in range(16):                                         # 盘底放射棱
        t = TAU * k / 16
        c, v = math.cos(t), math.sin(t)
        a.tube([(r * c, r * v, z) for r, z in ((0.28, 0.864), (0.52, 0.905), (0.70, 0.965), (0.79, 1.022))], 0.012, s, seg=6)
    water(0.79, 1.066, 0.004, 5, 9, 48)
    a.lathe([(0.15, 0.95), (0.15, 1.085), (0.135, 1.10), (0.105, 1.12), (0.080, 1.17), (0.075, 1.23), (0.095, 1.29), (0.100, 1.32), (0.080, 1.35), (0.090, 1.37)], s, seg=32, smooth=40)
    a.lathe([(0.07, 1.360), (0.16, 1.372), (0.28, 1.405), (0.355, 1.450), (0.385, 1.458), (0.395, 1.472), (0.385, 1.488), (0.358, 1.488), (0.34, 1.472), (0.25, 1.440), (0.05, 1.425)], s, seg=48, smooth=45)
    water(0.352, 1.473, 0.003, 9, 5, 36)
    a.lathe([(0.055, 1.43), (0.055, 1.49), (0.040, 1.51), (0.034, 1.55), (0.055, 1.585), (0.068, 1.63), (0.055, 1.675), (0.025, 1.705), (0.020, 1.72), (0.012, 1.725), (0, 1.725)], s, seg=24, smooth=50)
    limb(a, [(0, 0, 1.71), (0, 0, 1.78), (0, 0, 1.85)], 0.010, 0.004, "GlassBlue", seg=8)
    R = a.rnd

    def fall(r0, z0, r1, z1, n, off, w):                        # 一圈细水流(抛物线)
        for k in range(n):
            t = TAU * k / n + off
            c, v = math.cos(t), math.sin(t)
            pts = []
            for i in range(8):
                q = i / 7
                r = r0 + (r1 - r0) * q
                pts.append((r * c, r * v, z0 - (z0 - z1) * q * q + 0.012 * math.sin(math.pi * q)))
            limb(a, [((r0 - 0.05) * c, (r0 - 0.05) * v, z0 - 0.002)] + pts, w, w * 0.55, "GlassBlue", seg=6, steps=2, rough=0.5)
            for q in (0.016, 0.034, 0.052):                     # 落点水圈
                a.tube([tuple(p) for p in ring_pts(q, 12, z1 + 0.005, (r1 * c, r1 * v))], 0.0035, "PondWater", seg=4, closed=True)
            for j in range(5):
                u = R.uniform(0, TAU)
                a.sphere((r1 * c + 0.035 * math.cos(u), r1 * v + 0.035 * math.sin(u), z1 + R.uniform(0.012, 0.045)), R.uniform(0.004, 0.007), "GlassBlue", seg=6)
        for k in range(n):                                      # 出水嘴
            t = TAU * k / n + off
            with a.at((r0 * math.cos(t), r0 * math.sin(t), z0 - 0.018), (0, 0, math.degrees(t))):
                a.box((-0.012, 0, 0), (0.05, 0.06, 0.022), s, bevel=0.007, seg=2)
    for i in range(6):                                          # 顶上喷下来的几道弧水
        t = TAU * i / 6
        c, v = math.cos(t), math.sin(t)
        limb(a, [(0.01 * c, 0.01 * v, 1.76), (0.07 * c, 0.07 * v, 1.825), (0.15 * c, 0.15 * v, 1.78), (0.21 * c, 0.21 * v, 1.66), (0.245 * c, 0.245 * v, 1.48)], 0.006, 0.004, "GlassBlue", seg=6, steps=3, rough=0.4)
    fall(0.395, 1.484, 0.56, 1.066, 8, 0.2, 0.0085)
    fall(0.850, 1.078, 1.06, 0.315, 12, 0.0, 0.0110)
    for k in range(6):                                          # 池沿里的铜喷嘴
        t = TAU * k / 6 + 0.26
        a.cyl((1.16 * math.cos(t), 1.16 * math.sin(t), 0.28), (1.15 * math.cos(t), 1.15 * math.sin(t), 0.345), 0.012, "Copper", seg=10, r2=0.009)
    for yaw in (0, 45, 90, 135):
        a.hit(-1.48, 1.48, -0.60, 0.60, 0.0, 0.41, rot=(0, 0, yaw))
    a.hit_capsule((0, 0, 0.45), (0, 0, 1.55), 0.16)
    a.hit(-0.60, 0.60, -0.60, 0.60, 0.92, 1.08)


@asset("Sculpture_A", (1.00, 1.00, 2.20))
def sculpture_a(a):
    """拉丝不锈钢扭环，立在黑花岗岩座上。"""
    a.box((0, 0, 0.04), (1.00, 1.00, 0.08), "Granite", bevel=0.008, seg=2)
    a.box((0, 0, 0.335), (0.66, 0.66, 0.51), "GraniteDark", bevel=0.010, seg=2, grain="z")
    a.box((0, 0, 0.600), (0.72, 0.72, 0.035), "GraniteDark", bevel=0.006, seg=2)
    a.box((0.3315, 0, 0.36), (0.006, 0.30, 0.17), "Brass", bevel=0.002)                                # 铭牌
    for i in range(3):
        a.box((0.3350, -0.02 if i else 0, 0.405 - i * 0.042), (0.002, 0.17 if i else 0.20, 0.010 if i else 0.018), "SteelDark", bevel=0.0)
    for s in (-1, 1):
        for q in (-1, 1):
            bolt(a, (0.3345, s * 0.135, 0.36 + q * 0.070), "+x", 0.005, "SteelDark", 0.003)
    a.cyl((0, 0, 0.615), (0, 0, 0.64), 0.13, "SteelDark", seg=40, bevel=0.004)
    for k in range(6):
        t = TAU * k / 6
        bolt(a, (0.108 * math.cos(t), 0.108 * math.sin(t), 0.64), "+z", 0.010, "Steel", 0.008)

    def ribbon(N, fn, half, thick, twist, mat, phase=0.0):      # 扁带沿闭合曲线走，截面边走边扭
        P = [Vector(fn(TAU * i / N)) for i in range(N)]
        sec = rounded_rect(2 * half, thick, thick * 0.35, 3)
        rings = []
        ctr = sum(P, Vector()) / N
        for i in range(N):
            t = (P[(i + 1) % N] - P[i - 1]).normalized()
            out = P[i] - ctr
            out = (out - t * out.dot(t)).normalized()
            b = t.cross(out)
            q = twist * TAU * i / N + phase
            u, v = out * math.cos(q) + b * math.sin(q), b * math.cos(q) - out * math.sin(q)
            rings.append([P[i] + v * x + u * y for x, y in sec])
        loft(a, rings, mat, closed=True, smooth=50.0)
    zc = 1.36
    ribbon(150, lambda t: (0.10 * math.sin(2 * t), 0.335 * math.cos(t) * (1 + 0.12 * math.sin(t)), zc + 0.64 * math.sin(t)), 0.115, 0.034, 1.0, "Steel", 0.4)
    ribbon(120, lambda t: (0.270 * math.cos(t), 0.12 * math.sin(2 * t) + 0.03, zc - 0.06 + 0.40 * math.sin(t)), 0.060, 0.026, -1.0, "Copper", 1.2)
    a.cyl((0, 0, 0.63), (0, 0, 0.80), 0.055, "Steel", seg=28, r2=0.040, bevel=0.004)
    a.hit(-0.50, 0.50, -0.50, 0.50, 0.0, 0.08)
    a.hit(-0.36, 0.36, -0.36, 0.36, 0.08, 0.62)
    a.hit(-0.20, 0.20, -0.36, 0.36, 0.62, 2.10)


@asset("Sculpture_B", (1.20, 1.20, 1.90))
def sculpture_b(a):
    """圆润的抽象石雕：穿了偏心圆洞的大石片，洞里托着一颗石球。"""
    a.box((0, 0, 0.05), (1.20, 1.20, 0.10), "StoneGrey", bevel=0.010, seg=2)
    a.prism(rounded_rect(0.86, 0.94, 0.10, 5), 0.30, "StoneDark", plane="xy", offset=0.25, bevel=0.016, seg=3, smooth=50)

    def carve(add, cut, voxel=0.030, tris=5200, mat="Granite"):  # 椭球并起来再挖，体素重建+抹平
        def body(specs, name):
            bm = bmesh.new()
            for c, r, rot in specs:
                t = bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1.0)["verts"]
                m = Matrix.Translation(c) @ flib.euler(rot) @ Matrix.Diagonal((*r, 1))
                bmesh.ops.transform(bm, matrix=m, verts=t)
            me = bpy.data.meshes.new(name)
            bm.to_mesh(me)
            bm.free()
            ob = bpy.data.objects.new(name, me)
            bpy.context.scene.collection.objects.link(ob)
            return ob
        ob, hole = body(add, "carve"), body(cut, "hole")
        r = ob.modifiers.new("r", "REMESH")
        r.mode, r.voxel_size = "VOXEL", voxel
        b = ob.modifiers.new("b", "BOOLEAN")
        b.operation, b.object, b.solver = "DIFFERENCE", hole, "EXACT"
        r = ob.modifiers.new("r2", "REMESH")
        r.mode, r.voxel_size = "VOXEL", voxel * 0.75
        s = ob.modifiers.new("s", "SMOOTH")
        s.factor, s.iterations = 0.5, 22
        d = ob.modifiers.new("d", "DECIMATE")
        ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
        d.ratio = min(1.0, tris / max(1, len(ev.data.polygons) * 2))
        ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
        bm = bmesh.new()
        bm.from_mesh(ev.data)
        for x in (ob, hole):
            bpy.data.objects.remove(x, do_unlink=True)
        for l in list(bm.loops.layers.uv):
            bm.loops.layers.uv.remove(l)
        bm.normal_update()
        a.box_uv(bm, "z")
        a.merge(bm, mat, 180.0)
    carve([((0.0, 0.0, 1.13), (0.185, 0.56, 0.76), (-9, 0, 0)), ((0.0, -0.04, 0.50), (0.215, 0.30, 0.16), (0, 0, 0))], [((0.0, 0.10, 1.30), (0.60, 0.265, 0.290), (-9, 0, 0))], voxel=0.028, tris=9000)
    a.sphere((0.0, 0.085, 1.150), 0.150, "Marble", seg=40)
    a.hit(-0.60, 0.60, -0.60, 0.60, 0.0, 0.10)
    a.hit(-0.43, 0.43, -0.47, 0.47, 0.10, 0.40)
    a.hit(-0.18, 0.18, -0.42, 0.42, 0.40, 1.85)
    a.hit(-0.17, 0.17, -0.54, 0.54, 0.75, 1.50)


@asset("Flagpole", (0.60, 2.40, 5.00))
def flagpole(a):
    """三根一组的旗杆(中间高)，石座，纯色旗子微微垂着。"""
    masonry(a, BOX4(0.275, 1.175), 0.0, 2, 0.110, 0.14, 0.45, ("Granite",), gap=0.005, bevel=0.006, seg=2)
    a.box((0, 0, 0.12), (0.30, 2.10, 0.19), "StoneDark", bevel=0.0)
    a.prism(rounded_rect(0.60, 2.40, 0.012, 2), 0.050, "GraniteDark", plane="xy", offset=0.245, bevel=0.008, seg=2, grain="y")
    z0 = 0.270
    for y, top, m, seed in ((-0.80, 4.62, "CanvasBlue", 1.0), (0.0, 4.93, "CottonRed", 4.0), (0.80, 4.62, "CanvasGreen", 8.0)):
        a.cyl((0, y, z0), (0, y, z0 + 0.018), 0.115, "Steel", seg=32, bevel=0.003)
        for k in range(6):
            t = TAU * k / 6
            bolt(a, (0.092 * math.cos(t), y + 0.092 * math.sin(t), z0 + 0.018), "+z", 0.010, "Steel", 0.010)
        a.lathe([(0.075, 0.016), (0.062, 0.035), (0.048, 0.10), (0.046, 0.13)], "Steel", seg=28, center=(0, y, z0), smooth=60)
        a.cyl((0, y, z0 + 0.01), (0, y, top), 0.040, "Steel", seg=24, r2=0.022)
        a.lathe([(0.022, 0), (0.034, 0.004), (0.034, 0.018), (0.016, 0.024), (0.014, 0.034)], "Steel", seg=20, center=(0, y, top - 0.005), smooth=40)
        a.sphere((0, y, top + 0.058), 0.036, "Gold", seg=18)
        zt = top - 0.07                                         # 旗：上沿贴杆，尾端往下垂
        W, H = 0.95, 0.64
        nu, nv = 30, 16
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        g = {}
        for side in (0, 1):
            for j in range(nv + 1):
                for i in range(nu + 1):
                    u, v = i / nu, j / nv
                    # 横向只展开一半，其余变成竖褶
                    yy = 0.030 + 0.375 * (u ** 0.85) * (1 - 0.10 * math.sin(v * 2.5))
                    zz = zt - v * H - 0.52 * u ** 1.6 * (1 - 0.35 * v) + 0.015 * math.sin(u * 9 + v * 2 + seed)
                    xx = (0.060 * math.sin(u * 13 + v * 1.6 + seed) + 0.025 * math.sin(u * 23 - v * 2.4 + seed)) * min(1, u * 3.0)
                    g[side, j, i] = bm.verts.new((xx + (side - 0.5) * 0.004, y + yy, zz))
        for side in (0, 1):
            for j in range(nv):
                for i in range(nu):
                    q = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
                    q = q if side == 0 else q[::-1]
                    f = bm.faces.new([g[(side, *p)] for p in q])
                    for l, (p, o) in zip(f.loops, q):
                        l[uv].uv = (o / nu * W, p / nv * H)
        edge = [(0, i) for i in range(nu)] + [(j, nu) for j in range(nv)] + [(nv, i) for i in range(nu, 0, -1)] + [(j, 0) for j in range(nv, 0, -1)]
        for p, q in zip(edge, edge[1:] + edge[:1]):
            f = bm.faces.new([g[(0, *p)], g[(0, *q)], g[(1, *q)], g[(1, *p)]])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        a.merge(bm, m, 100.0)
        a.cyl((0, y + 0.030, zt - H - 0.012), (0, y + 0.030, zt + 0.012), 0.0065, "Canvas", seg=8)        # 旗绳套边
        for z in (zt - 0.015, zt - H * 0.5, zt - H + 0.015):
            a.tube([(0, y - 0.030, z), (0.030, y, z), (0, y + 0.034, z), (-0.030, y, z)], 0.0035, "Steel", seg=6, closed=True, fillet=0.02)
        r = 0.046                                               # 升旗绳+羊角扣
        a.tube([(r, y, 1.22), (r - 0.018, y, zt)], 0.0035, "Canvas", seg=5, caps=False)
        a.tube([(r, y + 0.012, 1.22), (r - 0.018, y + 0.008, zt)], 0.0035, "Canvas", seg=5, caps=False)
        a.box((0.044, y, 1.18), (0.020, 0.022, 0.045), "Steel", bevel=0.004)
        a.rod((0.058, y, 1.11), (0.058, y, 1.25), 0.007, "Steel", seg=10)
    a.hit(-0.30, 0.30, -1.20, 1.20, 0.0, 0.27)
    for y in (-0.80, 0.0, 0.80):
        a.hit_capsule((0, y, 0.35), (0, y, 4.6), 0.045)


@asset("YardLamp", (0.40, 0.40, 3.00))
def yard_lamp(a):
    """庭院灯：方杆收腰，四面透光的方灯笼头。"""
    m = "MetalDark"
    a.box((0, 0, 0.04), (0.30, 0.30, 0.08), "Granite", bevel=0.008, seg=2)
    a.box((0, 0, 0.088), (0.24, 0.24, 0.016), m, bevel=0.003)
    for sx in (-1, 1):
        for sy in (-1, 1):
            bolt(a, (sx * 0.098, sy * 0.098, 0.096), "+z", 0.010, "Steel", 0.012)
    a.box((0, 0, 0.26), (0.150, 0.150, 0.34), m, bevel=0.008, seg=2, grain="z")
    a.box((0, 0, 0.440), (0.170, 0.170, 0.022), m, bevel=0.005)
    a.box((0.0762, 0, 0.26), (0.004, 0.095, 0.20), m, bevel=0.0015)                                    # 检修门
    a.cyl((0.078, 0.032, 0.26), (0.082, 0.032, 0.26), 0.007, "Steel", seg=12)
    a.box((0, 0, 1.28), (0.085, 0.085, 1.68), m, bevel=0.010, seg=3, grain="z")
    for z in (0.52, 2.00):
        a.box((0, 0, z), (0.105, 0.105, 0.018), "Brass", bevel=0.004)
    for yaw in (0, 90, 180, 270):                               # 杆顶四片牛腿
        with a.at(rot=(0, 0, yaw)):
            a.prism([(0.040, 1.96), (0.055, 2.02), (0.095, 2.085), (0.150, 2.118), (0.150, 2.135), (0.040, 2.135)], 0.022, m, plane="xz", bevel=0.003)
    a.box((0, 0, 2.145), (0.330, 0.330, 0.026), m, bevel=0.006, seg=2)
    a.box((0, 0, 2.170), (0.300, 0.300, 0.026), m, bevel=0.004)
    a.box((0, 0, 2.440), (0.236, 0.236, 0.516), "LampShade", bevel=0.010, seg=2, grain="z")               # 外罩(微亮)
    for yaw in (0, 90, 180, 270):
        with a.at(rot=(0, 0, yaw)):
            a.box((0.1190, 0, 2.440), (0.006, 0.150, 0.400), "LightPanel", bevel=0.002, grain="z")          # 亮面
            for s in (-1, 1):
                a.box((0.128, s * 0.052, 2.44), (0.014, 0.010, 0.516), m, bevel=0.002, grain="z")
            for z in (2.29, 2.59):
                a.box((0.129, 0, z), (0.012, 0.236, 0.010), m, bevel=0.002)
            a.box((0.128, 0.128, 2.44), (0.026, 0.026, 0.530), m, bevel=0.004, grain="z")
    a.box((0, 0, 2.712), (0.300, 0.300, 0.030), m, bevel=0.005)
    rows = []
    for h, z in ((0.200, 2.726), (0.200, 2.744), (0.130, 2.800), (0.070, 2.845), (0.048, 2.890), (0.048, 2.905)):
        rows.append(rect_ring(-h, h, -h, h, z))
    loft(a, rows, m, smooth=25.0)
    a.lathe([(0.046, 2.90), (0.030, 2.915), (0.022, 2.93), (0.034, 2.95), (0.030, 2.975), (0.010, 2.995), (0, 3.0)], "Brass", seg=20, smooth=50)
    a.hit(-0.15, 0.15, -0.15, 0.15, 0.0, 0.45)
    a.hit(-0.05, 0.05, -0.05, 0.05, 0.45, 2.08)
    a.hit(-0.17, 0.17, -0.17, 0.17, 2.08, 2.85)


@asset("BollardLight", (0.20, 0.20, 0.80))
def bollard_light(a):
    """草坪灯：圆柱，百叶式灯头。"""
    m = "MetalDark"
    a.cyl((0, 0, 0), (0, 0, 0.014), 0.100, m, seg=36, bevel=0.003)
    for k in range(4):
        t = TAU * k / 4 + math.pi / 4
        bolt(a, (0.084 * math.cos(t), 0.084 * math.sin(t), 0.014), "+z", 0.007, "Steel", 0.007)
    a.cyl((0, 0, 0.012), (0, 0, 0.565), 0.066, m, seg=36, bevel=0.004)
    a.lathe([(0.066, 0.02), (0.073, 0.022), (0.073, 0.05), (0.066, 0.055)], m, seg=36)
    a.lathe([(0.0660, 0.515), (0.0675, 0.517), (0.0675, 0.533), (0.0660, 0.535)], "Brass", seg=36)
    a.cyl((0, 0, 0.56), (0, 0, 0.745), 0.040, "LightPanel", seg=28)
    for i in range(5):                                          # 挡光环片：外沿向下
        z = 0.585 + i * 0.033
        a.lathe([(0.043, z + 0.011), (0.071, z - 0.002), (0.075, z - 0.001), (0.075, z + 0.003), (0.072, z + 0.004), (0.043, z + 0.017)], m, seg=36, smooth=40)
    for k in range(3):
        t = TAU * k / 3 + 0.5
        a.cyl((0.058 * math.cos(t), 0.058 * math.sin(t), 0.56), (0.058 * math.cos(t), 0.058 * math.sin(t), 0.75), 0.0055, m, seg=10)
    a.lathe([(0, 0.742), (0.074, 0.742), (0.078, 0.748), (0.078, 0.768), (0.070, 0.780), (0.035, 0.795), (0, 0.80)], m, seg=40, smooth=40)
    a.hit(-0.07, 0.07, -0.07, 0.07, 0.0, 0.80)


@asset("BollardRow", (0.20, 2.40, 0.80))
def bollard_row(a):
    """四根不锈钢隔离柱，黄色反光带，间距0.73米，人能穿过去。"""
    for k in range(4):
        y = -1.10 + k * 2.20 / 3
        a.cyl((0, y, 0), (0, y, 0.010), 0.100, "Steel", seg=36, bevel=0.003)
        for i in range(4):
            t = TAU * i / 4 + math.pi / 4
            bolt(a, (0.081 * math.cos(t), y + 0.081 * math.sin(t), 0.010), "+z", 0.009, "SteelDark", 0.009)
        a.lathe([(0.076, 0.009), (0.062, 0.018), (0.0575, 0.032)], "Steel", seg=36, center=(0, y, 0), smooth=60)
        a.lathe([(0.057, 0.01), (0.057, 0.765), (0.0535, 0.783), (0.044, 0.795), (0.025, 0.80), (0, 0.80)], "Steel", seg=36, center=(0, y, 0), smooth=40)
        for z0, z1, m in ((0.585, 0.655, "PlasticYellow"), (0.470, 0.540, "PlasticYellow")):
            a.lathe([(0.0568, z0), (0.0582, z0 + 0.002), (0.0582, z1 - 0.002), (0.0568, z1)], m, seg=36, center=(0, y, 0))
        a.lathe([(0.0568, 0.715), (0.0600, 0.718), (0.0600, 0.734), (0.0568, 0.737)], "SteelDark", seg=36, center=(0, y, 0))
        a.hit_capsule((0, y, 0.06), (0, y, 0.74), 0.060)


@asset("SignTotem", (0.30, 0.90, 2.00))
def sign_totem(a):
    """立式导视牌：深色金属板身，侧边亮色翼，正反两面都有内容。"""
    a.box((0, 0, 0.03), (0.30, 0.90, 0.06), "GraniteDark", bevel=0.006, seg=2)
    a.box((0, 0.04, 0.08), (0.17, 0.72, 0.05), "SteelDark", bevel=0.004)
    a.box((0, 0.04, 1.03), (0.130, 0.70, 1.86), "MetalDark", bevel=0.008, seg=2, grain="z")
    a.box((0, -0.355, 1.05), (0.090, 0.075, 1.90), "MetalTeal", bevel=0.006, seg=2, grain="z")          # 侧翼，比板身高一点
    a.box((0, 0.04, 1.972), (0.145, 0.715, 0.024), "Steel", bevel=0.004)
    for yaw in (0, 180):
        with a.at(rot=(0, 0, yaw)):
            y = 0.04 if yaw == 0 else -0.04
            x = 0.0655
            for s in (-1, 1):                                   # 面板缝
                a.box((x, y + s * 0.335, 1.03), (0.003, 0.004, 1.80), "Black", bevel=0.0)
            rim(a, x - 0.002, x + 0.008, y - 0.31, y + 0.31, 1.14, 1.66, 0.014, "Steel")
            crop(a, "Signs/map", (0.02, 0.18, 0.98, 0.98), (x + 0.002, y, 1.40), 0.592, 0.492)
            a.cyl((x + 0.003, y + 0.06, 1.37), (x + 0.006, y + 0.06, 1.37), 0.014, "PlasticRed", seg=16)   # 当前位置
            a.box((x + 0.002, y - 0.20, 1.80), (0.005, 0.15, 0.15), "MetalTeal", bevel=0.002)            # 图标：i
            a.box((x + 0.005, y - 0.20, 1.785), (0.004, 0.020, 0.065), "MetalWhite", bevel=0.001)
            a.cyl((x + 0.003, y - 0.20, 1.842), (x + 0.007, y - 0.20, 1.842), 0.013, "MetalWhite", seg=16, bevel=0.0005)
            for k, w in enumerate((0.32, 0.24)):
                a.box((x + 0.001, y - 0.08 + w / 2, 1.835 - k * 0.062), (0.003, w, 0.026 - 0.008 * k), "MetalWhite", bevel=0.0008)
            for k, t in enumerate(("Signs/sign3", "Signs/sign4")):
                a.picture(t, (x + 0.006, y, 0.975 - k * 0.175), 0.60, 0.143, thick=0.005, back="MetalGrey")
            for k in range(3):
                a.box((x + 0.001, y - 0.215 + k * 0.215, 0.575), (0.003, 0.15, 0.15), ("MetalTeal", "MetalGrey", "MetalOrange")[k], bevel=0.001)
                a.box((x + 0.001, y - 0.215 + k * 0.215, 0.470), (0.003, 0.15, 0.016), "MetalWhite", bevel=0.0005)
    a.hit(-0.15, 0.15, -0.45, 0.45, 0.0, 0.10)
    a.hit(-0.075, 0.075, -0.395, 0.395, 0.10, 2.0)


@asset("NoticeBoardOut", (0.35, 1.80, 2.00))
def notice_board_out(a):
    """室外宣传栏：两根立柱，展框，小坡顶。正反两面。"""
    m = "MetalDark"
    for s in (-1, 1):
        y = s * 0.80
        a.box((0, y, 0.008), (0.24, 0.16, 0.016), "Steel", bevel=0.003)
        for q in (-1, 1):
            for k in (-1, 1):
                bolt(a, (q * 0.095, y + k * 0.055, 0.016), "+z", 0.010, "SteelDark", 0.010)
        a.box((0, y, 0.95), (0.080, 0.080, 1.87), m, bevel=0.006, seg=2, grain="z")
        a.prism([(-0.09, 0.016), (0.09, 0.016), (0.04, 0.13), (-0.04, 0.13)], 0.010, m, plane="xz", offset=y, bevel=0.002)
    a.box((0, 0, 0.500), (0.050, 1.52, 0.050), m, bevel=0.004)
    a.box((0, 0, 1.175), (0.070, 1.52, 1.18), "MetalGrey", bevel=0.004, grain="y")
    for yaw in (0, 180):
        with a.at(rot=(0, 0, yaw)):
            x = 0.035
            rim(a, x - 0.004, x + 0.024, -0.758, 0.758, 0.590, 1.760, 0.045, "Alu")
            a.box((x + 0.002, 0, 1.175), (0.006, 1.43, 1.085), "Plywood", bevel=0.0)
            if yaw == 0:
                a.picture("Posters/notice", (x + 0.0065, 0.0, 1.175), 1.42, 1.075)
                for y, z, w, h, t, r in ((0.585, 0.83, 0.17, 0.235, "Posters/sale", 2), (-0.60, 1.16, 0.14, 0.19, "Books/paper", -3), (0.02, 1.17, 0.20, 0.15, "Books/paper", 4)):
                    with a.at((x + 0.009, y, z), (r, 0, 0)):
                        a.picture(t, (0, 0, 0), w, h, thick=0.001, back="Wax")
                        a.sphere((0.001, 0, h / 2 - 0.014), 0.007, "PlasticRed", seg=8)
            else:
                for i, t in enumerate(("Posters/spa", "Posters/art1", "Posters/sale", "Posters/art3")):
                    a.picture(t, (x + 0.008, -0.525 + i * 0.35, 1.22), 0.31, 0.31 * (352 / 256 if i % 2 == 0 else 320 / 256), thick=0.002, back="Wax")
                a.box((x + 0.006, 0, 0.80), (0.004, 1.30, 0.10), "MetalTeal", bevel=0.001)
            for z in (0.75, 1.60):                              # 框上锁扣
                a.cyl((x + 0.022, 0.735, z), (x + 0.030, 0.735, z), 0.011, "Steel", seg=14)
            a.box((x + 0.040, 0, 1.735), (0.050, 1.40, 0.022), m, bevel=0.004)                            # 灯槽
            a.box((x + 0.042, 0, 1.7235), (0.026, 1.34, 0.004), "LightPanel", bevel=0.0)
    a.box((0, 0, 1.800), (0.060, 1.70, 0.070), m, bevel=0.004)
    for s in (-1, 1):                                           # 坡顶两片+屋脊
        with a.at((s * 0.0875, 0, 1.895), (0, s * 33, 0)):
            a.box((0, 0, 0), (0.210, 1.80, 0.016), "MetalTeal", bevel=0.004)
            for i in range(7):
                a.box((0, -0.87 + i * 0.29, 0.014), (0.205, 0.018, 0.016), "MetalTeal", bevel=0.004)
        for y in (-0.80, 0.80):
            a.tube([(0.0, y, 1.80), (s * 0.155, y, 1.835)], None, m, flat=(0.030, 0.030))
    a.cyl((0, -0.90, 1.962), (0, 0.90, 1.962), 0.024, "MetalTeal", seg=16)
    for y in (-0.80, 0.80):
        a.box((0, y, 1.89), (0.05, 0.05, 0.12), m, bevel=0.003)
    a.hit(-0.075, 0.075, -0.84, 0.84, 0.48, 1.84)
    a.hit(-0.17, 0.17, -0.90, 0.90, 1.84, 1.98)
    for s in (-1, 1):
        a.hit(-0.10, 0.10, s * 0.80 - 0.07, s * 0.80 + 0.07, 0.0, 0.48)


# ------------------------------------------------------------------ 生活设施
def bike(a, x, y, paint, rot=0.0, steer=0.0, basket=True, lean=0.0):
    """自行车，车头朝-X，(x,y)是两轮着地点中间。长1.70。"""
    with a.at((x, y, 0), (lean, 0, rot)):
        r, wb = 0.318, 0.515

        def wheel(cx):
            with a.at((cx, 0, r), (90, 0, 0)):
                a.lathe([(r - 0.028, -0.010), (r - 0.012, -0.017), (r - 0.003, -0.011), (r, 0.0), (r - 0.003, 0.011), (r - 0.012, 0.017), (r - 0.028, 0.010)], "Rubber", seg=40, smooth=80)
                a.lathe([(r - 0.042, 0.0), (r - 0.036, -0.012), (r - 0.026, -0.012), (r - 0.026, 0.012), (r - 0.036, 0.012), (r - 0.042, 0.0)], "Chrome", seg=40, smooth=40)
                a.cyl((0, 0, -0.045), (0, 0, 0.045), 0.016, "Chrome", seg=12)
                with coarse(a):
                    for k in range(16):
                        t = TAU * k / 16
                        o = t + (0.35 if k % 2 else -0.35)
                        s = 0.028 if k % 4 < 2 else -0.028
                        a.tube([(0.015 * math.cos(o), 0.015 * math.sin(o), s), ((r - 0.038) * math.cos(t), (r - 0.038) * math.sin(t), 0)], 0.0014, "Chrome", seg=3, caps=False)
        wheel(wb)
        bb, seat, head0, head1 = Vector((0.075, 0, 0.275)), Vector((0.215, 0, 0.72)), Vector((-0.365, 0, 0.60)), Vector((-0.335, 0, 0.745))
        hd = (head1 - head0).normalized()
        sd = (seat - bb).normalized()
        for p, q, w in ((bb, seat, 0.0155), (bb, head0, 0.0185), (seat - sd * 0.08, head1 - hd * 0.02, 0.0155), (head0 - hd * 0.02, head1 + hd * 0.015, 0.020)):
            a.tube([p, q], w, paint, seg=10)
        ax = Vector((wb, 0, r))
        for s in (-1, 1):                                       # 后叉
            o = Vector((0, s * 0.052, 0))
            a.tube([bb + Vector((0.02, s * 0.025, 0)), bb + Vector((0.10, s * 0.050, 0.008)), ax + o], 0.009, paint, seg=8, fillet=0.03)
            a.tube([seat - Vector((0.015, -s * 0.012, 0.07)), ax + o], 0.008, paint, seg=8)
            a.cyl(ax + o * 0.9, ax + o * 1.25, 0.012, "Steel", seg=8)
        a.cyl(bb - Vector((0, 0.04, 0)), bb + Vector((0, 0.04, 0)), 0.023, paint, seg=14)
        top = seat + sd * 0.135                                 # 座管、鞍座
        a.tube([seat - sd * 0.02, top], 0.0125, "Chrome", seg=10)
        a.cyl(seat - sd * 0.015, seat + sd * 0.012, 0.0205, "Steel", seg=12)
        rings = []
        for q, w, z, h in ((0.135, 0.020, 0.000, 0.018), (0.125, 0.075, 0.006, 0.030), (0.085, 0.090, 0.008, 0.038), (0.02, 0.060, 0.002, 0.034), (-0.06, 0.028, 0.000, 0.028), (-0.125, 0.018, -0.002, 0.020), (-0.135, 0.008, -0.005, 0.010)):
            rings.append([top + Vector((q, u * w * 2, z + v * h + 0.012)) for u, v in ((-0.5, -0.5), (0.5, -0.5), (0.5, 0.1), (0.30, 0.5), (-0.30, 0.5), (-0.5, 0.1))])
        loft(a, rings, "PlasticBlack", smooth=70.0)
        with a.at(tuple(head0), (0, 0, steer)):                 # 车把连前轮一起转，局部原点在车头管下端
            H = head0
            st = head1 + hd * 0.10 - H
            ax0 = Vector((-wb, 0, r)) - H
            crn = -hd * 0.030
            for s in (-1, 1):
                a.tube([crn + Vector((0, 0, 0)), crn + Vector((-0.010, s * 0.046, -0.02)), crn.lerp(ax0, 0.6) + Vector((0.012, s * 0.050, 0)), ax0 + Vector((0, s * 0.050, 0))], 0.010, paint, seg=8, fillet=0.03)
                a.cyl(ax0 + Vector((0, s * 0.045, 0)), ax0 + Vector((0, s * 0.062, 0)), 0.012, "Steel", seg=8)
            a.tube([head1 - H, st], 0.0125, "Chrome", seg=10)
            bar = [st + Vector((bx, s * by, bz)) for bx, by, bz, s in ((0.16, 0.275, 0.030, -1), (0.05, 0.245, 0.035, -1), (0.0, 0.11, 0.02, -1), (-0.01, 0, 0.0, 1), (0.0, 0.11, 0.02, 1), (0.05, 0.245, 0.035, 1), (0.16, 0.275, 0.030, 1))]
            a.tube(catmull(bar, 4), 0.0105, "Chrome", seg=8)
            for s, e in ((-1, bar[0]), (1, bar[-1])):           # 把套、刹把
                a.tube([e + Vector((0.005, 0, 0)), e + Vector((-0.095, -s * 0.022, 0.004))], 0.0155, "Rubber", seg=10)
                a.tube([e + Vector((-0.10, -s * 0.030, -0.005)), e + Vector((-0.06, -s * 0.004, -0.030)), e + Vector((0.0, s * 0.006, -0.035))], 0.0045, "Chrome", seg=6)
            with a.at((0, 0, -H.z)):
                wheel(-wb - H.x)
                a.tube([(-wb - H.x + (r + 0.018) * math.cos(t), 0, r + (r + 0.018) * math.sin(t)) for t in [math.radians(28 + 12 * k) for k in range(12)]], None, paint, flat=(0.046, 0.003))
            a.box(((crn.x + ax0.x) / 2 + 0.085, 0, r + r + 0.016 - H.z), (0.035, 0.020, 0.012), "Steel", bevel=0.003)
            if basket:                                          # 车筐：钢丝网
                c = st + Vector((-0.175, 0, -0.085))
                with coarse(a):
                    for k in range(6):
                        z = k / 5
                        hx, hy = 0.095 + 0.025 * z, 0.125 + 0.030 * z
                        a.tube([c + Vector((px * hx, py * hy, -0.09 + 0.19 * z)) for px, py in ((-1, -1), (1, -1), (1, 1), (-1, 1))], 0.0045 if k == 5 else 0.0022, "MetalBlack", seg=5, closed=True)
                    for px, py in [(i / 3, s) for i in range(-3, 4) for s in (-1, 1)] + [(s, i / 4) for i in range(-3, 4) for s in (-1, 1)]:
                        a.tube([c + Vector((px * 0.095, py * 0.125, -0.09)), c + Vector((px * 0.12, py * 0.155, 0.10))], 0.0018, "MetalBlack", seg=3, caps=False)
                    for i in range(-3, 4):
                        a.tube([c + Vector((-0.095, i * 0.036, -0.09)), c + Vector((0.095, i * 0.036, -0.09))], 0.0018, "MetalBlack", seg=3, caps=False)
                a.tube([c + Vector((0.10, 0, -0.02)), st + Vector((-0.005, 0, -0.04))], 0.007, "Steel", seg=6)
        # 后泥板、货架、链轮曲柄、脚撑
        a.tube([(wb + (r + 0.018) * math.cos(t), 0, r + (r + 0.018) * math.sin(t)) for t in [math.radians(5 + 13 * k) for k in range(13)]], None, paint, flat=(0.046, 0.003))
        for s in (-1, 1):
            a.tube([(0.200, s * 0.012, 0.665), (0.36, s * 0.055, 0.705), (0.66, s * 0.055, 0.705), (0.70, s * 0.03, 0.705)], 0.0055, "MetalBlack", seg=6, fillet=0.02)
            a.tube([(0.60, s * 0.055, 0.703), (wb + 0.01, s * 0.060, r + 0.015)], 0.0045, "MetalBlack", seg=6)
        for k in range(4):
            a.rod((0.38 + k * 0.085, -0.053, 0.706), (0.38 + k * 0.085, 0.053, 0.706), 0.0045, "MetalBlack", seg=6)
        a.box((0.700, 0, 0.690), (0.010, 0.055, 0.040), "MetalBlack", bevel=0.002)
        a.box((0.710, 0, 0.680), (0.016, 0.06, 0.035), "PlasticRed", bevel=0.004)                        # 尾灯
        for q, rr in ((bb, 0.082), (ax, 0.036)):
            a.cyl(q + Vector((0, 0.046, 0)), q + Vector((0, 0.050, 0)), rr, "Steel", seg=24, bevel=0.001)
        for s in (-1, 1):
            a.tube([bb + Vector((0, 0.048, s * 0.080)), ax + Vector((0, 0.048, s * 0.035))], 0.004, "SteelDark", seg=5)
        ca = Vector((0.12, 0, -0.11))
        for s in (-1, 1):
            a.tube([bb + Vector((0, s * 0.055, 0)), bb + ca * s + Vector((0, s * 0.062, 0))], 0.009, "Steel", seg=8)
            a.box(bb + ca * s + Vector((0, s * 0.108, 0)), (0.085, 0.080, 0.022), "PlasticBlack", bevel=0.004)
        a.cyl(bb - Vector((0, 0.060, 0)), bb + Vector((0, 0.060, 0)), 0.012, "Steel", seg=10)
        a.tube([(0.30, -0.045, 0.285), (0.33, -0.135, 0.012)], 0.0065, "Steel", seg=6)


@asset("BikeRack", (1.70, 2.40, 0.92))
def bike_rack(a):
    """自行车架停四辆车：车头朝-X(-X靠墙)，人从+X面取车。"""
    for x in (-0.75, -0.25):
        a.box((x, 0, 0.022), (0.045, 2.40, 0.044), "Galvanized", bevel=0.004, grain="y")
    for y in (-1.10, 0.0, 1.10):
        a.box((-0.50, y, 0.022), (0.46, 0.040, 0.038), "Galvanized", bevel=0.003)
    ys = (-0.90, -0.30, 0.30, 0.90)
    for y in ys:                                                # 卡轮的半圆管
        for s in (-1, 1):
            pts = [(-0.75, y + s * 0.042, 0.04)] + [(-0.50 - 0.25 * math.cos(t), y + s * 0.042, 0.28 + 0.22 * math.sin(t)) for t in [math.pi * k / 10 for k in range(11)]] + [(-0.25, y + s * 0.042, 0.04)]
            a.tube(pts, 0.011, "Galvanized", seg=8)
    for y, m, st, b, r, l in ((ys[0], "GlossBlue", 2, True, 0.8, 1.0), (ys[1], "MetalWhite", -2, True, -1.0, -1.0), (ys[2], "GlossRed", 1, False, 0.6, 1.2), (ys[3], "GlossMint", -2, True, -0.6, 0.8)):
        bike(a, 0.015, y, m, rot=r, steer=st, basket=b, lean=l)
    a.hit(-0.78, -0.22, -1.20, 1.20, 0.0, 0.09)
    for y in ys:
        a.hit(-0.83, 0.84, y - 0.06, y + 0.06, 0.0, 0.70)
    for y in (ys[0], ys[2]):
        a.hit(-0.60, -0.10, y - 0.26, y + 0.86, 0.70, 0.87)


@asset("ParcelLocker", (0.55, 2.20, 2.00))
def parcel_locker(a):
    """快递柜：中间操作屏，两侧大小格口，顶上雨棚。背面靠墙。"""
    body, door, acc = "MetalGrey", "MetalWhite", "MetalOrange"
    x0, x1 = -0.265, 0.150
    a.span(x0, x1 - 0.02, -1.065, 1.065, 0.0, 0.087, "MetalDark", bevel=0.004)
    a.span(x0, x1, -1.085, 1.085, 0.085, 1.855, body, bevel=0.006)
    hw = 0.235                                                  # 中间控制列半宽
    cw = (1.075 - hw) / 2
    cols = [(-1.075, (0.30, 0.20, 0.20, 0.145, 0.145, 0.145, 0.145, 0.20, 0.265)), (-1.075 + cw, (0.40, 0.265, 0.145, 0.145, 0.10, 0.10, 0.10, 0.10, 0.145, 0.245)),
            (hw, (0.40, 0.20, 0.20, 0.10, 0.10, 0.10, 0.10, 0.145, 0.145, 0.255)), (hw + cw, (0.30, 0.265, 0.145, 0.145, 0.145, 0.145, 0.20, 0.40))]
    for y0, hs in cols:
        s = 1.735 / sum(hs)
        z = 0.100
        for h in hs:
            h *= s
            a.door(x1 - 0.002, y0 + 0.004, y0 + cw - 0.004, z + 0.002, z + h - 0.002, door, thick=0.016, gap=0.0025)
            xx = x1 + 0.014
            a.box((xx, y0 + 0.030, z + h / 2), (0.004, 0.014, h - 0.030), acc, bevel=0.001, seg=1)        # 色条
            a.box((xx + 0.001, y0 + cw - 0.045, z + h / 2), (0.006, 0.030, 0.050 if h > 0.12 else 0.040), "PlasticDark", bevel=0.002, seg=1)
            a.cyl((xx + 0.003, y0 + cw - 0.045, z + h / 2 + 0.010), (xx + 0.006, y0 + cw - 0.045, z + h / 2 + 0.010), 0.004, "LedGreen" if a.rnd.random() < 0.7 else "LedRed", seg=10, bevel=0.0005)
            a.box((xx, y0 + 0.085, z + h / 2), (0.002, 0.050, 0.026), "PlasticGrey", bevel=0.0005, seg=1)                          # 格口号牌
            z += h
    # 控制列
    a.span(x1 - 0.002, x1 + 0.020, -hw + 0.006, hw - 0.006, 0.102, 1.833, "PlasticDark", bevel=0.006, grain="z")
    f = x1 + 0.020
    with a.at((f + 0.010, 0, 1.28), (0, -8, 0)):                # 屏幕略后仰
        a.box((0.002, 0, 0), (0.050, 0.380, 0.300), "PlasticBlack", bevel=0.008, seg=3)
        a.picture("Screens/desk2", (0.0278, 0, 0.0), 0.345, 0.225)
    a.box((f + 0.012, 0, 1.045), (0.034, 0.20, 0.085), "Steel", bevel=0.005)                             # 扫码窗
    a.box((f + 0.029, 0, 1.045), (0.004, 0.13, 0.045), "Black", bevel=0.001)
    a.box((f + 0.0315, 0, 1.045), (0.002, 0.10, 0.004), "LedRed", bevel=0.0)
    crop(a, "Goods/label", (0.10, 0.02, 0.90, 0.31), (f + 0.0035, 0, 1.545), 0.34, 0.085, thick=0.003)
    a.cyl((f - 0.002, 0, 1.70), (f + 0.012, 0, 1.70), 0.028, "PlasticBlack", seg=24)                     # 摄像头
    a.cyl((f + 0.010, 0, 1.70), (f + 0.014, 0, 1.70), 0.013, "GlassDark", seg=16)
    louvers(a, f + 0.012, -0.15, 0.15, 0.22, 0.42, 8, "PlasticGrey", depth=0.010, ang=35)
    rim(a, f - 0.002, f + 0.014, -0.16, 0.16, 0.21, 0.43, 0.012, "PlasticGrey")
    a.picture("Goods/boxmark", (f + 0.0035, 0, 0.74), 0.24, 0.16, thick=0.003)
    # 雨棚
    a.span(x0, x1 + 0.005, -1.095, 1.095, 1.853, 1.915, "MetalDark", bevel=0.005)
    with a.at((0.005, 0, 1.945), (0, 3.5, 0)):
        a.box((0, 0, 0), (0.540, 2.20, 0.040), "MetalDark", bevel=0.008, seg=2)
        a.box((0.273, 0, 0), (0.012, 2.20, 0.050), acc, bevel=0.004)
    for y in (-1.02, 1.02):
        a.prism([(x1 - 0.02, 1.80), (x1 - 0.02, 1.925), (0.255, 1.925)], 0.012, "MetalDark", plane="xz", offset=y, bevel=0.002)
    a.box((0.215, 0, 1.906), (0.035, 1.90, 0.016), "LightCool", bevel=0.003)
    a.hit(-0.27, 0.18, -1.10, 1.10, 0.0, 1.90)
    a.hit(-0.27, 0.275, -1.10, 1.10, 1.90, 2.0)


@asset("RecycleStation", (0.80, 2.40, 1.50))
def recycle_station(a):
    """四分类垃圾站：四个投口箱体(蓝绿红灰)，背板挑出顶棚。背面靠墙。"""
    x0, x1 = -0.360, 0.230
    for y in (-1.165, 1.165):                                   # 两侧框柱
        a.box((x0 + 0.03, y, 0.715), (0.060, 0.050, 1.43), "MetalDark", bevel=0.005, grain="z")
    a.span(x0, x0 + 0.03, -1.145, 1.145, 0.07, 1.40, "MetalGrey", bevel=0.003)
    a.span(x0 + 0.005, x1 - 0.03, -1.145, 1.145, 0.0, 0.077, "MetalDark", bevel=0.004)
    kinds = (("MetalBlue", "Signs/recycle"), ("MetalGreen", None), ("MetalRed", None), ("SteelDark", "Signs/trash"))
    w = 0.565
    for k, (m, tile) in enumerate(kinds):
        y = -0.8625 + k * 0.575
        a.span(x0 + 0.03, x1, y - w / 2, y + w / 2, 0.075, 0.93, m, bevel=0.010, seg=2, grain="z")
        a.prism([(x1 - 0.004, 0.915), (x1 - 0.004, 0.932), (x0 + 0.215, 1.040), (x0 + 0.031, 1.040), (x0 + 0.031, 0.915)], w - 0.006, m, plane="xz", offset=y, bevel=0.008, seg=2, grain="y", smooth=25)      # 斜盖
        rim(a, x1 - 0.002, x1 + 0.0015, y - w / 2 + 0.022, y + w / 2 - 0.022, 0.110, 0.880, 0.005, "Black", bevel=0.0)         # 门缝
        a.box((x1 + 0.003, y, 0.760), (0.012, 0.400, 0.175), "Steel", bevel=0.004)
        if k == 0:                                              # 可回收：圆孔
            a.cyl((x1 + 0.007, y, 0.760), (x1 + 0.0105, y, 0.760), 0.068, "Black", seg=32, bevel=0.0)
            a.lathe([(0.066, 0), (0.078, 0), (0.078, 0.008), (0.070, 0.010), (0.066, 0.002)], "PlasticBlack", seg=32, matrix=flib.frame((x1 + 0.007, y, 0.760), (1, 0, 0)))
        else:                                                   # 推板
            a.box((x1 + 0.008, y, 0.760), (0.005, 0.350, 0.128), "Black", bevel=0.0)
            with a.at((x1 + 0.013, y, 0.818), (0, -5, 0)):
                a.box((0.002, 0, -0.056), (0.006, 0.335, 0.108), "Alu", bevel=0.002)
                a.box((0.008, 0, -0.096), (0.012, 0.16, 0.014), "PlasticBlack", bevel=0.003)
        a.cyl((x1, y + 0.225, 0.50), (x1 + 0.010, y + 0.225, 0.50), 0.013, "Chrome", seg=16)
        for z in (0.20, 0.62):
            a.cyl((x1 + 0.004, y - w / 2 + 0.018, z - 0.03), (x1 + 0.004, y - w / 2 + 0.018, z + 0.03), 0.007, "Steel", seg=10)
        if tile:                                                # 标识
            a.picture(tile, (x1 + 0.004, y, 0.565), 0.34, 0.136, thick=0.003)
        else:
            a.box((x1 + 0.002, y, 0.565), (0.004, 0.34, 0.136), "MetalWhite", bevel=0.001)
            for j, q in enumerate((0.22, 0.14)):
                a.box((x1 + 0.0045, y, 0.585 - j * 0.040), (0.002, q, 0.018), m, bevel=0.0)
        cz, g = 0.355, x1 + 0.001
        if k == 0:                                              # 图标：瓶子
            a.prism([(-0.045, -0.085), (0.045, -0.085), (0.045, 0.02), (0.018, 0.055), (0.018, 0.090), (-0.018, 0.090), (-0.018, 0.055), (-0.045, 0.02)], 0.003, "MetalWhite", plane="yz", loc=(g, y, cz), bevel=0.0)
            a.box((g + 0.002, y, cz - 0.035), (0.002, 0.090, 0.030), m, bevel=0.0)
        elif k == 1:                                            # 厨余：苹果
            a.cyl((g - 0.001, y, cz - 0.01), (g + 0.002, y, cz - 0.01), 0.062, "MetalWhite", seg=28, bevel=0.0)
            a.prism([(0.0, 0.056), (0.028, 0.095), (0.062, 0.10), (0.048, 0.065)], 0.003, "MetalWhite", plane="yz", loc=(g, y, cz), bevel=0.0)
        elif k == 2:                                            # 有害：电池
            a.box((g, y, cz - 0.01), (0.003, 0.080, 0.130), "MetalWhite", bevel=0.0)
            a.box((g, y, cz + 0.063), (0.003, 0.034, 0.016), "MetalWhite", bevel=0.0)
            a.box((g + 0.002, y, cz - 0.005), (0.002, 0.044, 0.012), m, bevel=0.0)
            a.box((g + 0.0025, y, cz - 0.005), (0.002, 0.012, 0.044), m, bevel=0.0)
        else:                                                   # 其他：垃圾桶
            a.prism([(-0.042, -0.085), (0.042, -0.085), (0.054, 0.045), (-0.054, 0.045)], 0.003, "MetalWhite", plane="yz", loc=(g, y, cz), bevel=0.0)
            a.box((g, y, cz + 0.062), (0.003, 0.130, 0.014), "MetalWhite", bevel=0.0)
            a.box((g, y, cz + 0.077), (0.003, 0.040, 0.010), "MetalWhite", bevel=0.0)
        a.box((x1 + 0.003, y, 0.170), (0.004, 0.30, 0.006), "MetalWhite", bevel=0.0)
        a.box((x0 + 0.040, y, 1.300), (0.004, 0.46, 0.036), m, bevel=0.0)                                 # 背板上的说明条
        for j in range(3):
            a.box((x0 + 0.039, y - 0.23 + (0.46 - 0.07 * j) / 2, 1.240 - j * 0.035), (0.003, 0.46 - 0.07 * j, 0.010), "MetalGrey", bevel=0.0)
    a.span(x0 + 0.028, x0 + 0.038, -1.10, 1.10, 1.115, 1.345, "MetalWhite", bevel=0.002)
    for s in (-1, 1):                                           # 顶棚
        a.tube([(x0 + 0.03, s * 1.165, 1.412), (0.30, s * 1.165, 1.438)], None, "MetalDark", flat=(0.045, 0.040))
        a.tube([(x0 + 0.05, s * 1.165, 1.18), (-0.02, s * 1.165, 1.405)], None, "MetalDark", flat=(0.030, 0.030))
    with a.at((0, 0, 1.4625), (0, -3.6, 0)):
        a.box((0, 0, 0), (0.800, 2.40, 0.026), "MetalGreen", bevel=0.006, seg=2)
        for i in range(8):
            a.box((0, -1.155 + i * 0.33, 0.015), (0.79, 0.022, 0.014), "MetalGreen", bevel=0.004)
    a.hit(-0.37, 0.24, -1.17, 1.17, 0.0, 0.98)
    a.hit(-0.37, -0.29, -1.18, 1.18, 0.98, 1.43)
    a.hit(-0.40, 0.40, -1.20, 1.20, 1.43, 1.50)


@asset("Slide", (1.40, 3.00, 2.00))
def slide(a):
    """儿童滑梯：沿Y走，爬梯在-Y端，滑道出口在+Y端。"""
    post, pan = "MetalYellow", "PlasticBlue"
    zp, hx = 0.93, 0.46
    ya, yb = -0.98, -0.20                                       # 平台前后柱
    for sx in (-1, 1):
        for y in (ya, yb):
            a.cyl((sx * hx, y, 0), (sx * hx, y, 1.72), 0.038, post, seg=20)
            a.cyl((sx * hx, y, 0), (sx * hx, y, 0.012), 0.075, "Steel", seg=20)
            a.lathe([(0.038, 0.0), (0.043, 0.003), (0.043, 0.030), (0.038, 0.033)], "PlasticGrey", seg=20, center=(sx * hx, y, zp - 0.075))
    a.box((0, (ya + yb) / 2, zp - 0.02), (2 * hx + 0.02, yb - ya + 0.04, 0.040), "PlasticGrey", bevel=0.008, seg=2)
    with coarse(a):
        for i in range(9):                                      # 防滑条
            a.box((0, ya + 0.09 + i * 0.075, zp + 0.002), (0.80, 0.020, 0.008), "PlasticDark", bevel=0.003, seg=1)
    yc = (ya + yb) / 2
    for sx in (-1, 1):                                          # 侧护板：带圆孔的塑料板
        zc = zp + 0.33
        ang = [TAU * k / 48 for k in range(48)]               # 外轮廓用超椭圆，和圆孔同角度对应
        out = []
        for t in ang:
            k = (abs(math.cos(t) / 0.34) ** 9 + abs(math.sin(t) / 0.28) ** 9) ** (-1 / 9)
            out.append((k * math.cos(t), k * math.sin(t)))
        inn = [(0.145 * math.cos(t), 0.145 * math.sin(t)) for t in ang]
        rings = [[(sx * hx + d * 0.014, yc + p[0] * k, zc + p[1] * k) for p in P] for P, d, k in ((inn, -1, 1.0), (out, -1, 0.985), (out, -0.6, 1.0), (out, 0.6, 1.0), (out, 1, 0.985), (inn, 1, 1.0))]
        loft(a, rings, "PlasticRed" if sx > 0 else "PlasticGreen", closed=True, smooth=30.0)
        for z in (zp + 0.10, zp + 0.56):
            for y, s in ((ya, 1), (yb, -1)):
                a.box((sx * hx, y + s * 0.045, z), (0.034, 0.040, 0.045), "PlasticGrey", bevel=0.005)
    rows = [rect_ring(-0.66, 0.66, yc - 0.60, yc + 0.60, 1.66), rect_ring(-0.70, 0.70, yc - 0.64, yc + 0.64, 1.665), rect_ring(-0.70, 0.70, yc - 0.64, yc + 0.64, 1.695), rect_ring(-0.035, 0.035, yc - 0.035, yc + 0.035, 1.955)]
    loft(a, rows, "PlasticRed", smooth=20.0)                    # 尖顶
    a.sphere((0, yc, 1.958), 0.042, "PlasticYellow", seg=16)
    p0, p1 = Vector((0, -1.46, 0.0)), Vector((0, ya - 0.02, zp + 0.02))                                  # 爬梯
    for sx in (-1, 1):
        a.tube([(sx * 0.27, p0.y, 0.008), (sx * 0.27, p1.y, p1.z)], None, post, flat=(0.030, 0.060))
        a.tube([(sx * 0.31, -1.44, 0.0), (sx * 0.31, -1.44, 0.66), (sx * 0.31, ya - 0.10, zp + 0.54), (sx * 0.44, ya, zp + 0.54)], 0.016, post, seg=10, fillet=0.10)
        a.rod((sx * 0.285, p0.y + 0.235, 0.485), (sx * 0.31, p0.y + 0.235, 1.055), 0.011, post, seg=8)
    for k in range(4):
        p = p0.lerp(p1, (k + 0.85) / 4.8)
        a.box((0, p.y, p.z), (0.52, 0.13, 0.026), "PlasticGrey", bevel=0.006, seg=2)
        for j in (-1, 1):
            a.box((0, p.y + j * 0.035, p.z + 0.013), (0.46, 0.016, 0.006), "PlasticDark", bevel=0.002, seg=1)
    # 滑道：U形断面
    path = catmull([(0, yb - 0.02, zp + 0.005), (0, yb + 0.13, zp - 0.015), (0, yb + 0.42, zp - 0.215), (0, 0.62, 0.42), (0, 0.98, 0.225), (0, 1.22, 0.175), (0, 1.48, 0.175)], 5)
    t = 0.014
    prof = [(-0.27, 0.17), (-0.255, 0.18), (-0.24, 0.17), (-0.232, 0.05), (-0.205, 0.012), (-0.16, 0.0), (0.16, 0.0), (0.205, 0.012), (0.232, 0.05), (0.24, 0.17), (0.255, 0.18), (0.27, 0.17),
            (0.262, 0.045), (0.22, -t - 0.004), (0.16, -t - 0.012), (-0.16, -t - 0.012), (-0.22, -t - 0.004), (-0.262, 0.045)]
    sweep_yz(a, [(p.y, p.z) for p in path], prof, pan, smooth=50.0)
    for y, z in ((0.60, 0.40), (1.30, 0.155)):                  # 滑道支脚
        for sx in (-1, 1):
            a.tube([(sx * 0.17, y, z - 0.01), (sx * 0.22, y, 0.0)], 0.017, post, seg=10)
            a.cyl((sx * 0.22, y, 0), (sx * 0.22, y, 0.008), 0.042, "Steel", seg=14)
        a.box((0, y, z - 0.018), (0.40, 0.05, 0.020), post, bevel=0.003)
    for sx in (-1, 1):                                          # 滑口扶手
        a.tube([(sx * hx, yb, zp + 0.62), (sx * 0.30, yb + 0.045, zp + 0.62), (sx * 0.262, yb + 0.045, zp + 0.10)], 0.015, post, seg=10, fillet=0.06)
    a.rod((-0.30, yb + 0.045, zp + 0.62), (0.30, yb + 0.045, zp + 0.62), 0.015, post, seg=10)
    a.hit(-0.50, 0.50, ya - 0.04, yb + 0.04, zp - 0.06, zp + 0.01)
    for sx in (-1, 1):
        a.hit(sx * hx - 0.04, sx * hx + 0.04, ya - 0.04, yb + 0.04, 0.0, 1.68)
    a.hit(-0.70, 0.70, yc - 0.62, yc + 0.62, 1.66, 1.84)
    L = (p1 - p0).length
    a.hit(-0.30, 0.30, (p0.y + p1.y) / 2 - 0.05, (p0.y + p1.y) / 2 + 0.05, 0.475 - L / 2, 0.475 + L / 2, rot=(-math.degrees(math.atan2(p1.y - p0.y, p1.z - p0.z)), 0, 0))
    y0, z0, y1, z1 = yb, zp, 0.95, 0.24
    L = math.hypot(y1 - y0, z1 - z0)
    a.hit(-0.27, 0.27, (y0 + y1) / 2 - L / 2, (y0 + y1) / 2 + L / 2, (z0 + z1) / 2 - 0.03, (z0 + z1) / 2 + 0.07, rot=(math.degrees(math.atan2(z1 - z0, y1 - y0)), 0, 0))
    a.hit(-0.27, 0.27, 0.95, 1.50, 0.0, 0.25)


@asset("Fitness_A", (0.80, 1.90, 1.40))
def fitness_a(a):
    """漫步机(双人)：三根立柱一根横轴，吊着两副摆腿踏板。面朝+X使用。"""
    m, acc = "MetalBlue", "MetalYellow"
    for y in (-0.88, 0.0, 0.88):
        a.box((0, y, 0.006), (0.22, 0.14, 0.012), "Steel", bevel=0.003)
        for q in (-1, 1):
            a.cyl((q * 0.085, y, 0.010), (q * 0.085, y, 0.030), 0.016, "PlasticBlack", seg=12, bevel=0.006)
        a.cyl((0, y, 0.01), (0, y, 1.16), 0.045, m, seg=24)
        a.lathe([(0.045, 0), (0.052, 0.004), (0.052, 0.030), (0.045, 0.034)], acc, seg=24, center=(0, y, 0.95))
        a.sphere((0, y, 1.16), 0.045, m, seg=20, scale=(1, 1, 0.6))
    a.cyl((0, -0.88, 1.08), (0, 0.88, 1.08), 0.030, m, seg=20)
    for c in (-0.44, 0.44):                                     # 前把手：从横轴挑出来
        pts = [(0.0, c - 0.36, 1.08), (0.22, c - 0.36, 1.20), (0.30, c - 0.30, 1.375), (0.30, c + 0.30, 1.375), (0.22, c + 0.36, 1.20), (0.0, c + 0.36, 1.08)]
        a.tube(pts, 0.017, acc, seg=12, fillet=0.07)
        for s in (-1, 1):
            a.cyl((0.30, c + s * 0.07, 1.375), (0.30, c + s * 0.22, 1.375), 0.0215, "Rubber", seg=14)
        for s in (-1, 1):                                       # 摆腿：一前一后
            ang = 15 * s * (1 if c > 0 else -1)
            with a.at((0, c + s * 0.155, 1.08), (0, ang, 0)):
                a.cyl((0, -0.034, 0), (0, 0.034, 0), 0.046, "PlasticBlack", seg=24)
                a.tube([(0, 0, -0.03), (0, 0, -0.865)], 0.021, m, seg=14)
                with a.at((0, 0, -0.875), (0, -ang * 0.4, 0)):
                    a.box((0.01, 0, 0), (0.36, 0.135, 0.030), acc, bevel=0.008, seg=2)
                    a.box((0.01, 0, 0.016), (0.33, 0.110, 0.010), "Rubber", bevel=0.003)
                    for i in range(8):
                        a.box((-0.125 + i * 0.038, 0, 0.0215), (0.012, 0.100, 0.005), "Rubber", bevel=0.001, seg=1)
                    a.tube([(0.180, -0.055, 0.010), (0.198, -0.055, 0.055), (0.198, 0.055, 0.055), (0.180, 0.055, 0.010)], 0.008, acc, seg=8, fillet=0.02)
    for y in (-0.88, 0.0, 0.88):
        a.hit_capsule((0, y, 0.06), (0, y, 1.10), 0.05)
    a.hit(-0.04, 0.04, -0.88, 0.88, 1.03, 1.13)
    a.hit(0.24, 0.33, -0.80, 0.80, 1.16, 1.40)
    for c in (-0.44, 0.44):
        a.hit(-0.36, 0.36, c - 0.24, c + 0.24, 0.16, 0.34)


@asset("Fitness_B", (1.80, 2.40, 2.18))
def fitness_b(a):
    """单双杠组合：-Y侧单杠(横杠沿Y)，+Y侧双杠(杠沿X)。"""
    m, acc = "MetalGreen", "MetalYellow"

    def post(x, y, h, r=0.045, cap=True):
        a.cyl((x, y, 0), (x, y, 0.012), 0.095, "Steel", seg=24, bevel=0.003)
        for k in range(4):
            t = TAU * k / 4 + math.pi / 4
            a.cyl((x + 0.073 * math.cos(t), y + 0.073 * math.sin(t), 0.011), (x + 0.073 * math.cos(t), y + 0.073 * math.sin(t), 0.028), 0.013, "PlasticBlack", seg=10, bevel=0.005)
        a.cyl((x, y, 0.01), (x, y, h), r, m, seg=24)
        if cap:
            a.lathe([(r + 0.003, -0.02), (r + 0.004, 0.006), (r * 0.7, 0.028), (0, 0.036)], acc, seg=24, center=(x, y, h), smooth=60)

    def clamp(p, r):                                            # 抱箍(沿Y)
        n = Vector((0, 0.035, 0))
        a.cyl(Vector(p) - n, Vector(p) + n, r + 0.010, acc, seg=20, bevel=0.004)
    post(0, -1.10, 2.12)
    post(0, 0.18, 2.12)
    a.cyl((0, -1.10, 2.04), (0, 0.18, 2.04), 0.017, "Chrome", seg=20)                                    # 高杠
    a.cyl((0, -1.10, 0.42), (0, 0.18, 0.42), 0.020, m, seg=14)
    for y, s in ((-1.10, 1), (0.18, -1)):
        clamp((0, y + s * 0.065, 2.04), 0.017)
        clamp((0, y + s * 0.065, 0.42), 0.020)
    for s in (-1, 1):
        y = 0.80 + s * 0.27
        for x in (-0.62, 0.62):
            post(x, y, 1.24, 0.038, cap=False)
            a.box((x, y, 1.262), (0.10, 0.055, 0.050), acc, bevel=0.008, seg=2)
        a.cyl((-0.90, y, 1.305), (0.90, y, 1.305), 0.022, "Chrome", seg=20, bevel=0.005)
        for x in (-0.895, 0.895):
            a.cyl((x - 0.006, y, 1.305), (x + 0.006, y, 1.305), 0.0245, "PlasticBlack", seg=18)
        a.cyl((-0.62, y, 0.30), (0.62, y, 0.30), 0.018, m, seg=14)
    for x in (-0.62, 0.62):
        a.tube([(x, 0.53, 0.36), (x, 1.07, 0.36)], 0.018, m, seg=12)
    with a.at((0.047, 0.18, 1.52)):                             # 使用须知小牌
        a.box((0, 0, 0), (0.008, 0.20, 0.27), "MetalWhite", bevel=0.003)
        a.picture("Books/paper", (0.0052, 0, -0.01), 0.175, 0.225)
    for y in (-1.10, 0.18):
        a.hit_capsule((0, y, 0.06), (0, y, 2.06), 0.05)
    a.hit(-0.03, 0.03, -1.10, 0.18, 2.01, 2.07)
    for s in (-1, 1):
        y = 0.80 + s * 0.27
        a.hit(-0.90, 0.90, y - 0.03, y + 0.03, 1.22, 1.33)
        a.hit(-0.66, 0.66, y - 0.04, y + 0.04, 0.0, 0.38)
    # 双杠立柱细，只做下半截拦人的横档高度和上面的杠


# ------------------------------------------------------------------ 工业堆放
@asset("DrumStack", (1.20, 1.20, 1.04))
def drum_stack(a):
    """托盘上四个200升油桶。"""
    pallet(a, dx=1.2, dy=1.2)
    R = a.rnd
    r, h, z, c = 0.287, 0.880, 0.146, 0.2945
    for sx, sy, m in ((-1, -1, "MetalBlue"), (1, -1, "MetalBlue"), (-1, 1, "MetalRed"), (1, 1, "MetalBlue")):
        with a.at((sx * c, sy * c, z), (0, 0, R.uniform(0, 360))):
            def hoop(q):
                return [(r - 0.008, q - 0.022), (r - 0.002, q - 0.014), (r, q), (r - 0.002, q + 0.014), (r - 0.008, q + 0.022)]
            prof = [(0, 0.012), (r - 0.018, 0.012), (r - 0.014, 0.0), (r - 0.002, 0.0), (r, 0.010), (r - 0.002, 0.020), (r - 0.008, 0.026)] + hoop(0.31) + hoop(0.57)
            prof += [(r - 0.008, h - 0.026), (r - 0.002, h - 0.020), (r, h - 0.010), (r - 0.002, h), (r - 0.014, h), (r - 0.018, h - 0.016), (0, h - 0.014)]
            a.lathe(prof, m, seg=48, smooth=40)
            a.cyl((0.195, 0, h - 0.016), (0.195, 0, h + 0.001), 0.034, "Galvanized", seg=20)
            a.cyl((0.195, 0, h), (0.195, 0, h + 0.004), 0.024, "SteelDark", seg=8, smooth=20)
            a.cyl((-0.205, 0.02, h - 0.016), (-0.205, 0.02, h), 0.018, "Galvanized", seg=16)
        with a.at((sx * c, sy * c, z + 0.44), (0, 0, (0 if sx > 0 else 180) + R.uniform(-12, 12))):      # 桶身标签朝外
            n, w = 8, 0.27 / r
            _, u0, v0, u1, v1 = flib.PRINTS["Goods/label"]
            bm = bmesh.new()
            uv = bm.loops.layers.uv.new("UVMap")
            g = [[bm.verts.new(((r - 0.0065) * math.cos(w * (i / n - 0.5)), (r - 0.0065) * math.sin(w * (i / n - 0.5)), j * 0.18 - 0.09)) for i in range(n + 1)] for j in (0, 1)]
            for i in range(n):
                f = bm.faces.new([g[0][i], g[0][i + 1], g[1][i + 1], g[1][i]])
                for l, (p, o) in zip(f.loops, ((i, 0), (i + 1, 0), (i + 1, 1), (i, 1))):
                    l[uv].uv = (u0 + (u1 - u0) * p / n, v1 + (v0 - v1) * o)
            bm.normal_update()
            a.merge(bm, "PrintGoods", 60.0)
    for zz in (z + 0.70, z + 0.19):                             # 打包带
        q = r + 0.002
        pts = []
        for k, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
            for i in range(7):
                t = math.pi / 2 * (k + i / 6)
                pts.append((sx * c + q * math.cos(t), sy * c + q * math.sin(t), zz))
        a.tube(pts, None, "PlasticBlack", closed=True, flat=(0.003, 0.016))
    a.hit(-0.60, 0.60, -0.60, 0.60, 0.0, 0.146)
    a.hit(-0.575, 0.575, -0.575, 0.575, 0.146, 1.03)


@asset("Dumpster", (1.20, 2.00, 1.40))
def dumpster(a):
    """1100升大垃圾箱：斗形钢箱身，竖筋，两片塑料盖，万向轮。"""
    m = "MetalGreen"
    zb, zt = 0.235, 1.17
    b, t = (-0.40, 0.36, -0.82, 0.82), (-0.52, 0.52, -0.93, 0.93)                                        # 底、上口的范围
    rows = [rect_ring(b[0] + 0.03, b[1] - 0.03, b[2] + 0.03, b[3] - 0.03, zb - 0.015), rect_ring(*b, zb + 0.015), rect_ring(*t, zt)]
    loft(a, rows, m, smooth=20.0, steps=3)
    for i in range(7):                                          # 竖筋
        y = -0.78 + i * 0.26
        a.tube([(b[1] + 0.006, y * 0.93, zb + 0.03), (t[1] + 0.004, y, zt - 0.02)], None, m, flat=(0.050, 0.028))
        a.tube([(b[0] - 0.006, y * 0.93, zb + 0.03), (t[0] - 0.004, y, zt - 0.02)], None, m, flat=(0.050, 0.028))
    for s in (-1, 1):
        for x in (-0.27, 0.0, 0.27):
            a.tube([(x * 0.8 - 0.015, s * (b[3] + 0.006), zb + 0.03), (x, s * (t[3] + 0.004), zt - 0.02)], None, m, flat=(0.050, 0.028))
        a.box((0.0, s * 0.925, 0.93), (0.20, 0.050, 0.20), "SteelDark", bevel=0.004)                     # 吊轴
        a.cyl((0, s * 0.93, 0.93), (0, s * 1.0, 0.93), 0.030, "Steel", seg=18)
        a.cyl((0, s * 0.985, 0.93), (0, s * 1.0, 0.93), 0.045, "SteelDark", seg=20)
    for x0, x1 in ((t[1] - 0.02, t[1] + 0.045), (t[0] - 0.045, t[0] + 0.02)):                            # 上口卷边
        a.span(x0, x1, t[2] - 0.045, t[3] + 0.045, zt - 0.035, zt + 0.015, m, bevel=0.006)
    for s in (-1, 1):
        a.box((0, s * (t[3] + 0.0125), zt - 0.010), (2 * t[1] - 0.04, 0.060, 0.048), m, bevel=0.006)
        # 端头山墙，盖子往前斜
        a.prism([(0.50, zt + 0.005), (-0.54, zt + 0.005), (-0.54, zt + 0.160), (-0.46, zt + 0.160), (0.50, zt + 0.032)], 0.022, m, plane="xz", offset=s * 0.945, bevel=0.003)
    a.span(b[0] - 0.005, b[1] + 0.005, b[2] - 0.005, b[3] + 0.005, zb - 0.01, zb + 0.025, m, bevel=0.004)
    a.span(-0.555, -0.530, -0.95, 0.95, zt - 0.01, zt + 0.155, m, bevel=0.003)
    ang = math.degrees(math.atan2(0.130, 0.98))
    for s in (-1, 1):                                           # 两片盖
        with a.at((-0.015, s * 0.475, zt + 0.112), (0, ang, 0)):
            a.box((0, 0, 0), (1.115, 0.935, 0.022), "PlasticDark", bevel=0.008, seg=2)
            for i in range(4):
                a.box((-0.01, -0.33 + i * 0.22, 0.016), (0.92, 0.085, 0.022), "PlasticDark", bevel=0.009, seg=2)
            a.box((0.552, 0, -0.022), (0.020, 0.925, 0.055), "PlasticDark", bevel=0.005)
            a.handle((0.562, 0, -0.018), 0.22, "PlasticBlack", "y", out=0.030, r=0.009)
    a.cyl((-0.552, -0.96, zt + 0.195), (-0.552, 0.96, zt + 0.195), 0.013, "Steel", seg=12)                # 盖轴
    for y in (-0.90, -0.55, -0.10, 0.10, 0.55, 0.90):
        a.box((-0.545, y, zt + 0.180), (0.045, 0.055, 0.060), "PlasticDark", bevel=0.006)
    with slope(a, (b[1], zb + 0.015), (t[1], zt)):              # 标牌、警示贴、把手
        a.picture("Signs/trash", (0.026, 0.0, 0.14), 0.42, 0.168, thick=0.010)
        for s in (-1, 1):
            a.picture("Signs/hazard", (0.026, s * 0.755, -0.19), 0.12, 0.30, thick=0.010)
            a.handle((0.010, s * 0.52, 0.30), 0.22, "SteelDark", "y", out=0.060, r=0.012)
    for x in (-0.26, 0.23):                                     # 底梁+轮
        a.box((x, 0, zb - 0.030), (0.10, 1.56, 0.040), "SteelDark", bevel=0.004)
        for s in (-1, 1):
            caster(a, x, s * 0.62, r=0.083, fork="Galvanized", turn=25 * s + (40 if x > 0 else 0))
    a.hit(-0.46, 0.44, -0.90, 0.90, 0.0, 0.72)
    a.hit(-0.56, 0.56, -0.98, 0.98, 0.72, 1.20)
    a.hit(-0.57, 0.0, -0.96, 0.96, 1.20, 1.36)
    a.hit(0.0, 0.55, -0.96, 0.96, 1.20, 1.27)


@asset("ContainerSmall", (2.40, 3.00, 2.50))
def container_small(a):
    """小集装箱(侧开门)：+X长边两扇对开门带锁杆，其余三面瓦楞板。"""
    a.cut = 0.4
    m, dark = "MetalBlue", "SteelDark"
    X, Y, H = 1.175, 1.5, 2.5
    for sx in (-1, 1):
        for sy in (-1, 1):                                      # 角柱、角件
            a.box((sx * (X - 0.065), sy * (Y - 0.065), H / 2), (0.130, 0.130, H - 0.20), m, bevel=0.008, seg=2, grain="z")
            for z in (0.059, H - 0.059):
                a.box((sx * (X - 0.085), sy * (Y - 0.085), z), (0.178, 0.178, 0.118), dark, bevel=0.010, seg=2)
                hole = rounded_rect(0.062, 0.050, 0.024)
                a.prism(hole, 0.004, "Black", plane="yz", offset=sx * (X + 0.0035), loc=(0, sy * (Y - 0.085), z), bevel=0.0)
                a.prism(hole, 0.004, "Black", plane="xz", offset=sy * (Y + 0.0035), loc=(sx * (X - 0.085), 0, z), bevel=0.0)
    for s in (-1, 1):                                           # 上下梁
        for z, h in ((0.095, 0.130), (H - 0.075, 0.100)):
            a.box((s * (X - 0.045), 0, z), (0.075, 2 * Y - 0.34, h), m, bevel=0.005, grain="y")
            a.box((0, s * (Y - 0.045), z), (2 * X - 0.34, 0.075, h), m, bevel=0.005, grain="x")
        for k in (-0.42, 0.42):                                 # 叉车孔
            a.box((s * (X - 0.0065), k, 0.095), (0.004, 0.24, 0.090), "Black", bevel=0.0)
            rim(a, *sorted((s * (X - 0.012), s * (X - 0.002))), k - 0.135, k + 0.135, 0.038, 0.152, 0.014, m)
    a.box((0, 0, 0.135), (2 * X - 0.12, 2 * Y - 0.12, 0.05), dark, bevel=0.0)

    def corrugated(L, z0, z1, depth=0.036, pitch=0.278):        # 朝+X的瓦楞板，外沿x=0
        n = max(1, round(L / pitch))
        p = L / n
        pts = []
        for i in range(n):
            y = -L / 2 + i * p
            pts += [(0, y), (0, y + p * 0.26), (-depth, y + p * 0.50), (-depth, y + p * 0.76)]
        pts.append((0, L / 2))
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        nz = 6
        g = [[bm.verts.new((x, y, z0 + (z1 - z0) * k / nz)) for x, y in pts] for k in range(nz + 1)]
        for k in range(nz):
            for i in range(len(pts) - 1):
                f = bm.faces.new([g[k][i], g[k][i + 1], g[k + 1][i + 1], g[k + 1][i]])
                for l in f.loops:
                    v = l.vert.co
                    l[uv].uv = (v.z, v.y)
        bm.normal_update()
        a.merge(bm, m, 20.0)
    for yaw, half, L in ((180, X, 2 * Y - 0.26), (90, Y, 2 * X - 0.26), (-90, Y, 2 * X - 0.26)):
        with a.at(rot=(0, 0, yaw)):
            with a.at((half - 0.025, 0, 0)):
                corrugated(L, 0.155, H - 0.12)
                a.box((-0.060, 0, 1.28), (0.010, L, 2.26), dark, bevel=0.0)
    n = 9                                                       # 顶板：横向瓦楞
    with coarse(a, 0.5):
        a.box((0, 0, H - 0.060), (2 * X - 0.10, 2 * Y - 0.10, 0.020), m, bevel=0.0)
        for i in range(n):
            a.box((0, -1.22 + i * 2.44 / (n - 1), H - 0.048), (2 * X - 0.20, 0.15, 0.026), m, bevel=0.011, seg=2)
    for s in (-1, 1):                                           # 正面两扇门
        y0, y1 = sorted((s * 0.010, s * (Y - 0.14)))
        z0, z1 = 0.175, H - 0.140
        w = y1 - y0
        x = X - 0.030
        rim(a, x - 0.035, x + 0.010, y0, y1, z0, z1, 0.060, m, bevel=0.004)
        a.span(x - 0.030, x - 0.012, y0 + 0.05, y1 - 0.05, z0 + 0.05, z1 - 0.05, m, bevel=0.0, grain="z")
        for k in range(4):                                      # 门板横压槽
            z = z0 + (z1 - z0) * (k + 0.5) / 4
            a.box((x - 0.010, (y0 + y1) / 2, z), (0.020, w - 0.15, (z1 - z0) / 4 - 0.16), m, bevel=0.009, seg=2, grain="y")
        for q in (y0 + 0.004, y1 - 0.004):                      # 胶条
            a.box((x - 0.012, q, (z0 + z1) / 2), (0.048, 0.014, z1 - z0 + 0.01), "Rubber", bevel=0.003, grain="z")
        for k in range(4):                                      # 合页
            z = z0 + 0.16 + k * (z1 - z0 - 0.32) / 3
            yh = s * (Y - 0.125)
            a.cyl((X + 0.004, yh, z - 0.055), (X + 0.004, yh, z + 0.055), 0.014, dark, seg=12)
            a.box((X - 0.012, yh - s * 0.055, z), (0.014, 0.115, 0.075), m, bevel=0.003)
        for j, f in enumerate((0.20, 0.62)):                    # 锁杆
            y = s * (0.01 + f * w)
            xb = x + 0.036
            a.cyl((xb, y, z0 - 0.092), (xb, y, z1 + 0.092), 0.0165, "Galvanized", seg=14)
            for z in (z0 - 0.065, z1 + 0.065):
                a.box((xb - 0.006, y, z), (0.040, 0.085, 0.040), dark, bevel=0.005)
            for z in (z0 + 0.10, z0 + 0.62, z1 - 0.62, z1 - 0.10):
                a.box((xb - 0.012, y, z), (0.048, 0.080, 0.050), dark, bevel=0.004)
                for q in (-1, 1):
                    bolt(a, (xb + 0.012, y + q * 0.030, z), "+x", 0.006, "Steel")
            zh = z0 + 0.78 + 0.10 * j                           # 手柄+托
            a.tube([(xb + 0.005, y, zh), (xb + 0.026, y + 0.05 * s, zh), (xb + 0.026, y + 0.36 * s, zh - 0.015)], None, "Galvanized", flat=(0.010, 0.030), fillet=0.02)
            a.box((xb - 0.004, y + 0.30 * s, zh - 0.012), (0.052, 0.050, 0.060), dark, bevel=0.006)
    crop(a, "Goods/label", (0.10, 0.02, 0.90, 0.31), (X - 0.0235, 0.565, 2.03), 0.42, 0.105, thick=0.006)
    a.picture("Signs/hazard", (X - 0.0235, -1.10, 0.48), 0.18, 0.18, thick=0.006)
    for yaw in (90, -90):                                       # 端面通风罩
        with a.at(rot=(0, 0, yaw)):
            for s in (-1, 1):
                a.box((Y - 0.018, s * 0.80, 2.24), (0.045, 0.20, 0.09), m, bevel=0.010, seg=2)
                for k in range(3):
                    a.box((Y + 0.002, s * 0.80, 2.215 + k * 0.022), (0.008, 0.16, 0.008), "Black", bevel=0.0)
    a.hit(-1.19, 1.19, -1.5, 1.5, 0.0, 2.5)


@asset("CableReel", (1.25, 1.40, 1.25))
def cable_reel(a):
    """两个木电缆盘，盘面朝±Y，大的缠黑缆，小的缠橙缆，垫着三角木。"""
    R = a.rnd

    def disc(r, n, i):                                          # 圆盘切成n条拼板，取第i条的轮廓
        p0, p1 = -r + 2 * r * i / n + 0.0015, -r + 2 * r * (i + 1) / n - 0.0015
        v = [p0 + (p1 - p0) * q / 6 for q in range(7)]
        low = [(x, -math.sqrt(max(0, r * r - x * x))) for x in v]
        up = [(x, math.sqrt(max(0, r * r - x * x))) for x in v[::-1]]
        return low + up

    def reel(x, y, r, w, rc, rw, mat, turns):
        with a.at((x, y, r), (90, 0, 0)):
            for s in (-1, 1):
                z = s * (w / 2 - 0.022)
                with coarse(a, 0.4):
                    for i in range(9):
                        a.prism(disc(r, 9, i), 0.040, "Plank" if R.random() < 0.6 else "PlankGrey", plane="xy", offset=z, bevel=0.003, seg=1, grain="y")
                for q in (-0.45, 0.45):                         # 外侧横撑木
                    a.box((0, q * r, s * (w / 2 + 0.008)), (2 * r * 0.84, 0.085, 0.022), "Plank", bevel=0.003, seg=1, grain="x")
                a.cyl((0, 0, s * (w / 2 - 0.004)), (0, 0, s * (w / 2 + 0.006)), 0.085, "Galvanized", seg=28)
                a.cyl((0, 0, s * (w / 2 + 0.004)), (0, 0, s * (w / 2 + 0.007)), 0.040, "Black", seg=24, bevel=0.0)
                for k in range(6):
                    t = TAU * k / 6
                    bolt(a, ((rc - 0.03) * math.cos(t), (rc - 0.03) * math.sin(t), s * (w / 2 - 0.002)), "+z" if s > 0 else "-z", 0.013, "Steel", 0.010)
                a.lathe([(r - 0.002, z - 0.016), (r + 0.002, z - 0.015), (r + 0.002, z + 0.015), (r - 0.002, z + 0.016)], "Galvanized", seg=56)      # 铁箍
            a.cyl((0, 0, -w / 2 + 0.04), (0, 0, w / 2 - 0.04), rc, "Plank", seg=28)
            inner = w - 0.088                                   # 线圈：一圈圈的外廓
            cr = inner / turns / 2
            prof = [(rc - 0.01, -inner / 2)]
            for i in range(turns):
                c = -inner / 2 + cr * (2 * i + 1)
                o = -cr * 0.5 if i % 7 == 5 else 0.0
                prof += [(rw - cr + o + cr * math.cos(q), c + cr * math.sin(q)) for q in (-1.35, -0.75, 0.0, 0.75, 1.35)]
            a.lathe(prof + [(rc - 0.01, inner / 2)], mat, seg=40, smooth=60, rings=False)
            q = rw + cr * 0.6                                   # 收尾斜跨的一圈线头
            a.tube([(q * math.cos(t), q * math.sin(t), -inner * 0.25 + 0.10 * t) for t in [1.0 + 0.16 * k for k in range(13)]] + [((rw - cr * 2) * math.cos(3.2), (rw - cr * 2) * math.sin(3.2), -inner * 0.25 + 0.32)], cr * 0.95, mat, seg=8)
    sets = ((0.0, -0.34, 0.62, 0.68), (-0.10, 0.375, 0.47, 0.60))
    reel(*sets[0], 0.24, 0.49, "Rubber", 15)
    reel(*sets[1], 0.17, 0.36, "PlasticOrange", 19)
    for x, y, r, w in sets:
        for s in (-1, 1):                                       # 三角垫木：斜面切着盘沿
            for k in (-1, 1):
                q = math.radians(27)
                px, pz = x + s * r * math.sin(q), r * (1 - math.cos(q))
                g = math.tan(q)
                a.prism([(px - s * pz / g, 0.0), (px + s * 0.09, 0.0), (px + s * 0.09, pz + 0.035), (px + s * 0.035 / g, pz + 0.035)], 0.060, "Plank", plane="xz", offset=y + k * (w / 2 - 0.022), bevel=0.002, grain="x")
        a.hit(x - r * 0.924, x + r * 0.924, y - w / 2, y + w / 2, r * 0.617, r * 1.383)
        a.hit(x - r * 0.62, x + r * 0.62, y - w / 2, y + w / 2, r * 0.02, r * 1.97)
