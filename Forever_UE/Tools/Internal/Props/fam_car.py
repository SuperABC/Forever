# 私家车 3 款(三厢轿车 Sedan、两厢小车 Hatch、城市 SUV Suv；自己设计，不照搬真实车型)：每款两件
#   SKM_Car_<Name>        骨骼网格：车身(外皮+内皮+内饰)绑 root，四个轮子各绑 Phys_Wheel_FL/FR/BL/BR，座位骨骼 seat_* 只当定位点
#   SM_Car_<Name>_Lamps   灯罩(Head/Tail/Red/Green 四个现成槽名)，和车身同一个坐标系，凸出车身 6 毫米
# 坐标：车头 +X，左侧 +Y(左舵)，原点 = 车身(不含后视镜)包围盒中心的地面投影，轮底 z=0。
#
# 造车方法：车身外皮是一张参数曲面 P(U, V)
#   U = 沿侧视轮廓线(从前保险杠底、经机盖/风挡/车顶/后窗、到后保险杠底)的弧长；每个 U 对应一个 x=常数 的横断面
#   V = 沿横断面从门槛往上、翻过肩线(圆角)、到车顶中线的弧长
# 横断面 = 侧围包络线(俯视宽度曲线 + 下收/腰线/侧窗内倾)被"当前轮廓高度"截断并倒圆角。
# 所有细节(轮拱、车窗、灯位凹槽、格栅、缝线、饰板分色)都是 (U,V) 平面上的约束线/多边形，一次带约束的 Delaunay 三角剖分
# 生成整张外皮(同一个连通网格，没有叠层)；内皮用同一张曲面沿法线往里偏移。
import json
import math

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.geometry import delaunay_2d_cdt

import flib
import materials
from flib import frame
from props import prop

materials.M["VehicleGlass"].setdefault("glass", 0.30)     # 只影响 Blender 预览和烘遮蔽(光线能穿过车窗照进车里)；导入 UE 走 props.GLASS
TAU = 2 * math.pi


# ====================================================================== 小工具
def sstep(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


class Curve:
    """过控制点的单调三次曲线(不会过冲)，查表求值。"""

    def __init__(self, pts):
        pts = sorted(pts)
        x, y = np.array([p[0] for p in pts], float), np.array([p[1] for p in pts], float)
        n = len(x)
        if n == 1:
            self.X, self.Y = np.array([x[0], x[0] + 1]), np.array([y[0], y[0]])
            return
        h, d = np.diff(x), np.diff(y) / np.diff(x)
        m = np.zeros(n)
        m[0], m[-1] = d[0], d[-1]
        for i in range(1, n - 1):
            if d[i - 1] * d[i] > 0:
                w1, w2 = 2 * h[i] + h[i - 1], h[i] + 2 * h[i - 1]
                m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i])
        X = np.linspace(x[0], x[-1], 1200)
        k = np.clip(np.searchsorted(x, X, side="right") - 1, 0, n - 2)
        t = (X - x[k]) / h[k]
        self.X = X
        self.Y = (2 * t ** 3 - 3 * t ** 2 + 1) * y[k] + (t ** 3 - 2 * t ** 2 + t) * h[k] * m[k] + (-2 * t ** 3 + 3 * t ** 2) * y[k + 1] + (t ** 3 - t ** 2) * h[k] * m[k + 1]

    def __call__(self, x):
        return np.interp(x, self.X, self.Y)


def fillet2(P, R, step=math.radians(11)):
    """折线拐角倒圆(真圆弧)。P=[(a,b)]，R=每个顶点的半径。返回(加密后的点, 原顶点在新折线里的下标)。"""
    P = [np.array(p, float) for p in P]
    out, idx = [P[0]], [0]
    for i in range(1, len(P) - 1):
        a, b, c = P[i - 1], P[i], P[i + 1]
        u, w = a - b, c - b
        lu, lw = np.linalg.norm(u), np.linalg.norm(w)
        if R[i] <= 1e-6 or lu < 1e-9 or lw < 1e-9:
            out.append(b)
            idx.append(len(out) - 1)
            continue
        u, w = u / lu, w / lw
        ang = math.acos(float(np.clip(u.dot(w), -1, 1)))
        if ang > math.pi - 0.02:
            out.append(b)
            idx.append(len(out) - 1)
            continue
        t = min(R[i] / math.tan(ang / 2), lu * 0.45, lw * 0.45)
        re = t * math.tan(ang / 2)
        bis = (u + w) / np.linalg.norm(u + w)
        c0 = b + bis * (t / math.cos(ang / 2))
        p0, p1 = b + u * t, b + w * t
        a0 = math.atan2(p0[1] - c0[1], p0[0] - c0[0])
        da = math.atan2(p1[1] - c0[1], p1[0] - c0[0]) - a0
        da = (da + math.pi) % TAU - math.pi
        n = max(2, int(math.ceil(abs(da) / step)))
        k0 = len(out)
        for k in range(n + 1):
            q = a0 + da * k / n
            out.append(c0 + re * np.array([math.cos(q), math.sin(q)]))
        idx.append(k0 + n // 2)
    out.append(P[-1])
    idx.append(len(out) - 1)
    return np.array(out), idx


def densify(P, step, closed=False):
    P = np.asarray(P, float)
    n = len(P)
    out = []
    for i in range(n if closed else n - 1):
        a, b = P[i], P[(i + 1) % n]
        k = max(1, int(math.ceil(np.linalg.norm(b - a) / step - 1e-6)))
        out += [a + (b - a) * j / k for j in range(k)]
    if not closed:
        out.append(P[-1])
    return np.array(out)


def simplify(P, tol):
    """Douglas-Peucker(开折线)。"""
    P = np.asarray(P, float)
    keep = np.zeros(len(P), bool)
    keep[0] = keep[-1] = True
    stack = [(0, len(P) - 1)]
    while stack:
        i, j = stack.pop()
        if j <= i + 1:
            continue
        a, b = P[i], P[j]
        d = b - a
        l = np.linalg.norm(d)
        q = P[i + 1:j] - a
        dist = np.abs(q[:, 0] * d[1] - q[:, 1] * d[0]) / l if l > 1e-9 else np.linalg.norm(q, axis=1)
        k = int(np.argmax(dist))
        if dist[k] > tol:
            keep[i + 1 + k] = True
            stack += [(i, i + 1 + k), (i + 1 + k, j)]
    return P[keep]


def area2(P):
    x, y = P[:, 0], P[:, 1]
    return float(np.sum(x * np.roll(y, -1) - np.roll(x, -1) * y)) / 2


def round_closed(P, r):
    """闭合多边形所有拐角倒圆。"""
    P = np.asarray(P, float)
    n = len(P)
    L = np.linalg.norm(np.roll(P, -1, 0) - P, axis=1)
    i = int(np.argmax(L))
    m = (P[i] + P[(i + 1) % n]) / 2
    chain = [m] + [P[(i + 1 + k) % n] for k in range(n)] + [m]
    out, _ = fillet2(chain, [0] + [r] * n + [0])
    return out[:-1]


def _vnormals(P, closed):
    n = len(P)
    d = np.zeros_like(P)
    if closed:
        e = np.roll(P, -1, 0) - P
        e /= np.maximum(np.linalg.norm(e, axis=1, keepdims=True), 1e-12)
        en = np.stack([e[:, 1], -e[:, 0]], 1)               # 边的右手法线
        a, b = np.roll(en, 1, 0), en
    else:
        e = P[1:] - P[:-1]
        e /= np.maximum(np.linalg.norm(e, axis=1, keepdims=True), 1e-12)
        en = np.stack([e[:, 1], -e[:, 0]], 1)
        a, b = np.vstack([en[:1], en]), np.vstack([en, en[-1:]])
    m = a + b
    m /= np.maximum(np.linalg.norm(m, axis=1, keepdims=True), 1e-12)
    return m / np.maximum((m * a).sum(1, keepdims=True), 0.45)


def offset_closed(P, d):
    """闭合多边形往里收 d(负数=往外扩)。"""
    P = np.asarray(P, float)
    return P - _vnormals(P, True) * d * (1 if area2(P) > 0 else -1)


def offset_open(P, d):
    """开折线往行进方向的左边偏 d。"""
    P = np.asarray(P, float)
    return P - _vnormals(P, False) * d


def pip(pts, poly):
    """点在多边形内(射线法)。pts(N,2) poly(M,2) -> bool(N)。"""
    out = np.zeros(len(pts), bool)
    x0, y0 = poly[:, 0][None, :], poly[:, 1][None, :]
    x1, y1 = np.roll(poly[:, 0], -1)[None, :], np.roll(poly[:, 1], -1)[None, :]
    for s in range(0, len(pts), 4000):
        x, y = pts[s:s + 4000, 0][:, None], pts[s:s + 4000, 1][:, None]
        cond = (y0 > y) != (y1 > y)
        xin = (x1 - x0) * (y - y0) / np.where(np.abs(y1 - y0) < 1e-30, 1e-30, y1 - y0) + x0
        out[s:s + 4000] = (np.sum(cond & (x < xin), axis=1) % 2) == 1
    return out


def chain_dist(pts, chain, closed=False):
    """每个点到折线的最近距离。"""
    chain = np.asarray(chain, float)
    A = chain if closed else chain[:-1]
    B = np.roll(chain, -1, 0) if closed else chain[1:]
    out = np.full(len(pts), 1e9)
    if len(A) == 0:
        return out
    d = B - A
    l2 = np.maximum((d * d).sum(1), 1e-18)
    for s in range(0, len(pts), 2000):
        p = pts[s:s + 2000][:, None, :]
        t = np.clip(((p - A[None]) * d[None]).sum(2) / l2[None], 0, 1)
        q = A[None] + d[None] * t[:, :, None]
        out[s:s + 2000] = np.sqrt(((p - q) ** 2).sum(2)).min(1)
    return out


class Xf:
    """with Xf(a, 矩阵): 临时压一个任意矩阵进变换栈。"""

    def __init__(self, a, m):
        self.a, self.m = a, m

    def __enter__(self):
        self.a.xf.append(self.a.xf[-1] @ self.m)

    def __exit__(self, *_):
        self.a.xf.pop()


def merge_multi(a, bm, mats, smooth=38.0):
    """同 Asset.merge，但 bm 里每个面的 material_index 是 mats 的下标(一张连通的网格带多种材质)。"""
    idx = [a.mat_index(m) for m in mats]
    m = a.xf[-1]
    bm.transform(m)
    if m.determinant() < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    lay = bm.faces.layers.float.get("smooth") or bm.faces.layers.float.new("smooth")
    bone = bm.faces.layers.int.get("bone") or bm.faces.layers.int.new("bone")
    for f in bm.faces:
        f.smooth = True
        f[lay] = smooth
        f[bone] = a.cur_bone[-1]
        f.material_index = idx[f.material_index]
    tmp = bpy.data.meshes.new("tmp")
    bm.to_mesh(tmp)
    bm.free()
    a.bm.from_mesh(tmp)
    bpy.data.meshes.remove(tmp)


def raw(a, V, F, mat, smooth=40.0, toward=None, away=None, grain="x"):
    """直接给顶点和面。toward/away=参考点：把每个面翻到朝向/背向它(UE 单面渲染，朝向必须对)。"""
    bm = bmesh.new()
    vs = [bm.verts.new(tuple(float(c) for c in p)) for p in V]
    ref = Vector(toward if toward is not None else away) if (toward is not None or away is not None) else None
    for f in F:
        pts = [Vector(vs[i].co) for i in f]
        if len(set(f)) < 3:
            continue
        if ref is not None:
            n = (pts[1] - pts[0]).cross(pts[2] - pts[0])
            c = sum(pts, Vector()) / len(pts)
            s = n.dot(ref - c)
            if (s < 0) == (toward is not None):
                f = f[::-1]
        try:
            bm.faces.new([vs[i] for i in f])
        except ValueError:
            pass
    bm.normal_update()
    a.box_uv(bm, grain)
    a.merge(bm, mat, smooth)


# ====================================================================== 车身曲面
N1, NF, N3 = 26, 5, 12          # 横断面折线点数：侧围、肩部圆角、顶面


class Sec:
    __slots__ = ("x", "Y", "Z", "V", "Vfs", "Vfe", "Vtot", "Vb", "zb", "zt")


class Feat:
    """(U,V) 平面上的一处细节。kind: hole 挖洞 / recess 凹槽(外圈在表面、内圈以内压下去) / region 只换材质 / groove 缝线。"""

    def __init__(self, kind, **kw):
        self.kind, self.side, self.coarse, self.tag = kind, 0, False, ""
        self.__dict__.update(kw)


class Mesh:
    pass


class Shell:
    def __init__(self, sp):
        self.sp = sp
        self.L = sp["L"]
        self.xn = self.L / 2
        self.W0 = sp["W"] / 2
        self.gc = sp["gc"]
        nodes = sp["sil"]
        dense, idx = fillet2([(self.xn - n[0], n[1]) for n in nodes], [n[2] for n in nodes])
        assert np.all(np.diff(dense[:, 0]) <= 1e-9), sp["name"] + ": silhouette must run front to back"
        self.SX, self.SZ = dense[:, 0], dense[:, 1]
        self.SU = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(self.SX), np.diff(self.SZ)))])
        self.Umax = float(self.SU[-1])
        self.node = {n[3]: float(self.SU[i]) for n, i in zip(nodes, idx) if n[3]}
        self.NU = np.array([self.SU[i] for i in idx])
        self.NRC = np.array([n[4] for n in nodes], float)
        self.NCR = np.array([n[5] for n in nodes], float)
        self.fplan, self.fbelt, self.fzbot = Curve(sp["plan"]), Curve(sp["belt"]), Curve(sp["zbot"])
        self.cf, self.cr = sp["corner_f"], sp["corner_r"]
        sd = dict(tuck=0.045, zw=0.60, sh=0.012, tumble=20.0, tc=0.08, curl=0.02)
        sd.update(sp.get("side", {}))
        self.tuck, self.zw, self.shd, self.tc, self.curl = sd["tuck"], sd["zw"], sd["sh"], sd["tc"], sd["curl"]
        self.tt = math.tan(math.radians(sd["tumble"]))
        w = sp["wheel"]
        self.arch = [(self.xn - s, w["r"], w["r"] + sp.get("arch_gap", 0.075)) for s in sp["axles"]]
        self.flare, self.flare_w = sp.get("flare", 0.0), sp.get("flare_w", 0.12)
        bw = dict(f=0.05, r=0.04, w=0.06, b=0.04, lf=0.55, lr=0.5)
        bw.update(sp.get("bow", {}))
        self.bow_f, self.bow_r, self.bow_w, self.bow_b, self.Lbf, self.Lbr = bw["f"], bw["r"], bw["w"], bw["b"], bw["lf"], bw["lr"]
        xs = {k: float(np.interp(u, self.SU, self.SX)) for k, u in self.node.items()}
        self.zg0 = float(self.fbelt(self.xn - xs["cowl"])) - 0.12
        self.xw0, self.xw1 = xs["header"] - 0.35, xs["cowl"]
        self.xb0, self.xb1 = xs["rheader"] + 0.35, xs["deck"]
        self._sec = {}
        self._grid = None

    # ------------------------------------------------------------ 基本量
    def u_of_s(self, s):
        return float(np.interp(s, self.xn - self.SX, self.SU))

    def halfw(self, x):
        w = self.W0 * float(self.fplan(self.xn - x))
        for (wf, lc, p), d in ((self.cf, (self.xn - x)), (self.cr, (x + self.xn))):
            d = d / lc
            if d < 1:
                w *= wf + (1 - wf) * (1 - (1 - max(d, 0.0)) ** p) ** (1 / p)
        return w

    def env(self, x, z, zb, flare=True):
        """侧围包络线：x 处、高度 z 的半宽(不考虑车顶截断)。"""
        z = np.asarray(z, float)
        W = self.halfw(x)
        zbelt = float(self.fbelt(self.xn - x))
        zw = min(self.zw, zbelt - 0.06)
        lo = W - self.tuck * ((zw - z) / (zw - self.gc)) ** 2
        mid = W - self.shd * ((z - zw) / (zbelt - zw)) ** 2
        d = z - zbelt
        hi = W - self.shd - self.tt * d - self.tc * d * d
        y = np.where(z <= zw, lo, np.where(z <= zbelt, mid, hi))
        c = np.clip(1 - (z - zb) / 0.05, 0, 1)
        y = y - self.curl * c * c
        if flare and self.flare:
            for xa, za, R in self.arch:
                y = y + self.flare * (1 - sstep((np.sqrt((x - xa) ** 2 + (z - za) ** 2) - R) / self.flare_w))
        return y

    def warp(self, x, y, z):
        """俯视的弧度：前后脸两侧往后收，风挡/后窗两侧往后(前)收。"""
        k = 0.0
        if self.bow_f:
            k = k - self.bow_f * sstep((x - (self.xn - self.Lbf)) / self.Lbf)
        if self.bow_r:
            k = k + self.bow_r * sstep(((self.Lbr - self.xn) - x) / self.Lbr)
        if self.bow_w or self.bow_b:
            g = sstep((z - self.zg0) / 0.10)
            k = k - self.bow_w * g * sstep((x - self.xw0) / 0.35) * (1 - sstep((x - self.xw1) / 0.5))
            k = k + self.bow_b * g * sstep((self.xb0 - x) / 0.35) * (1 - sstep((self.xb1 - x) / 0.5))
        return x + k * (y / self.W0) ** 2

    def section(self, u):
        u = min(max(float(u), 0.0), self.Umax)
        key = int(round(u * 2e5))
        s = self._sec.get(key)
        if s is not None:
            return s
        x, zt = float(np.interp(u, self.SU, self.SX)), float(np.interp(u, self.SU, self.SZ))
        rc, crown = float(np.interp(u, self.NU, self.NRC)), float(np.interp(u, self.NU, self.NCR))
        zb = float(self.fzbot(self.xn - x))
        zt = max(zt, zb + 0.003)
        W2 = self.W0 * self.W0
        zc = zt
        for _ in range(3):
            yc = float(self.env(x, zc, zb))
            zc = max(zt - crown * yc * yc / W2, zb + 0.002)
        yc = float(self.env(x, zc, zb))
        dy = (float(self.env(x, zc + 0.002, zb)) - float(self.env(x, zc - 0.002, zb))) / 0.004
        te = np.array([dy, 1.0]) / math.hypot(dy, 1.0)
        tp = np.array([-1.0, 2 * crown * yc / W2])
        tp /= np.linalg.norm(tp)
        ang = math.acos(float(np.clip(-te.dot(tp), -1, 1)))
        t = min(rc / max(math.tan(ang / 2), 1e-3), 0.85 * (zc - zb), 0.5 * yc)
        z0 = zc - te[1] * t
        y1 = yc + tp[0] * t
        zs = np.linspace(zb, z0, N1)
        zbelt = float(self.fbelt(self.xn - x))
        vb_ok = zb + 0.02 < zbelt < z0 - 0.02
        if vb_ok:
            j = int(np.argmin(np.abs(zs - zbelt)))
            j = min(max(j, 1), N1 - 2)
            zs[j] = zbelt
        ys = self.env(x, zs, zb)
        p0 = np.array([ys[-1], z0])
        p1 = np.array([y1, zt - crown * y1 * y1 / W2])
        C = np.array([yc, zc])
        ks = np.arange(1, NF + 1) / NF
        fil = np.outer((1 - ks) ** 2, p0) + np.outer(2 * ks * (1 - ks), C) + np.outer(ks ** 2, p1)
        yt = y1 * (1 - np.arange(1, N3 + 1) / N3)
        s = Sec()
        s.x, s.zb, s.zt = x, zb, zt
        s.Y = np.concatenate([ys, fil[:, 0], yt])
        s.Z = np.concatenate([zs, fil[:, 1], zt - crown * yt * yt / W2])
        s.V = np.concatenate([[0.0], np.cumsum(np.hypot(np.diff(s.Y), np.diff(s.Z)))])
        s.Vfs, s.Vfe, s.Vtot = float(s.V[N1 - 1]), float(s.V[N1 - 1 + NF]), float(s.V[-1])
        s.Vb = float(s.V[j]) if vb_ok else None
        self._sec[key] = s
        return s

    def surf(self, U, V):
        s = self.section(U)
        V = min(max(V, 0.0), s.Vtot)
        y, z = float(np.interp(V, s.V, s.Y)), float(np.interp(V, s.V, s.Z))
        return np.array([float(self.warp(s.x, y, z)), y, z])

    def side_point(self, x, z):
        zb = float(self.fzbot(self.xn - x))
        y = float(self.env(x, z, zb))
        return np.array([float(self.warp(x, y, z)), y, z])

    def normal(self, U, V):
        s = self.section(U)
        V = min(max(V, 0.0), s.Vtot)
        e = 0.004
        if V <= s.Vfs:
            z = float(np.interp(V, s.V, s.Z))
            tu = self.side_point(s.x - e, z) - self.side_point(s.x + e, z)
        else:
            D = s.Vtot - V
            u0, u1 = max(U - e, 0.0), min(U + e, self.Umax)
            if V > s.Vfe:
                tu = self.surf(u1, self.section(u1).Vtot - D) - self.surf(u0, self.section(u0).Vtot - D)
            else:
                tu = self.surf(u1, V) - self.surf(u0, V)
        tv = self.surf(U, min(V + e, s.Vtot)) - self.surf(U, max(V - e, 0.0))
        n = np.cross(tu, tv)
        l = float(np.linalg.norm(n))
        return n / l if l > 1e-12 else np.array([0.0, 1.0, 0.0])

    def vtot(self, u):
        return self.section(u).Vtot

    def dedge(self, u):
        """顶面半宽(从中线到肩部圆角)的弧长。"""
        s = self.section(u)
        return s.Vtot - s.Vfe

    def vbelt(self, u):
        s = self.section(u)
        return s.Vb if s.Vb is not None else s.Vfs

    def vz(self, u, z):
        """侧围上高度 z 处的 V。"""
        s = self.section(u)
        return float(np.interp(z, s.Z[:N1], s.V[:N1]))

    # ------------------------------------------------------------ 投影(把三视图里画的东西落到曲面上)
    def grid(self):
        if self._grid is None:
            us = np.unique(np.concatenate([np.arange(0, self.Umax, 0.02), self.SU, [self.Umax]]))
            P, GV = [], []
            for u in us:
                s = self.section(u)
                P.append(np.stack([self.warp(s.x, s.Y, s.Z), s.Y, s.Z], 1))
                GV.append(s.V)
            P, GV = np.array(P), np.array(GV)
            n, k = P.shape[0], P.shape[1]
            ii, jj = np.meshgrid(np.arange(n - 1), np.arange(k - 1), indexing="ij")
            a, b, c, d = ii * k + jj, (ii + 1) * k + jj, (ii + 1) * k + jj + 1, ii * k + jj + 1
            tris = np.concatenate([np.stack([a, b, c], -1).reshape(-1, 3), np.stack([a, c, d], -1).reshape(-1, 3)])
            flat = P.reshape(-1, 3)
            bvh = BVHTree.FromPolygons([tuple(p) for p in flat], [tuple(int(i) for i in t) for t in tris])
            uv = np.stack([np.repeat(us, k), GV.reshape(-1)], 1)
            self._grid = (bvh, flat, tris, uv)
        return self._grid

    def cast(self, origin, direction):
        bvh, P, T, uv = self.grid()
        loc, _, index, _ = bvh.ray_cast(Vector(origin), Vector(direction))
        if loc is None:
            return None
        i, j, k = T[index]
        a, b, c, p = P[i], P[j], P[k], np.array(loc)
        v0, v1, v2 = b - a, c - a, p - a
        d00, d01, d11, d20, d21 = v0.dot(v0), v0.dot(v1), v1.dot(v1), v2.dot(v0), v2.dot(v1)
        den = d00 * d11 - d01 * d01
        if abs(den) < 1e-18:
            return None
        w1, w2 = (d11 * d20 - d01 * d21) / den, (d00 * d21 - d01 * d20) / den
        q = uv[i] * (1 - w1 - w2) + uv[j] * w1 + uv[k] * w2
        return (float(q[0]), float(q[1]))

    def project(self, view, pts):
        """view: side=(s,z) 从左侧看；top=(s,y) 俯视；front/rear=(y,z)。打不到的点往车身里挪一点再试。"""
        out = []
        for p, q in pts:
            for it in range(80):
                if view == "side":
                    r = self.cast((self.xn - p, 4.0, q + 0.002 * it), (0, -1, 0))
                elif view == "top":
                    r = self.cast((self.xn - p, max(q, 1e-4) * (1 - 0.01 * it), 4.0), (0, 0, -1))
                else:
                    r = self.cast(((self.xn + 3.0) * (1 if view == "front" else -1), max(p, 1e-4) * (1 - 0.006 * it), q), (-1 if view == "front" else 1, 0, 0))
                if r is not None:
                    break
            assert r is not None, "%s: cannot project %s point (%.3f, %.3f)" % (self.sp["name"], view, p, q)
            out.append(r)
        return np.array(out)

    # ------------------------------------------------------------ 剖分
    def stations(self, h, must=(), lo=0.0, hi=None):
        hi = self.Umax if hi is None else hi
        base = [u for u in self.SU if lo <= u <= hi] + [lo, hi]
        base = sorted(set(round(float(u), 6) for u in base))
        us = []
        for a, b in zip(base, base[1:]):
            n = max(1, int(math.ceil((b - a) / h - 1e-6)))
            us += [a + (b - a) * k / n for k in range(n)]
        us.append(base[-1])
        must = sorted(set(round(float(m), 6) for m in must if lo <= m <= hi) | {round(lo, 6), round(hi, 6)})
        out = list(must)
        last = None
        for u in us:
            if min(abs(u - m) for m in must) < 0.014 or (last is not None and u - last < 0.012):
                continue
            out.append(u)
            last = u
        return sorted(out)

    def column(self, u, h, fil=3, odd=False):
        """一个断面上的采样点。odd=奇数列错开半格：三角剖分出来是规整的错位网格，高光不会锯齿。"""
        s = self.section(u)
        vs = [0.0]

        def seg(a, b, n=None):
            if b - a < 1e-4:
                return
            n = n or max(1, int(round((b - a) / h)))
            if odd and n >= 2:
                vs.extend(a + (b - a) * (k + 0.5) / n for k in range(n))
                vs.append(b)
            else:
                vs.extend(a + (b - a) * k / n for k in range(1, n + 1))
        if s.Vb is not None and 0.03 < s.Vb < s.Vfs - 0.03:
            seg(0.0, s.Vb)
            seg(s.Vb, s.Vfs)
        else:
            seg(0.0, s.Vfs)
        seg(s.Vfs, s.Vfe, fil if s.Vfe - s.Vfs > 0.03 else 1)
        seg(s.Vfe, s.Vtot)
        out = [0.0]
        for v in vs[1:-1]:
            if v - out[-1] > 0.006 and s.Vtot - v > 0.006:
                out.append(v)
        out.append(s.Vtot)
        return out

    def mesh(self, feats, h, inner=None, extra_b=(), extra_c=()):
        """带约束剖分一半车身(y>=0)。inner=dict(u0,u1,zf,t_up,t_dn)：内皮(往里偏移、只要座舱那一段、地板以上)。
        返回 Mesh：P 顶点、T 三角形(朝外为正面；内皮朝里)、C 每个三角形的类别名、UV。"""
        V2, E = [], []

        def chain(pts, closed=False):
            i0, n = len(V2), len(pts)
            V2.extend((float(p[0]), float(p[1])) for p in pts)
            E.extend((i0 + k, i0 + k + 1) for k in range(n - 1))
            if closed:
                E.append((i0 + n - 1, i0))
        cons = []                                           # 细节的约束线(用来清掉离得太近的采样点)
        for f in feats:
            for pts, closed in getattr(f, "cons", []) + getattr(f, "icons", []):
                cons.append((np.asarray(pts, float), closed))
        if inner:
            us = self.stations(h, [], inner["u0"], inner["u1"])
            zf = inner["zf"]

            def vf(u):
                s = self.section(u)
                return 0.0 if zf <= s.zb else min(self.vz(u, zf), s.Vfs)
            cols = {}
            for u in us:
                f0 = vf(u)
                cols[u] = [f0] + [v for v in self.column(u, h, 2, len(cols) % 2 == 1) if v > f0 + 0.03]
            low = [(u, cols[u][0]) for u in us]
            b1 = [(u, max(self.vbelt(u), cols[u][0] + 0.05)) for u in us]
            b2 = [(u, max(self.vbelt(u) - 0.045, cols[u][0] + 0.025)) for u in us]
            chain(low)
            chain(b1)
            chain(b2)
            cons += [(np.array(b1), False), (np.array(b2), False)]
            cen = sorted(set(us) | set(round(float(c), 6) for c in extra_c if inner["u0"] <= c <= inner["u1"]))
        else:
            us = self.stations(h)
            cols = {u: self.column(u, h, 4, i % 2 == 1) for i, u in enumerate(us)}
            low = [(u, 0.0) for u in sorted(set(us) | set(round(float(b), 6) for b in extra_b))]
            chain(low)
            cen = sorted(set(us) | set(round(float(c), 6) for c in extra_c))
        top = [(u, self.vtot(u)) for u in cen]
        chain(top)
        chain([(us[0], v) for v in cols[us[0]]])
        chain([(us[-1], v) for v in cols[us[-1]]])
        for pts, closed in cons:
            chain(pts, closed)
        S, SI = [], []
        for i, u in enumerate(us[1:-1]):
            for j, v in enumerate(cols[u][1:-1]):
                S.append((u, v))
                SI.append((i % 2 == 0) and (j % 2 == 0))
        S, SI = np.array(S), np.array(SI)
        keep = np.ones(len(S), bool)
        for pts, closed in cons:
            keep &= chain_dist(S, pts, closed) > 0.45 * h
        for f in feats:
            if f.kind == "hole":
                keep &= ~pip(S, f.poly)
            elif f.coarse and not inner:
                keep &= ~(pip(S, f.ipoly) & ~SI)
            elif f.kind == "recess" and inner:
                keep &= ~pip(S, f.ipoly)
        V2.extend((float(p[0]), float(p[1])) for p in S[keep])
        res = delaunay_2d_cdt([Vector(p) for p in V2], E, [], 0, 1e-6)
        ov = np.array([(v.x, v.y) for v in res[0]])
        T = np.array([tuple(f) for f in res[2] if len(f) == 3], int)
        a, b, c = ov[T[:, 0]], ov[T[:, 1]], ov[T[:, 2]]
        flip = ((b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (b[:, 1] - a[:, 1]) * (c[:, 0] - a[:, 0])) < 0
        T[flip] = T[flip][:, ::-1]
        cen_ = (a + b + c) / 3
        tu, tv = np.array([p[0] for p in top]), np.array([p[1] for p in top])
        lu, lv = np.array([p[0] for p in low]), np.array([p[1] for p in low])
        ok = (cen_[:, 1] < np.interp(cen_[:, 0], tu, tv)) & (cen_[:, 1] > np.interp(cen_[:, 0], lu, lv)) & (cen_[:, 0] > us[0]) & (cen_[:, 0] < us[-1])
        names = ["paint"]
        cls = np.zeros(len(T), int)

        def cid(n):
            if n not in names:
                names.append(n)
            return names.index(n)
        depth = np.zeros(len(ov))
        if inner:
            bu, bv = np.array([p[0] for p in b1]), np.array([p[1] for p in b1])
            cls[:] = np.where(cen_[:, 1] < np.interp(cen_[:, 0], bu, bv), cid("door"), cid("liner"))
            for f in feats:
                if f.kind == "hole":
                    ok &= ~pip(cen_, f.poly)
                elif f.kind == "recess":
                    ok &= ~pip(cen_, f.ipoly)
        else:
            for f in feats:
                if f.kind == "region":
                    cls[pip(cen_, f.poly)] = cid(f.cls)
            for f in feats:
                if f.kind == "recess":
                    cls[pip(cen_, f.poly)] = cid(f.cwall)
                    cls[pip(cen_, f.ipoly)] = cid(f.cin)
                    near = np.zeros(len(ov), bool)
                    for pts, closed in f.icons:
                        near |= chain_dist(ov, pts, closed) < 2e-4
                    depth[pip(ov, f.ipoly) | near] = f.depth
                elif f.kind == "groove":
                    depth[chain_dist(ov, f.line, getattr(f, "closed", False)) < 2e-4] = f.depth
            for f in feats:
                if f.kind == "hole":
                    ok &= ~pip(cen_, f.poly)
        T, cls = T[ok], cls[ok]
        P = np.full((len(ov), 3), np.nan)
        for i in np.unique(T):
            u, v = float(ov[i, 0]), float(ov[i, 1])
            p = self.surf(u, v)
            if inner:
                s = self.section(u)
                t = inner["t_up"]
                if v < s.Vfs:
                    t += (inner["t_dn"] - inner["t_up"]) * float(sstep((float(self.fbelt(self.xn - s.x)) - p[2]) / 0.045))
                p = p - self.normal(u, v) * t
            elif depth[i]:
                p = p - self.normal(u, v) * depth[i]
            P[i] = p
        m = Mesh()
        m.P, m.T, m.C, m.UV = P, (T[:, ::-1] if inner else T), [names[c] for c in cls], ov
        return m


def shell_bm(parts, mats):
    """parts=[(Mesh, 是否镜像到 -Y)] 合成一个连通的 bmesh(中线焊在一起)。mats=类别名->材质名。返回(bm, 材质名表)。"""
    bm = bmesh.new()
    uvl = bm.loops.layers.uv.new("UVMap")
    names = []
    for m, mirror in parts:
        vs = {}
        for t, c in zip(m.T, m.C):
            i, j, k = (int(t[0]), int(t[2]), int(t[1])) if mirror else (int(t[0]), int(t[1]), int(t[2]))
            pa, pb, pc = m.P[i], m.P[j], m.P[k]
            if np.linalg.norm(np.cross(pb - pa, pc - pa)) < 2e-8 or min(np.linalg.norm(pb - pa), np.linalg.norm(pc - pb), np.linalg.norm(pa - pc)) < 2e-4:
                continue
            for q in (i, j, k):
                if q not in vs:
                    p = m.P[q]
                    vs[q] = bm.verts.new((p[0], -p[1] if mirror else p[1], p[2]))
            try:
                f = bm.faces.new((vs[i], vs[j], vs[k]))
            except ValueError:
                continue
            mat = mats[c]
            if mat not in names:
                names.append(mat)
            f.material_index = names.index(mat)
            for l, q in zip(f.loops, (i, j, k)):
                l[uvl].uv = (m.UV[q][0], m.UV[q][1])
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1.5e-4)
    bm.normal_update()
    return bm, names


# ====================================================================== 一辆车
class Car:
    def __init__(self, sp):
        self.sp, self.name = sp, sp["name"]
        self.sh = sh = Shell(sp)
        self.xn = sh.xn
        self.h = sp.get("mesh", 0.072)
        w = sp["wheel"]
        self.r, self.tw = w["r"], w["w"]
        self.Ra = self.r + sp.get("arch_gap", 0.075)
        self.ax = [self.xn - s for s in sp["axles"]]
        self.wy, self.yin = [], []
        for k, x in enumerate(self.ax):
            zb = float(sh.fzbot(self.xn - x))
            yb = float(sh.env(x, self.r + self.Ra * 0.7, zb, flare=False))
            yc = yb - self.tw / 2 - sp.get("wheel_inset", 0.02)
            self.wy.append(yc)
            self.yin.append(yc - self.tw / 2 - (0.24 if k == 0 else 0.05))
        it = dict(seat="LeatherTan", trim="PlasticDark", door="PlasticGrey", liner="LinenWhite", carpet="CarpetGrey", dash="PlasticDark")
        it.update(sp.get("interior", {}))
        self.it = it
        self.mats = dict(paint=sp["paint"], roof=sp.get("paint2", sp["paint"]), glass="VehicleGlass", seal="PlasticBlack", dark="Black", grille="GrilleDark",
                         clad="PlasticDark", chrome="Chrome", door=it["door"], liner=it["liner"], bed="PlasticDark")
        self.feats, self.windows, self.lenses, self.arcs, self.inner_arcs = [], [], [], [], []
        self.extra_b, self.extra_c, self.handles, self.grille3 = [], [], [], []
        self.shift = None
        for k, s in enumerate(sp["axles"]):                    # 轮拱顶不能高过翼子板
            sec = sh.section(sh.u_of_s(s))
            if float(sec.Z[N1 - 1 + NF:].min()) < self.r + self.Ra + 0.02:
                print("  WARN %s: arch %d top %.3f above fender %.3f" % (self.name, k, self.r + self.Ra, float(sec.Z[N1 - 1 + NF:].min())))
        self.layout()
        self.make_features()

    def X(self, s):
        return self.xn - s

    # ------------------------------------------------------------ 座舱布置
    def layout(self):
        sp, sh = self.sp, self.sh
        st = sp["seats"]
        nd = sh.node
        c = Mesh()
        c.zc = st["z"]                                   # 坐垫上表面高度
        c.zf = st.get("floor", c.zc - 0.30)              # 地板上表面
        c.xc = float(np.interp(nd["cowl"], sh.SU, sh.SX))    # 风挡下沿的 x
        c.zcowl = float(np.interp(nd["cowl"], sh.SU, sh.SZ))
        c.sfw = max(sp["axles"][0] + self.Ra + 0.05, (self.xn - c.xc) + 0.04)    # 防火墙(离车头的距离)
        c.xfw = self.xn - c.sfw
        c.t_dn = sp.get("door_t", 0.12)
        c.u0 = nd["cowl"] - 0.10
        c.zcargo = self.r + self.Ra + 0.05                # 行李厢地板(高过后轮拱)
        kind = sp.get("tail", "sedan")
        if kind == "sedan":
            c.u1 = nd["deck"] + 0.07
        elif kind == "pickup":
            c.u1 = nd["deck"] - 0.02
        else:
            c.u1 = self.u_rear_at(c.zcargo - 0.02)
        c.xh = [self.xn - st["front"]] + ([self.xn - st["rear"]] if st.get("rear") else [])      # 臀点 x
        c.y = st.get("y", 0.36)
        self.cab = c

    def u_front_at(self, z):
        sh = self.sh
        i = int(np.argmax(sh.SZ))
        return float(np.interp(z, sh.SZ[:i + 1], sh.SU[:i + 1]))

    def u_rear_at(self, z):
        sh = self.sh
        i = int(np.argmax(sh.SZ))
        return float(np.interp(z, sh.SZ[i:][::-1], sh.SU[i:][::-1]))

    def wall_y(self, x, z, inner=True):
        """车门内侧面(inner)或外皮在 (x,z) 的 y。"""
        sh = self.sh
        zb = float(sh.fzbot(self.xn - x))
        y = float(sh.env(x, max(z, zb), zb, flare=False))
        if not inner:
            return y
        zbelt = float(sh.fbelt(self.xn - x))
        return y - (0.035 + (self.cab.t_dn - 0.035) * float(sstep((zbelt - z) / 0.045)))

    def top_pt(self, s, y, lift=0.0):
        """顶面上 (离车头 s, 横向 y) 的点，沿法线抬高 lift。"""
        sh = self.sh
        u = sh.u_of_s(s)
        return self.top_uv(u, y, lift)

    def top_uv(self, u, y, lift=0.0):
        sh = self.sh
        sec = sh.section(u)
        v = float(np.interp(-abs(y), -sec.Y[N1 - 1 + NF:], sec.V[N1 - 1 + NF:]))
        p = sh.surf(u, v)
        n = sh.normal(u, v)
        p = p + n * lift
        if y < 0:
            p[1], n[1] = -p[1], -n[1]
        return p, n

    # ------------------------------------------------------------ 细节
    def cext(self, u_from, u_to):
        n = max(2, int(abs(u_to - u_from) / 0.02) + 1)
        return [(u, self.sh.vtot(u) + 0.05) for u in np.linspace(u_from, u_to, n)]

    def snap_c(self, uv, start=True, end=True):
        for i in ([0] if start else []) + ([-1] if end else []):
            uv[i, 1] = self.sh.vtot(uv[i, 0])
            self.extra_c.append(float(uv[i, 0]))

    def arc_side(self, k, R, n=None, zmin=0.006):
        """轮拱圆弧(侧视)从前下到后下，投到车身上；两端贴到门槛线(V=0)。"""
        sh = self.sh
        xa, za = self.ax[k], self.r

        def ok(t):
            x = xa + R * math.cos(t)
            return za + R * math.sin(t) >= float(sh.fzbot(self.xn - x)) + zmin
        ta = next(t for t in np.linspace(-math.pi / 2, math.pi / 2, 400) if ok(t))
        tb = next(t for t in np.linspace(1.5 * math.pi, math.pi / 2, 400) if ok(t))
        n = n or max(16, int(R * (tb - ta) / 0.05))
        ts = np.linspace(ta, tb, n)
        uv = sh.project("side", [(self.xn - (xa + R * math.cos(t)), za + R * math.sin(t)) for t in ts])
        uv[0, 1] = uv[-1, 1] = 0.0
        self.extra_b += [float(uv[0, 0]), float(uv[-1, 0])]
        return uv

    def top_chain(self, u0, u1, inset, r):
        """顶面上的 U 形线(半边)：从中线横着出来、沿肩线内侧 inset 走、再横着回中线。"""
        sh = self.sh
        n = max(2, int((u1 - u0) / 0.2) + 1)
        us = np.linspace(u0, u1, n)
        pts = [(u0, 0.0)] + [(u, sh.dedge(u) - inset) for u in us] + [(u1, 0.0)]
        P, _ = fillet2(pts, [0, r] + [0] * (n - 2) + [r, 0])
        P = densify(P, 0.04)
        uv = np.array([(u, sh.vtot(u) - d) for u, d in P])
        self.snap_c(uv)
        return uv

    def add_glass_top(self, u0, u1, frame_=0.045, r=0.06, seal=0.013):
        O = self.top_chain(u0, u1, frame_, r)
        I = self.top_chain(u0 + seal, u1 - seal, frame_ + seal, max(r - seal, 0.02))
        f = Feat("recess", poly=np.vstack([O, self.cext(O[-1, 0], O[0, 0])]), cons=[(O, False)], ipoly=np.vstack([I, self.cext(I[-1, 0], I[0, 0])]), icons=[(I, False)],
                 depth=0.004, cin="glass", cwall="seal", coarse=True, tag="window")
        self.feats.append(f)
        self.windows.append(f)

    def add_pane(self, s0, s1, frame_=0.042, sill=0.016, r=0.035, seal=0.013):
        sh = self.sh
        ua, ub = sh.u_of_s(s0), sh.u_of_s(s1)
        lo, hi = [], []
        for u in np.arange(ua, ub + 1e-6, 0.015):
            s = sh.section(u)
            if s.Vb is None:
                continue
            v0, v1 = s.Vb + sill, s.Vfs - frame_
            if v1 - v0 >= 0.045:
                lo.append((u, v0))
                hi.append((u, v1))
        if len(lo) < 4:
            return
        P = np.vstack([simplify(lo, 0.002), simplify(hi, 0.002)[::-1]])
        P = densify(round_closed(P, r), 0.04, True)
        I = offset_closed(P, seal)
        f = Feat("recess", poly=P, cons=[(P, True)], ipoly=I, icons=[(I, True)], depth=0.004, cin="glass", cwall="seal", coarse=True, tag="window")
        self.feats.append(f)
        self.windows.append(f)

    def add_groove(self, uv, w=0.0035, depth=0.0045, side=0, cs=False, ce=False, closed=False):
        uv = np.array(uv, float)
        if closed:
            L, R = offset_closed(uv, w), offset_closed(uv, -w)
        else:
            L, R = offset_open(uv, w), offset_open(uv, -w)
            for q in (uv, L, R):
                self.snap_c(q, cs, ce)
        self.feats.append(Feat("groove", line=uv, cons=[(uv, closed), (L, closed), (R, closed)], depth=depth, side=side, closed=closed))

    def add_seam_side(self, pts, radii=None, side=0):
        P, _ = fillet2(pts, radii or [0] + [0.03] * (len(pts) - 2) + [0])
        self.add_groove(self.sh.project("side", densify(P, 0.045)), side=side)

    def add_panel(self, u0, u1, inset=0.012, r=0.05):
        self.add_groove(self.top_chain(u0, u1, inset, r), cs=True, ce=True)

    def add_recess(self, view, poly, r=0.015, depth=0.014, cin="dark", cwall="dark", inset=0.004, tag="", side=0):
        P = np.array(poly, float)
        if r:
            P = round_closed(P, r)
        O = densify(P, 0.03, True)
        uo, ui = self.sh.project(view, O), self.sh.project(view, offset_closed(O, inset))
        self.feats.append(Feat("recess", poly=uo, cons=[(uo, True)], ipoly=ui, icons=[(ui, True)], depth=depth, cin=cin, cwall=cwall, tag=tag, side=side))
        return uo

    def add_lamp(self, view, kind, poly, r=0.015, depth=0.014):
        """灯位：车身上一个深色凹槽 + 灯罩网格里一块同形状的灯片。poly=[(y/前(后)脸半宽, z)]。"""
        wf = self.sh.W0 * float(self.sh.fplan(0.0 if view == "front" else self.sh.L))
        P = np.array([(y * wf, z) for y, z in poly])
        self.add_recess(view, P, r, depth, tag="lamp")
        Q = P
        if r:
            n = len(P)
            m = (P[0] + P[1]) / 2
            Q, _ = fillet2([m] + [P[(1 + k) % n] for k in range(n)] + [m], [0] + [r] * n + [0], step=math.radians(95))
            Q = Q[:-1]
        self.lenses.append((kind, self.sh.project(view, offset_closed(densify(Q, 0.10, True), -0.003))))

    def add_grille(self, view, poly, cls="grille", depth=0.02, r=0.02, inset=0.006):
        """跨中线的格栅/进气口(半边)：poly=[(y,z)] 从中线出发、回到中线。"""
        P, _ = fillet2(poly, [0] + [r] * (len(poly) - 2) + [0])
        P = densify(P, 0.03)
        c = P.mean(0)
        I = offset_open(P, inset)
        if np.linalg.norm(I[len(I) // 2] - c) > np.linalg.norm(P[len(P) // 2] - c):
            I = offset_open(P, -inset)
        Fr = 2 * P - I                                         # 镀铬框的中心线：凹槽外沿再往外 6 毫米，压在车身上(不和槽壁叠)
        I[0, 0] = I[-1, 0] = Fr[0, 0] = Fr[-1, 0] = 0.0
        uo, ui, uf = self.sh.project(view, P), self.sh.project(view, I), self.sh.project(view, Fr[::2])
        self.snap_c(uo)
        self.snap_c(ui)
        uf[0, 1], uf[-1, 1] = self.sh.vtot(uf[0, 0]), self.sh.vtot(uf[-1, 0])
        self.feats.append(Feat("recess", poly=np.vstack([uo, self.cext(uo[-1, 0], uo[0, 0])]), cons=[(uo, False)], ipoly=np.vstack([ui, self.cext(ui[-1, 0], ui[0, 0])]), icons=[(ui, False)],
                               depth=depth, cin=cls, cwall="seal", tag="grille"))
        self.grille3.append((uf if cls == "grille" else None, depth, view, P))

    def add_clad(self, zf, zr, hs, ring=0.0):
        """下护板(黑塑料)：前脸 zf 以下、后脸 zr 以下、侧面门槛往上 hs；ring>0 时轮拱外再包一圈。"""
        sh = self.sh
        uf, ur = self.u_front_at(zf), self.u_rear_at(zr)
        a = [(uf, v) for v in np.linspace(sh.vtot(uf), hs, max(3, int((sh.vtot(uf) - hs) / 0.05)))]
        b = [(u, hs) for u in np.linspace(uf, ur, max(3, int((ur - uf) / 0.06)))][1:-1]
        c = [(ur, v) for v in np.linspace(hs, sh.vtot(ur), max(3, int((sh.vtot(ur) - hs) / 0.05)))]
        line = np.array(a + b + c)
        self.snap_c(line)
        poly = np.array([(-1, -1), (sh.Umax + 1, -1), (sh.Umax + 1, 9), (ur, 9), (ur, hs), (uf, hs), (uf, 9), (-1, 9)], float)
        self.feats.append(Feat("region", poly=poly, cons=[(line, False)], cls="clad"))
        if ring:
            for k in range(2):
                uv = self.arc_side(k, self.Ra + ring)
                self.feats.append(Feat("region", poly=uv, cons=[(uv, False)], cls="clad"))

    def add_roof2(self):
        sh = self.sh
        u0, u1 = sh.node["header"] - 0.03, sh.node["rheader"] + 0.03
        us = np.linspace(u0, u1, max(4, int((u1 - u0) / 0.06)))
        line = np.array([(u0, sh.vtot(u0))] + [(u, sh.section(u).Vfs - 0.014) for u in us] + [(u1, sh.vtot(u1))])
        line = np.vstack([densify(line[:2], 0.05)[:-1], line[1:-1], densify(line[-2:], 0.05)[1:]])
        self.snap_c(line)
        self.feats.append(Feat("region", poly=np.vstack([line, self.cext(u1, u0)]), cons=[(line, False)], cls="roof"))

    def make_features(self):
        sp, sh = self.sp, self.sh
        nd = sh.node
        if sp.get("clad"):
            self.add_clad(**sp["clad"])
        if sp.get("roof2"):
            self.add_roof2()
        for fn in sp.get("pre", []):
            fn(self)
        # 车窗
        ws = sp.get("ws", (0.05, 0.09))
        self.add_glass_top(nd["cowl"] + ws[0], nd["header"] - ws[1])
        bl = sp.get("bl", ("rheader", 0.09, "deck", 0.05))
        if bl:
            self.add_glass_top(nd[bl[0]] + bl[1], nd[bl[2]] - bl[3])
        for p in sp["panes"]:
            self.add_pane(*p)
        # 车门缝线和把手凹槽
        doors = sp.get("doors", [])
        za = self.r
        for i, (s0, s1) in enumerate(doors):
            zs0, zs1 = float(sh.fzbot(s0)) + 0.075, float(sh.fzbot(s1)) + 0.075
            t0, t1 = float(sh.fbelt(s0)) + 0.006, float(sh.fbelt(s1)) + 0.006
            pts, rad = [], []
            if i == 0 or abs(doors[i - 1][1] - s0) > 0.02:
                sf, Rr = sp["axles"][0], self.Ra + 0.055
                if s0 < sf + Rr - 0.01:                       # 前缘落在前轮拱范围里：沿轮拱走
                    q0, q1 = math.acos((s0 - sf) / Rr), math.asin(min(1.0, max(-1.0, (zs0 - za) / Rr)))
                    pts += [(s0, t0)] + [(sf + Rr * math.cos(q), za + Rr * math.sin(q)) for q in np.linspace(q0, q1, 9)]
                    rad += [0] * 10
                else:
                    pts += [(s0, t0), (s0, zs0)]
                    rad += [0, 0.03]
            else:
                pts += [(s0, zs0)]
                rad += [0]
            sr, Rr = sp["axles"][1], self.Ra + 0.055
            if sr - Rr + 0.01 < s1 < sr:                      # 后缘落在后轮拱范围里
                q0, q1 = math.asin(min(1.0, max(-1.0, (zs1 - za) / Rr))), math.acos((sr - s1) / Rr)
                pts += [(sr - Rr * math.cos(q), za + Rr * math.sin(q)) for q in np.linspace(q0, q1, 9)] + [(s1, t1)]
                rad += [0] * 10
            else:
                pts += [(s1, zs1), (s1, t1)]
                rad += [0.03, 0]
            rad[0] = rad[-1] = 0
            self.add_seam_side(pts, rad)
            hs_ = s1 - sp.get("handle_off", 0.16)
            hz = float(sh.fbelt(hs_)) - sp.get("handle_drop", 0.085)
            if sp.get("handles", True):
                self.add_recess("side", [(hs_ - 0.10, hz - 0.028), (hs_ + 0.10, hz - 0.028), (hs_ + 0.10, hz + 0.028), (hs_ - 0.10, hz + 0.028)], r=0.022, depth=0.014, tag="handle")
                self.handles.append((hs_, hz))
        # 机盖、后备厢盖/尾门
        hd = sp.get("hood", ("nose", 0.07, "cowl", 0.03))
        if hd:
            self.add_panel(nd[hd[0]] + hd[1], nd[hd[2]] - hd[3])
        tk = sp.get("trunk")
        if tk:
            self.add_panel(nd[tk[0]] + tk[1], nd[tk[2]] + tk[3], r=tk[4] if len(tk) > 4 else 0.05, inset=tk[5] if len(tk) > 5 else 0.012)
        if sp.get("fuel"):
            s, z, side = sp["fuel"]
            self.add_groove(sh.project("side", [(s + 0.075 * math.cos(q), z + 0.075 * math.sin(q)) for q in np.linspace(0, TAU, 17)[:-1]]), closed=True, side=side)
        for view, poly, kw in sp.get("grilles", []):
            self.add_grille(view, poly, **kw)
        for view, kind, poly, kw in sp.get("lamps", []):
            self.add_lamp(view, kind, poly, **kw)
        for fn in sp.get("post", []):
            fn(self)
        # 轮拱(最后挖)
        for k in range(2):
            uv = self.arc_side(k, self.Ra)
            self.feats.append(Feat("hole", poly=uv, cons=[(uv, False)]))
            self.arcs.append(uv)
            self.inner_arcs.append(self.arc_side(k, self.Ra + 0.015, n=14))

    # ------------------------------------------------------------ 车身各层
    def shell(self, a):
        sh = self.sh
        left = sh.mesh([f for f in self.feats if f.side >= 0], self.h, extra_b=self.extra_b, extra_c=self.extra_c)
        right = sh.mesh([f for f in self.feats if f.side <= 0], self.h, extra_b=self.extra_b, extra_c=self.extra_c) if any(f.side for f in self.feats) else left
        bm, names = shell_bm([(left, False), (right, True)], self.mats)
        merge_multi(a, bm, names, 38.0)

    def inner(self, a):
        """内皮(车顶内衬、立柱、车门内板)和窗洞的侧壁。"""
        sh, c = self.sh, self.cab
        fs = [Feat("recess", poly=f.ipoly, ipoly=f.ipoly, icons=f.icons, cons=[]) for f in self.windows]
        fs += [Feat("hole", poly=uv, cons=[(uv, False)]) for uv in self.inner_arcs]
        m = sh.mesh(fs, 0.13, inner=dict(u0=c.u0, u1=c.u1, zf=c.zf - 0.03, t_up=0.035, t_dn=c.t_dn), extra_c=self.extra_c)
        bm, names = shell_bm([(m, False), (m, True)], self.mats)
        merge_multi(a, bm, names, 38.0)
        for f in self.windows:
            for pts, closed in f.icons:
                pts = list(pts[::2]) + ([] if closed or len(pts) % 2 else [pts[-1]])
                A = [sh.surf(u, v) - sh.normal(u, v) * f.depth for u, v in pts]
                B = [sh.surf(u, v) - sh.normal(u, v) * 0.035 for u, v in pts]
                n = len(A)
                F = [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n if closed else n - 1)]
                cen = np.mean(A, 0)
                if not closed:
                    cen[1] = 0.0
                for sgn in (1, -1):
                    with a.at(scale=(1, sgn, 1)):
                        raw(a, A + B, F, "PlasticBlack", toward=cen)

    def wells(self, a):
        """轮拱内衬(朝车轮)和它在车厢里鼓出来的包(朝车厢)。"""
        sh, c = self.sh, self.cab
        for k, uv in enumerate(self.arcs):
            A = [sh.surf(u, v) for u, v in uv]
            xa, za, R = sh.arch[k]
            yin, yc = self.yin[k], self.wy[k]
            n = len(A)
            V = [tuple(p) for p in A] + [(p[0], yin, p[2]) for p in A] + [(xa, yin, za)]
            F = [(i, i + 1, n + i + 1, n + i) for i in range(n - 1)] + [(2 * n, n + i, n + i + 1) for i in range(n - 1)] + [(2 * n, 2 * n - 1, n)]
            Rh = R + 0.04
            yo = self.wall_y(xa, za + R * 0.5, inner=False) - 0.03
            y1 = yin - 0.02
            t0 = math.asin(max(-0.9, min(0.0, (c.zf - 0.04 - za) / Rh)))
            ts = np.linspace(t0, math.pi - t0, 18)
            H = [(xa + Rh * math.cos(t), yo, za + Rh * math.sin(t)) for t in ts] + [(xa + Rh * math.cos(t), y1, za + Rh * math.sin(t)) for t in ts] + [(xa, y1, za)]
            m = len(ts)
            HF = [(i, i + 1, m + i + 1, m + i) for i in range(m - 1)] + [(2 * m, m + i, m + i + 1) for i in range(m - 1)]
            lip = [np.array(p) + np.array([0, 0.004, 0]) for p in A[1:-1][::2]]      # 不走到两端：贴门槛那一段拐得急，扫掠会甩出尖片
            for sgn in (1, -1):
                with a.at(scale=(1, sgn, 1)):
                    raw(a, V, F, "PlasticBlack", toward=(xa, yc, za))
                    raw(a, H, HF, self.it["trim"], away=(xa, yo, za))
                    a.tube(lip, self.sp.get("lip_r", 0.008), self.mats["clad"] if (self.sp.get("clad") or {}).get("ring") else self.mats["paint"], seg=6, caps=True)

    def under(self, a):
        """底盘平板。"""
        sh = self.sh
        xs = set(float(x) for x in np.arange(-self.xn + 0.004, self.xn - 0.004, 0.16)) | {self.xn - 0.004}
        rng = []
        for k, uv in enumerate(self.arcs):
            x1, x0 = sh.surf(*uv[0])[0], sh.surf(*uv[-1])[0]
            rng.append((x0, x1, self.yin[k]))
            xs |= {x0 - 0.004, x0 + 0.004, x1 - 0.004, x1 + 0.004}
        rows = []
        for x in sorted(xs):
            zb = float(sh.fzbot(self.xn - x))
            hw = float(sh.env(x, zb + 0.004, zb, flare=False)) - 0.004
            for x0, x1, yin in rng:
                if x0 < x < x1:
                    hw = min(hw, yin)
            rows.append([(float(sh.warp(x, y, zb + 0.004)), y, zb + 0.004) for y in (-hw, -hw / 2, 0.0, hw / 2, hw)])
        V = [p for r in rows for p in r]
        F = [(i * 5 + j, i * 5 + j + 1, (i + 1) * 5 + j + 1, (i + 1) * 5 + j) for i in range(len(rows) - 1) for j in range(4)]
        raw(a, V, F, "PlasticBlack", away=(0, 0, 5))

    # ------------------------------------------------------------ 内饰
    def plate(self, a, x0, x1, z, mat, grow=0.02, step=0.12):
        """跟着车身俯视轮廓走的水平板(单面朝上)：地板、行李厢地板、后窗台。后轮包的位置自动收窄。"""
        sh = self.sh
        Rh = self.Ra + 0.045
        xs = set(float(x) for x in np.linspace(x0, x1, max(2, int(abs(x1 - x0) / step) + 1)))
        low = z < self.r + self.Ra + 0.03
        if low:
            for xa in self.ax:
                xs |= {x for x in (xa - Rh - 0.002, xa - Rh + 0.002, xa + Rh - 0.002, xa + Rh + 0.002) if min(x0, x1) < x < max(x0, x1)}
        rows = []
        for x in sorted(xs):
            hw = self.wall_y(x, z + 0.03) + grow
            if low:
                for k, xa in enumerate(self.ax):
                    if abs(x - xa) < Rh:
                        hw = min(hw, self.yin[k] - 0.03)
            rows.append([(x, y, z) for y in (-hw, -hw / 2, 0.0, hw / 2, hw)])
        V = [p for r in rows for p in r]
        F = [(i * 5 + j, i * 5 + j + 1, (i + 1) * 5 + j + 1, (i + 1) * 5 + j) for i in range(len(rows) - 1) for j in range(4)]
        raw(a, V, F, mat, toward=(0, 0, 9))

    def seat(self, a, xh, y, w, heads=(0.0,), bh=0.60, rec=22.0, cl=0.50):
        """座椅：xh=臀点 x。底座、坐垫、靠背、头枕。"""
        c, it = self.cab, self.it
        zf, zc = c.zf, c.zc
        a.span(xh - 0.13, xh + 0.30, y - w / 2 + 0.05, y + w / 2 - 0.05, zf - 0.01, zc - 0.09, it["trim"], bevel=0.015)
        a.cushion((xh + 0.10, y, zc - 0.045), (cl, w, 0.13), it["seat"], puff=0.018, round_=0.045, wrinkle=0.002, rot=(0, -5, 0), res=0.09)
        q = math.radians(rec)
        d = Vector((-math.sin(q), 0, math.cos(q)))
        pv = Vector((xh - 0.14, y, zc - 0.01))
        a.cushion(pv + d * (bh / 2), (bh, w, 0.12), it["seat"], puff=0.018, round_=0.045, wrinkle=0.002, rot=(0, -(90 + rec), 0), res=0.09)
        for hy in heads:
            o = Vector((0, hy, 0))
            a.box(pv + o + d * (bh + 0.115), (0.10, 0.24, 0.17), it["seat"], bevel=0.035, seg=2, rot=(0, -rec + 8, 0))
            for s in (-0.06, 0.06):
                a.rod(pv + o + Vector((0, s, 0)) + d * (bh - 0.03), pv + o + Vector((0, s, 0)) + d * (bh + 0.06), 0.006, "Steel", seg=6)

    def interior(self, a):
        sp, sh, c, it = self.sp, self.sh, self.cab, self.it
        st = sp["seats"]
        zf, zc = c.zf, c.zc
        xh0 = c.xh[0]
        xbk = c.xh[-1] - 0.53                                  # 后隔板
        kind = sp.get("tail", "sedan")
        zh = self.r + self.Ra + 0.05                           # 后轮包顶
        # 地板、中央通道、防火墙、后隔板
        self.plate(a, xbk - 0.02, c.xfw + 0.02, zf, it["carpet"])
        a.span(xbk, c.xfw, -0.085, 0.085, zf - 0.03, zf + (0.10 if st.get("tunnel", True) else 0.02), it["carpet"], bevel=0.03)
        ywf = self.wall_y(c.xfw, zf + 0.25, inner=False) - 0.05
        xr = min(c.xc - 0.40, c.xfw - 0.16)                    # 仪表台后沿(朝乘员的一面)
        zt0 = c.zcowl - sp.get("dash_drop", 0.03)
        a.span(c.xfw, c.xfw + 0.02, -ywf, ywf, zf - 0.02, zt0 - 0.10, "PlasticBlack", bevel=0.002)
        ynr = min(self.wall_y(xbk, zf + 0.2), self.yin[1] - 0.03 if abs(xbk - self.ax[1]) < self.Ra + 0.05 else 9)
        ztop = dict(sedan=float(np.interp(sh.node["deck"], sh.SU, sh.SZ)) - 0.09, pickup=float(np.interp(sh.node["deck"], sh.SU, sh.SZ)) + 0.02).get(kind, c.zcargo)
        a.span(xbk - 0.02, xbk, -ynr, ynr, zf - 0.02, min(zh, ztop), it["trim"], bevel=0.002)
        if ztop > zh + 0.02:
            yw = self.wall_y(xbk, zh + 0.05) + 0.03
            a.span(xbk - 0.021, xbk - 0.001, -yw, yw, zh, ztop, it["trim"], bevel=0.002)
        if kind == "sedan":
            self.plate(a, float(np.interp(sh.node["deck"], sh.SU, sh.SX)) - 0.03, xbk, ztop, it["trim"], grow=0.03)
        elif kind != "pickup":
            self.plate(a, float(np.interp(c.u1, sh.SU, sh.SX)) + 0.05, xbk, c.zcargo, it["carpet"], grow=0.03)
        # 仪表台
        yd = self.wall_y(xr + 0.15, zt0 - 0.12) + 0.01
        xa = c.xc - 0.03
        a.prism([(xa, zt0 - 0.05), (xr + 0.06, zt0), (xr, zt0 - 0.035), (xr + 0.03, zt0 - 0.21), (xr + 0.10, zt0 - 0.37), (xa, zt0 - 0.37)], 2 * yd, it["dash"], plane="xz", bevel=0.012)
        a.prism([(xr + 0.035, zt0 - 0.02), (xr + 0.02, zt0 + 0.06), (xr + 0.15, zt0 + 0.065), (xr + 0.24, zt0 - 0.02)], 0.36, it["dash"], plane="xz", offset=c.y, bevel=0.012)
        screen_slab(a, None, (xr + 0.024, c.y, zt0 + 0.018), 0.26, 0.062)
        for s in (-0.07, 0.07):                                # 两个表盘圈
            a.cyl((xr + 0.02, c.y + s, zt0 + 0.018), (xr + 0.008, c.y + s, zt0 + 0.018), 0.026, "Chrome", seg=14)
        screen_slab(a, "Screens/clock", (xr - 0.004, 0.0, zt0 - 0.085), 0.25, 0.14)
        for y in (-yd + 0.12, -0.20, 0.20, yd - 0.12):         # 出风口
            a.box((xr + 0.004, y, zt0 - 0.075 if abs(y) > 0.25 else zt0 - 0.20), (0.03, 0.11, 0.045), "Black", bevel=0.004, seg=1)
        a.box((xr + 0.02, -c.y, zt0 - 0.22), (0.03, 0.34, 0.012), "PlasticBlack", bevel=0.003, seg=1)          # 手套箱拉手
        # 方向盘和转向柱
        xs, zs = min(xh0 + 0.43, xr - 0.08), zc + 0.335
        with a.at((xs, c.y, zs), rot=(0, 24, 0)):
            a.tube([(0, 0.185 * math.cos(t), 0.185 * math.sin(t)) for t in np.linspace(0, TAU, 21)[:-1]], 0.016, "LeatherBlack", seg=8, closed=True)
            a.cyl((0.035, 0, 0), (-0.012, 0, 0), 0.052, it["dash"], seg=16, bevel=0.008)
            for s in (-1, 1):
                a.box((0.012, s * 0.115, 0.0), (0.02, 0.14, 0.034), it["dash"], bevel=0.006, seg=1)
                a.box((0.10, s * 0.13, 0.03), (0.018, 0.15, 0.018), "PlasticBlack", bevel=0.004, seg=1)          # 灯光/雨刷拨杆
            a.box((0.012, 0, -0.105), (0.02, 0.038, 0.15), it["dash"], bevel=0.006, seg=1)
            a.cyl((0.03, 0, 0), (max(0.12, xr - xs + 0.12), 0, 0), 0.036, "PlasticBlack", seg=14)
        # 踏板
        for k, (dy, hgt) in enumerate(((-0.13, 0.11), (0.0, 0.09), (0.12, 0.09))):
            a.box((c.xfw - 0.07, c.y + dy, zf + 0.13), (0.018, 0.05 if k else 0.045, hgt), "Rubber", bevel=0.004, seg=1, rot=(0, -22, 0))
            a.rod((c.xfw - 0.06, c.y + dy, zf + 0.15), (c.xfw + 0.0, c.y + dy, zf + 0.26), 0.007, "Steel", seg=6)
        # 中控台
        a.span(xh0 - 0.34, xr + 0.03, -0.095, 0.095, zf + 0.02, zc + 0.045, it["dash"], bevel=0.02)
        a.box((xh0 - 0.17, 0, zc + 0.075), (0.30, 0.16, 0.07), it["seat"], bevel=0.025, seg=3)          # 扶手
        a.cyl((xh0 + 0.20, 0, zc + 0.03), (xh0 + 0.185, 0, zc + 0.13), 0.011, "Steel", seg=10)
        a.sphere((xh0 + 0.183, 0, zc + 0.145), 0.026, "LeatherBlack", seg=12)
        for s in (-0.045, 0.045):                              # 杯托
            a.cyl((xh0 + 0.03, s, zc + 0.04), (xh0 + 0.03, s, zc + 0.053), 0.037, "Black", seg=14)
        a.box((xh0 + 0.33, 0, zc + 0.06), (0.10, 0.03, 0.05), "PlasticBlack", bevel=0.008, seg=1, rot=(0, -20, 0))   # 手刹
        # 座椅
        wf = min(0.50, 2 * (c.y - 0.105))
        for s in (1, -1):
            self.seat(a, xh0, s * c.y, wf, rec=st.get("rec", 22.0), bh=st.get("bh", 0.60))
        self.seat_pos = [("seat_driver", (xh0, c.y, zc)), ("seat_passenger_1", (xh0, -c.y, zc))]
        if len(c.xh) > 1:
            x2 = c.xh[1]
            lim = self.wall_y(x2, zc + 0.1) - 0.04
            if x2 - 0.5 < self.ax[1] + self.Ra + 0.05:
                lim = min(lim, self.yin[1] - 0.03)
            ry = st.get("rear_y", min(0.40, lim - 0.24))
            if st.get("n", 3) == 3:
                self.seat(a, x2, 0.0, 2 * lim, heads=(ry, 0.0, -ry), rec=24.0, bh=0.58)
                self.seat_pos += [("seat_passenger_2", (x2, ry, zc)), ("seat_passenger_3", (x2, -ry, zc)), ("seat_passenger_4", (x2, 0.0, zc))]
            else:
                ry = st.get("rear_y", min(0.34, lim - 0.22))
                for s in (1, -1):
                    self.seat(a, x2, s * ry, min(0.46, 2 * (lim - ry), 2 * ry - 0.04), rec=24.0, bh=0.56)
                self.seat_pos += [("seat_passenger_2", (x2, ry, zc)), ("seat_passenger_3", (x2, -ry, zc))]
        # 门内板上的扶手、拉手、扬声器
        for s in (1, -1):
            with a.at(scale=(1, s, 1)):
                for i, xh in enumerate(c.xh):
                    if i and not sp.get("rear_doors", True):
                        continue
                    yw = self.wall_y(xh + 0.12, zc + 0.20)
                    a.box((xh + 0.12, yw - 0.025, zc + 0.20), (0.46, 0.075, 0.05), it["trim"], bevel=0.015)
                    a.box((xh + 0.30, yw - 0.07, zc + 0.245), (0.10, 0.014, 0.022), "Chrome", bevel=0.004, seg=1)
                    yw = self.wall_y(xh + 0.42, zf + 0.20)
                    a.cyl((xh + 0.42, yw + 0.02, zf + 0.20), (xh + 0.42, yw - 0.009, zf + 0.20), 0.07, "Black", seg=12)
        # 车内后视镜
        ws = sp.get("ws", (0.05, 0.09))
        p, n = self.top_uv(sh.node["header"] - ws[1] - 0.02, 0.0, -0.085)
        a.box((p[0] - 0.01, 0, p[2]), (0.028, 0.23, 0.065), "PlasticBlack", bevel=0.01, seg=1)
        a.rod((p[0] - 0.005, 0, p[2] + 0.02), (p[0] + 0.02, 0, p[2] + 0.06), 0.008, "PlasticBlack", seg=6)
        # 头顶净空(坐垫到车顶内衬)，给接入的人看
        self.headroom = []
        for xh in c.xh:
            p, n = self.top_pt(self.xn - (xh - 0.18), c.y)
            self.headroom.append(round(float(p[2]) - 0.035 - zc, 3))

    # ------------------------------------------------------------ 外饰小件
    def plate_at(self, a, view, z):
        sh = self.sh
        u, v = sh.project(view, [(0.0, z)])[0]
        p, n = sh.surf(u, sh.vtot(u)), sh.normal(u, sh.vtot(u) - 0.01)
        n[1] = 0
        n /= np.linalg.norm(n)
        ang = -math.degrees(math.atan2(n[2], n[0]))
        a.box(p - n * 0.002, (0.016, 0.47, 0.165), "PlasticBlack", bevel=0.004, seg=1, rot=(0, ang, 0))
        a.box(p + n * 0.005, (0.014, 0.44, 0.14), "PlasticWhite", bevel=0.003, seg=1, rot=(0, ang, 0))

    def exterior(self, a):
        sp, sh = self.sp, self.sh
        nd = sh.node
        paint = self.mats["paint"]
        if sp.get("plate_f"):
            self.plate_at(a, "front", sp["plate_f"])
        if sp.get("plate_r"):
            self.plate_at(a, "rear", sp["plate_r"])
        for s in (1, -1):
            with a.at(scale=(1, s, 1)):
                for hs_, hz in self.handles:                   # 门把手
                    p = sh.side_point(self.xn - hs_, hz)
                    a.box((p[0], p[1] + 0.004, p[2]), (0.17, 0.02, 0.024), sp.get("handle_mat", paint), bevel=0.008, seg=2)
                for uo, depth, view, P in self.grille3:        # 格栅镀铬框和横条
                    if uo is not None:
                        a.tube([sh.surf(u, v) + sh.normal(u, v) * 0.003 for u, v in uo], 0.007, "Chrome", seg=6)
                    z0, z1 = P[:, 1].min(), P[:, 1].max()
                    ns = max(1, int((z1 - z0) / sp.get("slat", 0.032)) - 1)
                    for k in range(ns):
                        z = z0 + (z1 - z0) * (k + 1) / (ns + 1)
                        ym = max(float(np.interp(z, [P[i][1], P[i + 1][1]], [P[i][0], P[i + 1][0]]) if P[i][1] < P[i + 1][1] else np.interp(z, [P[i + 1][1], P[i][1]], [P[i + 1][0], P[i][0]]))
                                 for i in range(len(P) - 1) if min(P[i][1], P[i + 1][1]) <= z <= max(P[i][1], P[i + 1][1]) and abs(P[i][1] - P[i + 1][1]) > 1e-6)
                        uv = sh.project(view, [(y, z) for y in np.linspace(0.0, max(ym - 0.012, 0.02), 5)])
                        uv[0, 1] = sh.vtot(uv[0, 0])
                        a.tube([sh.surf(u, v) - sh.normal(u, v) * (depth - 0.009) for u, v in uv], 0.005, sp.get("slat_mat", "PlasticBlack"), seg=6)
        # 雨刷
        ws = sp.get("ws", (0.05, 0.09))
        uw = nd["cowl"] + ws[0] + 0.045
        yw = sh.dedge(uw) - 0.10
        for y0, y1, yp in ((yw, 0.08, yw * 0.45), (-0.02, -yw + 0.10, -yw * 0.55)):
            blade = [self.top_uv(uw + 0.012 * abs(k - 2), y0 + (y1 - y0) * k / 4, 0.018)[0] for k in range(5)]
            a.tube(blade, 0.006, "PlasticBlack", seg=6)
            pv = self.top_uv(nd["cowl"] + ws[0] - 0.02, yp, 0.012)[0]
            a.tube([pv, self.top_uv(uw - 0.01, (y0 + y1) / 2 * 0.6 + yp * 0.4, 0.032)[0], blade[2] + np.array([0, 0, 0.008])], 0.0045, "MetalBlack", seg=6)
            a.cyl(pv - np.array([0, 0, 0.02]), pv + np.array([0, 0, 0.006]), 0.012, "PlasticBlack", seg=10)
        # 排气管
        for y in sp.get("exhaust", ()):
            z = float(sh.fzbot(sh.L)) - 0.012
            x1 = -self.xn + 0.012
            with Xf(a, frame((x1 + 0.22, y, z), (-1, 0, 0))):
                a.lathe([(0.03, 0.0), (0.03, 0.22), (0.024, 0.22), (0.024, 0.14), (0.0, 0.14)], "Chrome", seg=14)
        # 车顶行李架
        if sp.get("rails"):
            s0, s1, yf = sp["rails"]
            for s in (1, -1):
                y = s * yf * sh.W0
                a.tube([self.top_pt(q, y, 0.05)[0] for q in np.linspace(s0, s1, 9)], 0.013, sp.get("rail_mat", "Alu"), seg=8)
                for q in (s0 + 0.04, (s0 + s1) / 2, s1 - 0.04):
                    p, n = self.top_pt(q, y, 0.022)
                    a.box(p, (0.08, 0.03, 0.05), "PlasticBlack", bevel=0.008, seg=1)
        # 鲨鱼鳍天线
        if sp.get("fin"):
            p, n = self.top_pt(sp["fin"], 0.0)
            a.prism([(p[0] - 0.07, p[2] - 0.012), (p[0] + 0.09, p[2] - 0.012), (p[0] - 0.045, p[2] + 0.055)], 0.035, paint, plane="xz", bevel=0.008)
        for fn in sp.get("extras", []):
            fn(self, a)

    def mirrors(self, a):
        sp, sh = self.sp, self.sh
        sm = sp.get("mirror_s", self.xn - self.cab.xc + 0.16)
        u = sh.u_of_s(sm)
        p = sh.surf(u, sh.vbelt(u) + sp.get("mirror_up", 0.04))
        for s in (1, -1):
            with a.at(scale=(1, s, 1)):
                hc = np.array([p[0] + 0.01, p[1] + 0.135, p[2] + 0.045])
                a.box(hc, (0.085, 0.19, 0.115), sp.get("mirror_mat", self.mats["paint"]), bevel=0.03, seg=3)
                a.box(hc - np.array([0.045, 0, 0]), (0.011, 0.15, 0.08), "Mirror", bevel=0.003, seg=1)
                a.box((p[0] + 0.01, p[1] + 0.03, p[2] + 0.012), (0.06, 0.10, 0.028), "PlasticBlack", bevel=0.008, seg=1)

    # ------------------------------------------------------------ 轮子
    def wheels(self, a):
        w = self.sp["wheel"]
        for k, (fb, x) in enumerate(zip("FB", self.ax)):
            for side, sgn in (("L", 1), ("R", -1)):
                name = "Phys_Wheel_%s%s" % (fb, side)
                c = (x, sgn * self.wy[k], self.r)
                a.joint(name, c)
                with a.bone(name):
                    wheel(a, c, (0, sgn, 0), self.r, self.tw, w.get("rim", self.r * 0.66), w.get("style", "star5"), w.get("rim_mat", "Alu"))

    # ------------------------------------------------------------ 成品
    def build_body(self, a):
        self.shell(a)
        self.inner(a)
        self.wells(a)
        self.under(a)
        self.interior(a)
        self.exterior(a)
        xs = [v.co.x for v in a.bm.verts]
        ys = [v.co.y for v in a.bm.verts]
        zs = [v.co.z for v in a.bm.verts]
        self.shift = -(max(xs) + min(xs)) / 2
        self.dims = (max(xs) - min(xs), max(ys) - min(ys), max(zs))
        self.mirrors(a)
        self.wheels(a)
        for name, pos in self.seat_pos:
            a.joint(name, pos)
        bmesh.ops.translate(a.bm, vec=(self.shift, 0, 0), verts=a.bm.verts)
        a.joints = [(n, p, q if n == "root" else (q[0] + self.shift, q[1], q[2])) for n, p, q in a.joints]
        info = dict(name=self.name, dims=[round(v, 3) for v in self.dims], wheel_r=self.r, wheelbase=round(self.ax[0] - self.ax[1], 3), gc=self.sp["gc"], shift=round(self.shift, 4),
                    headroom=self.headroom, joints={n: [round(q[0], 3), round(q[1], 3), round(q[2], 3)] for n, p, q in a.joints}, paint=self.sp["paint"])
        print("CARINFO " + json.dumps(info), flush=True)

    def build_lamps(self, a):
        a.no_hit()
        if self.shift is None:
            tmp = flib.Asset("scratch")
            self.build_body(tmp)
            tmp.bm.free()
        sh = self.sh
        with a.at((self.shift, 0, 0)):
            for kind, uv in self.lenses:
                n = len(uv)
                lo, hi = uv.min(0), uv.max(0)
                G = np.array([(u, v) for u in np.arange(lo[0] + 0.04, hi[0], 0.075) for v in np.arange(lo[1] + 0.04, hi[1], 0.075)] or [(9.0, 9.0)])
                G = G[pip(G, uv) & (chain_dist(G, uv, True) > 0.03)]
                pts = [tuple(p) for p in uv] + [tuple(p) for p in G]
                res = delaunay_2d_cdt([Vector(p) for p in pts], [(i, (i + 1) % n) for i in range(n)], [list(range(n))], 1, 1e-6)
                ov = [(v.x, v.y) for v in res[0]]
                top = [sh.surf(u, v) + sh.normal(u, v) * 0.006 for u, v in ov]
                cen = np.mean(top, 0) - sh.normal(*np.mean(uv, 0)) * 0.5
                rim = [sh.surf(u, v) + sh.normal(u, v) * 0.006 for u, v in uv] + [sh.surf(u, v) - sh.normal(u, v) * 0.001 for u, v in uv]
                for s in (1, -1):
                    with a.at(scale=(1, s, 1)):
                        raw(a, top, [tuple(f) for f in res[2]], kind, smooth=60.0, away=cen)
                        raw(a, rim, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], kind, smooth=30.0, away=cen)


def screen_slab(a, tile, center, w, h, thick=0.016):
    """朝 -X(对着乘员)的屏幕：一个实心薄块，正面贴图集里的画面(tile=None 就是黑屏)，其余面取图集里的黑边。"""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(thick, w, h), verts=bm.verts)
    bmesh.ops.bevel(bm, geom=bm.edges[:], offset=0.002, segments=1, profile=0.5, affect="EDGES")
    uv = bm.loops.layers.uv.new("UVMap")
    bm.normal_update()
    _, u0, v0, u1, v1 = flib.PRINTS[tile] if tile else (None, 0, 0, 0, 0)
    for f in bm.faces:
        for l in f.loops:
            if tile and f.normal.x < -0.9:
                c = l.vert.co
                l[uv].uv = (u0 + (u1 - u0) * min(1, max(0, 0.5 - c.y / (w - 0.004))), v1 + (v0 - v1) * min(1, max(0, 0.5 + c.z / (h - 0.004))))
            else:
                l[uv].uv = SCREEN_DARK
    a.merge(bm, "Screen", 30.0, Matrix.Translation(center))


SCREEN_DARK = (0.655, 0.995)     # 屏幕图集里一块纯黑的地方

WHEEL_STYLES = {"star5": (5, 0.075, 0.048, 0), "multi10": (10, 0.032, 0.024, 0), "twin5": (5, 0.030, 0.024, 11)}     # 名字 -> (条数, 根部宽, 外端宽, 成对张角(度))


def wheel(a, c, axis, r, w, rr, style, rim_mat):
    """轮子：绕车轴的旋转体(轮胎、轮辋、刹车盘、轮毂) + 按圆周均布的轮辐。局部 Z = 车轴朝外。"""
    n, w0, w1, pair = WHEEL_STYLES[style]
    hw = w / 2
    hs = hw - 0.035                                           # 轮辐正面
    with Xf(a, frame(c, axis)):
        tire = [(rr, -hw + 0.012), (rr + 0.012, -hw), (r - 0.04, -hw), (r - 0.012, -hw + 0.012), (r, -hw + 0.032)]
        for g in (-0.2, 0.2):
            tire += [(r, g * w - 0.009), (r - 0.007, g * w - 0.0055), (r - 0.007, g * w + 0.0055), (r, g * w + 0.009)]
        tire += [(r, hw - 0.032), (r - 0.012, hw - 0.012), (r - 0.04, hw), (rr + 0.012, hw), (rr, hw - 0.012)]
        a.lathe(tire, "Rubber", seg=24, smooth=50.0, rings=False)
        a.lathe([(rr, hw - 0.012), (rr - 0.012, hw - 0.004), (rr - 0.022, hw - 0.03), (rr - 0.03, -hw * 0.45), (0.0, -hw * 0.45)], rim_mat, seg=24, smooth=50.0, rings=False)
        a.lathe([(0.0, -hw + 0.012), (rr, -hw + 0.012)], "Black", seg=24, rings=False)
        a.lathe([(rr * 0.80, -0.03), (rr * 0.80, -0.008), (0.05, -0.008)], "SteelDark", seg=22, rings=False)       # 刹车盘
        a.lathe([(0.085, hs - 0.03), (0.085, hs + 0.005), (0.05, hs + 0.012), (0.044, hs + 0.026), (0.0, hs + 0.028)], rim_mat, seg=16, rings=False)
        for k in range(5):
            q = TAU * (k + 0.5) / 5
            a.lathe([(0.009, hs + 0.004), (0.009, hs + 0.016), (0.0, hs + 0.018)], "Steel", seg=5, center=(0.067 * math.cos(q), 0.067 * math.sin(q), 0), rings=False)
        for k in range(n):
            for d in ((-pair, pair) if pair else (0,)):
                with a.at(rot=(0, 0, 360.0 * k / n + d + 90)):
                    a.prism([(0.075, -w0 / 2), (rr - 0.02, -w1 / 2), (rr - 0.02, w1 / 2), (0.075, w0 / 2)], 0.026, rim_mat, plane="xy", offset=hs - 0.013, bevel=0.004, seg=1)


# ====================================================================== 登记
CARS = {}


def car(sp):
    if sp["name"] not in CARS:
        CARS[sp["name"]] = Car(sp)
    return CARS[sp["name"]]


def register(sp):
    def body(a):
        car(sp).build_body(a)

    def lamps(a):
        car(sp).build_lamps(a)
    body.__doc__ = sp.get("doc", sp["name"])
    lamps.__doc__ = sp["name"] + " 灯罩"
    prop("SKM_Car_" + sp["name"], "vehicle", keep_origin=True)(body)
    prop("SM_Car_%s_Lamps" % sp["name"], "vehicle_static", keep_origin=True, nanite=False)(lamps)


# ====================================================================== 各款车的参数(再加车型就照着添一份)
# 距离都从车头最前端往后量(s，米)，高度从地面量(z)。sil=侧视轮廓控制点：(s, z, 拐角半径, 名字, 该处横断面肩部圆角, 顶面横向拱高)。
# 必须有的名字：nose 机盖前沿、cowl 风挡下沿、header 风挡上沿、rheader 后窗上沿、deck 后窗下沿、tail 尾部上沿。
def rect(y0, y1, z0, z1):
    return [(y0, z0), (y1, z0), (y1, z1), (y0, z1)]


SEDAN = dict(
    name="Sedan", doc="三厢轿车", L=4.66, W=1.80, gc=0.16, paint="CarPaintNavy", tail="sedan",
    wheel=dict(r=0.325, w=0.215, rim=0.215, style="star5"), axles=(0.90, 3.62),
    sil=[(0.00, 0.215, 0, "f0", 0.03, 0.0), (0.00, 0.50, 0.03, "", 0.05, 0.01), (0.035, 0.555, 0.02, "", 0.06, 0.02), (0.075, 0.69, 0.08, "nose", 0.09, 0.04),
         (0.40, 0.79, 0.40, "", 0.11, 0.055), (1.26, 0.905, 0.10, "cowl", 0.07, 0.055), (2.04, 1.405, 0.28, "header", 0.09, 0.06), (2.65, 1.45, 1.5, "roof", 0.10, 0.065),
         (3.42, 1.385, 0.35, "rheader", 0.09, 0.055), (4.04, 1.01, 0.12, "deck", 0.08, 0.045), (4.57, 0.975, 0.07, "tail", 0.07, 0.03), (4.635, 0.56, 0.03, "", 0.05, 0.01),
         (4.66, 0.51, 0.03, "", 0.05, 0.01), (4.66, 0.235, 0, "r0", 0.03, 0.0)],
    belt=[(0, 0.74), (1.26, 0.865), (2.0, 0.90), (3.0, 0.93), (4.04, 0.965), (4.66, 0.96)],
    zbot=[(0, 0.215), (0.35, 0.17), (0.6, 0.16), (4.0, 0.16), (4.4, 0.19), (4.66, 0.235)],
    plan=[(0, 0.93), (0.9, 0.975), (2.3, 1.0), (3.6, 0.99), (4.66, 0.94)], corner_f=(0.64, 0.50, 2.4), corner_r=(0.70, 0.40, 2.4),
    side=dict(tumble=21),
    seats=dict(front=2.32, rear=3.14, z=0.50, y=0.37, n=3),
    panes=[(1.2, 2.37), (2.47, 3.36), (3.44, 3.98)], doors=[(1.40, 2.42), (2.42, 3.40)],
    trunk=("deck", 0.06, "tail", 0.30), fuel=(3.98, 0.80, 1), plate_f=0.415, plate_r=0.80, exhaust=(-0.50,), fin=3.30,
    grilles=[("front", [(0, 0.585), (0.36, 0.585), (0.40, 0.668), (0, 0.676)], dict()), ("front", [(0, 0.255), (0.52, 0.255), (0.47, 0.325), (0, 0.325)], dict(cls="dark", depth=0.03))],
    lamps=[("front", "Head", [(0.50, 0.615), (0.80, 0.635), (0.90, 0.70), (0.52, 0.678)], dict()),
           ("front", "Head", rect(0.66, 0.86, 0.345, 0.395), dict(r=0.012)),
           ("rear", "Tail", [(0.56, 0.78), (0.93, 0.80), (0.93, 0.90), (0.56, 0.885)], dict()),
           ("rear", "Red", rect(0.30, 0.53, 0.78, 0.885), dict())],
)

HATCH = dict(
    name="Hatch", doc="两厢小车", L=4.05, W=1.74, gc=0.15, paint="CarPaintRed", tail="hatch", interior=dict(seat="TweedGrey", carpet="CarpetDark"),
    wheel=dict(r=0.305, w=0.195, rim=0.20, style="multi10"), axles=(0.82, 3.38),
    sil=[(0.00, 0.21, 0, "f0", 0.03, 0.0), (0.00, 0.47, 0.03, "", 0.05, 0.01), (0.03, 0.53, 0.02, "", 0.06, 0.02), (0.07, 0.70, 0.09, "nose", 0.09, 0.04),
         (0.35, 0.80, 0.35, "", 0.11, 0.05), (1.05, 0.93, 0.10, "cowl", 0.07, 0.05), (1.78, 1.43, 0.25, "header", 0.09, 0.06), (2.50, 1.49, 1.5, "roof", 0.10, 0.06),
         (3.42, 1.44, 0.12, "rheader", 0.09, 0.05), (3.86, 1.00, 0.10, "deck", 0.08, 0.03), (3.98, 0.62, 0.05, "tail", 0.06, 0.02), (4.05, 0.55, 0.03, "", 0.05, 0.01),
         (4.05, 0.24, 0, "r0", 0.03, 0.0)],
    belt=[(0, 0.76), (1.05, 0.89), (2.0, 0.93), (3.2, 0.97), (4.05, 1.00)],
    zbot=[(0, 0.21), (0.3, 0.16), (0.55, 0.15), (3.5, 0.15), (3.8, 0.18), (4.05, 0.24)],
    plan=[(0, 0.93), (0.8, 0.98), (2.0, 1.0), (3.2, 0.99), (4.05, 0.95)], corner_f=(0.66, 0.45, 2.4), corner_r=(0.74, 0.32, 2.4),
    side=dict(tumble=20),
    seats=dict(front=2.08, rear=2.86, z=0.52, y=0.36, n=3),
    panes=[(1.0, 2.14), (2.24, 3.05), (3.13, 3.62)], doors=[(1.31, 2.19), (2.19, 3.10)],
    bl=("rheader", 0.08, "deck", 0.05), trunk=("rheader", -0.09, "tail", -0.03), fuel=(3.50, 0.80, 1), plate_f=0.40, plate_r=0.80, exhaust=(-0.45,), fin=3.10,
    grilles=[("front", [(0, 0.60), (0.34, 0.60), (0.36, 0.655), (0, 0.665)], dict()), ("front", [(0, 0.25), (0.50, 0.25), (0.46, 0.325), (0, 0.325)], dict(cls="dark", depth=0.03))],
    lamps=[("front", "Head", [(0.52, 0.615), (0.82, 0.64), (0.90, 0.715), (0.58, 0.69)], dict()),
           ("front", "Head", rect(0.64, 0.84, 0.34, 0.39), dict(r=0.012)),
           ("rear", "Tail", rect(0.50, 0.79, 0.80, 0.93), dict()),
           ("rear", "Red", rect(0.50, 0.79, 0.70, 0.785), dict())],
)

SUV = dict(
    name="Suv", doc="城市SUV", L=4.56, W=1.86, gc=0.20, mesh=0.08, paint="CarPaintWhite", tail="hatch", arch_gap=0.085, flare=0.02, interior=dict(seat="LeatherCream"),
    wheel=dict(r=0.365, w=0.235, rim=0.25, style="twin5"), axles=(0.90, 3.60),
    sil=[(0.00, 0.28, 0, "f0", 0.03, 0.0), (0.00, 0.60, 0.04, "", 0.05, 0.01), (0.03, 0.66, 0.02, "", 0.06, 0.02), (0.07, 0.88, 0.09, "nose", 0.09, 0.04),
         (0.40, 0.98, 0.40, "", 0.11, 0.05), (1.18, 1.10, 0.10, "cowl", 0.07, 0.05), (1.86, 1.60, 0.25, "header", 0.09, 0.06), (2.60, 1.68, 1.8, "roof", 0.10, 0.06),
         (3.86, 1.63, 0.14, "rheader", 0.09, 0.05), (4.34, 1.15, 0.10, "deck", 0.08, 0.03), (4.48, 0.74, 0.05, "tail", 0.06, 0.02), (4.56, 0.66, 0.03, "", 0.05, 0.01),
         (4.56, 0.31, 0, "r0", 0.03, 0.0)],
    belt=[(0, 0.92), (1.18, 1.06), (2.0, 1.09), (3.2, 1.13), (4.56, 1.16)],
    zbot=[(0, 0.28), (0.3, 0.22), (0.55, 0.20), (3.9, 0.20), (4.25, 0.24), (4.56, 0.31)],
    plan=[(0, 0.94), (0.9, 0.98), (2.2, 1.0), (3.6, 0.99), (4.56, 0.95)], corner_f=(0.66, 0.48, 2.4), corner_r=(0.74, 0.34, 2.4),
    side=dict(tumble=19, zw=0.75, tuck=0.05),
    seats=dict(front=2.20, rear=3.02, z=0.66, y=0.38, n=3),
    panes=[(1.1, 2.28), (2.38, 3.24), (3.34, 4.10)], doors=[(1.42, 2.33), (2.33, 3.30)],
    clad=dict(zf=0.50, zr=0.52, hs=0.14, ring=0.06), rails=(2.0, 3.8, 0.60),
    bl=("rheader", 0.09, "deck", 0.05), trunk=("rheader", -0.10, "tail", -0.03), fuel=(3.85, 0.98, 1), plate_f=0.50, plate_r=0.92, exhaust=(-0.50, 0.50), fin=3.55,
    grilles=[("front", [(0, 0.675), (0.36, 0.675), (0.39, 0.855), (0, 0.865)], dict()), ("front", [(0, 0.31), (0.50, 0.31), (0.46, 0.40), (0, 0.40)], dict(cls="dark", depth=0.03))],
    lamps=[("front", "Head", [(0.50, 0.80), (0.88, 0.82), (0.90, 0.88), (0.52, 0.865)], dict()),
           ("front", "Head", rect(0.66, 0.84, 0.525, 0.585), dict(r=0.015)),
           ("rear", "Tail", rect(0.50, 0.80, 0.98, 1.10), dict()),
           ("rear", "Red", rect(0.50, 0.80, 0.88, 0.965), dict())],
)

SPECS = [SEDAN, HATCH, SUV]
for _sp in SPECS:
    register(_sp)
