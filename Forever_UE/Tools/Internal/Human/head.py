# 头和脸、头发、眼睛(动漫风格：大眼睛、小鼻子小嘴、尖下巴、成缕的头发)。
# 坐标都相对头的原点 O(头骨骼关节附近，大约在耳垂高度)，再乘整体缩放 s。只定义 x>=0 的一半。脸朝 -Y。
# 关键高度(局部 z)：头顶 0.181、眉 0.072、眼 0.046(偏低、很大)、鼻尖 0.017、嘴 -0.012、下巴尖 -0.040(脸短)。
import math

import numpy as np

from sdf import Ellipsoid, Limb, Node, RCone, Sphere, Sub, Tube, U, smax, smin, smooth_table, table_at

V = lambda *a: np.array(a, float)     # noqa: E731

# face：脸的截面表 (局部高度, 半宽, 前表面 y, 后表面 y, 超椭圆指数)，从下巴尖到眉上；再往上是颅骨的椭球。
# eye：(眼睛正中的点, 所在球面的半径, 朝外转的度数)——眼睛是一块很平的球冠，比脸表面凹进去几毫米，朝外转是为了贴合脸的弧度(不转外眼角会顶出脸皮)；opening：眼裂 (半宽, 上弧高, 下弧高, 外眼角上挑度数)。
# 脸的宽窄(脸颊、下颌)和下巴的形状直接改 face 表，不要靠另外加球、加棱去垫(垫出来的是鼓包，用户明确不要)。cheek、jaw、chin、muzzle 因此都是 None。
# face 表最下面几行就是下巴：下唇 -> 唇下微凹 -> 下巴略前出 -> 收到下巴底(有宽度、是圆的)。
# socket：眼窝(以眼睛为中心挖一个浅坑的椭球半轴，两个眼窝之间留下的就是鼻梁)；cheek：脸颊鼓出来的椭球；jaw：下颌线(下巴到耳下的一道棱)；
# muzzle：嘴周围微微前突的一块；lip_up / lip_low：上下唇。侧面轮廓要有起伏：眉弓 -> 鼻根凹 -> 鼻尖 -> 鼻下凹 -> 唇 -> 唇下凹 -> 下巴。
# 脸不是一个竖直的平面：从鼻子往下逐渐后退(face 表里前表面 y 越往下越接近 0)。退多少用户调过两次：下巴最前点比鼻下的脸面靠后约 0.7 厘米，
# 退到 1.1 厘米他嫌多，完全不退(竖直)他嫌假。
MALE = dict(
    s=1.06,
    cranium=((0, 0.004, 0.089), (0.0780, 0.095, 0.092)),
    face=[(-0.047, 0.012, -0.0650, -0.042, 2.2), (-0.040, 0.022, -0.0770, -0.034, 2.2), (-0.032, 0.032, -0.0820, -0.022, 2.2), (-0.024, 0.041, -0.0810, -0.010, 2.3),
          (-0.016, 0.050, -0.0832, 0.000, 2.4), (-0.008, 0.056, -0.0850, 0.010, 2.6), (-0.002, 0.060, -0.0860, 0.015, 2.8),
          (0.018, 0.068, -0.0885, 0.020, 2.9), (0.034, 0.071, -0.0885, 0.020, 2.9), (0.048, 0.073, -0.0880, 0.020, 2.9), (0.062, 0.073, -0.0890, 0.020, 2.9),
          (0.074, 0.071, -0.0915, 0.020, 2.6), (0.090, 0.066, -0.0850, 0.020, 2.1), (0.102, 0.059, -0.073, 0.020, 2.0)],
    chin=None,                                               # 下巴另外加的小球(中心, 半径)；现在不加，下巴直接写在 face 表最下面几行
    jaw=None,                                                # 下颌线另外加的一道棱(起点, 终点, 两端半径)；现在不加，下颌的宽度直接写在 face 表里
    cheek=None,                                              # 脸颊另外鼓一块的椭球(中心, 半轴)；用户看了说不要，现在不加
    muzzle=None,                                             # 嘴周围前突的椭球；现在不加
    socket=(0.027, 0.0125, 0.0190),
    nose=((0, -0.0875, 0.034), (0, -0.0975, 0.016), 0.0030, 0.0046),
    lip_up=((0, -0.0840, -0.0088), (0.008, -0.0827, -0.0094), 0.0026, 0.0016),
    lip_low=((0, -0.0822, -0.0152), (0.007, -0.0812, -0.0150), 0.0030, 0.0018),
    eye=((0.0345, -0.0815, 0.048), 0.034, 13.0), opening=(0.0155, 0.0088, 0.0072, 2.0), eye_span=36.0,
    ear=((0.0715, 0.006, 0.045), 25.0, 8.0),                  # (耳朵前缘贴在头上的位置, 后缘往外张的角度, 顶端往后仰的角度)
)
FEMALE = dict(
    MALE, s=1.04,
    face=[(-0.046, 0.010, -0.0640, -0.042, 2.2), (-0.040, 0.019, -0.0755, -0.034, 2.2), (-0.032, 0.029, -0.0805, -0.022, 2.2), (-0.024, 0.038, -0.0798, -0.010, 2.3),
          (-0.016, 0.047, -0.0820, 0.000, 2.4), (-0.008, 0.054, -0.0838, 0.010, 2.6), (-0.002, 0.058, -0.0848, 0.015, 2.8),
          (0.018, 0.067, -0.0875, 0.020, 2.9), (0.034, 0.071, -0.0875, 0.020, 2.9), (0.048, 0.073, -0.0870, 0.020, 2.9), (0.062, 0.073, -0.0878, 0.020, 2.9),
          (0.074, 0.071, -0.0895, 0.020, 2.6), (0.090, 0.066, -0.0845, 0.020, 2.1), (0.102, 0.059, -0.073, 0.020, 2.0)],
    nose=((0, -0.0865, 0.032), (0, -0.0955, 0.016), 0.0026, 0.0040),
    lip_up=((0, -0.0828, -0.0086), (0.0075, -0.0816, -0.0092), 0.0028, 0.0016),
    lip_low=((0, -0.0810, -0.0152), (0.0065, -0.0800, -0.0150), 0.0033, 0.0018),
    eye=((0.0350, -0.0808, 0.047), 0.034, 13.0), opening=(0.0165, 0.0108, 0.0086, 4.0),
)


class EyeOpening(Node):
    """眼裂：正面看是上下两段圆弧围成的杏仁形，从脸前面沿 Y 往里挖到 c.y + depth。"""

    def __init__(self, c, half, up, low, tilt, depth):
        self.c, self.depth = np.asarray(c, np.float32), depth
        self.arcs = []
        for b, sgn in ((up, 1.0), (low, -1.0)):
            R = (half * half + b * b) / (2 * b)
            self.arcs.append((R, sgn * (b - R)))               # 圆心在竖直方向的偏移
        a = math.radians(tilt)
        self.cs, self.sn = math.cos(a), math.sin(a)
        self.lo = self.c - np.array([half, 0.08, max(up, low)]) - 0.004
        self.hi = self.c + np.array([half, depth, max(up, low)]) + 0.004

    def ev(self, P):
        q = P - self.c
        x = q[:, 0] * self.cs + q[:, 2] * self.sn
        z = -q[:, 0] * self.sn + q[:, 2] * self.cs
        d = None
        for R, cz in self.arcs:
            di = np.sqrt(x * x + (z - cz) ** 2) - R
            d = di if d is None else np.maximum(d, di)
        return np.maximum(d, q[:, 1] - self.depth)


def build_head(O, p):
    """返回 (头的形状, (眼睛球心, 朝向), 眼睛球面半径, 光头颅骨)。O=头的原点(M 空间)。"""
    s = p["s"]

    def W(c):
        return O + V(*c) * s
    cranium = Ellipsoid(W(p["cranium"][0]), V(*p["cranium"][1]) * s)
    face = Tube([(O[2] + z * s, a * s, O[1] + yf * s, O[1] + yb * s, n) for z, a, yf, yb, n in p["face"]], cap=0.008 * s, win=0.006, step=0.001)
    skull = U([cranium, face], 0.010 * s)
    parts = [skull]
    if p["chin"]:
        parts.append(Sphere(W(p["chin"][0]), p["chin"][1] * s))
    if p["jaw"]:
        ja, jb, jr1, jr2 = p["jaw"]
        parts.append(RCone(W(ja), W(jb), jr1 * s, jr2 * s))
    base = U(parts, 0.011 * s) if len(parts) > 1 else skull
    if p["cheek"]:
        base = U([base, Ellipsoid(W(p["cheek"][0]), V(*p["cheek"][1]) * s)], 0.010 * s)
    if p["muzzle"]:
        base = U([base, Ellipsoid(W(p["muzzle"][0]), V(*p["muzzle"][1]) * s)], 0.012 * s)
    front, er, yaw = W(p["eye"][0]), p["eye"][1] * s, math.radians(p["eye"][2])
    axis = V(math.sin(yaw), -math.cos(yaw), 0.0)
    ec = front - axis * er
    sr = V(*p["socket"]) * s
    base = Sub(base, Ellipsoid(front + V(0, -sr[1] + 0.0030 * s, 0), sr), 0.016 * s)          # 眼窝：挖到眼睛前面 3 毫米，边缘放缓
    na, nb, nr1, nr2 = p["nose"]
    base = U([base, RCone(W(na), W(nb), nr1 * s, nr2 * s)], 0.007 * s)
    lips = [RCone(W(a), W(b), r1 * s, r2 * s) for a, b, r1, r2 in (p["lip_up"], p["lip_low"])]
    base = U([base] + lips, 0.0035 * s)
    half, up, low, tilt = p["opening"]
    base = Sub(base, EyeOpening(front + V(0, 0.0105 * s, 0), half * s, up * s, low * s, tilt, 0.0), 0.0012)
    # 耳朵：上宽下窄的一片(上面耳轮、下面耳垂)，前缘贴着头、后缘往外张，外侧面挖出耳窝留一圈耳轮。
    # 耳朵自己的坐标：x=耳廓外侧面的法线，y=沿耳廓往后，z=往上。
    attach, flare, tilt = p["ear"]
    a, t = math.radians(flare), math.radians(tilt)
    rz = np.array([[math.cos(a), math.sin(a), 0], [-math.sin(a), math.cos(a), 0], [0, 0, 1]])      # 往后走的同时往外(+x)张
    rx = np.array([[1, 0, 0], [0, math.cos(t), math.sin(t)], [0, -math.sin(t), math.cos(t)]])      # 顶端往后仰
    rot = rz @ rx
    ce = W(attach) + rot @ V(0.0015, 0.0120, 0.0) * s

    def E(offset, radii):
        return Ellipsoid(ce + rot @ V(*offset) * s, V(*radii) * s, rot)
    plate = U([E((0, 0.0, 0.0070), (0.0055, 0.0145, 0.0190)), E((0, -0.0025, -0.0150), (0.0050, 0.0090, 0.0110))], 0.007 * s)
    ear = Sub(plate, E((0.0058, 0.0015, 0.0045), (0.0036, 0.0062, 0.0105)), 0.003 * s)
    base = U([base, ear], 0.004 * s)
    return base, (ec, axis), er, skull


def child_face(p):
    """童颜(变形目标 ChildFace 的目标形状)：下巴更短、脸颊更圆、鼻子更小。眼睛和嘴的位置不动(贴图画在顶点上)。"""
    q = dict(p)
    face = []
    for z, a, yf, yb, n in p["face"]:
        if z < -0.016:
            z2, a2 = -0.016 + (z + 0.016) * 0.85, a * 1.10
        else:
            z2, a2 = z, a + (0.003 if z < 0.05 else 0.0)
        face.append((z2, a2, yf + (0.0015 if z < 0.05 else 0.0), yb, n))
    q["face"] = face
    if p["chin"]:
        (cc, cr) = p["chin"]
        q["chin"] = ((cc[0], cc[1] + 0.003, cc[2] + 0.006), cr * 1.05)
    if p["jaw"]:
        ja, jb, jr1, jr2 = p["jaw"]
        q["jaw"] = ((ja[0], ja[1] + 0.003, ja[2] + 0.006), jb, jr1 * 0.8, jr2 * 0.8)
    na, nb, r1, r2 = p["nose"]
    q["nose"] = (na, tuple(np.array(nb) + np.array([0, 0.003, 0.001])), r1 * 0.85, r2 * 0.85)
    return q


# ---------------------------------------------------------------------------- 头发
class Hair(Node):
    """头发：颅骨外扩一层(加上可选的下垂部分)按发际线裁掉，再并上一缕一缕的发束，最后把头本身掏掉。
    line = [(方位角度数(0=正前, 180=正后), 发际线的局部高度)]；drop=下垂到的局部高度(None=不下垂)；window=(高度, 角度)脸前面开窗。"""

    def __init__(self, O, s, skull, head, line, thick_top, thick_side, strands=None, drop=None, window=None, ridges=18, amp=0.0010):
        self.O, self.s, self.skull, self.head, self.strands = np.asarray(O, np.float32), s, skull, head, strands
        ln = np.asarray(line, float)
        self.tline = smooth_table(ln[:, 0], ln[:, 1] * s, 0, 180, 1.0, 9.0)
        self.tt, self.ts, self.drop, self.window, self.ridges, self.amp = thick_top * s, thick_side * s, drop, window, ridges, amp
        self.lo = skull.lo - 0.03
        self.hi = skull.hi + 0.03
        if drop is not None:
            self.lo = self.lo.copy()
            self.lo[2] = O[2] + drop * s - 0.02
        if strands is not None:
            self.lo, self.hi = np.minimum(self.lo, strands.lo), np.maximum(self.hi, strands.hi)

    def ev(self, P):
        q = P - self.O
        phi = np.degrees(np.arctan2(np.abs(q[:, 0]), -q[:, 1]))          # 0 正前，180 正后
        z = q[:, 2]
        t = np.clip((z - 0.09 * self.s) / (0.07 * self.s), 0, 1)
        th = self.ts + (self.tt - self.ts) * t * t * (3 - 2 * t)
        d = self.skull.ev(P) - th
        if self.drop is not None:                                       # 下垂：颅骨最宽处往下是一根竖直的柱子
            zc = 0.075 * self.s
            r = np.sqrt((q[:, 0] / (0.0765 * self.s + self.ts)) ** 2 + ((q[:, 1] - 0.012 * self.s) / (0.095 * self.s + self.ts)) ** 2)
            col = (r - 1.0) * (0.0765 * self.s + self.ts)
            col = smax(col, z - zc, 0.01)
            col = smax(col, self.drop * self.s - z, 0.008)
            d = smin(d, col, 0.02)
        line = table_at(self.tline, phi)
        d = smax(d, line - z, 0.006)
        if self.window is not None:
            zf, pw = self.window
            w = np.maximum(z - zf * self.s, (phi - pw) * 0.0016)
            d = smax(d, -w, 0.006)
        if self.amp:
            fade = np.clip((self.head.ev(P) - 0.001) / 0.004, 0, 1)
            rho = np.clip(np.sqrt(q[:, 0] ** 2 + q[:, 1] ** 2) / 0.05, 0, 1)
            edge = np.clip((z - line) / 0.022, 0, 1)                      # 发际线附近不起棱，边缘才整齐
            d = d + self.amp * np.sin(np.radians(phi) * self.ridges + z * 60.0) * fade * rho * edge
        if self.strands is not None:
            d = smin(d, self.strands.ev(P), 0.005)
        return np.maximum(d, -(self.head.ev(P) + 0.003))


class Lock(Node):
    """一缕发束：沿一条折线走的扁带子(宽而薄)，每个点给半宽、半厚和"朝外"的方向。"""

    def __init__(self, pts, widths, thicks, normals):
        self.segs = []
        for k in range(len(pts) - 1):
            a, b = np.asarray(pts[k], np.float32), np.asarray(pts[k + 1], np.float32)
            u = b - a
            L = float(np.linalg.norm(u))
            u = u / L
            n = np.asarray(normals[k], np.float32) + np.asarray(normals[k + 1], np.float32)
            n = n - (n @ u) * u
            n = n / np.linalg.norm(n)
            self.segs.append((a, u, L, n, np.cross(u, n), widths[k], widths[k + 1], thicks[k], thicks[k + 1], k == 0, k == len(pts) - 2))
        P = np.asarray(pts)
        pad = float(max(widths))
        self.lo, self.hi = P.min(0) - pad, P.max(0) + pad

    def ev(self, P):
        d = None
        for a, u, L, n, bn, w0, w1, h0, h1, first, last in self.segs:
            q = P - a
            along = q @ u
            t = np.clip(along / L, 0.0, 1.0)
            w, h = w0 + (w1 - w0) * t, h0 + (h1 - h0) * t
            ds = along - t * L
            g = np.sqrt((q @ bn / w) ** 2 + (q @ n / h) ** 2 + (ds / np.minimum(w, h)) ** 2)
            di = (g - 1.0) * np.minimum(w, h)
            d = di if d is None else np.minimum(d, di)
        return d


CR_C, CR_R = V(0, 0.004, 0.089), V(0.078, 0.095, 0.092)          # 颅骨椭球(和 MALE["cranium"] 一致)


def lock(O, s, phi, th_end, width, sweep=0.0, off=0.016, flare=0.0, thick=0.0055, th0=8.0, lift=0.004, n=8):
    """从头顶顺着头型弯下来的一缕：phi=方位角(0 正前、180 正后)，th_end=从头顶往下走到的角度(90=颅骨最宽处，再往下是竖直下垂，
    每多 1 度约垂 1.6 毫米)，width=最宽处的宽度，sweep=一路往旁边偏的角度，off=离头皮的距离，flare=下垂段往外(正)或往里(负)收。"""
    r = CR_R + off
    pts, nrm = [], []
    for i in range(n + 1):
        t = i / n
        th, ph = th0 + (th_end - th0) * t, math.radians(phi + sweep * t)
        out = V(math.sin(ph), -math.cos(ph), 0.0)
        if th <= 90.0:
            a = math.radians(th)
            p = CR_C + V(r[0] * math.sin(a) * math.sin(ph), -r[1] * math.sin(a) * math.cos(ph), r[2] * math.cos(a))
            nv = V(math.sin(a) * math.sin(ph) / r[0], -math.sin(a) * math.cos(ph) / r[1], math.cos(a) / r[2])
        else:
            dd = math.radians(th - 90.0)
            k = 1.0 + flare * dd
            p = CR_C + V(r[0] * math.sin(ph) * k, -r[1] * math.cos(ph) * k, -r[2] * dd)
            nv = out
        nv = nv / np.linalg.norm(nv)
        pts.append(O + (p + nv * lift * t ** 3) * s)
        nrm.append(nv)
    prof = [(0.0, 0.55, 0.8), (0.3, 1.0, 1.0), (0.65, 0.84, 0.85), (0.88, 0.46, 0.6), (1.0, 0.10, 0.3)]
    ts = [i / n for i in range(n + 1)]
    w = np.interp(ts, [x[0] for x in prof], [x[1] for x in prof]) * width * 0.5 * s
    h = np.interp(ts, [x[0] for x in prof], [x[2] for x in prof]) * thick * s
    return Lock(pts, w.tolist(), h.tolist(), nrm)


class LockHair(Node):
    """整个头发 = 一层薄底(防露头皮) + 很多缕发束，最后把头本身掏掉。发束之间只做很小的平滑，保留一缕一缕的沟。"""

    def __init__(self, base, locks, head):
        self.base, self.locks, self.head = base, locks, head
        self.lo = np.min([base.lo] + [k.lo for k in locks], axis=0)
        self.hi = np.max([base.hi] + [k.hi for k in locks], axis=0)

    def cull(self, lo, hi):
        if not self.near(lo, hi):
            return None
        locks = [k for k in self.locks if k.near(lo, hi)]
        base = self.base.cull(lo, hi)
        if not locks and base is None:
            return None
        return _LockHairPart(base, locks, self.head)

    def ev(self, P):
        return _LockHairPart(self.base, self.locks, self.head).ev(P)


class _LockHairPart(Node):
    def __init__(self, base, locks, head):
        self.base, self.locks, self.head = base, locks, head

    def ev(self, P):
        d = self.base.ev(P) if self.base is not None else np.full(len(P), 1.0, np.float32)
        for k in self.locks:
            d = smin(d, k.ev(P), 0.0025)
        return np.maximum(d, -(self.head.ev(P) + 0.003))


def male_hair(O, s, skull, head):
    line = [(0, 0.136), (25, 0.140), (42, 0.146), (58, 0.124), (72, 0.094), (84, 0.080), (98, 0.088), (118, 0.058), (140, 0.032), (180, 0.022)]
    base = Hair(O, s, skull, head, line, 0.009, 0.007, amp=0.0)
    K = lambda *a, **k: lock(O, s, *a, **k)     # noqa: E731
    locks = [
        # 刘海：中间一缕最长，垂到两眼之间；左右交替偏向
        K(2, 114, 0.030, 6, 0.016, -0.45), K(15, 102, 0.032, -10, 0.021, -0.45), K(29, 108, 0.032, 9, 0.015, -0.45),
        K(43, 101, 0.032, -7, 0.020, -0.40), K(57, 107, 0.032, 8, 0.015, -0.30),
        # 鬓角和两侧
        K(71, 116, 0.034, 5, 0.019, -0.15), K(85, 124, 0.034, -5, 0.015, -0.12), K(99, 118, 0.034, 5, 0.020, -0.15),
        # 后脑勺到后颈
        K(113, 126, 0.036, -5, 0.015, -0.22), K(127, 132, 0.036, 5, 0.020, -0.25), K(141, 137, 0.036, -4, 0.015, -0.25),
        K(155, 139, 0.036, 4, 0.020, -0.25), K(169, 141, 0.036, -3, 0.015, -0.25), K(180, 138, 0.036, 0, 0.021, -0.25),
        # 上面一层短的，把头顶垫蓬
        K(9, 72, 0.036, 12, 0.026), K(36, 77, 0.036, -11, 0.027), K(63, 82, 0.036, 9, 0.026), K(92, 86, 0.038, -8, 0.027),
        K(122, 90, 0.038, 7, 0.026), K(152, 93, 0.038, -6, 0.027), K(176, 94, 0.038, 0, 0.026),
    ]
    return LockHair(base, locks, head)


def female_hair(O, s, skull, head):
    line = [(0, 0.150), (40, 0.150), (62, 0.120), (75, -0.2), (180, -0.2)]
    base = Hair(O, s, skull, head, line, 0.009, 0.007, drop=-0.032, window=(0.100, 62.0), amp=0.0)
    K = lambda *a, **k: lock(O, s, *a, **k)     # noqa: E731
    locks = [
        # 刘海
        K(2, 105, 0.032, 6, 0.016, -0.45), K(15, 100, 0.034, -9, 0.021, -0.45), K(29, 104, 0.034, 8, 0.015, -0.45),
        K(43, 100, 0.034, -6, 0.020, -0.40), K(57, 107, 0.032, 6, 0.015, -0.30),
        # 脸两侧：垂到下巴
        K(70, 172, 0.040, 3, 0.019, -0.10), K(84, 168, 0.042, -3, 0.015, -0.10), K(98, 164, 0.042, 3, 0.020, -0.10),
        # 后面：齐下巴的短发，发梢略往里收
        K(112, 162, 0.046, -3, 0.015, -0.12), K(126, 164, 0.046, 3, 0.020, -0.14), K(140, 166, 0.046, -3, 0.015, -0.14),
        K(154, 166, 0.046, 3, 0.020, -0.14), K(168, 167, 0.046, -2, 0.015, -0.14), K(180, 165, 0.046, 0, 0.021, -0.14),
        # 上面一层短的
        K(9, 76, 0.038, 11, 0.026), K(36, 82, 0.038, -10, 0.027), K(63, 88, 0.038, 8, 0.026), K(92, 100, 0.040, -7, 0.027, -0.05),
        K(122, 108, 0.040, 6, 0.026, -0.08), K(152, 112, 0.040, -5, 0.027, -0.08), K(176, 114, 0.040, 0, 0.026, -0.08),
    ]
    return LockHair(base, locks, head)


def eyeball(center, r, span=34.0, segs=16, rings=5):
    """眼睛：球面上朝 axis 方向的一块球冠。center=(球心, 轴向)。返回 (顶点, 法线, uv, 三角形)，uv 是沿轴向看的平面投影(各乘 0.5)。"""
    c, axis = center
    side = np.array([-axis[1], axis[0], 0.0])                # 水平、垂直于轴(脸的左手方向)
    up = np.array([0.0, 0.0, 1.0])
    v, uv = [c + axis * r], [(0.5, 0.5)]
    for i in range(1, rings + 1):
        a = math.radians(span * i / rings)
        for j in range(segs):
            b = 2 * math.pi * j / segs
            lx, lz = math.sin(a) * math.cos(b), math.sin(a) * math.sin(b)
            v.append(c + (axis * math.cos(a) + side * lx + up * lz) * r)
            uv.append((0.5 + lx * 0.5, 0.5 + lz * 0.5))
    tri = []
    for j in range(segs):
        tri.append((0, 1 + (j + 1) % segs, 1 + j))
    for i in range(rings - 1):
        a0, a1 = 1 + i * segs, 1 + (i + 1) * segs
        for j in range(segs):
            k = (j + 1) % segs
            tri += [(a0 + j, a0 + k, a1 + j), (a0 + k, a1 + k, a1 + j)]
    v = np.array(v)
    n = (v - c) / r
    return v, n, np.array(uv, np.float32), np.array(tri, np.int32)


# ---------------------------------------------------------------------------- 贴图上画的五官(局部 x, z；粗细是米)
# brow=(折线, 根部粗, 梢部粗)；lash=(上睫毛中间粗, 是否带外眼角的尾巴, 是否画下睫毛)；mouth=(嘴缝半宽, 嘴缝高度)。颜色都是乘在肤色上的系数。
PAINT_MALE = dict(
    brow=([(0.014, 0.0700), (0.028, 0.0730), (0.044, 0.0720), (0.056, 0.0670)], 0.0034, 0.0014, (0.22, 0.17, 0.14)),
    lash=(0.0036, False, False), lash_color=(0.10, 0.08, 0.08),
    mouth=(0.0120, -0.0118), mouth_color=(0.64, 0.40, 0.38), lip_color=(0.97, 0.88, 0.86), blush=None,
)
PAINT_FEMALE = dict(
    brow=([(0.014, 0.0730), (0.028, 0.0762), (0.044, 0.0752), (0.056, 0.0700)], 0.0022, 0.0010, (0.34, 0.24, 0.18)),
    lash=(0.0046, True, True), lash_color=(0.10, 0.07, 0.07),
    mouth=(0.0105, -0.0118), mouth_color=(0.70, 0.36, 0.38), lip_color=(0.94, 0.76, 0.76), blush=((0.046, 0.012), 0.017, (1.0, 0.88, 0.87)),
)
