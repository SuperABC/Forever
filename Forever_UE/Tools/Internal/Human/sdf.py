# 隐式曲面小库：人体用一堆基本形状(球、椭球、圆台、沿骨骼的肢体、躯干筒)做平滑并集拼出来，再提取成网格。
# 所有形状都是"点 -> 近似有符号距离(米，外正内负)"。树形组合；按块求值时先按包围盒剪枝，远处的形状不算。
import numpy as np

BIG = 1.0
PAD = 0.035          # 剪枝时包围盒外扩(要大于用到的最大平滑半径)


def smin(a, b, k):
    if k <= 0:
        return np.minimum(a, b)
    h = np.maximum(k - np.abs(a - b), 0.0) / k
    return np.minimum(a, b) - h * h * k * 0.25


def smax(a, b, k):
    return -smin(-a, -b, k)


def smooth_table(xs, ys, lo, hi, step=0.001, win=0.012):
    """把折线 (xs, ys) 采成等距表再做一遍滑动平均，得到没有折角的剖面。返回 (起点, 步长, 表)。"""
    g = np.arange(lo - 3 * win, hi + 3 * win + step, step)
    v = np.interp(g, xs, ys)
    n = max(int(win / step), 1)
    ker = np.hanning(2 * n + 1)
    ker /= ker.sum()
    v = np.convolve(np.pad(v, n, mode="edge"), ker, mode="valid")
    return g[0], step, v.astype(np.float32)


def table_at(tab, x):
    x0, step, v = tab
    f = np.clip((x - x0) / step, 0, len(v) - 1.001)
    i = f.astype(np.int32)
    t = (f - i).astype(np.float32)
    return v[i] * (1 - t) + v[i + 1] * t


class Node:
    lo = np.full(3, -1e9)
    hi = np.full(3, 1e9)

    def near(self, lo, hi, pad=PAD):
        return bool(np.all(self.lo - pad <= hi) and np.all(self.hi + pad >= lo))

    def cull(self, lo, hi):
        return self if self.near(lo, hi) else None

    def ev(self, P):
        raise NotImplementedError


class Sphere(Node):
    def __init__(self, c, r):
        self.c, self.r = np.asarray(c, np.float32), float(r)
        self.lo, self.hi = self.c - r, self.c + r

    def ev(self, P):
        return np.linalg.norm(P - self.c, axis=1) - self.r


class Ellipsoid(Node):
    """c 中心，r 三个半轴，rot 的三列是局部轴在世界里的方向(不给就是轴对齐)。"""

    def __init__(self, c, r, rot=None):
        self.c, self.r = np.asarray(c, np.float32), np.asarray(r, np.float32)
        self.rot = None if rot is None else np.asarray(rot, np.float32)
        e = self.r if rot is None else np.abs(self.rot) @ self.r
        self.lo, self.hi = self.c - e, self.c + e

    def ev(self, P):
        q = P - self.c
        if self.rot is not None:
            q = q @ self.rot
        k0 = np.linalg.norm(q / self.r, axis=1)
        k1 = np.linalg.norm(q / (self.r * self.r), axis=1)
        return np.where(k1 > 1e-9, k0 * (k0 - 1.0) / np.maximum(k1, 1e-9), -self.r.min())


class RCone(Node):
    """两端半径不同的圆头圆台。"""

    def __init__(self, a, b, ra, rb):
        self.a, self.b, self.ra, self.rb = np.asarray(a, np.float32), np.asarray(b, np.float32), float(ra), float(rb)
        self.lo = np.minimum(self.a - ra, self.b - rb)
        self.hi = np.maximum(self.a + ra, self.b + rb)

    def ev(self, P):
        ab = self.b - self.a
        t = np.clip(((P - self.a) @ ab) / max(float(ab @ ab), 1e-12), 0.0, 1.0)
        return np.linalg.norm(P - self.a - t[:, None] * ab, axis=1) - (self.ra + (self.rb - self.ra) * t)


class Chain(Node):
    """一串首尾相接的圆台(手指)。"""

    def __init__(self, pts, radii):
        self.parts = [RCone(pts[i], pts[i + 1], radii[i], radii[i + 1]) for i in range(len(pts) - 1)]
        self.lo = np.min([p.lo for p in self.parts], axis=0)
        self.hi = np.max([p.hi for p in self.parts], axis=0)

    def ev(self, P):
        d = self.parts[0].ev(P)
        for p in self.parts[1:]:
            d = np.minimum(d, p.ev(P))
        return d


class Limb(Node):
    """沿 a->b 的肢体：截面是椭圆，半径沿长度按剖面表变化。
    prof = [(t, 侧向半径, 前后半径, 沿"后"方向的中心偏移)]，t 在 0~1；back=截面"后"方向的大致朝向(会被正交化)。"""

    def __init__(self, a, b, prof, back=(0, 1, 0)):
        self.a, self.b = np.asarray(a, np.float32), np.asarray(b, np.float32)
        ab = self.b - self.a
        self.L = float(np.linalg.norm(ab))
        self.u = ab / self.L
        w = np.asarray(back, np.float32)
        w = w - (w @ self.u) * self.u
        self.w = w / np.linalg.norm(w)
        self.s = np.cross(self.u, self.w)
        pr = np.asarray(prof, np.float32)
        self.t_side = smooth_table(pr[:, 0], pr[:, 1], 0, 1, 0.002, 0.03)
        self.t_fb = smooth_table(pr[:, 0], pr[:, 2], 0, 1, 0.002, 0.03)
        self.t_off = smooth_table(pr[:, 0], pr[:, 3], 0, 1, 0.002, 0.03)
        rmax = float(pr[:, 1:3].max() + np.abs(pr[:, 3]).max())
        self.lo = np.minimum(self.a, self.b) - rmax
        self.hi = np.maximum(self.a, self.b) + rmax

    def ev(self, P):
        q = P - self.a
        s = q @ self.u
        t = np.clip(s / self.L, 0.0, 1.0)
        r1, r2, off = table_at(self.t_side, t), table_at(self.t_fb, t), table_at(self.t_off, t)
        ds = s - t * self.L
        x1 = q @ self.s
        x2 = q @ self.w - off
        rm = np.minimum(r1, r2)
        g = np.sqrt((x1 / r1) ** 2 + (x2 / r2) ** 2 + (ds / rm) ** 2)
        return (g - 1.0) * rm


class Tube(Node):
    """竖直的躯干筒：每个高度一个超椭圆截面。stations = [(z, 半宽, 前表面y, 后表面y, 指数)]，上下两端平滑封口。"""

    def __init__(self, stations, cap=0.02, win=0.03, step=0.002):
        st = np.asarray(stations, np.float32)
        self.z0, self.z1, self.cap = float(st[0, 0]), float(st[-1, 0]), cap
        self.ta = smooth_table(st[:, 0], st[:, 1], self.z0, self.z1, step, win)          # win=剖面的平滑窗口：脸的起伏只有一两厘米，要用小窗口
        self.tc = smooth_table(st[:, 0], (st[:, 2] + st[:, 3]) / 2, self.z0, self.z1, step, win)
        self.tb = smooth_table(st[:, 0], (st[:, 3] - st[:, 2]) / 2, self.z0, self.z1, step, win)
        self.tn = smooth_table(st[:, 0], st[:, 4], self.z0, self.z1, step, win)
        a = float(st[:, 1].max())
        self.lo = np.array([-a, float(st[:, 2].min()), self.z0], np.float32)
        self.hi = np.array([a, float(st[:, 3].max()), self.z1], np.float32)

    def ev(self, P):
        z = np.clip(P[:, 2], self.z0, self.z1)
        a, b, c, n = table_at(self.ta, z), table_at(self.tb, z), table_at(self.tc, z), table_at(self.tn, z)
        g = (np.abs(P[:, 0] / a) ** n + np.abs((P[:, 1] - c) / b) ** n) ** (1.0 / n)
        d = (g - 1.0) * np.minimum(a, b)
        d = smax(d, P[:, 2] - self.z1, self.cap)
        return smax(d, self.z0 - P[:, 2], self.cap)


class Plane(Node):
    """半空间：n·p > d 的一侧是外面。"""

    def __init__(self, n, d):
        self.n, self.d = np.asarray(n, np.float32), float(d)

    def ev(self, P):
        return P @ self.n - self.d


class U(Node):
    """平滑并集(k=0 是普通并集)。"""

    def __init__(self, children, k=0.0):
        self.ch, self.k = [c for c in children if c is not None], k
        self.lo = np.min([c.lo for c in self.ch], axis=0)
        self.hi = np.max([c.hi for c in self.ch], axis=0)

    def cull(self, lo, hi):
        ch = [c for c in (x.cull(lo, hi) for x in self.ch) if c is not None]
        if not ch:
            return None
        return ch[0] if len(ch) == 1 else U(ch, self.k)

    def ev(self, P):
        d = self.ch[0].ev(P)
        for c in self.ch[1:]:
            d = smin(d, c.ev(P), self.k)
        return d


class Sub(Node):
    """从 a 里挖掉 b。"""

    def __init__(self, a, b, k=0.0):
        self.a, self.b, self.k = a, b, k
        self.lo, self.hi = a.lo, a.hi

    def cull(self, lo, hi):
        a = self.a.cull(lo, hi)
        if a is None:
            return None
        b = self.b.cull(lo, hi)
        return a if b is None else Sub(a, b, self.k)

    def ev(self, P):
        return smax(self.a.ev(P), -self.b.ev(P), self.k)


class Inter(Node):
    def __init__(self, a, b, k=0.0):
        self.a, self.b, self.k = a, b, k
        self.lo, self.hi = np.maximum(a.lo, b.lo), np.minimum(a.hi, b.hi)

    def cull(self, lo, hi):
        if not self.near(lo, hi):
            return None
        a, b = self.a.cull(lo, hi), self.b.cull(lo, hi)
        return None if a is None or b is None else Inter(a, b, self.k)

    def ev(self, P):
        return smax(self.a.ev(P), self.b.ev(P), self.k)


class Offset(Node):
    """整体外扩 r(负数内缩)，再可选叠加一个位移函数 fn(P)。"""

    def __init__(self, a, r, fn=None):
        self.a, self.r, self.fn = a, float(r), fn
        self.lo, self.hi = a.lo - max(r, 0) - 0.004, a.hi + max(r, 0) + 0.004

    def cull(self, lo, hi):
        if not self.near(lo, hi):
            return None
        a = self.a.cull(lo - abs(self.r) - 0.004, hi + abs(self.r) + 0.004)
        return None if a is None else Offset(a, self.r, self.fn)

    def ev(self, P):
        d = self.a.ev(P) - self.r
        return d if self.fn is None else d + self.fn(P)


class MirrorX(Node):
    """左右对称：只定义 x>=0 的一半。"""

    def __init__(self, a):
        self.a = a
        self.lo = a.lo * np.array([0, 1, 1]) - np.array([a.hi[0], 0, 0])
        self.hi = a.hi

    def cull(self, lo, hi):
        x0 = min(abs(lo[0]), abs(hi[0])) if lo[0] * hi[0] > 0 else 0.0
        lo2 = np.array([x0, lo[1], lo[2]])
        hi2 = np.array([max(abs(lo[0]), abs(hi[0])), hi[1], hi[2]])
        a = self.a.cull(lo2, hi2)
        return None if a is None else MirrorX(a)

    def ev(self, P):
        Q = P.copy()
        Q[:, 0] = np.abs(Q[:, 0])
        return self.a.ev(Q)


def grid_eval(node, lo, step, shape, tile=56):
    """在规则网格上求值(lo=第一个采样点，step=间距)。按块剪枝，离所有形状都远的块填 BIG。"""
    F = np.full(shape, BIG, np.float32)
    lo = np.asarray(lo, np.float64)
    for i0 in range(0, shape[0], tile):
        for j0 in range(0, shape[1], tile):
            for k0 in range(0, shape[2], tile):
                n = np.minimum(np.array(shape) - (i0, j0, k0), tile)
                tlo = lo + np.array([i0, j0, k0]) * step
                thi = tlo + (n - 1) * step
                sub = node.cull(tlo, thi)
                if sub is None:
                    continue
                ax = [tlo[d] + np.arange(n[d]) * step for d in range(3)]
                X, Y, Z = np.meshgrid(ax[0], ax[1], ax[2], indexing="ij")
                P = np.stack([X.ravel(), Y.ravel(), Z.ravel()], 1).astype(np.float32)
                F[i0:i0 + n[0], j0:j0 + n[1], k0:k0 + n[2]] = sub.ev(P).reshape(n)
    return F


def gradient(node, P, h=0.0008):
    P = np.asarray(P, np.float32)
    g = np.empty_like(P)
    for d in range(3):
        e = np.zeros(3, np.float32)
        e[d] = h
        g[:, d] = node.ev(P + e) - node.ev(P - e)
    n = np.linalg.norm(g, axis=1, keepdims=True)
    return g / np.maximum(n, 1e-12)
