# 树的生成库(fam_tree.py 的 10 棵树、fam_willow.py 的柳树共用)。不登记任何道具。
# 做法：按生长规则生成分级枝干(主干 -> 大枝 -> 小枝 -> 细枝)，叶片成簇长在细枝上，树冠轮廓由"包络"(每个高度允许长到多远)和
# 枝条共同决定；每根小枝的叶簇里垫一个深色内芯挡叶缝。叶片是几何片(不用透明贴图)，主材质 M_Tree 是双面的，所以只出一层。
# 每个顶点带风摆数据(make_props.py 的 tree_data 写进顶点色和第二套 UV，材质 M_Tree 读)：
#   wb  枝权重   从所属大枝的根沿枝条走到这个点的路程 ÷ 7 米(主干上=0)              -> 顶点色 G
#   wp  枝相位   所属大枝的随机相位(同一根大枝上的枝、叶、内芯都一样，小枝略有偏差)  -> 顶点色 A
#   wh  垂条权重 柳条这类往下垂的细条上，离挂点多远 ÷ 4 米(别的树=0)                 -> 顶点色 B
#   lw  叶权重   叶片上离叶柄多远(枝干、内芯=0)                                    -> UV1.x
#   lp  叶相位   每片叶一个随机数                                                  -> UV1.y
#   cn  法线     叶片用"朝树冠外"的统一法线(不用每片叶自己的朝向，避免单片反光、明暗更柔和)；枝干、内芯全 0=用几何法线
import math

import bmesh
import bpy
import numpy as np

TAU = 2 * math.pi
GOLD = 2.39996
ROOT = -0.15            # 树干埋进地下的深度
UP = np.array([0.0, 0.0, 1.0])
REF_BRANCH = 7.0        # 枝权重按绝对路程算：沿枝走 7 米=1。小树的枝短，权重自然小，摆幅也小
REF_HANG = 4.0          # 垂条权重：垂 4 米=1


def unit(v):
    v = np.asarray(v, float)
    return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)


def frame(d):
    a = UP if abs(d[2]) < 0.9 else np.array([1.0, 0.0, 0.0])
    u = unit(np.cross(d, a))
    return u, np.cross(d, u)


def tilt(d, ang, phi):
    """把方向 d 偏开 ang(弧度)，偏向绕 d 的方位 phi。"""
    u, v = frame(d)
    return unit(d * math.cos(ang) + (u * math.cos(phi) + v * math.sin(phi)) * math.sin(ang))


def icosphere():
    t = (1 + 5 ** 0.5) / 2
    V = unit(np.array([(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t), (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)], float))
    F = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6), (7, 1, 8),
         (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10), (8, 6, 7), (9, 8, 1)]
    base = (np.array(V), np.array(F))
    V, mid, out = list(V), {}, []
    for a, b, c in F:
        m = []
        for p, q in ((a, b), (b, c), (c, a)):
            k = (min(p, q), max(p, q))
            if k not in mid:
                mid[k] = len(V)
                V.append(unit(V[p] + V[q]))
            m.append(mid[k])
        out += [(a, m[0], m[2]), (b, m[1], m[0]), (c, m[2], m[1]), (m[0], m[1], m[2])]
    return np.array(V), np.array(out), base


ICO_V, ICO_F, (ICO12_V, ICO12_F) = icosphere()

# 叶片外形：(沿长度 0~1, 横向 -1~1) 的点 + 三角形；第 0 个点是叶柄
KITE = ([(0, 0), (0.42, 1), (0.42, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                      # 普通阔叶
DELTA = ([(0, 0), (0.30, 1), (0.30, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                     # 杨树：三角状卵形，最宽处靠近叶柄
LANCE = ([(0, 0), (0.45, 1), (0.45, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                     # 槐树复叶、柳叶(靠长宽比区分)
PETAL = ([(0, 0), (0.60, 1), (0.60, -1), (1, 0)], [(0, 1, 3), (0, 3, 2)])                     # 花瓣
PALM = ([(0, 0), (0.50, 1), (0.62, 0.36), (1, 0), (0.62, -0.36), (0.50, -1)], [(0, 1, 2), (0, 2, 3), (0, 3, 4), (0, 4, 5)])   # 梧桐：三裂掌状
NEEDLE = ([(0, 1), (0, -1), (1, 0)], [(0, 1, 2)])                                              # 松针束


class Buf:
    """一种材质的三角形，攒够了一次成网。"""

    def __init__(self):
        self.V, self.F, self.U, self.W, self.N, self.n = [], [], [], [], [], 0

    def add(self, V, F, U, W, N=None):
        V = np.asarray(V, float).reshape(-1, 3)
        k = len(V)
        W = np.asarray(W, float)
        self.V.append(V)
        self.F.append(np.asarray(F, int).reshape(-1, 3) + self.n)
        self.U.append(np.asarray(U, float).reshape(-1, 2))
        self.W.append(np.broadcast_to(W, (k, 5)) if W.ndim == 1 else W)
        self.N.append(np.zeros((k, 3)) if N is None else np.broadcast_to(np.asarray(N, float), (k, 3)))
        self.n += k

    def flush(self, a, mat, smooth=60.0):
        if not self.n:
            return
        V, F, U, W, N = (np.concatenate(x) for x in (self.V, self.F, self.U, self.W, self.N))
        me = bpy.data.meshes.new("tree")
        me.from_pydata(V.tolist(), [], F.tolist())
        me.uv_layers.new(name="UVMap").data.foreach_set("uv", U[F.reshape(-1)].astype(np.float32).reshape(-1))
        for k, name in enumerate(("wb", "wp", "wh", "lw", "lp")):
            me.attributes.new(name, "FLOAT", "POINT").data.foreach_set("value", np.ascontiguousarray(W[:, k], np.float32))
        me.attributes.new("cn", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", N.astype(np.float32).reshape(-1))
        bm = bmesh.new()
        bm.from_mesh(me)
        bpy.data.meshes.remove(me)
        a.merge(bm, mat, smooth)
        self.__init__()


class Limb:
    def __init__(self, P, R, level, phase, dist0, hang=0.0):
        self.P = np.asarray(P, float)
        self.R = np.asarray(R, float)
        d = np.linalg.norm(np.diff(self.P, axis=0), axis=1)
        self.S = np.concatenate([[0.0], np.cumsum(d)])
        self.L = float(self.S[-1])
        self.level, self.phase, self.dist0, self.hang = level, phase, dist0, hang
        self.center = self.P[len(self.P) // 2:].mean(0)

    def at(self, t):
        """沿枝 t(0~1) 处的 (点, 切向, 半径, 路程)。"""
        s = t * self.L
        i = int(min(max(np.searchsorted(self.S, s) - 1, 0), len(self.P) - 2))
        f = (s - self.S[i]) / max(self.S[i + 1] - self.S[i], 1e-9)
        return self.P[i] + (self.P[i + 1] - self.P[i]) * f, unit(self.P[i + 1] - self.P[i]), self.R[i] + (self.R[i + 1] - self.R[i]) * f, s


class Tree:
    def __init__(self, a, bark, bark_size=0.8, seed=None):
        self.a = a
        self.rs = np.random.RandomState(a.rnd.randrange(1 << 30) if seed is None else seed)
        self.bark, self.bark_size = bark, bark_size
        self.limbs = []
        self.leaf = {}          # 材质 -> [(根点, 方向, 长, 宽, 枝路程, 相位, 垂条权重, 簇心, 外形key, 折, 垂)]
        self.cores = []         # (中心, 半径3, 路程, 相位, 材质, 细)
        self.env = None
        self.crown_center, self.crown_dome = np.zeros(3), False
        self.leaf_cap, self.leaf_count = 0, (0, 0)

    # ------------------------------------------------------------ 枝干
    def path(self, p0, d0, L, n, up=0.0, wobble=0.12, droop=0.0, clip=True):
        """从 p0 沿 d0 长出一条长 L 的折线：up>0 越长越往上弯(向光)，droop>0 末端下垂，wobble 随机弯曲；出了树冠包络就停。"""
        P, d, step = [np.asarray(p0, float)], unit(d0), L / n
        for i in range(n):
            t = (i + 1) / n
            d = unit(d + UP * (up / n) - UP * droop * t * (2.0 / n) + self.rs.normal(0, wobble / math.sqrt(n), 3))
            p = P[-1] + d * step
            if clip and self.env is not None and i >= 1 and not self.env(p):
                break
            P.append(p)
        return np.array(P)

    def limb(self, P, r0, r1, level, phase, dist0, hang=0.0, flare=0.0):
        t = np.linspace(0, 1, len(P))
        R = r0 + (r1 - r0) * t ** 0.9
        if flare:
            R = R * (1 + flare * np.exp(-np.maximum(P[:, 2], 0) / 0.35))
        lb = Limb(P, R, level, phase, dist0, hang)
        self.limbs.append(lb)
        return lb

    def child(self, parent, t, ang, phi, L, n, r_ratio, r_tip, level, up=0.0, wobble=0.12, droop=0.0, phase_jitter=0.04, toward=None, flat=0.0):
        """从 parent 的 t 处分出一根枝：和母枝夹角 ang、绕母枝方位 phi(toward 给了就直接朝那个方向)。"""
        p, tan, r, s = parent.at(t)
        d = unit(toward) if toward is not None else tilt(tan, ang, phi)
        if flat:
            d = unit(d * np.array([1.0, 1.0, 1.0 - flat]))
        P = self.path(p, d, L, n, up, wobble, droop)
        if len(P) < 3:
            return None
        phase = self.rs.uniform() if parent.dist0 < 0 else (parent.phase + self.rs.normal(0, phase_jitter)) % 1.0
        dist0 = 0.0 if parent.dist0 < 0 else parent.dist0 + s
        return self.limb(P, max(r * r_ratio, r_tip * 1.5), r_tip, level, phase, dist0)

    # ------------------------------------------------------------ 叶
    def leaves(self, limb, mat, shape, t0, t1, spacing, size, ang=(0.7, 1.2), hang=0.0, fold=0.25, droop=0.15, per=1, center=None, jitter=0.3, whang=0.0, spread=0.0, bias=1.0):
        """沿 limb 的 t0~t1 每隔 spacing 米长一处叶(每处 per 片)：方向和枝夹角 ang，再往下垂 hang。mat 可以是 [暗, 中, 亮]。
        spread>0：叶柄不画，叶根离枝最多 spread 米(省掉最末一级细枝)，并按 bias 偏向树冠外侧：叶子集中在看得见的外面，里面靠内芯挡。"""
        n = max(1, int((t1 - t0) * limb.L / spacing))
        o = self.rs.uniform(0, TAU)
        c = limb.center if center is None else center
        for k in range(n):
            t = t0 + (t1 - t0) * (k + self.rs.uniform(0.2, 0.8)) / n
            p, tan, r, s = limb.at(min(t, 0.999))
            for j in range(per):
                d = tilt(tan, self.rs.uniform(*ang), o + (k * per + j) * GOLD)
                if spread:
                    out = unit(p - self.crown_center) if self.crown_dome else unit(np.array([p[0], p[1], 0.0]) + 1e-6)
                    z0, z1, _ = self.tone_box
                    lift = min(max((p[2] - z0) / max(z1 - z0, 1e-6), 0.0), 1.0) - 0.35       # 树冠下部的叶往下偏，盖住底面
                    side = unit(tilt(tan, 1.45, self.rs.uniform(0, TAU)) + out * bias + UP * lift * bias)
                    p = p + side * spread * self.rs.uniform(0.25, 1.0)
                    d = unit(d * 0.6 + side * 0.7)
                d = unit(d - UP * hang)
                L = size[0] * self.rs.uniform(1 - jitter, 1 + jitter)
                m = mat if isinstance(mat, str) else mat[self.tone(p)]
                self.leaf.setdefault((m, id(shape)), (shape, []))[1].append(
                    (p + d * r * (0.0 if spread else 0.5), d, L, L * size[1] / size[0], limb.dist0 + s if limb.dist0 >= 0 else 0.0, limb.phase, whang * t if whang else limb.hang, c, fold, droop))

    def tone(self, p):
        """叶色档：高处、靠外的亮，里面、底下的暗。"""
        z0, z1, rmax = self.tone_box
        u = (p[2] - z0) / max(z1 - z0, 1e-6)
        q = math.hypot(p[0], p[1]) / max(rmax, 1e-6)
        v = 0.55 * u + 0.45 * q + self.rs.normal(0, 0.16)
        return 0 if v < 0.48 else 1 if v < 0.82 else 2

    def core(self, c, r, limb, t, mat, fine=False):
        p, tan, rr, s = limb.at(t)
        self.cores.append((np.asarray(c, float), np.asarray(r, float), limb.dist0 + s if limb.dist0 >= 0 else 0.0, limb.phase, mat, fine))

    # ------------------------------------------------------------ 成网
    def flush(self, crown_center, segs=(10, 7, 5, 3)):
        rs = self.rs
        ref = REF_BRANCH
        bark = Buf()
        for lb in self.limbs:                                    # 枝干：分级减边数，根部 UV 绕一圈整数次
            seg = segs[min(lb.level, len(segs) - 1)]
            k = len(lb.P)
            tan = unit(np.gradient(lb.P, axis=0))
            u, v = frame(tan[0])
            reps = max(1, round(TAU * lb.R[0] / self.bark_size))
            V, U, W = [], [], []
            for i in range(k):
                u = unit(u - tan[i] * np.dot(u, tan[i]))
                v = np.cross(tan[i], u)
                for j in range(seg + 1):
                    q = TAU * j / seg
                    V.append(lb.P[i] + (u * math.cos(q) + v * math.sin(q)) * lb.R[i])
                    U.append((j / seg * reps * self.bark_size, lb.S[i]))
                wb = 0.0 if lb.dist0 < 0 else min((lb.dist0 + lb.S[i]) / ref, 1.0)
                W += [(wb, lb.phase, lb.hang * lb.S[i] / max(lb.L, 1e-6), 0.0, 0.0)] * (seg + 1)
            tip = len(V)
            V.append(lb.P[-1] + tan[-1] * lb.R[-1] * 1.5)
            U.append((0.5 * reps * self.bark_size, lb.S[-1]))
            W.append(W[-1])
            F = []
            for i in range(k - 1):
                for j in range(seg):
                    a0, b0 = i * (seg + 1) + j, (i + 1) * (seg + 1) + j
                    F += [(a0, a0 + 1, b0 + 1), (a0, b0 + 1, b0)]
            F += [((k - 1) * (seg + 1) + j, (k - 1) * (seg + 1) + j + 1, tip) for j in range(seg)]
            bark.add(V, F, U, np.array(W))
        bark.flush(self.a, self.bark, 70.0)
        by_mat = {}
        total = sum(len(items) for _, items in self.leaf.values())
        keep = min(1.0, self.leaf_cap / max(total, 1)) if self.leaf_cap else 1.0
        self.leaf_count = (total, int(total * keep))
        for (m, _), (shape, items) in self.leaf.items():          # 叶片(超过上限就均匀抽稀)
            if keep < 1.0:
                items = [it for it in items if rs.uniform() < keep]
            if not items:
                continue
            pts, tris = shape
            pts = np.array(pts, float)
            n, k = len(items), len(pts)
            p = np.array([it[0] for it in items])
            d = np.array([it[1] for it in items])
            L = np.array([it[2] for it in items])[:, None]
            Wd = np.array([it[3] for it in items])[:, None] / 2
            fold = np.array([it[8] for it in items])[:, None]
            droop = np.array([it[9] for it in items])[:, None]
            up = np.tile(UP, (n, 1)) + rs.uniform(-0.5, 0.5, (n, 3))
            s = unit(np.cross(d, up) + 1e-6)
            nu = np.cross(s, d)
            V = np.stack([p + d * L * t - nu * L * droop * t * t + s * Wd * x + nu * Wd * abs(x) * fold for t, x in pts], 1)
            c = np.array([it[7] for it in items])
            cn = unit(0.6 * unit(p - crown_center) + 0.4 * unit(p - c) + 0.2 * UP)
            lp = rs.uniform(0, 1, n)
            W = np.zeros((n, k, 5))
            W[:, :, 0] = np.clip((np.array([it[4] for it in items])[:, None] + L * pts[None, :, 0]) / ref, 0, 1)
            W[:, :, 1] = np.array([it[5] for it in items])[:, None]
            W[:, :, 2] = np.array([it[6] for it in items])[:, None]
            W[:, :, 3] = np.clip(pts[:, 0] * 0.8 + np.abs(pts[:, 1]) * 0.5, 0, 1)[None, :]
            W[:, :, 4] = lp[:, None]
            F = (np.array(tris)[None] + (np.arange(n) * k)[:, None, None]).reshape(-1, 3)
            U = np.tile(np.stack([pts[:, 0] * 0.25, 0.125 + pts[:, 1] * 0.115], 1), (n, 1))
            by_mat.setdefault(m, Buf()).add(V.reshape(-1, 3), F, U, W.reshape(-1, 5), np.repeat(cn, k, 0))
        for c, r, dist, phase, m, fine in self.cores:              # 内芯：起伏的椭球(默认 20 面，fine=80 面)
            iv, jf = (ICO_V, ICO_F) if fine else (ICO12_V, ICO12_F)
            sft = rs.uniform(0, 50, 3)
            k = 1 + 0.25 * np.sin(iv @ np.array([2.3, 1.7, 2.9]) * 2.2 + sft[0]) * np.cos(iv @ np.array([1.1, 2.7, 1.9]) * 2.0 + sft[1])
            V = c + iv * r * k[:, None]
            by_mat.setdefault(m, Buf()).add(V, jf, V[:, [0, 2]] * 0.5, (min(dist / ref, 1.0), phase, 0.0, 0.0, 0.0))
        for m, buf in by_mat.items():
            buf.flush(self.a, m, 180.0)
        return ref


# ====================================================================== 两种树形
def dress(T, limb, subs, depth, leaf, cores, center=None):
    """给一根枝长下一级枝(subs[depth])；最末一级和各级的外段长叶；cores 里点名的层级放内芯。
    subs 每级：dens=每米几根、t0/t1=长在母枝的哪一段、ang=和母枝夹角范围、len=相对母枝的长度、taper=越靠梢越短、up/droop/flat/wobble、
    seg=分几段、r=根部相对母枝粗细、leafy=母枝从这个位置往外也长叶(1=不长)。"""
    rs = T.rs
    c = limb.center if center is None else center
    if depth < len(subs):
        s = subs[depth]
        n = max(s.get("min", 1), int(round(limb.L * s["dens"])))
        o = rs.uniform(0, TAU)
        t0, t1 = s.get("t0", 0.25), s.get("t1", 0.97)
        for k in range(n):
            t = t0 + (t1 - t0) * (k + rs.uniform(0.25, 0.75)) / n
            L = max(s.get("lmin", 0.15), limb.L * s["len"] * (1 - s.get("taper", 0.5) * t) * rs.uniform(0.75, 1.2))
            ch = T.child(limb, t, rs.uniform(*s["ang"]), o + k * GOLD + rs.normal(0, 0.3), L, s.get("seg", 3), s.get("r", 0.5), s.get("tip", 0.004), limb.level + 1,
                         up=s.get("up", 0.3), wobble=s.get("wobble", 0.15), droop=s.get("droop", 0.0), flat=s.get("flat", 0.0))
            if ch is not None:
                dress(T, ch, subs, depth + 1, leaf, cores, limb.center)
        if s.get("leafy", 0.55) < 1:
            put_leaves(T, limb, leaf, s.get("leafy", 0.55), c)
    else:
        put_leaves(T, limb, leaf, leaf.get("t0", 0.12), c)
    for cs in cores:
        if cs["depth"] == depth and limb.L > cs.get("lmin", 0.3):
            q = np.array(cs.get("squash", (1.0, 1.0, 0.85)))
            if "r" in cs:                                       # 固定半径，沿枝隔一段放一个
                n = max(1, int(round(limb.L * (1 - cs.get("t0", 0.2)) / (cs["r"] * cs.get("step", 1.5)))))
                for i in range(n):
                    t = cs.get("t0", 0.2) + (1 - cs.get("t0", 0.2)) * (i + 0.5) / n
                    T.core(limb.at(t)[0] + UP * cs.get("lift", 0.0), q * cs["r"] * rs.uniform(0.85, 1.15), limb, t, cs["mat"])
            else:
                p = limb.at(cs.get("t", 0.62))[0]
                T.core(p + UP * cs.get("lift", 0.0), q * limb.L * cs["k"], limb, cs.get("t", 0.62), cs["mat"])


def put_leaves(T, limb, lf, t0, center):
    T.leaves(limb, lf["mats"], lf["shape"], t0, 1.0, lf["spacing"], lf["size"], lf.get("ang", (0.7, 1.2)), lf.get("hang", 0.0), lf.get("fold", 0.25), lf.get("droop", 0.15),
             lf.get("per", 1), center, spread=lf.get("spread", 0.0), bias=lf.get("bias", 1.0))


def make_env(T, z0, H, Rm, prof, slack=0.25):
    def radius(z):
        u = (z - z0) / max(H - z0, 1e-6)
        return Rm * prof(u) if 0.0 <= u <= 1.0 else 0.0
    T.env = lambda p: z0 - 0.3 <= p[2] <= H + 0.05 and math.hypot(p[0], p[1]) <= radius(p[2]) * (1.0 + 0.14 * math.sin(3 * math.atan2(p[1], p[0]) + p[2] * 1.3)) + slack
    T.tone_box = (z0, H, Rm)
    return radius


def trunk_hit(a, H, branch_z, r0):
    """碰撞只有树干一根(用户 2026-12-19 定)：从地面起(胶囊下半球埋在地下，地面处就是整圈树干粗)，往上到第一根大枝的高度，
    但不低于 2.2 米(矮树从根就分枝，也得挡住人，不能从树心穿过去)、不超过树高的六成。树冠不挡。"""
    top = min(max(branch_z, 2.2), H * 0.6)
    a.hit_capsule((0, 0, 0.0), (0, 0, top), r0 * 1.1)


def leader_tree(a, sp):
    """主干通顶的树(杨树、松树)：大枝沿主干一路分出去。sp 的键见 fam_tree.py 里的例子。"""
    T = Tree(a, sp["bark"], sp.get("bark_size", 0.8), sp.get("seed"))
    rs = T.rs
    H, hc, r0 = sp["H"], sp["clear"], sp["r0"]
    z0 = sp.get("crown_z0", hc * 0.9)
    radius = make_env(T, z0, H, sp["R"], sp["prof"], sp.get("slack", 0.25))
    T.crown_center = np.array([0.0, 0.0, z0 + (H - z0) * 0.45])
    top = H * sp.get("trunk_top", 0.96)
    P = T.path((0, 0, ROOT), (0, 0, 1), top - ROOT, max(8, int(H / 0.6)), up=0.8, wobble=sp.get("trunk_wobble", 0.05), clip=False)
    trunk = T.limb(P, r0, max(r0 * 0.07, 0.006), 0, 0.0, -1.0, flare=sp.get("flare", 0.35))
    n1, whorl = sp["n1"], sp.get("whorl")
    ztop = top - sp.get("top_gap", 0.25)
    for k in range(n1):
        if whorl:
            tiers = math.ceil(n1 / whorl)
            tier = k // whorl
            z = hc + (ztop - hc) * ((tier + 0.5) / tiers) ** sp.get("zpow", 1.0) + rs.uniform(-0.06, 0.06)
            phi = tier * 0.9 + (k % whorl) * TAU / whorl + rs.normal(0, 0.15)
        else:
            z = hc + (ztop - hc) * ((k + rs.uniform(0.2, 0.8)) / n1) ** sp.get("zpow", 1.0)
            phi = k * GOLD + rs.normal(0, 0.25)
        u = (z - hc) / max(ztop - hc, 1e-6)
        ang = math.radians(sp["a1"][0] + (sp["a1"][1] - sp["a1"][0]) * u)
        L = max(sp.get("l1min", 0.3), radius(z + sp.get("reach_dz", 0.0)) / max(math.sin(ang), 0.35) * sp.get("reach", 1.0) * rs.uniform(0.85, 1.1))
        sc = T.child(trunk, (z - ROOT) / (P[-1][2] - ROOT), ang, phi, L, sp.get("n1seg", 6), sp.get("r1", 0.45), sp.get("tip1", 0.006), 1,
                     up=sp.get("up1", 0.4), wobble=sp.get("wobble1", 0.12), droop=sp.get("droop1", 0.0))
        if sc is not None:
            dress(T, sc, sp["subs"], 0, sp["leaf"], sp.get("cores", []))
    if sp.get("top_leaf", True):                                  # 主干梢上也长叶
        put_leaves(T, trunk, sp["leaf"], 0.9, None)
    T.leaf_cap = sp.get("max_leaves", 0)
    T.flush(T.crown_center, sp.get("segs", (10, 6, 4, 3)))
    print("  %s leaves %d -> %d, limbs %d, cores %d" % (a.name, T.leaf_count[0], T.leaf_count[1], len(T.limbs), len(T.cores)), flush=True)
    trunk_hit(a, H, hc, r0)
    return T


def fork_tree(a, sp):
    """主干在 fork 高度分成几根大枝的树(樱、梧桐、槐、柳)：大枝斜向上撑开，树冠是包络里的一团。"""
    T = Tree(a, sp["bark"], sp.get("bark_size", 0.8), sp.get("seed"))
    rs = T.rs
    H, hf, r0 = sp["H"], sp["fork"], sp["r0"]
    z0 = sp.get("crown_z0", hf * 0.85)
    make_env(T, z0, H, sp["R"], sp["prof"], sp.get("slack", 0.25))
    T.crown_center, T.crown_dome = np.array([0.0, 0.0, z0 + (H - z0) * sp.get("center", 0.35)]), True
    P = T.path((0, 0, ROOT), unit((sp.get("lean", 0.0), 0, 1)), hf - ROOT, max(5, int(hf / 0.5)), up=0.5, wobble=sp.get("trunk_wobble", 0.06), clip=False)
    trunk = T.limb(P, r0, r0 * sp.get("r_fork", 0.62), 0, 0.0, -1.0, flare=sp.get("flare", 0.4))
    n1 = sp["n1"]
    o = rs.uniform(0, TAU)
    scaf = []
    for k in range(n1):
        ang = math.radians(rs.uniform(*sp["a1"]))
        L = sp["L1"] * rs.uniform(0.85, 1.12)
        sc = T.child(trunk, rs.uniform(0.86, 0.99), ang, o + k * TAU / n1 + rs.normal(0, 0.22), L, sp.get("n1seg", 7), sp.get("r1", 0.62), sp.get("tip1", 0.012), 1,
                     up=sp.get("up1", 0.5), wobble=sp.get("wobble1", 0.16), droop=sp.get("droop1", 0.0))
        if sc is not None:
            scaf.append(sc)
    if sp.get("leader"):                                          # 中间再往上一根
        sc = T.child(trunk, 0.99, 0.0, 0.0, sp["leader"], sp.get("n1seg", 7), sp.get("r1", 0.62), sp.get("tip1", 0.012), 1, up=0.8, wobble=0.14, toward=(rs.normal(0, 0.12), rs.normal(0, 0.12), 1))
        if sc is not None:
            scaf.append(sc)
    for sc in scaf:
        dress(T, sc, sp["subs"], 0, sp["leaf"], sp.get("cores", []))
    T.scaf = scaf
    if sp.get("after"):
        sp["after"](T, sp)
    T.leaf_cap = sp.get("max_leaves", 0)
    T.flush(T.crown_center, sp.get("segs", (10, 7, 5, 3)))
    print("  %s leaves %d -> %d, limbs %d, cores %d" % (a.name, T.leaf_count[0], T.leaf_count[1], len(T.limbs), len(T.cores)), flush=True)
    trunk_hit(a, H, hf, r0)
    return T
