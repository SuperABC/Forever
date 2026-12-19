# 私家车 5 款(2026-12-19 替换掉旧的 fam_car.py 三款；自己设计，只取风格，不做车标)：超跑 Super、行政轿车 Exec、溜背轿跑 Fastback、越野车 Offroad、甲壳虫 Bug。每款两件
#   SKM_Car_<Name>        骨骼网格：车身和内饰绑 root，四个轮子各绑 Phys_Wheel_FL/FR/BL/BR，座位骨骼 seat_* 只当定位点
#   SM_Car_<Name>_Lamps   灯罩(Head/Tail/Red/Green 四个现成槽名)，和车身同一个坐标系，凸出车身 6 毫米
# 坐标：车头 +X，左侧 +Y(左舵)，原点 = 车身包围盒中心的地面投影，轮底 z=0。
#
# 造车方法：粗控制笼 + 细分曲面(Catmull-Clark 两级，折痕权重控制棱线软硬)。
#   控制笼是一个格点表面，格点下标 (i, j, k)：i=沿车长的站位(车头 0 -> 车尾 I)，j=横向列(中线 0 -> 车身最外 J)，k=高度层。
#   下车体"盆"：k=0..Kt 共 Kt+1 条环绕全车的层线(底边、保险杠棱、腰线、特征线、肩线)，每条层线给侧视高度曲线 z(s) 和俯视半宽曲线 y(s)，
#               车头车尾两个端面按层线各自的前伸量和后掠收拢；顶面(机盖/行李厢盖/肩台)在 k=Kt。
#   座舱：顶面上 i∈[g0,g1]、j<=Jg 的一块往上拔两层：玻璃上沿(Kt+1)、车顶边(Kt+2)。
#   轮拱：侧面上挖掉 ka 层高、4 格长的一块，洞口一圈格点摆在圆上。
# 每个笼面带一个标签(车漆/玻璃/格栅/灯位/某块钣金)，细分后按标签做：钣金缝(沿边界内收一圈细条换黑)、玻璃黑边、格栅内凹、
# 轮拱里的轮罩、灯罩(把灯位的面沿法线抬 6 毫米单独成件)。车身外皮是一张连通网格，没有叠层。
# 建模时用 s 坐标(从车头最前端往后量，米)，最后整体镜像成车头 +X。
import json
import math
import os

import bmesh
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

import flib
import materials
from flib import frame
from props import prop

materials.M["VehicleGlass"].setdefault("glass", 0.30)     # 只影响 Blender 预览和烘遮蔽
TAU = 2 * math.pi
ARCH_M = 4          # 轮拱顶上占几格


class Cv:
    """过控制点的单调三次曲线(不过冲)。只给一个数就是常数。"""

    def __init__(self, pts):
        if isinstance(pts, (int, float)):
            pts = [(0.0, pts), (1.0, pts)]
        p = np.array(sorted(pts), float)
        self.x, self.y = p[:, 0], p[:, 1]
        n = len(p)
        d = np.diff(self.y) / np.diff(self.x)
        m = np.zeros(n)
        m[0], m[-1] = d[0], d[-1]
        for i in range(1, n - 1):
            m[i] = 0.0 if d[i - 1] * d[i] <= 0 else 2 * d[i - 1] * d[i] / (d[i - 1] + d[i])
        self.m = m

    def __call__(self, x):
        x = float(min(max(x, self.x[0]), self.x[-1]))
        i = int(min(max(np.searchsorted(self.x, x) - 1, 0), len(self.x) - 2))
        h = self.x[i + 1] - self.x[i]
        t = (x - self.x[i]) / h
        return float((2 * t ** 3 - 3 * t ** 2 + 1) * self.y[i] + (t ** 3 - 2 * t ** 2 + t) * h * self.m[i] + (-2 * t ** 3 + 3 * t ** 2) * self.y[i + 1] + (t ** 3 - t ** 2) * h * self.m[i + 1])


# 标签 -> 怎么处理。mat: "Paint"=这款车的车漆；seam=沿边界内收一圈黑缝；frit=玻璃黑边宽；recess=(边框宽, 内凹深)、frame=边框材质；
# lamp=灯罩槽名(这些面抬 6 毫米放进灯罩网格)、margin=灯罩比灯位缩进多少。
TAGS = {
    "body": dict(mat="Paint"),
    "hood": dict(mat="Paint", seam=True),
    "trunk": dict(mat="Paint", seam=True),
    "door1": dict(mat="Paint", seam=True),
    "door2": dict(mat="Paint", seam=True),
    "bumper": dict(mat="Paint", seam=True),
    "glass": dict(mat="VehicleGlass", frit=0.016),
    "glass_s": dict(mat="VehicleGlass", frit=0.015, fritmat="Chrome"),      # 侧窗：一圈镀铬窗框
    "pillar": dict(mat="Black"),
    "black": dict(mat="Black"),
    "clad": dict(mat="PlasticBlack"),
    "chrome": dict(mat="Chrome"),
    "grille": dict(mat="GrilleDark", recess=(0.014, 0.03), frame="Chrome"),
    "intake": dict(mat="GrilleDark", recess=(0.012, 0.045), frame="PlasticBlack"),
    "vent": dict(mat="Black", recess=(0.010, 0.05), frame="Paint"),
    "head": dict(mat="Black", lamp="Head", margin=0.014),
    "tail": dict(mat="Black", lamp="Tail", margin=0.010),
    "red": dict(mat="Black", lamp="Red", margin=0.010),
}


def merge_multi(a, bm, mats, smooth=38.0):
    """bm 里每个面的 material_index 是 mats 的下标(一张连通的网格带多种材质)。"""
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


def subdivide(V, F, mi, creases, levels):
    """控制笼 -> 细分后的 bmesh(面的 material_index 继承笼面的)。creases={(顶点下标a, 顶点下标b): 权重}。"""
    bm = bmesh.new()
    vs = [bm.verts.new(p) for p in V]
    cr = bm.edges.layers.float.new("crease_edge")
    for f, m in zip(F, mi):
        bm.faces.new([vs[i] for i in f]).material_index = m
    bm.edges.index_update()
    for (p, q), w in creases.items():
        e = bm.edges.get((vs[p], vs[q]))
        if e is not None:
            e[cr] = w
    for e in bm.edges:
        if e.is_boundary:
            e[cr] = max(e[cr], 0.0)
    me = bpy.data.meshes.new("cage")
    bm.to_mesh(me)
    bm.free()
    for i in range(max(mi) + 1):
        me.materials.append(None)
    ob = bpy.data.objects.new("cage", me)
    bpy.context.scene.collection.objects.link(ob)
    mod = ob.modifiers.new("s", "SUBSURF")
    mod.levels = levels
    mod.subdivision_type = "CATMULL_CLARK"
    ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
    out = bmesh.new()
    out.from_mesh(ev.to_mesh())
    ev.to_mesh_clear()
    bpy.data.objects.remove(ob, do_unlink=True)
    bpy.data.meshes.remove(me)
    bmesh.ops.recalc_face_normals(out, faces=out.faces)
    out.normal_update()
    far = max(out.faces, key=lambda f: f.calc_center_median().y)
    if far.normal.y < 0:
        bmesh.ops.reverse_faces(out, faces=out.faces)
        out.normal_update()
    return out


def grid_surface(a, P, mat, levels=2, closed_u=False, closed_v=False, creases=(), smooth=40.0, flip=False):
    """独立的小曲面(翼子板、鼓包)：P[u][v]=控制点，细分后并进来。creases=[("u", 下标, 权重) / ("v", 下标, 权重)]。"""
    nu, nv = len(P), len(P[0])
    V = [tuple(p) for row in P for p in row]
    F = []
    for u in range(nu if closed_u else nu - 1):
        for v in range(nv if closed_v else nv - 1):
            u2, v2 = (u + 1) % nu, (v + 1) % nv
            F.append((u * nv + v, u2 * nv + v, u2 * nv + v2, u * nv + v2))
    cr = {}
    for kind, n, w in creases:
        if kind == "u":
            for v in range(nv if closed_v else nv - 1):
                cr[(n * nv + v, n * nv + (v + 1) % nv)] = w
        else:
            for u in range(nu if closed_u else nu - 1):
                cr[(u * nv + n, ((u + 1) % nu) * nv + n)] = w
    bm = subdivide(V, F, [0] * len(F), cr, levels)
    if flip:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    bm.normal_update()
    a.box_uv(bm, "x")
    a.merge(bm, mat, smooth)


# ====================================================================== 轮子
def wheel(a, c, axis, r, w, rr, style, rim_mat="Alu", lugs=False):
    """绕车轴的旋转体(轮胎、轮辋、刹车盘、轮毂) + 轮辐。局部 Z = 车轴朝外。style: multi10 / twin5 / y5 / steel / cap。"""
    hw = w / 2
    hs = hw - 0.030                                           # 轮辐正面
    with flib_at(a, frame(c, axis)):
        tire = [(rr, -hw + 0.010), (rr + 0.014, -hw), (r - 0.040, -hw), (r - 0.013, -hw + 0.013), (r, -hw + 0.038),
                (r, hw - 0.038), (r - 0.013, hw - 0.013), (r - 0.040, hw), (rr + 0.014, hw), (rr, hw - 0.010)]
        a.lathe(tire, "Rubber", seg=24, smooth=50.0, rings=False)
        a.lathe([(rr, hw - 0.010), (rr - 0.010, hw - 0.003), (rr - 0.020, hw - 0.028), (rr - 0.034, -hw * 0.45), (0.0, -hw * 0.45)], rim_mat, seg=24, smooth=50.0, rings=False)
        a.lathe([(0.0, -hw + 0.010), (rr, -hw + 0.010)], "Black", seg=24, rings=False)
        if lugs:                                              # 越野胎：胎肩一圈花纹块
            for k in range(14):
                with a.at(rot=(0, 0, 360.0 * k / 14)):
                    for sz in (-1, 1):
                        a.box((r - 0.006, 0, sz * (hw - 0.03)), (0.030, 0.085, 0.062), "Rubber", bevel=0.0, seg=1)
        if style in ("steel", "cap"):
            a.lathe([(rr - 0.030, hs - 0.030), (rr * 0.80, hs - 0.012), (rr * 0.62, hs + 0.012), (rr * 0.36, hs + 0.020), (0.0, hs + 0.020)], rim_mat, seg=24, smooth=50.0, rings=False)
            if style == "cap":                                # 镀铬轮盖
                a.lathe([(rr * 0.66, hs + 0.006), (rr * 0.62, hs + 0.026), (rr * 0.36, hs + 0.050), (0.0, hs + 0.058)], "Chrome", seg=24, smooth=60.0, rings=False)
            else:
                a.lathe([(0.062, hs + 0.018), (0.056, hs + 0.040), (0.0, hs + 0.046)], "SteelDark", seg=14, rings=False)
                for k in range(5):
                    q = TAU * k / 5
                    a.lathe([(0.011, hs + 0.018), (0.011, hs + 0.034), (0.0, hs + 0.036)], "Steel", seg=6, center=(0.105 * math.cos(q), 0.105 * math.sin(q), 0), rings=False)
            return
        a.lathe([(rr * 0.78, -0.030), (rr * 0.78, -0.008), (0.05, -0.008)], "SteelDark", seg=20, rings=False)       # 刹车盘
        a.lathe([(0.080, hs - 0.030), (0.080, hs + 0.004), (0.050, hs + 0.012), (0.0, hs + 0.016)], rim_mat, seg=14, rings=False)
        ro = rr - 0.018

        def spoke(poly, rot):
            with a.at(rot=(0, 0, rot)):
                a.prism(poly, 0.024, rim_mat, plane="xy", offset=hs - 0.012, bevel=0.004, seg=1)
        if style == "multi10":
            for k in range(10):
                spoke([(0.070, -0.014), (ro, -0.011), (ro, 0.011), (0.070, 0.014)], 36.0 * k)
        elif style == "twin5":
            for k in range(5):
                for d in (-9, 9):
                    spoke([(0.070, -0.012), (ro, -0.011), (ro, 0.011), (0.070, 0.012)], 72.0 * k + d)
        elif style == "y5":
            rm = ro * 0.56
            for k in range(5):
                spoke([(0.060, -0.022), (rm, -0.018), (rm, 0.018), (0.060, 0.022)], 72.0 * k)
                for d in (-1, 1):
                    q = math.radians(d * 21)
                    tip = (ro * math.cos(q), ro * math.sin(q))
                    nx, ny = -math.sin(q) * 0.013, math.cos(q) * 0.013
                    spoke([(rm - 0.02, -0.014 + d * 0.004), (tip[0] - nx, tip[1] - ny), (tip[0] + nx, tip[1] + ny), (rm - 0.02, 0.014 + d * 0.004)][::1 if d > 0 else 1], 72.0 * k)


class flib_at:
    """with flib_at(a, 矩阵): 临时压一个任意矩阵进变换栈。"""

    def __init__(self, a, m):
        self.a, self.m = a, m

    def __enter__(self):
        self.a.xf.append(self.a.xf[-1] @ self.m)

    def __exit__(self, *_):
        self.a.xf.pop()


# ====================================================================== 车
class Auto:
    def __init__(self, sp):
        self.sp = sp
        self.name = sp["name"]
        self.done = False
        self.lenses = []            # [(槽名, 顶点, 面)]，s 坐标
        self.rounds = []            # 圆灯：[(槽名, 位置, 朝向, 半径)]
        self.setup()

    # ------------------------------------------------------------ 参数整理
    def setup(self):
        sp = self.sp
        self.L = sp["L"]
        self.paint = os.environ.get("AUTO_PAINT") or sp["paint"]      # 调外形时临时换浅色车漆看得清
        w = sp["wheel"]
        self.r, self.tw = w["r"], w["w"]
        self.S = sp["S"]
        self.Jg = len(self.S) - 1
        self.J = self.Jg + 1
        self.Kt = len(sp["levels"]) - 1
        self.ka = sp.get("ka", 3)
        self.gap = sp.get("arch_gap", 0.045)
        self.Ra = (self.r + self.gap) / 0.972
        self.lv = []
        for d in sp["levels"]:
            nose, tail = d["nose"], d["tail"]
            self.lv.append(dict(z=Cv(d["z"]), y=Cv(d["y"]), xf=nose[0], sf=nose[1], pf=nose[2] if len(nose) > 2 else 2.2,
                                xr=tail[0], sr=tail[1], pr=tail[2] if len(tail) > 2 else 2.2, lift_f=d.get("lift_f", 0.0), lift_r=d.get("lift_r", 0.0)))
        cap = sp["cap"]
        self.zc, self.ledge, self.lrise, self.bow = Cv(cap["zc"]), Cv(cap["ledge"]), Cv(cap.get("lrise", 0.0)), Cv(cap.get("bow", 0.0))
        self.q = cap.get("q", 2.0)
        # 轮拱：洞口一圈 2*ka+ARCH_M+1 个格点均匀摆在圆弧上
        st = [(0.0, "front"), (self.L, "rear")] + [(s if isinstance(s, tuple) else (s, "")) for s in sp["stations"]]
        st = [(float(x), n) for x, n in st]
        self.arch_pts = {}
        for name, xc in zip("fr", sp["axles"] if sp.get("arches", True) else ()):
            zb = self.lv[0]["z"](xc)
            beta = math.degrees(math.asin((self.r - zb) / self.Ra))
            n = 2 * self.ka + ARCH_M
            th = [math.radians(180 + beta - k * (180 + 2 * beta) / n) for k in range(n + 1)]
            pts = [(xc + self.Ra * math.cos(t), self.r + self.Ra * math.sin(t)) for t in th]
            self.arch_pts[name] = pts
            st += [(pts[self.ka + t][0], "%sa%d" % (name, t)) for t in range(ARCH_M + 1)]
        st.sort()
        for (x0, n0), (x1, n1) in zip(st, st[1:]):
            assert x1 - x0 > 0.035, "%s: stations too close: %s %.3f / %s %.3f" % (self.name, n0, x0, n1, x1)
        self.X = [x for x, _ in st]
        self.lab = {n: i for i, (_, n) in enumerate(st) if n}
        self.I = len(st) - 1
        self.arches = [(name, xc, self.lab[name + "a0"], self.lab[name + "a%d" % ARCH_M]) for name, xc in zip("fr", sp["axles"]) if name in self.arch_pts]
        g = sp["green"]
        self.g0, self.g1 = self.lab[g["i0"]], self.lab[g["i1"]]
        assert len(g["top"]) == self.g1 - self.g0 + 1, "%s: green top needs %d points" % (self.name, self.g1 - self.g0 + 1)
        self.wy = [sp["wheel_y"] if "wheel_y" in sp else self.lv[min(2, self.Kt)]["y"](xc) - self.tw / 2 - sp.get("tuck", 0.012) for xc in sp["axles"]]       # 轮心 y
        self.yw = [y - self.tw / 2 - 0.035 for y in self.wy]                                                          # 轮罩内壁 y

    def irange(self, r):
        if r is None:
            return range(0, self.I)
        if isinstance(r, str):
            a, b = r.split(":")
            return range(self.lab[a] if a else 0, self.lab[b] if b else self.I)
        return range(r[0], r[1])

    # ------------------------------------------------------------ 格点位置
    def side(self, i, k):
        lv = self.lv[k]
        cf, cr = lv["xf"] + lv["sf"], lv["xr"] - lv["sr"]
        x = cf if i == 0 else cr if i == self.I else min(max(self.X[i], cf + 0.09 * i), cr - 0.09 * (self.I - i))
        return x, lv["y"](x), lv["z"](x)

    def capcol(self, i, j):
        """顶面 (i, j<=Jg) 的 y 占肩线半宽的比例之外的绝对值。"""
        x, y, z = self.side(i, self.Kt)
        return self.S[j] * (y - self.ledge(x))

    def pos(self, key):
        i, j, k = key
        aj = abs(j)
        p = self.pos_half(i, aj, k)
        d = self.sp.get("move", {}).get((self.rlab.get(i, i), aj, k))
        if d:
            p = (p[0] + d[0], p[1] + d[1], p[2] + d[2])
        return (p[0], -p[1], p[2]) if j < 0 else p

    def pos_half(self, i, j, k):
        Kt, J, Jg, S = self.Kt, self.J, self.Jg, self.S
        if k <= Kt:
            if j == J:
                for name, xc, a0, a1 in self.arches:            # 轮拱洞口
                    n = None
                    if i == a0 and k <= self.ka:
                        n = k
                    elif i == a1 and k <= self.ka:
                        n = 2 * self.ka + ARCH_M - k
                    elif a0 < i < a1 and k == self.ka:
                        n = self.ka + (i - a0)
                    if n is not None:
                        x, z = self.arch_pts[name][n]
                        return x, self.lv[k]["y"](x) + self.sp.get("flare", 0.0), z
                return self.side(i, k)
            if i in (0, self.I):                                # 车头/车尾端面
                front = i == 0
                lv = self.lv[k]
                xe, ye, ze = self.side(i, k)
                xt, yt, zt = self.side(i, Kt)
                T = self.capcol(i, j) / yt
                p = lv["pf"] if front else lv["pr"]
                x = lv["xf"] + lv["sf"] * T ** p if front else lv["xr"] - lv["sr"] * T ** p
                if k == Kt:
                    zin = ze + self.lrise(xe)
                    return x, T * ye, zin + (self.zc(x) - zin) * (1 - S[j] ** self.q)
                return x, T * ye, ze + (lv["lift_f"] if front else lv["lift_r"]) * (1 - T * T)
            xe, ye, ze = self.side(i, Kt)                       # 顶面内部
            x = xe + self.bow(xe) * (1 - S[j] ** 2)
            zin = ze + self.lrise(xe)
            return x, S[j] * (ye - self.ledge(xe)), zin + (self.zc(x) - zin) * (1 - S[j] ** self.q)
        g = self.sp["green"]                                    # 座舱
        m, last = i - self.g0, self.g1 - self.g0
        gx, gy, gz = g["top"][m]
        u = (gx - g["top"][0][0]) / (g["top"][-1][0] - g["top"][0][0])
        s2 = S[j] ** 2
        if k == Kt + 1:
            b = -g.get("bow1", 0.14) if m == 0 else g.get("rbow1", 0.12) if m == last else 0.0
            return gx + b * (1 - s2), S[j] * gy, gz + g.get("hcrown", 0.03) * (1 - s2)
        rx = gx + g.get("head_f", 0.07) * (1 - u) - g.get("head_r", 0.07) * u
        ry, rz = gy - g.get("rail_dy", 0.07), gz + g.get("rail_dz", 0.045)
        b = -g.get("bow2", 0.12) if m == 0 else g.get("rbow2", 0.10) if m == last else 0.0
        crown = g.get("crown", 0.035)
        crown = Cv(crown)(rx) if not isinstance(crown, (int, float)) else crown
        return rx + b * (1 - s2), S[j] * ry, rz + crown * (1 - S[j] ** self.q)

    # ------------------------------------------------------------ 控制笼
    def cage(self):
        sp, I, J, Jg, Kt = self.sp, self.I, self.J, self.Jg, self.Kt
        self.rlab = {i: n for n, i in self.lab.items()}
        faces = {}                                              # (类别, a, b) -> 四个格点

        def in_arch(i, k):
            return any(a0 <= i < a1 and k < self.ka for _, _, a0, a1 in self.arches)
        for i in range(I):
            for k in range(Kt):
                if not in_arch(i, k):
                    faces[("side", i, k)] = [(i, J, k), (i + 1, J, k), (i + 1, J, k + 1), (i, J, k + 1)]
        for j in range(J):
            for k in range(Kt):
                faces[("front", j, k)] = [(0, j, k), (0, j + 1, k), (0, j + 1, k + 1), (0, j, k + 1)]
                faces[("rear", j, k)] = [(I, j, k), (I, j + 1, k), (I, j + 1, k + 1), (I, j, k + 1)]
        for i in range(I):
            for j in range(J):
                if not (self.g0 <= i < self.g1 and j < Jg):
                    faces[("cap", i, j)] = [(i, j, Kt), (i + 1, j, Kt), (i + 1, j + 1, Kt), (i, j + 1, Kt)]
        for i in range(self.g0, self.g1):
            for g in range(2):
                faces[("gs", i, g)] = [(i, Jg, Kt + g), (i + 1, Jg, Kt + g), (i + 1, Jg, Kt + g + 1), (i, Jg, Kt + g + 1)]
            for j in range(Jg):
                faces[("roof", i, j)] = [(i, j, Kt + 2), (i + 1, j, Kt + 2), (i + 1, j + 1, Kt + 2), (i, j + 1, Kt + 2)]
        for j in range(Jg):
            for g in range(2):
                faces[("gf", j, g)] = [(self.g0, j, Kt + g), (self.g0, j + 1, Kt + g), (self.g0, j + 1, Kt + g + 1), (self.g0, j, Kt + g + 1)]
                faces[("gr", j, g)] = [(self.g1, j, Kt + g), (self.g1, j + 1, Kt + g), (self.g1, j + 1, Kt + g + 1), (self.g1, j, Kt + g + 1)]
        # 标签
        tag = {k: "body" for k in faces}
        rules = [("gs", None, (0, 1), sp.get("side_glass", "glass")), ("gf", (0, Jg - 1), (0, 1), "glass"), ("gr", (0, Jg - 1), (0, 1), "glass")] + list(sp.get("rules", []))
        for kind, ra, rb, t in rules:
            ia = self.irange(ra) if kind in ("side", "cap", "gs", "roof") else (range(0, 99) if ra is None else range(ra[0], ra[1]))
            ib = range(0, 99) if rb is None else range(rb[0], rb[1])
            n = 0
            for a_ in ia:
                for b_ in ib:
                    if (kind, a_, b_) in tag:
                        tag[(kind, a_, b_)] = t
                        n += 1
            assert n, "%s: rule matches nothing: %s" % (self.name, (kind, ra, rb, t))
        # 折痕
        cr = {}

        def crease(a_, b_, w):
            for sg in (1, -1):
                ka_, kb_ = (a_[0], a_[1] * sg, a_[2]), (b_[0], b_[1] * sg, b_[2])
                cr[(ka_, kb_)] = max(cr.get((ka_, kb_), 0.0), w)
        for c in [("arch", 1.0)] + list(sp.get("creases", [])):
            kind, w = c[0], c[-1]
            if kind == "lvl":                                   # ("lvl", k, [站位范围,] 权重)：层线，绕全车或只在侧面一段
                k = c[1]
                rng = self.irange(c[2]) if len(c) > 3 else range(I)
                for i in rng:
                    crease((i, J, k), (i + 1, J, k), w)
                if len(c) == 3 or c[2] is None or (isinstance(c[2], str) and c[2].startswith(":")):
                    for j in range(J):
                        crease((0, j, k), (0, j + 1, k), w)
                if len(c) == 3 or c[2] is None or (isinstance(c[2], str) and c[2].endswith(":")):
                    for j in range(J):
                        crease((I, j, k), (I, j + 1, k), w)
            elif kind == "col":                                 # ("col", j, 站位范围, 权重)：顶面上沿车长的一条线
                for i in self.irange(c[2]):
                    if not (self.g0 <= i < self.g1 and c[1] < Jg):
                        crease((i, c[1], Kt), (i + 1, c[1], Kt), w)
            elif kind == "fcol":                                # ("fcol"/"rcol", j, (k0,k1), 权重)：端面上的竖线
                for k in range(c[2][0], c[2][1]):
                    crease((0, c[1], k), (0, c[1], k + 1), w)
            elif kind == "rcol":
                for k in range(c[2][0], c[2][1]):
                    crease((I, c[1], k), (I, c[1], k + 1), w)
            elif kind == "sta":                                 # ("sta", 站位, (k0,k1), 权重)：侧面上的竖线
                i = self.lab[c[1]]
                for k in range(c[2][0], c[2][1]):
                    crease((i, J, k), (i + 1 - 1, J, k + 1), w)
            elif kind == "row":                                 # ("row", 站位, 权重)：顶面上横贯的一条线
                i = self.lab[c[1]]
                for j in range(J):
                    crease((i, j, Kt), (i, j + 1, Kt), w)
            elif kind in ("gbase", "gtop", "redge"):            # 座舱底边一圈 / 玻璃上沿一圈 / 车顶边一圈
                k = Kt + ("gbase", "gtop", "redge").index(kind)
                for i in range(self.g0, self.g1):
                    crease((i, Jg, k), (i + 1, Jg, k), w)
                for j in range(Jg):
                    crease((self.g0, j, k), (self.g0, j + 1, k), w)
                    crease((self.g1, j, k), (self.g1, j + 1, k), w)
            elif kind == "gpost":                               # ("gpost", 站位, 权重)：座舱侧面的竖线(柱子边)；站位给 "f"/"r" 就是前后转角
                i = self.g0 if c[1] == "f" else self.g1 if c[1] == "r" else self.lab[c[1]]
                for k in (Kt, Kt + 1):
                    crease((i, Jg, k), (i, Jg, k + 1), w)
            elif kind == "arch":
                for name, xc, a0, a1 in self.arches:
                    ring = [(a0, J, k) for k in range(self.ka + 1)] + [(i, J, self.ka) for i in range(a0 + 1, a1 + 1)] + [(a1, J, k) for k in range(self.ka - 1, -1, -1)]
                    for p, q in zip(ring, ring[1:]):
                        crease(p, q, w)
            else:
                raise ValueError(kind)
        # 顶点和面(左右镜像，中线上的点共用)
        index, V, F, T = {}, [], [], []

        def vid(key):
            if key[1] == 0:
                key = (key[0], 0, key[2])
            if key not in index:
                index[key] = len(V)
                p = self.pos(key)
                V.append((p[0], 0.0, p[2]) if key[1] == 0 else p)
            return index[key]
        for fk, vs in faces.items():
            F.append([vid(v) for v in vs])
            T.append((tag[fk], fk[0]))
            F.append([vid((v[0], -v[1], v[2])) for v in vs][::-1])
            T.append((tag[fk], fk[0]))
        self.combos = sorted(set(T))
        mi = [self.combos.index(t) for t in T]
        creases = {}
        for (p, q), w in cr.items():
            if p in index and q in index:
                creases[(index[p], index[q])] = w
        return V, F, mi, creases

    # ------------------------------------------------------------ 细分后的加工
    def shell(self, a):
        sp = self.sp
        tags = dict(TAGS)
        tags.update(sp.get("tags", {}))
        V, F, mi, creases = self.cage()
        bm = subdivide(V, F, mi, creases, 2)
        mats = []

        def mat(name):
            name = {"Paint": self.paint}.get(name, name)
            if name not in mats:
                mats.append(name)
            return mats.index(name)
        ltag = bm.faces.layers.int.new("tag")
        lgreen = bm.faces.layers.int.new("green")
        names = sorted({t for t, _ in self.combos})
        for f in bm.faces:
            t, kind = self.combos[f.material_index]
            f[ltag] = names.index(t)
            f[lgreen] = int(kind in ("gs", "gf", "gr", "roof"))
            f.material_index = mat(tags[t]["mat"])
        # 灯罩(先取，后面内收会改拓扑)
        self.lenses, self.rounds = [], []
        for t in names:
            if "lamp" in tags[t]:
                self.lens(bm, [f for f in bm.faces if f[ltag] == names.index(t)], tags[t]["lamp"], tags[t].get("margin", 0.012))
        # 轮罩
        well = mat("PlasticBlack")
        bnd = [e for e in bm.edges if e.is_boundary]
        for k, (name, xc, a0, a1) in enumerate(self.arches):
            zb = self.lv[0]["z"](xc)
            for sg in (1, -1):
                es = []
                for e in bnd:
                    p, q = e.verts[0].co, e.verts[1].co
                    mid = (p + q) / 2
                    if mid.y * sg < 0.2 or max(math.hypot(p.x - xc, p.z - self.r), math.hypot(q.x - xc, q.z - self.r)) > (self.r + self.gap) * 1.10:
                        continue
                    if mid.z > zb + 0.03 or abs(p.z - q.z) > 0.45 * (p - q).length:
                        es.append(e)
                link = {}
                for e in es:
                    for v in e.verts:
                        link.setdefault(v, []).append(e)
                ends = sorted((v for v, l in link.items() if len(l) == 1), key=lambda v: v.co.x)
                assert len(ends) == 2, "%s arch %s: %d loose ends" % (self.name, name, len(ends))
                chain, e = [ends[0]], None
                while chain[-1] is not ends[1]:
                    e = next(x for x in link[chain[-1]] if x is not e)
                    chain.append(e.other_vert(chain[-1]))
                inner = [bm.verts.new((v.co.x, sg * self.yw[k], v.co.z)) for v in chain]
                new = [bm.faces.new([chain[n], chain[n + 1], inner[n + 1], inner[n]]) for n in range(len(chain) - 1)]
                new.append(bm.faces.new(inner))
                for f in new:
                    f.material_index = well
                    f[ltag] = -1
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.normal_update()
        far = max(bm.faces, key=lambda f: f.calc_center_median().z)
        if far.normal.z < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        # 钣金缝、玻璃黑边、格栅内凹
        seam = mat("Black")
        for t in names:
            d = tags[t]
            fs = [f for f in bm.faces if f[ltag] == names.index(t)]
            if not fs:
                continue
            if d.get("seam"):
                r = bmesh.ops.inset_region(bm, faces=fs, thickness=sp.get("seam", 0.0045), depth=0.0, use_boundary=False, use_even_offset=True)
                for f in r["faces"]:
                    f.material_index = seam
                    f[ltag] = -1
            elif d.get("frit"):
                r = bmesh.ops.inset_region(bm, faces=fs, thickness=d["frit"], depth=0.0, use_boundary=False, use_even_offset=True)
                fm = mat(d.get("fritmat", "Black"))
                for f in r["faces"]:
                    f.material_index = fm
                    f[ltag] = -1
            elif d.get("recess"):
                r = bmesh.ops.inset_region(bm, faces=fs, thickness=d["recess"][0], depth=-d["recess"][1], use_boundary=True, use_even_offset=True)
                fm = mat(d.get("frame", "Black"))
                for f in r["faces"]:
                    f.material_index = fm
                    f[ltag] = -1
        bm.normal_update()
        self.bvh = BVHTree.FromBMesh(bm)
        self.mats_shell = mats
        a.box_uv(bm, "x")
        merge_multi(a, bm, mats, smooth=sp.get("smooth", 36.0))
        # 座舱内皮(车顶、柱子里面那一层，细分低一级)
        bm1 = subdivide(V, F, mi, creases, 1)
        keep = [f for f in bm1.faces if self.combos[f.material_index][1] in ("gs", "gf", "gr", "roof") and tags[self.combos[f.material_index][0]]["mat"] != "VehicleGlass"]
        keep = set(keep)
        bmesh.ops.delete(bm1, geom=[f for f in bm1.faces if f not in keep], context="FACES")
        bm1.normal_update()
        for v in bm1.verts:
            v.co -= v.normal * 0.028
        bmesh.ops.reverse_faces(bm1, faces=bm1.faces)
        bm1.normal_update()
        a.box_uv(bm1, "x")
        a.merge(bm1, sp.get("liner", "TweedGrey"), 40.0)

    def lens(self, bm, faces, kind, margin):
        """把一组面复制出来，四周缩进 margin，沿法线抬 6 毫米，边上加一圈裙边接回车身。"""
        if not faces:
            return
        tmp = bmesh.new()
        vm = {}
        for f in faces:
            for v in f.verts:
                if v not in vm:
                    vm[v] = tmp.verts.new(v.co)
            tmp.faces.new([vm[v] for v in f.verts])
        tmp.normal_update()
        if margin > 0:
            r = bmesh.ops.inset_region(tmp, faces=tmp.faces[:], thickness=margin, depth=0.0, use_boundary=True, use_even_offset=True)
            bmesh.ops.delete(tmp, geom=r["faces"], context="FACES")
            tmp.normal_update()
        nrm = {v: v.normal.copy() for v in tmp.verts}
        edge = [e for e in tmp.edges if e.is_boundary]
        low = {}
        for e in edge:
            for v in e.verts:
                if v not in low:
                    low[v] = tmp.verts.new(v.co - nrm[v] * 0.002)
        for e in edge:
            p, q = e.verts
            f = e.link_faces[0]
            lp = [l.vert for l in f.loops]
            if lp[(lp.index(p) + 1) % len(lp)] is q:
                p, q = q, p
            tmp.faces.new([p, q, low[q], low[p]])
        for v in nrm:
            v.co += nrm[v] * 0.006
        tmp.normal_update()
        tmp.verts.index_update()
        self.lenses.append((kind, [tuple(v.co) for v in tmp.verts], [[v.index for v in f.verts] for f in tmp.faces]))
        tmp.free()

    def round_lamp(self, a, pos, axis, r, kind, ring="Chrome", back=0.06):
        """圆灯：车身上一个灯座(外圈 + 黑底)，灯罩(凸面)记下来放进灯罩网格。pos=灯面中心，axis=朝外。"""
        m = frame(pos, axis)
        a.lathe([(r * 0.7, -back), (r + 0.012, -back * 0.6), (r + 0.014, 0.0), (r + 0.006, 0.012), (r - 0.004, 0.012), (r - 0.006, 0.0), (0.0, 0.0)], ring, seg=18, matrix=m, smooth=50.0, rings=False)
        self.rounds.append((kind, tuple(pos), tuple(axis), r))

    # ------------------------------------------------------------ 取车身表面上的点(s 坐标)
    def hit(self, o, d):
        loc, nrm, _, _ = self.bvh.ray_cast(Vector(o), Vector(d))
        assert loc is not None, "%s: ray %s %s misses" % (self.name, o, d)
        return loc, nrm

    def side_y(self, s, z):
        return self.hit((s, 3.0, z), (0, -1, 0))[0].y

    def front_s(self, y, z):
        return self.hit((-1.0, y, z), (1, 0, 0))[0].x

    def rear_s(self, y, z):
        return self.hit((self.L + 1.0, y, z), (-1, 0, 0))[0].x

    def top_z(self, s, y):
        return self.hit((s, y, 3.0), (0, 0, -1))[0].z

    # ------------------------------------------------------------ 底板和内饰(粗)
    def interior(self, a):
        sp = self.sp
        it = sp["seats"]
        a.cut = 5.0                 # 内饰方块不为烘遮蔽加切分线(省面)
        gc = self.lv[0]["z"](self.L / 2)
        fa1, ra0 = (self.arch_pts["f"][-1][0] + 0.03, self.arch_pts["r"][0][0] - 0.03) if self.arches else (0.45, self.L - 0.45)
        yb = self.lv[0]["y"](self.L / 2) - 0.03
        z0, z1 = gc + 0.012, gc + 0.07
        dark = sp.get("trim", "PlasticDark")
        a.span(fa1, ra0, -yb, yb, z0, z1, "PlasticBlack", bevel=0.01, seg=1)                                      # 底板：中段整宽，前后段夹在轮罩之间
        if self.arches:
            a.span(0.30, fa1, -self.yw[0] + 0.01, self.yw[0] - 0.01, z0, z1, "PlasticBlack", bevel=0.01, seg=1)
            a.span(ra0, self.L - 0.30, -self.yw[1] + 0.01, self.yw[1] - 0.01, z0, z1, "PlasticBlack", bevel=0.01, seg=1)
        xg0, xg1 = self.X[self.g0], self.X[self.g1]
        belt = self.side(self.g0 + 2, self.Kt)
        yi = belt[1] - self.ledge(belt[0]) - 0.07                                                               # 内饰板内表面 y
        zb = belt[2]
        cab0, cab1 = it.get("cab0", xg0 + 0.02), it.get("cab1", xg1 - 0.25)
        for sg in (1, -1):                                                                                      # 门内饰板
            a.span(cab0, cab1, min(sg * yi, sg * (yi + 0.04)), max(sg * yi, sg * (yi + 0.04)), z1 - 0.01, zb - 0.02, dark, bevel=0.012, seg=1)
        a.span(cab0 - 0.30, cab0 + 0.34, -yi, yi, z1 - 0.01, zb - 0.03, dark, bevel=0.05, seg=2)                 # 仪表台(连前围)
        a.span(cab0 + 0.34, cab0 + 0.40, 0.14, 0.60, zb - 0.21, zb - 0.06, "Black", bevel=0.01, seg=1)            # 仪表罩
        xs = it["front"] - 0.40
        with a.at((xs, it["y"], it["z"] + 0.34), rot=(0, -24, 0)):                                              # 方向盘
            a.tube([(0, 0.175 * math.cos(TAU * k / 14), 0.175 * math.sin(TAU * k / 14)) for k in range(14)], 0.016, "LeatherBlack", seg=6, closed=True)
            a.box((0.0, 0, 0), (0.03, 0.30, 0.05), "LeatherBlack", bevel=0.01, seg=1)
            a.cyl((0.0, 0, 0), (-0.26, 0, 0), 0.03, "Black", seg=8)
        seat = it.get("mat", "LeatherBlack")
        self.seat_pos = []
        cw = it.get("width", 0.50)

        def chair(x, y, w, head, bh=0.62):
            a.box((x, y, it["z"] - 0.09), (0.50, w, 0.18), seat, bevel=0.045, seg=1)
            with a.at((x + 0.27, y, it["z"] + 0.02), rot=(0, 16, 0)):
                a.box((0, 0, bh / 2 - 0.01), (0.13, w, bh), seat, bevel=0.045, seg=1)
                for hy in head:
                    a.box((0.0, hy, bh + 0.08), (0.10, 0.24, 0.18), seat, bevel=0.04, seg=1)
            if it["z"] - 0.17 > z1 + 0.02:
                a.span(x - 0.22, x + 0.30, y - w / 2 + 0.03, y + w / 2 - 0.03, z1 - 0.01, it["z"] - 0.17, "Black", bevel=0.01, seg=1)
        chair(it["front"], it["y"], cw, (0,), it.get("front_back", 0.62))
        chair(it["front"], -it["y"], cw, (0,), it.get("front_back", 0.62))
        self.seat_pos += [("seat_driver", (it["front"], it["y"], it["z"])), ("seat_passenger_1", (it["front"], -it["y"], it["z"]))]
        a.span(it["front"] - 0.50, it["front"] + 0.30, -0.10, 0.10, z1 - 0.01, it["z"] + 0.04, dark, bevel=0.02, seg=1)    # 中控台
        if it.get("rear"):
            wb = 2 * yi - 0.10
            chair(it["rear"], 0.0, wb, (-wb * 0.30, wb * 0.30) if it.get("rear_head", True) else (), it.get("rear_back", 0.62))
            self.seat_pos += [("seat_passenger_2", (it["rear"], wb * 0.30, it["z"])), ("seat_passenger_3", (it["rear"], -wb * 0.30, it["z"]))]
            if it.get("n", 3) >= 3:
                self.seat_pos.append(("seat_passenger_4", (it["rear"], 0.0, it["z"])))
        back = it.get("back", (it.get("rear") or it["front"]) + 0.42)
        a.span(back, back + 0.06, -yi, yi, z1 - 0.01, zb - 0.02, dark, bevel=0.01, seg=1)                         # 后隔板
        if it.get("shelf", True):
            a.span(back + 0.06, cab1 + 0.20, -yi, yi, zb - 0.08, zb - 0.03, dark, bevel=0.01, seg=1)             # 后窗台板

    # ------------------------------------------------------------ 外饰小件
    def exterior(self, a):
        sp = self.sp
        paint = self.paint
        mr = sp.get("mirror", {})
        xm = self.X[self.g0] + mr.get("dx", 0.16)
        zm = self.side(self.g0 + 1, self.Kt)[2] + mr.get("dz", 0.07)
        for sg in (1, -1):                                                                                      # 后视镜
            with a.at(scale=(1, sg, 1)):
                ym = self.side_y(xm, zm - 0.05) + 0.02
                a.box((xm, ym + 0.02, zm - 0.03), (0.05, 0.10, 0.03), "Black", bevel=0.008, seg=1)
                a.box((xm - 0.01, ym + 0.12, zm), (0.085, 0.19, 0.115), mr.get("mat", paint), bevel=0.035, seg=2)
                a.box((xm + 0.036, ym + 0.12, zm), (0.012, 0.16, 0.085), "Mirror", bevel=0.004, seg=1)
        for s0, zh in sp.get("handles", []):                                                                    # 门把手
            for sg in (1, -1):
                with a.at(scale=(1, sg, 1)):
                    yh = self.side_y(s0, zh)
                    a.box((s0, yh + 0.004, zh), (0.17, 0.026, 0.028), sp.get("handle_mat", "Chrome"), bevel=0.009, seg=1)
        if "plate_f" in sp:                                                                                     # 车牌
            z = sp["plate_f"]
            x = min(self.front_s(0.0, z), self.front_s(0.2, z))
            a.box((x - 0.004, 0, z), (0.014, 0.44, 0.115), "PlasticWhite", bevel=0.003, seg=1)
        if "plate_r" in sp:
            z = sp["plate_r"]
            x = max(self.rear_s(0.0, z), self.rear_s(0.2, z))
            a.box((x + 0.004, 0, z), (0.014, 0.44, 0.115), "PlasticWhite", bevel=0.003, seg=1)
        for y, z, r in sp.get("exhaust", []):                                                                   # 排气管
            x = self.rear_s(y, z + r + 0.03) if sp.get("exhaust_in", True) else self.L
            m = frame((x - 0.12, y, z), (1, 0, 0))                                                              # 空心尾管：镀铬外壁 + 里面一块黑底
            a.lathe([(0.0, 0.0), (r, 0.0), (r, 0.135), (r * 0.80, 0.135), (r * 0.80, 0.075)], "Chrome", seg=12, matrix=m, rings=False)
            a.lathe([(r * 0.80, 0.075), (0.0, 0.075)], "Black", seg=12, matrix=m, rings=False)
        for face, hw, z0, z1, n, mat, deep in sp.get("vslats", []):                                             # 竖条格栅
            for k in range(n):
                y = -hw + 2 * hw * (k + 0.5) / n
                x = (self.front_s if face == "front" else self.rear_s)(abs(y), (z0 + z1) / 2)
                a.box((x + deep if face == "front" else x - deep, y, (z0 + z1) / 2), (0.014, 2 * hw / n * 0.36, z1 - z0), mat, bevel=0.0, seg=1)
        for face, hw, z0, z1, n, mat, deep in sp.get("slats", []):                                              # 格栅/进气口里的横条：(端面, 半宽, 下, 上, 条数, 材质, 比表面缩进多少)
            fn, sg = (self.front_s, 1) if face == "front" else (self.rear_s, -1)
            for k in range(n):
                z = z0 + (z1 - z0) * (k + 0.5) / n
                for m in range(6):                                                                              # 分 6 段跟着端面的弧度走
                    ya, yb = -hw + 2 * hw * m / 6, -hw + 2 * hw * (m + 1) / 6
                    xa, xb = fn(abs(ya), z) + sg * deep, fn(abs(yb), z) + sg * deep
                    ln = math.hypot(xb - xa, yb - ya)
                    a.box(((xa + xb) / 2, (ya + yb) / 2, z), (0.014, ln + 0.004, (z1 - z0) / n * 0.34), mat, bevel=0.0, seg=1, rot=(0, 0, math.degrees(math.atan2(-(xb - xa), yb - ya))))
        if sp.get("extra"):
            sp["extra"](self, a)

    def wheels(self, a):
        w = self.sp["wheel"]
        for k, (fb, x) in enumerate(zip("FB", self.sp["axles"])):
            for side, sgn in (("L", 1), ("R", -1)):
                name = "Phys_Wheel_%s%s" % (fb, side)
                c = (x, sgn * self.wy[k], self.r)
                a.joint(name, c)
                with a.bone(name):
                    wheel(a, c, (0, sgn, 0), self.r, self.tw, w["rim"], w.get("style", "multi10"), w.get("rim_mat", "Alu"), w.get("lugs", False))

    # ------------------------------------------------------------ 成品
    def build_body(self, a):
        with a.at((self.L / 2, 0, 0), scale=(-1, 1, 1)):
            count = [0]

            def stage(what):
                n = sum(len(f.verts) - 2 for f in a.bm.faces)
                print("  %-8s %6d tris" % (what, n - count[0]), flush=True)
                count[0] = n
            self.shell(a)
            stage("shell")
            self.interior(a)
            stage("interior")
            self.exterior(a)
            stage("exterior")
            self.wheels(a)
            stage("wheels")
            for name, pos in self.seat_pos:
                a.joint(name, pos)
        self.done = True
        co = np.array([v.co for v in a.bm.verts])
        info = dict(name=self.name, size=[round(float(v), 3) for v in co.max(0) - co.min(0)], wheel_r=self.r, wheelbase=round(self.sp["axles"][1] - self.sp["axles"][0], 3),
                    joints={n: [round(q[0], 3), round(q[1], 3), round(q[2], 3)] for n, p, q in a.joints}, paint=self.sp["paint"])
        print("AUTOINFO " + json.dumps(info), flush=True)

    def build_lamps(self, a):
        a.no_hit()
        if not self.done:
            tmp = flib.Asset("scratch")
            self.build_body(tmp)
            tmp.bm.free()
        with a.at((self.L / 2, 0, 0), scale=(-1, 1, 1)):
            for kind, V, F in self.lenses:
                bm = bmesh.new()
                vs = [bm.verts.new(p) for p in V]
                for f in F:
                    bm.faces.new([vs[i] for i in f])
                bm.normal_update()
                a.box_uv(bm, "x")
                a.merge(bm, kind, 50.0)
            for kind, pos, axis, r in self.rounds:
                a.lathe([(r - 0.006, 0.001), (r - 0.008, 0.008), (r * 0.6, 0.020), (0.0, 0.026)], kind, seg=18, matrix=frame(pos, axis), smooth=60.0, rings=False)


AUTOS = {}


def auto(sp):
    if sp["name"] not in AUTOS:
        AUTOS[sp["name"]] = Auto(sp)
    return AUTOS[sp["name"]]


def register(sp):
    def body(a):
        auto(sp).build_body(a)

    def lamps(a):
        auto(sp).build_lamps(a)
    body.__doc__ = sp.get("doc", sp["name"])
    lamps.__doc__ = sp["name"] + " 灯罩"
    prop("SKM_Car_" + sp["name"], "vehicle", keep_origin=True)(body)
    prop("SM_Car_%s_Lamps" % sp["name"], "vehicle_static", keep_origin=True, nanite=False)(lamps)


# ====================================================================== 各款车的参数
# 距离都从车头最前端往后量(s，米)，高度从地面量(z)，y 是半宽。
# levels: 自下而上的层线，每条 z=[(s, 高)]、y=[(s, 半宽)]、nose=(车头中线处的 s, 到转角的后掠量, 后掠曲线指数)、tail=(车尾中线处的 s, 后掠量, 指数)。
# cap: 顶面。zc=机盖/行李厢盖中线高度，ledge=肩台宽(肩线到座舱侧面底边的距离；车头车尾处就是机盖缝到翼子板边的距离)，bow=中线比边上前凸(负)/后凸(正)多少。
# green: 座舱。i0/i1=前后风挡底边所在站位，top=从 i0 到 i1 每个站位对应的玻璃上沿点 (s, 半宽, 高)。
EXEC = dict(
    name="Exec", doc="行政轿车(三厢)", L=4.95, paint="AutoPaintBlack", S=[0.0, 0.5, 0.9, 1.0], flare=0.010,
    wheel=dict(r=0.355, w=0.245, rim=0.272, style="multi10"), axles=(0.90, 3.84),
    stations=[(0.30, "n1"), (1.36, "cowl"), (1.50, "ap"), 2.08, (2.64, "bp0"), (2.74, "bp1"), 3.16, (4.48, "t0"), (4.74, "t1")],
    levels=[
        dict(z=[(0, 0.21), (0.45, 0.16), (4.45, 0.17), (4.95, 0.28)], y=[(0, 0.76), (0.6, 0.85), (2.5, 0.865), (4.4, 0.855), (4.95, 0.78)], nose=(0.10, 0.26, 2.0), tail=(4.88, 0.20, 2.0)),
        dict(z=[(0, 0.36), (0.5, 0.33), (2.4, 0.31), (4.4, 0.36), (4.95, 0.44)], y=[(0, 0.83), (0.6, 0.925), (2.5, 0.93), (4.4, 0.93), (4.95, 0.85)], nose=(0.0, 0.33, 2.0), tail=(4.95, 0.25, 2.0)),
        dict(z=[(0, 0.595), (1.0, 0.56), (3.0, 0.58), (4.95, 0.70)], y=[(0, 0.845), (0.6, 0.945), (2.5, 0.948), (4.5, 0.945), (4.95, 0.86)], nose=(0.0, 0.34, 2.0), tail=(4.95, 0.27, 2.0)),
        dict(z=[(0, 0.685), (0.9, 0.77), (2.5, 0.815), (4.0, 0.865), (4.95, 0.875)], y=[(0, 0.82), (0.6, 0.94), (2.5, 0.952), (4.5, 0.94), (4.95, 0.84)], nose=(0.03, 0.35, 2.0), tail=(4.93, 0.27, 2.0)),
        dict(z=[(0, 0.745), (0.5, 0.82), (1.4, 0.915), (2.5, 0.955), (4.0, 0.99), (4.7, 0.995), (4.95, 0.985)], y=[(0, 0.75), (0.6, 0.855), (1.5, 0.865), (2.5, 0.865), (4.2, 0.85), (4.95, 0.77)],
             nose=(0.10, 0.37, 2.0), tail=(4.90, 0.27, 2.0)),
    ],
    cap=dict(zc=[(0.10, 0.745), (0.5, 0.87), (1.15, 0.97), (4.3, 1.04), (4.78, 1.045), (4.90, 1.025)], ledge=[(0, 0.15), (1.0, 0.09), (1.36, 0.055), (2.5, 0.045), (4.0, 0.06), (4.95, 0.13)],
             lrise=[(0, 0.0), (1.36, 0.012), (4.0, 0.012), (4.95, 0.0)], bow=[(0.3, 0.0), (1.1, -0.14), (1.5, -0.20), (2.4, 0.0), (3.4, 0.0), (4.13, 0.18), (4.45, 0.08), (4.74, 0.0)]),
    green=dict(i0="cowl", i1="ra4", top=[(2.12, 0.70, 1.335), (2.21, 0.705, 1.355), (2.44, 0.715, 1.385), (2.66, 0.715, 1.40), (2.76, 0.715, 1.40), (3.02, 0.71, 1.39),
                                           (3.24, 0.70, 1.37), (3.32, 0.695, 1.36), (3.40, 0.69, 1.35), (3.47, 0.685, 1.337), (3.54, 0.68, 1.32)],
               crown=0.05, rail_dy=0.09, rail_dz=0.05, bow1=0.13, bow2=0.11, rbow1=0.12, rbow2=0.09),
    move={(0, 1, 1): (0, -0.07, 0), (0, 1, 3): (0, -0.03, 0), (0, 1, 2): (0, 0.02, 0)},
    side_glass="glass_s", slats=[("front", 0.30, 0.39, 0.67, 6, "Chrome", 0.012), ("front", 0.56, 0.235, 0.345, 2, "PlasticBlack", 0.02)],
    rules=[("gs", "cowl:ap", None, "body"), ("gs", "bp0:bp1", (0, 1), "pillar"), ("gs", "ra0:ra4", None, "body"),
           ("cap", ":cowl", (0, 3), "hood"), ("cap", "ra4:", (0, 3), "trunk"), ("rear", (0, 3), (2, 3), "trunk"),
           ("side", "cowl:bp0", (1, 4), "door1"), ("side", "bp0:ra0", (1, 4), "door2"),
           ("front", (0, 1), (1, 3), "grille"), ("front", (0, 2), (0, 1), "intake"),
           ("front", (1, 2), (2, 3), "black"), ("front", (2, 4), (2, 3), "head"), ("side", ":n1", (2, 3), "head"),
           ("rear", (0, 4), (3, 4), "tail"), ("side", "t1:", (3, 4), "tail"), ("rear", (0, 3), (0, 1), "clad")],
    creases=[("lvl", 4, 0.5), ("lvl", 1, 0.5), ("lvl", 3, 0.75), ("lvl", 2, ":n1", 0.7), ("gbase", 0.75), ("gtop", 0.5), ("col", 3, ":cowl", 0.3),
             ("col", 1, ":cowl", 0.25), ("fcol", 1, (1, 3), 0.8)],
    seats=dict(front=2.42, rear=3.16, z=0.50, y=0.38, rear_back=0.56),
    handles=[(2.46, 0.82), (3.36, 0.85)], plate_f=0.29, plate_r=0.62, exhaust=[(0.52, 0.27, 0.04), (-0.52, 0.27, 0.04)],
)

FASTBACK = dict(
    name="Fastback", doc="溜背轿跑", L=4.70, paint="AutoPaintSilver", S=[0.0, 0.5, 0.9, 1.0], flare=0.012,
    wheel=dict(r=0.34, w=0.245, rim=0.262, style="twin5"), axles=(0.86, 3.62),
    stations=[(0.28, "n1"), (1.32, "cowl"), (1.46, "ap"), 2.00, (2.52, "bp0"), (2.61, "bp1"), 3.02, (4.20, "t0"), (4.48, "t1")],
    levels=[
        dict(z=[(0, 0.20), (0.45, 0.15), (4.2, 0.16), (4.70, 0.28)], y=[(0, 0.76), (0.6, 0.85), (2.4, 0.865), (4.2, 0.86), (4.70, 0.78)], nose=(0.10, 0.28, 2.0), tail=(4.63, 0.20, 2.0)),
        dict(z=[(0, 0.34), (0.5, 0.31), (2.3, 0.29), (4.2, 0.35), (4.70, 0.44)], y=[(0, 0.83), (0.6, 0.925), (2.4, 0.93), (4.2, 0.935), (4.70, 0.85)], nose=(0.0, 0.36, 2.0), tail=(4.70, 0.25, 2.0)),
        dict(z=[(0, 0.565), (1.0, 0.54), (3.0, 0.57), (4.70, 0.71)], y=[(0, 0.85), (0.6, 0.945), (2.4, 0.948), (4.2, 0.955), (4.70, 0.865)], nose=(0.0, 0.37, 2.0), tail=(4.70, 0.27, 2.0)),
        dict(z=[(0, 0.65), (0.9, 0.74), (2.4, 0.79), (3.8, 0.86), (4.70, 0.895)], y=[(0, 0.83), (0.6, 0.94), (2.4, 0.95), (4.2, 0.955), (4.70, 0.85)], nose=(0.03, 0.38, 2.0), tail=(4.68, 0.27, 2.0)),
        dict(z=[(0, 0.71), (0.5, 0.79), (1.4, 0.895), (2.5, 0.94), (3.8, 0.99), (4.5, 1.005), (4.70, 1.0)], y=[(0, 0.76), (0.6, 0.86), (1.5, 0.865), (2.4, 0.865), (3.9, 0.875), (4.70, 0.78)],
             nose=(0.10, 0.40, 2.0), tail=(4.66, 0.27, 2.0)),
    ],
    cap=dict(zc=[(0.10, 0.71), (0.5, 0.84), (1.10, 0.945), (4.34, 1.035), (4.60, 1.065), (4.66, 1.045)], ledge=[(0, 0.15), (1.0, 0.09), (1.32, 0.055), (2.5, 0.05), (3.6, 0.09), (4.2, 0.11), (4.70, 0.13)],
             lrise=[(0, 0.0), (1.32, 0.012), (4.0, 0.012), (4.70, 0.0)], bow=[(0.3, 0.0), (1.05, -0.14), (1.46, -0.20), (2.3, 0.0), (3.6, 0.0), (4.20, 0.14), (4.48, 0.0)]),
    green=dict(i0="cowl", i1="t0", top=[(2.02, 0.69, 1.285), (2.11, 0.695, 1.305), (2.34, 0.70, 1.332), (2.54, 0.70, 1.34), (2.63, 0.70, 1.34), (2.92, 0.695, 1.325),
                                          (3.14, 0.685, 1.305), (3.24, 0.68, 1.29), (3.34, 0.675, 1.275), (3.44, 0.67, 1.255), (3.53, 0.665, 1.235), (3.62, 0.66, 1.21)],
               crown=0.045, rail_dy=0.09, rail_dz=0.045, bow1=0.13, bow2=0.11, rbow1=0.10, rbow2=0.08),
    move={(0, 2, 1): (0, -0.05, 0), (0, 2, 3): (0, -0.04, 0)},
    side_glass="glass_s", slats=[("front", 0.50, 0.36, 0.63, 5, "SteelDark", 0.012), ("front", 0.60, 0.215, 0.33, 2, "PlasticBlack", 0.02)],
    rules=[("gs", "cowl:ap", None, "body"), ("gs", "bp0:bp1", (0, 1), "pillar"), ("gs", "ra2:t0", None, "body"),
           ("cap", ":cowl", (0, 3), "hood"), ("cap", "t0:", (0, 3), "trunk"), ("rear", (0, 3), (2, 3), "trunk"),
           ("side", "cowl:bp0", (1, 4), "door1"), ("side", "bp0:ra0", (1, 4), "door2"),
           ("front", (0, 2), (1, 3), "grille"), ("front", (0, 3), (0, 1), "intake"),
           ("front", (2, 4), (2, 3), "head"), ("side", ":n1", (2, 3), "head"),
           ("rear", (0, 4), (3, 4), "tail"), ("side", "t1:", (3, 4), "tail"), ("rear", (0, 3), (0, 1), "clad")],
    tags={"grille": dict(mat="GrilleDark", recess=(0.012, 0.03), frame="Black")},
    creases=[("lvl", 4, 0.5), ("lvl", 1, 0.5), ("lvl", 3, 0.8), ("lvl", 2, ":n1", 0.7), ("gbase", 0.75), ("gtop", 0.5), ("col", 3, ":cowl", 0.35), ("col", 1, ":cowl", 0.3), ("fcol", 2, (1, 3), 0.8)],
    seats=dict(front=2.36, rear=3.06, z=0.46, y=0.38, cab1=3.75, rear_back=0.50, rear_head=False),
    handles=[(2.34, 0.81), (3.16, 0.845)], plate_f=0.27, plate_r=0.60, exhaust=[(0.56, 0.26, 0.036), (0.46, 0.26, 0.036), (-0.56, 0.26, 0.036), (-0.46, 0.26, 0.036)],
)


def offroad_extra(c, a):
    xr = c.rear_s(0.0, 1.06)                                                                                # 后门背备胎
    a.cyl((xr - 0.02, 0, 1.06), (xr + 0.07, 0, 1.06), 0.11, "PlasticBlack", seg=10)
    wheel(a, (xr + 0.07 + 0.132, 0, 1.06), (1, 0, 0), 0.40, 0.265, 0.27, "steel", "SteelDark", lugs=True)
    zt = c.top_z(3.0, 0.0)                                                                                  # 车顶行李架
    for sg in (1, -1):
        a.tube([(2.05, sg * 0.62, zt + 0.02), (2.05, sg * 0.62, zt + 0.085), (4.25, sg * 0.62, zt + 0.085), (4.25, sg * 0.62, zt + 0.02)], 0.016, "Black", seg=6, fillet=0.03)
        a.span(1.40, 2.96, min(sg * 0.90, sg * 1.03), max(sg * 0.90, sg * 1.03), 0.37, 0.41, "PlasticBlack", bevel=0.012, seg=1)     # 侧踏板
    for x in (2.25, 2.85, 3.45, 4.05):
        a.span(x - 0.02, x + 0.02, -0.62, 0.62, zt + 0.07, zt + 0.095, "Black", bevel=0.006, seg=1)
    a.span(-0.05, 0.09, -0.82, 0.82, 0.40, 0.53, "PlasticBlack", bevel=0.025, seg=1)                          # 前钢梁保险杠
    a.span(c.L - 0.09, c.L + 0.04, -0.82, 0.82, 0.40, 0.52, "PlasticBlack", bevel=0.025, seg=1)
    for sg in (1, -1):
        x = c.front_s(0.66, 0.875)
        c.round_lamp(a, (x - 0.004, sg * 0.66, 0.875), (-1, 0, 0), 0.098, "Head")
        c.round_lamp(a, (-0.064, sg * 0.56, 0.465), (-1, 0, 0), 0.042, "Head", ring="PlasticBlack", back=0.02)


OFFROAD = dict(
    name="Offroad", doc="越野车(方盒子)", L=4.60, paint="AutoPaintOlive", S=[0.0, 0.5, 0.92, 1.0], flare=0.05, arch_gap=0.06, smooth=32.0, liner="TweedCharcoal",
    wheel=dict(r=0.40, w=0.265, rim=0.27, style="steel", rim_mat="SteelDark", lugs=True), axles=(0.80, 3.55),
    stations=[(0.22, "n1"), (1.36, "cowl"), (1.48, "ap"), 1.95, (2.42, "bp0"), (2.52, "bp1"), (2.98, "rf"), (4.10, "cp"), (4.48, "t1")],
    levels=[
        dict(z=[(0, 0.36), (0.35, 0.27), (4.2, 0.27), (4.6, 0.37)], y=[(0, 0.86), (2.3, 0.88), (4.6, 0.86)], nose=(0.05, 0.07, 3.0), tail=(4.57, 0.06, 3.0)),
        dict(z=[(0, 0.54), (2.3, 0.50), (4.6, 0.54)], y=[(0, 0.905), (2.3, 0.92), (4.6, 0.905)], nose=(0.0, 0.08, 3.0), tail=(4.60, 0.07, 3.0)),
        dict(z=[(0, 0.76), (2.3, 0.74), (4.6, 0.76)], y=[(0, 0.912), (2.3, 0.928), (4.6, 0.912)], nose=(0.01, 0.08, 3.0), tail=(4.59, 0.07, 3.0)),
        dict(z=[(0, 0.90), (2.3, 0.89), (4.6, 0.90)], y=[(0, 0.915), (2.3, 0.93), (4.6, 0.915)], nose=(0.02, 0.08, 3.0), tail=(4.58, 0.07, 3.0)),
        dict(z=[(0, 1.00), (2.3, 0.995), (4.6, 1.00)], y=[(0, 0.915), (2.3, 0.93), (4.6, 0.915)], nose=(0.03, 0.08, 3.0), tail=(4.57, 0.07, 3.0)),
        dict(z=[(0, 1.10), (1.36, 1.125), (4.6, 1.125)], y=[(0, 0.90), (2.3, 0.915), (4.6, 0.90)], nose=(0.05, 0.08, 3.0), tail=(4.56, 0.07, 3.0)),
    ],
    cap=dict(zc=[(0.05, 1.115), (1.2, 1.145), (4.6, 1.14)], ledge=[(0, 0.10), (1.36, 0.07), (4.6, 0.06)], bow=[(0.2, 0.0), (1.2, -0.03), (1.5, -0.05), (2.0, 0.0), (4.0, 0.0), (4.48, 0.02)], q=2.0),
    green=dict(i0="cowl", i1="t1", top=[(1.60, 0.80, 1.70), (1.68, 0.80, 1.715), (2.00, 0.805, 1.73), (2.43, 0.805, 1.735), (2.53, 0.805, 1.735), (2.98, 0.805, 1.735), (3.23, 0.805, 1.735),
                                          (3.38, 0.805, 1.735), (3.55, 0.805, 1.735), (3.72, 0.805, 1.73), (3.87, 0.805, 1.73), (4.10, 0.80, 1.725), (4.40, 0.795, 1.71)],
               crown=0.02, rail_dy=0.05, rail_dz=0.05, head_f=0.05, head_r=0.02, bow1=0.03, bow2=0.03, rbow1=0.02, rbow2=0.02, hcrown=0.01),
    vslats=[("front", 0.40, 0.78, 0.985, 7, "Black", 0.014)],
    rules=[("gs", "cowl:ap", None, "body"), ("gs", "bp0:bp1", None, "body"), ("gs", "ra1:ra2", None, "body"), ("gs", "cp:t1", None, "body"),
           ("cap", ":cowl", (0, 3), "hood"), ("side", "cowl:bp0", (1, 5), "door1"), ("side", "bp0:rf", (1, 5), "door2"),
           ("front", None, (0, 1), "clad"), ("rear", None, (0, 1), "clad"), ("side", None, (0, 1), "clad"),
           ("side", "n1:fa0", (0, 3), "clad"), ("side", "fa0:fa4", (3, 4), "clad"), ("side", "fa4:cowl", (0, 3), "clad"),
           ("side", "rf:ra0", (0, 3), "clad"), ("side", "ra0:ra4", (3, 4), "clad"), ("side", "ra4:cp", (0, 3), "clad"),
           ("front", (0, 2), (2, 4), "grille"), ("rear", (3, 4), (2, 4), "tail"), ("rear", (0, 3), (1, 5), "door2")],
    tags={"grille": dict(mat="Black", recess=(0.016, 0.03), frame="Paint")},
    creases=[("lvl", 1, 0.7), ("lvl", 5, 0.85), ("lvl", 4, ":n1", 0.6), ("gbase", 0.9), ("gtop", 0.6), ("redge", 0.7), ("gpost", "f", 0.8), ("gpost", "r", 0.8),
             ("sta", "front", (0, 5), 0.8), ("sta", "rear", (0, 5), 0.8), ("col", 3, None, 0.6), ("row", "cowl", 0.5)],
    seats=dict(front=2.30, rear=3.15, z=0.72, y=0.40, mat="LeatherTan", cab1=4.20),
    handles=[(2.30, 1.02), (2.86, 1.02)], handle_mat="PlasticBlack", mirror=dict(mat="PlasticBlack", dz=0.10), plate_f=0.66, plate_r=0.66, extra=offroad_extra,
)

SUPER = dict(
    name="Super", doc="超跑(楔形中置)", L=4.60, paint="AutoPaintYellow", S=[0.0, 0.5, 0.86, 1.0], flare=0.0, arch_gap=0.035, smooth=30.0, seam=0.005, liner="TweedCharcoal",
    wheel=dict(r=0.35, w=0.30, rim=0.285, style="y5", rim_mat="SteelDark"), axles=(0.98, 3.66),
    stations=[(0.34, "n1"), (1.46, "cowl"), (1.60, "ap"), 2.00, (2.42, "bp0"), (2.52, "bp1"), (2.90, "sv"), (4.22, "t0"), (4.44, "t1")],
    levels=[
        dict(z=[(0, 0.10), (4.1, 0.11), (4.6, 0.24)], y=[(0, 0.88), (0.8, 0.95), (2.3, 0.93), (3.6, 0.97), (4.6, 0.90)], nose=(0.06, 0.30, 1.6), tail=(4.50, 0.10, 2.5)),
        dict(z=[(0, 0.165), (0.6, 0.22), (2.3, 0.24), (4.6, 0.36)], y=[(0, 0.90), (0.8, 0.975), (2.3, 0.95), (3.6, 0.995), (4.6, 0.93)], nose=(0.0, 0.36, 1.6), tail=(4.58, 0.12, 2.5)),
        dict(z=[(0, 0.235), (0.6, 0.36), (2.3, 0.40), (3.6, 0.46), (4.6, 0.52)], y=[(0, 0.90), (0.8, 0.985), (2.3, 0.955), (3.6, 1.0), (4.6, 0.94)], nose=(0.0, 0.38, 1.6), tail=(4.60, 0.12, 2.5)),
        dict(z=[(0, 0.295), (0.6, 0.50), (1.5, 0.56), (2.6, 0.62), (3.6, 0.70), (4.6, 0.72)], y=[(0, 0.88), (0.8, 0.98), (2.3, 0.95), (3.6, 0.995), (4.6, 0.935)], nose=(0.03, 0.40, 1.6), tail=(4.59, 0.12, 2.5)),
        dict(z=[(0, 0.355), (0.5, 0.60), (0.98, 0.775), (1.5, 0.79), (2.4, 0.81), (3.3, 0.86), (3.7, 0.885), (4.3, 0.865), (4.6, 0.84)], y=[(0, 0.80), (0.8, 0.93), (2.3, 0.875), (3.6, 0.955), (4.6, 0.89)],
             nose=(0.08, 0.42, 1.6), tail=(4.56, 0.12, 2.5)),
    ],
    cap=dict(zc=[(0.08, 0.355), (0.5, 0.52), (1.04, 0.68), (4.22, 0.875), (4.5, 0.895), (4.56, 0.86)], ledge=[(0, 0.16), (1.0, 0.14), (1.46, 0.14), (2.4, 0.145), (3.4, 0.24), (4.2, 0.23), (4.6, 0.20)],
             lrise=[(0, 0.0), (1.46, -0.015), (3.6, -0.03), (4.6, -0.01)], bow=[(0.3, 0.0), (1.0, -0.30), (1.46, -0.42), (2.2, 0.0), (3.6, 0.0), (4.22, 0.10), (4.44, 0.0)], q=1.6),
    green=dict(i0="cowl", i1="t0", top=[(2.02, 0.60, 1.045), (2.10, 0.605, 1.06), (2.26, 0.61, 1.075), (2.50, 0.61, 1.08), (2.58, 0.61, 1.078), (2.78, 0.60, 1.06),
                                          (2.96, 0.59, 1.04), (3.04, 0.585, 1.03), (3.12, 0.58, 1.02), (3.20, 0.575, 1.01), (3.27, 0.57, 1.0), (3.34, 0.565, 0.99)],
               crown=0.02, rail_dy=0.06, rail_dz=0.03, head_f=0.05, head_r=0.05, bow1=0.20, bow2=0.16, rbow1=0.06, rbow2=0.05, hcrown=0.02),
    rules=[("gs", "cowl:ap", None, "body"), ("gs", "bp0:bp1", (0, 1), "pillar"), ("gs", "sv:t0", None, "body"), ("gr", (0, 2), (0, 1), "black"),
           ("cap", ":cowl", (0, 3), "hood"), ("side", "cowl:bp1", (1, 4), "door1"), ("side", "bp1:sv", (1, 3), "vent"),
           ("side", None, (0, 1), "clad"), ("front", (0, 3), (0, 2), "intake"), ("front", (3, 4), (2, 3), "head"), ("side", ":n1", (2, 3), "head"),
           ("rear", (0, 4), (1, 3), "intake"), ("rear", (1, 4), (3, 4), "tail"), ("rear", None, (0, 1), "clad")],
    tags={"intake": dict(mat="GrilleDark", recess=(0.012, 0.05), frame="Black")},
    creases=[("lvl", 1, 0.8), ("lvl", 2, 0.5), ("lvl", 3, 0.8), ("lvl", 4, 0.85), ("gbase", 0.9), ("gtop", 0.7), ("redge", 0.7), ("col", 3, None, 0.8), ("col", 1, ":cowl", 0.7),
             ("fcol", 2, (0, 4), 0.7), ("rcol", 3, (0, 4), 0.7), ("sta", "bp1", (0, 4), 0.6)],
    seats=dict(front=2.46, z=0.37, y=0.37, mat="LeatherBlack", back=2.86, shelf=False, cab1=2.92, width=0.46, front_back=0.48),
    mirror=dict(dx=0.30, dz=0.05), plate_r=0.62, exhaust=[(0.10, 0.50, 0.045), (0.22, 0.50, 0.045), (-0.10, 0.50, 0.045), (-0.22, 0.50, 0.045)],
)


def mudguard(a, xc, zc, R, y_in, y_out, mat, th0=205.0, th1=-28.0, n=6, fx=1.0, thick=0.095):
    """独立的翼子板(挡泥板)：绕轮心的一条弯"香蕉"，断面是闭合的一圈，两头收成一点。"""
    P = []
    for k in range(n):
        t = k / (n - 1)
        th = math.radians(th0 + (th1 - th0) * t)
        h = thick * (0.45 + 0.55 * math.sin(math.pi * min(1.0, max(0.0, t)) ** 0.8))
        prof = [(y_in, R + h * 0.85), (y_in + (y_out - y_in) * 0.40, R + h), (y_out - 0.035, R + h * 0.72), (y_out, R + 0.006), (y_out - 0.03, R - 0.012), (y_in, R - 0.004)]
        P.append([(xc + rho * math.cos(th) * fx, y, zc + rho * math.sin(th)) for y, rho in prof])
    for row in (P[0], P[-1]):                                   # 两头收拢
        c = np.mean(row, 0)
        cap = [tuple(c + (np.array(p) - c) * 0.35) for p in row]
        if row is P[0]:
            P.insert(0, cap)
        else:
            P.append(cap)
    grid_surface(a, P, mat, levels=2, closed_v=True, creases=[("v", 3, 0.5)])
    for row in (P[0], P[-1]):                                   # 端面补上
        bm = bmesh.new()
        bm.faces.new([bm.verts.new(p) for p in row])
        bm.normal_update()
        a.box_uv(bm, "x")
        a.merge(bm, "PlasticBlack", 40.0)


def bug_extra(c, a):
    paint, r = c.paint, c.r
    for k, xc in enumerate(c.sp["axles"]):
        for sg in (1, -1):
            with a.at(scale=(1, sg, 1)):
                if k == 0:
                    mudguard(a, xc, r, r + 0.055, 0.50, 0.775, paint, th0=196.0, th1=-6.0, fx=1.12)
                else:
                    mudguard(a, xc, r, r + 0.055, 0.52, 0.785, paint, th0=186.0, th1=-24.0, fx=1.10)
    for sg in (1, -1):
        a.span(1.02, 2.80, min(sg * 0.60, sg * 0.775), max(sg * 0.60, sg * 0.775), 0.255, 0.29, "Rubber", bevel=0.008, seg=1)      # 侧踏板
        c.round_lamp(a, (0.33, sg * 0.635, 0.665), (-1.0, 0.0, 0.22), 0.088, "Head")
        c.round_lamp(a, (3.555, sg * 0.66, 0.60), (1.0, 0.0, 0.30), 0.05, "Tail")
        a.cyl((0.05, sg * 0.30, 0.33), (0.05, sg * 0.30, 0.50), 0.022, "Chrome", seg=8)                       # 保险杠护角
        a.cyl((c.L - 0.03, sg * 0.30, 0.33), (c.L - 0.03, sg * 0.30, 0.50), 0.022, "Chrome", seg=8)
    a.tube([(0.36, -0.74, 0.40), (0.12, -0.50, 0.40), (0.02, 0.0, 0.40), (0.12, 0.50, 0.40), (0.36, 0.74, 0.40)], 0.030, "Chrome", seg=8, fillet=0.12)      # 镀铬保险杠
    a.tube([(c.L - 0.42, -0.76, 0.40), (c.L - 0.14, -0.50, 0.40), (c.L, 0.0, 0.40), (c.L - 0.14, 0.50, 0.40), (c.L - 0.42, 0.76, 0.40)], 0.030, "Chrome", seg=8, fillet=0.12)


BUG = dict(
    name="Bug", doc="甲壳虫", L=4.08, paint="AutoPaintCream", S=[0.0, 0.5, 0.9, 1.0], arches=False, wheel_y=0.66, smooth=45.0, liner="TweedCream",
    wheel=dict(r=0.31, w=0.165, rim=0.20, style="cap", rim_mat="AutoPaintCream"), axles=(0.72, 3.12),
    stations=[(0.25, "n1"), 0.50, 0.80, 1.05, (1.28, "cowl"), (1.38, "ap"), 1.80, (2.22, "bp0"), (2.30, "bp1"), 2.62, (2.86, "cp"), 3.08, (3.30, "g1"), 3.60, (3.85, "t1")],
    levels=[
        dict(z=[(0, 0.30), (0.5, 0.24), (3.5, 0.24), (4.08, 0.32)], y=[(0, 0.30), (0.5, 0.52), (1.2, 0.60), (2.9, 0.62), (3.6, 0.54), (4.08, 0.32)], nose=(0.14, 0.10, 2.0), tail=(3.98, 0.10, 2.0)),
        dict(z=[(0, 0.36), (0.5, 0.36), (1.2, 0.40), (2.9, 0.40), (3.6, 0.38), (4.08, 0.38)], y=[(0, 0.34), (0.5, 0.58), (1.2, 0.66), (2.9, 0.68), (3.6, 0.60), (4.08, 0.36)], nose=(0.10, 0.12, 2.0), tail=(4.02, 0.12, 2.0)),
        dict(z=[(0, 0.42), (0.5, 0.50), (1.2, 0.60), (2.9, 0.60), (3.6, 0.52), (4.08, 0.44)], y=[(0, 0.34), (0.5, 0.60), (1.2, 0.69), (2.9, 0.71), (3.6, 0.62), (4.08, 0.36)], nose=(0.09, 0.13, 2.0), tail=(4.04, 0.13, 2.0)),
        dict(z=[(0, 0.48), (0.5, 0.62), (1.2, 0.78), (2.9, 0.78), (3.6, 0.64), (4.08, 0.50)], y=[(0, 0.32), (0.5, 0.58), (1.2, 0.685), (2.9, 0.70), (3.6, 0.60), (4.08, 0.34)], nose=(0.10, 0.13, 2.0), tail=(4.03, 0.13, 2.0)),
        dict(z=[(0, 0.52), (0.5, 0.72), (1.0, 0.87), (1.3, 0.93), (2.9, 0.93), (3.3, 0.84), (3.7, 0.66), (4.08, 0.54)], y=[(0, 0.26), (0.5, 0.52), (1.2, 0.65), (2.9, 0.665), (3.6, 0.54), (4.08, 0.28)],
             nose=(0.14, 0.12, 2.0), tail=(3.99, 0.12, 2.0)),
    ],
    cap=dict(zc=[(0.14, 0.56), (0.5, 0.80), (0.9, 0.93), (1.15, 0.985), (3.0, 1.0), (3.3, 0.93), (3.7, 0.74), (3.99, 0.58)], ledge=[(0, 0.06), (1.2, 0.05), (2.9, 0.05), (4.08, 0.06)],
             bow=[(0.3, 0.0), (1.0, -0.08), (1.3, -0.10), (1.8, 0.0), (2.6, 0.0), (3.3, 0.14), (3.6, 0.05), (3.85, 0.0)]),
    green=dict(i0="cowl", i1="g1", top=[(1.50, 0.50, 1.30), (1.58, 0.51, 1.335), (1.86, 0.525, 1.40), (2.20, 0.525, 1.41), (2.28, 0.525, 1.405), (2.56, 0.51, 1.35), (2.74, 0.495, 1.28),
                                          (2.86, 0.48, 1.22), (2.96, 0.465, 1.16)],
               crown=0.07, rail_dy=0.10, rail_dz=0.04, head_f=0.06, head_r=0.06, bow1=0.06, bow2=0.05, rbow1=0.06, rbow2=0.05),
    side_glass="glass_s",
    rules=[("gs", "cowl:ap", None, "body"), ("gs", "bp0:bp1", None, "body"), ("gs", "cp:g1", None, "body"),
           ("cap", ":cowl", (0, 3), "hood"), ("cap", "g1:", (0, 3), "trunk"), ("side", "cowl:bp0", (1, 4), "door1")],
    creases=[("lvl", 4, 0.25), ("gbase", 0.6), ("gtop", 0.4)],
    seats=dict(front=1.95, rear=2.54, z=0.46, y=0.29, mat="LeatherTan", width=0.44, n=2, cab1=3.0, rear_head=False, rear_back=0.50, back=2.90, shelf=False),
    handles=[(2.10, 0.80)], mirror=dict(mat="Chrome", dx=0.14, dz=0.05), plate_f=0.47, plate_r=0.62, exhaust=[(0.16, 0.27, 0.022), (-0.16, 0.27, 0.022)], exhaust_in=False, extra=bug_extra,
)

SPECS = [SUPER, EXEC, FASTBACK, OFFROAD, BUG]
for _sp in SPECS:
    register(_sp)
