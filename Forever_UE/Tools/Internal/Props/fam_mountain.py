# Sample 的山区资产：山坡上的阔叶橡、松、低矮石南灌丛，以及风化岩石、露岩、倒木和树桩。
# 全部是程序生成的原创几何：树沿用 treelib 的分级枝干/叶片和风摆顶点数据；山石用确定性点云的凸包做出有平断面
# 的断块，再细分、沿法线做不同频率的剥蚀，叠贴地苔垫。原点在落地点，根/石脚略埋到 z=0 以下。
import math
import random

import bmesh
from mathutils import Vector

from props import prop
from treelib import ICO_V, ICO_F, KITE, LANCE, NEEDLE, TAU, fork_tree, leader_tree


def leafset(name):
    return ["Tree%sLeafDark" % name, "Tree%sLeaf" % name, "Tree%sLeafLight" % name, "Tree%sLeafCore" % name]


# ------------------------------------------------------------------ 树

def mountain_oak(big):
    return dict(
        bark="TreeBarkMountainOak", H=13.0 if big else 8.2, fork=3.5 if big else 2.2, r0=0.44 if big else 0.23,
        R=7.4 if big else 4.6, crown_z0=3.0 if big else 2.0,
        prof=lambda u: math.sqrt(max(0.0, 1.0 - ((u - 0.43) / 0.58) ** 2)),
        center=0.22, n1=6 if big else 5, a1=(30, 62) if big else (36, 56), L1=9.1 if big else 5.6,
        leader=7.2 if big else 4.7, up1=0.38, wobble1=0.25, r1=0.68 if big else 0.64,
        trunk_wobble=0.11, lean=0.025, flare=0.55,
        subs=[dict(dens=1.55 if big else 2.1, t0=0.22, ang=(0.52, 1.02), len=0.52, taper=0.4, up=0.2, wobble=0.26, flat=0.3, seg=5 if big else 4, r=0.55, leafy=0.62),
              dict(dens=2.0 if big else 2.5, t0=0.18, ang=(0.5, 1.0), len=0.5, taper=0.4, up=0.14, wobble=0.22, seg=3, r=0.5, leafy=0.32, lmin=0.25)],
        leaf=dict(mats=leafset("MountainOak")[:3], shape=KITE, size=(0.30, 0.25) if big else (0.24, 0.20),
                  spacing=0.042 if big else 0.034, per=2, ang=(0.65, 1.35), hang=0.35, fold=0.22, droop=0.28,
                  spread=0.35 if big else 0.24, bias=1.08), max_leaves=11500 if big else 7600,
        cores=[dict(depth=2, r=0.20 if big else 0.12, step=3.0, mat="TreeMountainOakLeafCore", lmin=0.3),
               dict(depth=1, r=0.20 if big else 0.12, step=3.2, t0=0.4, mat="TreeMountainOakLeafCore", lmin=0.55)],
    )


@prop("SM_Tree_MountainOak_L", "sample_tree", keep_origin=True)
def tree_mountain_oak_l(a):
    """高山阔叶橡大树：高约 13 米、冠幅约 15 米，宽伞形树冠，山脚和山坡的主景树。"""
    fork_tree(a, mountain_oak(True))


@prop("SM_Tree_MountainOak_M", "sample_tree", keep_origin=True)
def tree_mountain_oak_m(a):
    """高山阔叶橡中树：高约 8 米、冠幅约 9 米，补林缘和树群的中间层。"""
    fork_tree(a, mountain_oak(False))


def mountain_pine(big):
    return dict(
        bark="TreeBarkMountainPine", H=11.2 if big else 4.5, clear=3.1 if big else 0.55, r0=0.23 if big else 0.06,
        R=3.35 if big else 1.55, crown_z0=2.9 if big else 0.42,
        prof=(lambda u: (1 - u ** 2.35) ** 0.55 * (0.62 + 0.38 * (1 - u))) if big else (lambda u: (1 - u) ** 0.82 * 0.94 + 0.06),
        trunk_wobble=0.115 if big else 0.03, lean=0.035, n1=29 if big else 24, whorl=0,
        a1=(80, 56) if big else (76, 45), up1=0.20, droop1=0.14 if big else 0.02, reach=1.0,
        r1=0.42, n1seg=6 if big else 4, top_gap=0.18, flare=0.34,
        subs=[dict(dens=1.8 if big else 2.8, t0=0.24, ang=(0.58, 1.05), len=0.45, taper=0.45, up=0.11, flat=0.8, seg=3, r=0.5, leafy=0.4)],
        leaf=dict(mats=leafset("MountainPine")[:3], shape=NEEDLE, size=(0.25, 0.062) if big else (0.19, 0.052),
                  spacing=0.047 if big else 0.043, per=5, ang=(0.3, 0.9), hang=-0.16, fold=0.0, droop=0.0,
                  spread=0.17 if big else 0.105, bias=0.6), max_leaves=16800 if big else 7900,
        cores=[dict(depth=1, r=0.13 if big else 0.075, step=3.0, squash=(1.0, 1.0, 0.5), mat="TreeMountainPineLeafCore", lmin=0.2),
               dict(depth=0, r=0.13 if big else 0.075, step=3.2, t0=0.3, squash=(1.0, 1.0, 0.5), mat="TreeMountainPineLeafCore", lmin=0.4)],
    )


@prop("SM_Tree_MountainPine_L", "sample_tree", keep_origin=True)
def tree_mountain_pine_l(a):
    """山区松树大树：高约 11 米、冠幅约 6.5 米，枝层不规则，长在岩坡和山脊上。"""
    leader_tree(a, mountain_pine(True))


@prop("SM_Tree_MountainPine_S", "sample_tree", keep_origin=True)
def tree_mountain_pine_s(a):
    """山区松树小树：高约 4.5 米、冠幅约 3.2 米，补林下和石缝。"""
    leader_tree(a, mountain_pine(False))


MOUNTAIN_HEATH = dict(
    bark="TreeBarkMountainHeath", H=1.9, fork=0.18, r0=0.065, R=1.35, crown_z0=0.18, center=0.3,
    prof=lambda u: math.sqrt(max(0.0, 1.0 - ((u - 0.48) / 0.58) ** 2)),
    n1=6, a1=(42, 70), L1=1.75, leader=1.35, up1=0.5, wobble1=0.28, r1=0.55, flare=0.25,
    subs=[dict(dens=3.1, t0=0.15, ang=(0.5, 1.05), len=0.52, taper=0.42, up=0.25, wobble=0.25, seg=3, r=0.5, leafy=0.66)],
    leaf=dict(mats=leafset("MountainHeath")[:3], shape=LANCE, size=(0.15, 0.075), spacing=0.035, per=2,
              ang=(0.7, 1.4), hang=0.35, fold=0.2, droop=0.25, spread=0.22, bias=1.0), max_leaves=3200,
    cores=[dict(depth=1, r=0.14, step=2.0, mat="TreeMountainHeathLeafCore", lmin=0.3),
           dict(depth=0, r=0.12, step=2.2, t0=0.35, mat="TreeMountainHeathLeafCore", lmin=0.5)],
)


@prop("SM_Shrub_MountainHeath", "sample_tree", keep_origin=True)
def shrub_mountain_heath(a):
    """山区低矮石南状灌丛：高约 1.8 米、丛幅约 2.6 米，多主枝，覆盖林缘和石缝。"""
    fork_tree(a, MOUNTAIN_HEATH)


# ------------------------------------------------------------------ 岩石：细分二十面体 + 确定性变形

def subdivide(V, F, levels):
    """细分球面三角网，保留每级的中点为独立顶点。"""
    V = [tuple(v) for v in V]
    F = [tuple(f) for f in F]
    for _ in range(levels):
        mid = {}
        new_faces = []
        for a, b, c in F:
            ids = []
            for p, q in ((a, b), (b, c), (c, a)):
                k = (min(p, q), max(p, q))
                if k not in mid:
                    v = Vector(V[p]) + Vector(V[q])
                    v.normalize()
                    mid[k] = len(V)
                    V.append(tuple(v))
                ids.append(mid[k])
            new_faces += [(a, ids[0], ids[2]), (b, ids[1], ids[0]), (c, ids[2], ids[1]), (ids[0], ids[1], ids[2])]
        F = new_faces
    return V, F


def hull_rock(a, seed, center, rx, ry, zlo, zhi, n=52, jag=0.20, yaw=0.0, mat="RockMountainGrey", smooth=24.0, uvscale=0.36,
              rough=0.075, detail=2, boxy=0.0):
    """用确定性点云的凸包生成一块有断口、有棱面的岩石；平面之间不焊圆，保留石头该有的劈裂感。"""
    rng = random.Random(seed)
    cx, cy = center
    zc = (zlo + zhi) * 0.5
    hz = (zhi - zlo) * 0.5
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    bm = bmesh.new()
    for i in range(n):
        # 黄金角铺方位，竖向分层；少量径向扰动让轮廓不对称，但顶点都落在凸包上。
        zt = -1.0 + 2.0 * (i + rng.uniform(0.12, 0.88)) / n
        theta = i * 2.399963229728653 + rng.uniform(-0.42, 0.42)
        radial = math.sqrt(max(0.0, 1.0 - zt * zt))
        rr = 1.0 + jag * (rng.uniform(-1.0, 1.0) + 0.35 * math.sin(3.0 * theta + seed))
        nx, ny, nz = radial * math.cos(theta), radial * math.sin(theta), zt
        if boxy:
            # 把部分球面方向推上方体轮廓：山石有平的大断面，不是鹅卵石。
            k = max(abs(nx), abs(ny), abs(nz), 1e-6)
            nx = nx * (1.0 - boxy) + (nx / k) * boxy
            ny = ny * (1.0 - boxy) + (ny / k) * boxy
            nz = nz * (1.0 - boxy) + (nz / k) * boxy
        x = nx * rx * rr
        y = ny * ry * rr
        z = nz * hz + 0.10 * hz * math.sin(2.0 * theta + seed * 0.37)
        # 顶部和底部各压扁一点，整块像山石一样坐稳。
        if abs(zt) < 1e-6: z += rng.uniform(-0.025, 0.025) * hz
        xr, yr = x * c - y * s, x * s + y * c
        bm.verts.new((cx + xr, cy + yr, zc + z))
    res = bmesh.ops.convex_hull(bm, input=list(bm.verts))
    dead = list({v for v in res.get("geom_interior", []) + res.get("geom_unused", []) if isinstance(v, bmesh.types.BMVert)})
    if dead: bmesh.ops.delete(bm, geom=dead, context="VERTS")
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    # 凸包只给大形；破开太平整的断面：细分一次，沿法线叠三层不同频率的确定性起伏，得到粗糙的岩面。
    if detail:
        bmesh.ops.subdivide_edges(bm, edges=list(bm.edges), cuts=detail, use_grid_fill=True)
        bm.normal_update()
        p1, p2, p3 = rng.uniform(0, TAU), rng.uniform(0, TAU), rng.uniform(0, TAU)
        for v in bm.verts:
            q = v.co
            n = (math.sin(q.x * 5.1 + p1) * math.cos(q.y * 4.7 + p2) * 0.55
                 + math.sin(q.z * 8.3 + p3) * math.sin(q.x * 3.7 + p2) * 0.30
                 + math.sin((q.x + q.y + q.z) * 11.0 + p1) * 0.15)
            v.co += v.normal * (rough * n)
        bm.normal_update()
    a.box_uv(bm, "z", uvscale)
    a.merge(bm, mat, smooth)


def emit_mesh(a, V, F, mat, smooth=32.0, uvscale=0.36):
    bm = bmesh.new()
    vs = [bm.verts.new(v) for v in V]
    for ia, ib, ic in F:
        try:
            bm.faces.new((vs[ia], vs[ib], vs[ic]))
        except ValueError:
            pass
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.box_uv(bm, "z", uvscale)
    a.merge(bm, mat, smooth)


def moss_cushion(a, center, rx, ry, rz, seed, mat="RockMountainMoss"):
    rng = random.Random(seed)
    V, F = subdivide(ICO_V, ICO_F, 2)
    phases = [rng.uniform(0, TAU) for _ in range(6)]
    out = []
    for vx, vy, vz in V:
        theta = math.atan2(vy, vx)
        r = 1.0 + 0.15 * math.sin(3 * theta + phases[0]) + 0.09 * math.sin(5 * theta + phases[1])
        # 顶部半球的浅圆垫：底边落进岩石，不悬空。
        zz = max(-0.55, vz)
        out.append((center[0] + vx * rx * r, center[1] + vy * ry * r, center[2] + zz * rz * r))
    emit_mesh(a, out, F, mat, smooth=180.0, uvscale=0.7)


def boulder_asset(a, seed, rx, ry, top, bury, mat, moss, shoulder=None):
    hull_rock(a, seed, (0.0, 0.0), rx, ry, -bury, top, n=110, jag=0.16, yaw=(seed % 23) - 11, mat=mat, rough=0.105, boxy=0.78)
    if shoulder:
        sx, sy, srx, sry, stop = shoulder
        hull_rock(a, seed + 17, (sx, sy), srx, sry, -bury * 0.45, stop, n=68, jag=0.17, yaw=31, mat=mat, rough=0.075, boxy=0.72)
    for k, (cx, cy, sx, sy, sz) in enumerate(moss):
        moss_cushion(a, (cx, cy, top * (0.86 - 0.08 * k)), sx, sy, sz, seed * 13 + k)
    a.hit(-rx * 0.64, rx * 0.64, -ry * 0.64, ry * 0.64, 0.0, top * 0.78)


@prop("SM_Rock_MountainBoulder_A", "sample_static", keep_origin=True, nanite=True)
def rock_mountain_boulder_a(a):
    """山区主景巨石：约 3.2×2.6×2.75 米，不规则断块的凸包岩体加一块错落的肩石，顶部积苔，根部埋入地面。"""
    boulder_asset(a, 101, 1.6, 1.28, 2.72, 0.35, "RockMountainWarm",
                  [(-0.42, 0.11, 0.66, 0.40, 0.14), (0.35, -0.28, 0.36, 0.27, 0.11), (0.10, 0.40, 0.24, 0.19, 0.08)],
                  shoulder=(0.95, 0.22, 0.72, 0.56, 1.22))


@prop("SM_Rock_MountainBoulder_B", "sample_static", keep_origin=True, nanite=True)
def rock_mountain_boulder_b(a):
    """山区散石：约 2.0×1.6×1.4 米，偏长的劈裂岩块，顶面有一片苔。"""
    boulder_asset(a, 207, 1.05, 0.80, 1.38, 0.22, "RockMountainGrey",
                  [(0.10, -0.08, 0.42, 0.31, 0.10), (-0.35, 0.18, 0.24, 0.18, 0.07)])
    # 一道从岩体侧面错开的碎块，让轮廓不只是单个卵形。
    hull_rock(a, 233, (0.68, -0.18), 0.42, 0.34, -0.10, 0.70, n=56, jag=0.20, yaw=23, mat="RockMountainGrey", rough=0.055, boxy=0.72)


@prop("SM_Rock_MountainBoulder_C", "sample_static", keep_origin=True, nanite=True)
def rock_mountain_boulder_c(a):
    """山区小石块：约 0.7×0.55×0.45 米，多面劈裂碎石母型，由植被分格的矮物件通道撒。"""
    hull_rock(a, 319, (0.0, 0.0), 0.34, 0.28, -0.10, 0.46, n=56, jag=0.20, yaw=17, mat="RockMountainDark", rough=0.03, boxy=0.78)
    a.hit(-0.20, 0.20, -0.16, 0.16, 0.0, 0.34)


@prop("SM_Rock_MountainOutcrop_A", "sample_static", keep_origin=True, nanite=True)
def rock_mountain_outcrop_a(a):
    """山区露岩：约 5.5×2.8×2.3 米的层状岩台，三块错动叠压的棱面岩板，局部积苔。"""
    hull_rock(a, 431, (-0.15, 0.0), 2.72, 1.36, -0.42, 0.72, n=112, jag=0.15, yaw=-4, mat="RockMountainGrey", rough=0.10, boxy=0.88)
    hull_rock(a, 449, (-0.62, 0.15), 2.05, 1.08, 0.45, 1.12, n=90, jag=0.18, yaw=7, mat="RockMountainWarm", rough=0.085, boxy=0.82)
    hull_rock(a, 467, (0.73, -0.18), 1.38, 0.78, 0.78, 1.58, n=72, jag=0.20, yaw=-13, mat="RockMountainGrey", rough=0.07, boxy=0.78)
    for k, (cx, cy, sx, sy, sz) in enumerate([(-1.25, 0.12, 0.61, 0.34, 0.09), (0.88, -0.22, 0.42, 0.26, 0.08)]):
        moss_cushion(a, (cx, cy, 1.28 + 0.10 * k), sx, sy, sz, 600 + k)
    a.hit(-2.55, 2.35, -1.15, 1.15, 0.0, 1.48)


# ------------------------------------------------------------------ 倒木、树桩

@prop("SM_Deadwood_MountainLog_A", "sample_static", keep_origin=True, nanite=True)
def deadwood_mountain_log_a(a):
    """山区倒木：约 5×0.8×0.75 米，弯曲主干、撕裂端头和残枝，树皮上沿一条苔带。"""
    pts = [(-2.45, 0.02, 0.42), (-1.8, 0.13, 0.47), (-1.0, 0.06, 0.53), (-0.15, -0.11, 0.56),
           (0.72, -0.06, 0.49), (1.45, 0.09, 0.42), (2.12, 0.05, 0.39), (2.56, 0.0, 0.35)]
    a.tube(pts, 0.37, "DeadwoodMountainBark", seg=16, fillet=0.10, caps=True, smooth=55.0)
    # 劈裂的端头：浅色木芯比树皮略细，端面不齐。
    a.cyl((-2.44, 0.02, 0.42), (-2.62, -0.02, 0.40), 0.29, "DeadwoodMountainWood", r2=0.10, seg=13, bevel=0.01)
    a.cyl((2.55, 0.0, 0.35), (2.76, -0.05, 0.33), 0.22, "DeadwoodMountainWood", r2=0.035, seg=11, bevel=0.005)
    # 几根折断的残枝，尖端向上。
    a.cyl((0.72, 0.16, 0.68), (0.90, 0.48, 1.12), 0.12, "DeadwoodMountainBark", r2=0.03, seg=9, bevel=0.005)
    a.cyl((-0.88, -0.08, 0.82), (-1.06, -0.36, 1.18), 0.105, "DeadwoodMountainBark", r2=0.025, seg=9, bevel=0.005)
    a.cyl((1.48, 0.19, 0.74), (1.61, 0.32, 0.99), 0.085, "DeadwoodMountainBark", r2=0.02, seg=8, bevel=0.005)
    # 剥落的一块树皮和沿顶生长的苔垫。
    a.tube([(-1.1, -0.34, 0.36), (-0.2, -0.46, 0.32), (0.7, -0.39, 0.29)], 0.085, "DeadwoodMountainWood", seg=8, caps=True)
    moss_cushion(a, (-1.0, 0.16, 0.76), 0.54, 0.22, 0.11, 711)
    moss_cushion(a, (1.22, 0.10, 0.68), 0.34, 0.18, 0.09, 712)
    a.hit_capsule((-2.15, 0.02, 0.42), (2.15, 0.02, 0.42), 0.40)


@prop("SM_Deadwood_MountainStump_A", "sample_static", keep_origin=True, nanite=True)
def deadwood_mountain_stump_a(a):
    """山区劈裂树桩：约 1×0.9×0.8 米，外翻根盘、不规则断口和苔边。"""
    # 根盘略宽，向上收成截断的主干；断口分成三根参差的劈裂木刺。
    a.cyl((0.0, 0.0, -0.22), (0.02, 0.03, 0.44), 0.50, "DeadwoodMountainBark", r2=0.36, seg=14, bevel=0.02)
    a.cyl((0.02, 0.03, 0.43), (-0.02, 0.03, 0.66), 0.34, "DeadwoodMountainWood", r2=0.24, seg=13, bevel=0.005)
    a.cyl((-0.13, 0.10, 0.58), (-0.22, 0.14, 0.88), 0.12, "DeadwoodMountainWood", r2=0.025, seg=9, bevel=0.004)
    a.cyl((0.13, -0.04, 0.58), (0.24, -0.08, 0.80), 0.105, "DeadwoodMountainWood", r2=0.022, seg=9, bevel=0.004)
    a.cyl((0.01, -0.15, 0.56), (0.03, -0.28, 0.74), 0.09, "DeadwoodMountainWood", r2=0.018, seg=8, bevel=0.004)
    # 四条外露、渐细的根。
    for k, (dx, dy, ex, ey) in enumerate([(0.33, 0.05, 0.68, 0.12), (-0.28, 0.14, -0.62, 0.26),
                                          (0.08, 0.31, -0.04, 0.64), (-0.10, -0.33, -0.30, -0.66)]):
        a.cyl((dx, dy, 0.06), (ex, ey, -0.10), 0.12, "DeadwoodMountainBark", r2=0.028, seg=8, bevel=0.006)
    moss_cushion(a, (0.19, -0.13, 0.40), 0.21, 0.16, 0.08, 811)
    moss_cushion(a, (-0.24, 0.20, 0.24), 0.16, 0.12, 0.07, 812)
    a.hit(-0.34, 0.34, -0.32, 0.34, 0.0, 0.56)
