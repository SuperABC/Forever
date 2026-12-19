# 钟楼会堂(Sample mod 的成品建筑，一个静态网格)。尺寸是和游戏里的房间划分、寻路对着写死的，改之前先看任务说明。
# 坐标：米，+Z上，+X东，+Y北(导入UE后Y取反)。原点=占地矩形(24×15)正中的地面。
#   占地 x∈[-12,12] y∈[-7.5,7.5]，任何东西都不伸出去；台基顶面 z=0.30 是全楼室内地面。
#   外墙厚0.30(内皮 x=±11.7, y=±7.2)，檐口 z=6.3，屋脊(沿X) z=9.6；隔墙 x∈[5.85,6.15]，西边大厅、东边侧室。
#   钟楼平面 x∈[7,12] y∈[2.5,7.5]，塔身到 z=17，尖顶到 z=21。
# 墙的做法：砖面比占地边线内退3厘米，石材(转角、勒脚、窗套、檐口)正好在占地边线上——凸出来的线脚都靠砖面内退得到。
# 墙面是单面片(外皮砖、内皮抹灰各一张，洞口处挖空)，洞口里塞一圈通墙厚的石套/木套，所以没有两层叠着的面。
# 环境变量 LANDMARK_CUT=1：在 z=3.5 水平剖开(只给预览看室内用，不要拿它导出)。
import math
import os

import bmesh
import numpy as np
from mathutils import Matrix, Vector
from mathutils.geometry import delaunay_2d_cdt

from props import prop

HX, HY, T, FL = 12.0, 7.5, 0.30, 0.30
EAVE, RIDGE = 6.3, 9.6
SLOPE = (RIDGE - EAVE) / HY
PITCH = math.degrees(math.atan(SLOPE))
REC = 0.03                 # 砖面内退
CAPZ = 5.95                # 檐口石的底(砖面到这里)
RT = 0.12                  # 屋面板竖向厚度
PW0, PW1 = 5.85, 6.15      # 隔墙
TX0, TX1, TY0, TY1 = 7.0, 12.0, 2.5, 7.5
BAND_Z, TOWER_Z, SPIRE_Z = 16.5, 17.0, 21.0
CLOCK_Z, CLOCK_R = 14.2, 1.2
QH = (CAPZ - 0.9) / 11     # 转角石每皮的高度

BRICK, STONE, GRAN, PLASTER, ROOF = "Brick", "StoneWarm", "Granite", "LandmarkPlaster", "LandmarkRoofTile"
WOOD, PEW, GLASS, IRON = "OakDark", "Oak", "LandmarkGlass", "MetalBlack"
WOODP = [(-0.06, -0.20), (0, -0.20), (0, -0.11), (-0.06, -0.11)]      # 窗的木框截面(往洞里6厘米)


def roof_z(y):
    return RIDGE - SLOPE * abs(y)


def zd(y):
    """望板(屋面板下面那层木板)的底。"""
    return roof_z(y) - 0.17


class cut:
    """with cut(a, 步长): 临时改大面切分的间距(存遮蔽的顶点密度)。"""
    def __init__(self, a, v):
        self.a, self.v = a, v

    def __enter__(self):
        self.old, self.a.cut = self.a.cut, self.v

    def __exit__(self, *_):
        self.a.cut = self.old


def B(a, x0, x1, y0, y1, z0, z1, mat, bevel=0.0, **kw):
    a.span(x0, x1, y0, y1, z0, z1, mat, bevel=bevel, seg=1, **kw)


# ------------------------------------------------------------------ 墙面内的二维路径(u沿墙, z向上)，都是逆时针
def arc(uc, zc, r, a0, a1, n):
    return [(uc + r * math.cos(math.radians(a0 + (a1 - a0) * k / n)), zc + r * math.sin(math.radians(a0 + (a1 - a0) * k / n))) for k in range(n + 1)]


def rect_path(u0, u1, z0, z1):
    return [(u0, z0), (u1, z0), (u1, z1), (u0, z1)]


def arch_path(u0, u1, z0, zt, n=12):
    """半圆顶洞口：宽 u0..u1，底 z0，拱顶 zt。"""
    r = (u1 - u0) / 2
    return [(u1, z0), (u1, zt - r)] + arc((u0 + u1) / 2, zt - r, r, 0, 180, n)[1:-1] + [(u0, zt - r), (u0, z0)]


def half_disc(uc, z0, r, n=16):
    return [(uc + r, z0)] + arc(uc, z0, r, 0, 180, n)[1:-1] + [(uc - r, z0)]


def circle_path(uc, zc, r, n=32):
    return arc(uc, zc, r, 0, 360, n)[:-1]


def miters(path, closed):
    """每个顶点往洞外(行进方向右手边)偏1个单位时的位移(拐角斜接)。"""
    P = [Vector(p) for p in path]
    n = len(P)

    def sn(i):
        d = (P[(i + 1) % n] - P[i]).normalized()
        return Vector((d.y, -d.x))
    out = []
    for i in range(n):
        if closed or 0 < i < n - 1:
            n0, n1 = sn((i - 1) % n), sn(i)
            out.append((n0 + n1) / (1 + n0.dot(n1)))
        else:
            out.append(sn(0) if i == 0 else sn(n - 2))
    return P, out, sn


def offset_path(path, o, closed=True):
    P, M, _ = miters(path, closed)
    return [tuple(p + m * o) for p, m in zip(P, M)]


def inside(poly, p):
    x, y = p
    c = False
    n = len(poly)
    for i in range(n):
        (x0, y0), (x1, y1) = poly[i], poly[(i + 1) % n]
        if (y0 > y) != (y1 > y) and x < x0 + (y - y0) * (x1 - x0) / (y1 - y0):
            c = not c
    return c


# ------------------------------------------------------------------ 公用件
def sheet(a, y, outline, holes, mat, out=True, grid=None):
    """墙面单面片：在当前坐标系的 y 处，轮廓 outline 挖掉 holes，朝 +y(out) 或 -y。里面按 grid 撒点(存遮蔽)。"""
    grid = grid or a.cut
    pts, edges, loops = [], [], []
    for loop in [outline] + list(holes):
        dense = []
        n = len(loop)
        for i in range(n):
            p, q = Vector(loop[i]), Vector(loop[(i + 1) % n])
            if (q - p).length < 1e-6:
                continue
            k = max(1, int(math.ceil((q - p).length / grid - 1e-6)))
            dense += [p.lerp(q, j / k) for j in range(k)]
        base = len(pts)
        pts += dense
        edges += [(base + i, base + (i + 1) % len(dense)) for i in range(len(dense))]
        loops.append([tuple(p) for p in dense])
    us, zs = [p[0] for p in loops[0]], [p[1] for p in loops[0]]
    nu, nz = max(1, int(round((max(us) - min(us)) / grid))), max(1, int(round((max(zs) - min(zs)) / grid)))
    cand = [(min(us) + (i + 0.5) * (max(us) - min(us)) / nu, min(zs) + (j + 0.5) * (max(zs) - min(zs)) / nz) for i in range(nu) for j in range(nz)]
    cand = [p for p in cand if inside(loops[0], p) and not any(inside(h, p) for h in loops[1:])]
    if cand:
        A = np.array([tuple(pts[i]) for i, _ in edges])
        D = np.array([tuple(pts[j]) for _, j in edges]) - A
        G = np.array(cand)
        t = np.clip(((G[:, None, :] - A[None]) * D[None]).sum(2) / (D ** 2).sum(1)[None], 0, 1)
        dist = np.sqrt(((G[:, None, :] - (A[None] + t[..., None] * D[None])) ** 2).sum(2)).min(1)
        pts += [Vector(p) for p, d in zip(cand, dist) if d > grid * 0.35]
    res = delaunay_2d_cdt([Vector(p) for p in pts], edges, [], 0, 1e-6)
    V2, F = res[0], res[2]
    bm = bmesh.new()
    vs = {}
    for f in F:
        c = sum((V2[i] for i in f), Vector((0, 0))) / len(f)
        if not inside(loops[0], c) or any(inside(h, c) for h in loops[1:]):
            continue
        for i in f:
            if i not in vs:
                vs[i] = bm.verts.new((V2[i][0], y, V2[i][1]))
        bm.faces.new([vs[i] for i in f])
    bm.normal_update()
    bmesh.ops.reverse_faces(bm, faces=[f for f in bm.faces if f.normal.y * (1 if out else -1) < 0])
    bm.normal_update()
    a.box_uv(bm, "x")
    a.merge(bm, mat, 180.0)


def sweep(a, path, prof, mat, closed=True, smooth=30.0):
    """截面 prof=[(o, y)] 沿洞口路径扫一圈：o=离洞口边线的距离(正=往洞外的墙里，负=往洞里)，y=墙厚方向。不闭合时两头封口。"""
    P, M, sn = miters(path, closed)
    n = len(P)
    secs = []
    for i in range(n if closed else n - 1):
        j = (i + 1) % n
        secs.append((P[i], M[i]))
        k = int((P[j] - P[i]).length / a.cut)
        secs += [(P[i].lerp(P[j], t / (k + 1)), sn(i)) for t in range(1, k + 1)]
    if not closed:
        secs.append((P[-1], M[-1]))
    bm = bmesh.new()
    rings = [[bm.verts.new((p.x + m.x * o, y, p.y + m.y * o)) for o, y in prof] for p, m in secs]
    m = len(prof)
    for s in range(len(secs) if closed else len(secs) - 1):
        A, D = rings[s], rings[(s + 1) % len(secs)]
        for k in range(m):
            bm.faces.new([A[k], A[(k + 1) % m], D[(k + 1) % m], D[k]])
    if not closed:
        bm.faces.new(rings[0])
        bm.faces.new(list(reversed(rings[-1])))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    a.box_uv(bm, "x")
    a.merge(bm, mat, smooth)


def stone_prof(d, w=0.15):
    """石套截面：外圈一条和占地边线齐平，里圈退4厘米；通墙厚 d。"""
    return [(0, -d), (w, -d), (w, 0), (w * 0.45, 0), (w * 0.45, -0.04), (0, -0.04)]


def win_arch(a, u, z0=1.3, zt=4.8, w=1.4):
    """半圆顶高窗(石套+木框+竖梃横梃+玻璃)。返回墙上要挖的洞。"""
    r = w / 2
    zs = zt - r
    path = arch_path(u - r, u + r, z0, zt)
    sweep(a, path, stone_prof(T + 0.02), STONE)
    sweep(a, path, WOODP, WOOD)
    a.prism(arch_path(u - r + 0.03, u + r - 0.03, z0 + 0.03, zt - 0.03), 0.008, GLASS, plane="xz", offset=-0.155, bevel=0)
    a.box((u, -0.155, (z0 + zt) / 2), (0.045, 0.05, zt - z0 - 0.06), WOOD, bevel=0)
    for z in (zs, z0 + (zs - z0) * 0.5):
        a.box((u, -0.155, z), (w - 0.06, 0.07, 0.045), WOOD, bevel=0)
    return offset_path(path, 0.15)


def win_rect(a, u, z0, z1, w):
    path = rect_path(u - w / 2, u + w / 2, z0, z1)
    sweep(a, path, stone_prof(T + 0.02, 0.12), STONE)
    sweep(a, path, WOODP, WOOD)
    a.prism(rect_path(u - w / 2 + 0.03, u + w / 2 - 0.03, z0 + 0.03, z1 - 0.03), 0.008, GLASS, plane="xz", offset=-0.155, bevel=0)
    a.box((u, -0.155, (z0 + z1) / 2), (0.045, 0.05, z1 - z0 - 0.06), WOOD, bevel=0)
    return offset_path(path, 0.12)


def rose(a, u, zc, R=1.2):
    """圆形玫瑰窗：石套、石花格(外圈+内圈+8根辐条)、玻璃。"""
    path = circle_path(u, zc, R)
    sweep(a, path, stone_prof(T + 0.02, 0.16), STONE)
    sweep(a, path, [(-0.07, -0.20), (0, -0.20), (0, -0.10), (-0.07, -0.10)], STONE)
    sweep(a, circle_path(u, zc, 0.36, 16), [(-0.05, -0.20), (0.05, -0.20), (0.05, -0.10), (-0.05, -0.10)], STONE)
    for k in range(8):
        th = math.radians(22.5 + 45 * k)
        r0, r1 = 0.38, R - 0.03
        rm = (r0 + r1) / 2
        a.box((u - math.sin(th) * rm, -0.15, zc + math.cos(th) * rm), (0.07, 0.08, r1 - r0), STONE, rot=(0, -math.degrees(th), 0), bevel=0)
    a.prism(circle_path(u, zc, R - 0.03), 0.008, GLASS, plane="xz", offset=-0.15, bevel=0)
    return offset_path(path, 0.16)


def clock(a, u, zc=CLOCK_Z, R=CLOCK_R):
    """钟面：石圈里凹进去12厘米的表盘，刻度、指针、轴都是立在表盘上的实体(最前面离占地边线还差4.5厘米)。
    从外面看 +x 在左手边，所以顺时针转 θ 的方向是 (-sinθ, cosθ)。指针停在 10:10。"""
    path = circle_path(u, zc, R)
    sweep(a, path, [(0, -0.25), (0.16, -0.25), (0.16, 0), (0.07, 0), (0.07, -0.04), (0, -0.04)], STONE)
    sheet(a, -0.12, circle_path(u, zc, R + 0.01), [], "LacCream", grid=0.4)
    for k in range(12):
        th = math.radians(30 * k)
        ln, wd = (0.30, 0.10) if k % 3 == 0 else (0.20, 0.06)
        rm = R - 0.12 - ln / 2
        a.box((u - math.sin(th) * rm, -0.115, zc + math.cos(th) * rm), (wd, 0.03, ln), IRON, rot=(0, -30 * k, 0), bevel=0)
    for ang, L, wd, yc in ((305.0, 0.62, 0.11, -0.095), (60.0, 0.95, 0.08, -0.07)):
        poly = [(-wd / 2, -0.16), (wd / 2, -0.16), (wd * 0.35, L - 0.14), (0, L), (-wd * 0.35, L - 0.14)]
        a.prism(poly, 0.02, IRON, plane="xz", offset=yc, bevel=0, rot=(0, -ang, 0), loc=(u, 0, zc))
    a.cyl((u, -0.125, zc), (u, -0.045, zc), 0.07, "Brass", seg=12)
    return offset_path(path, 0.16)


def louver(a, u, z0=9.7, zt=11.5, w=0.9):
    """钟楼的百叶窗：石套、斜木百叶、后面一块深色底板(塔身里面是空的，不能看穿)。"""
    path = arch_path(u - w / 2, u + w / 2, z0, zt, n=8)
    sweep(a, path, [(0, -0.25), (0.14, -0.25), (0.14, 0), (0.06, 0), (0.06, -0.04), (0, -0.04)], STONE)
    sheet(a, -0.22, offset_path(path, 0.01), [], "Ebony", grid=0.5)
    z = z0 + 0.08
    while z <= zt - 0.12 + 1e-6:
        a.box((u, -0.13, z), (w + 0.04, 0.13, 0.02), WOOD, rot=(-35, 0, 0), bevel=0)
        z += 0.15
    return offset_path(path, 0.14)


def tower_face(a, u):
    """钟楼一个面上的东西(钟、百叶、腰线)，u=这个面的中线。返回砖面上要挖的洞。"""
    B(a, u - 2.2, u + 2.2, -0.05, 0, 12.3, 12.5, STONE, bevel=0.01)
    return [clock(a, u), louver(a, u)]


def base(a, u0, u1):
    """勒脚石(z 0.3~0.9，顶上一道斜面)。"""
    a.prism([(-0.05, FL), (0, FL), (0, 0.84), (-0.022, 0.9), (-0.05, 0.9)], u1 - u0, STONE, plane="yz", offset=(u0 + u1) / 2, bevel=0)


def cornice(a, u0, u1):
    """檐口石：外面两道线脚，里面探出8厘米当屋架的垫梁。"""
    a.prism([(0, EAVE), (0, 6.10), (-0.015, 6.085), (-0.015, CAPZ), (-T - 0.08, CAPZ), (-T - 0.08, EAVE)], u1 - u0, STONE, plane="yz", offset=(u0 + u1) / 2, bevel=0)


def quoins(a, u, d):
    """转角石：隔一皮伸出一块(紧挨转角柱)。"""
    for i in range(0, 11, 2):
        B(a, min(u, u + d * 0.35), max(u, u + d * 0.35), -0.05, 0, 0.9 + QH * i, 0.9 + QH * (i + 1), STONE, bevel=0.012)


def stack(a, x0, x1, y0, y1, z0, z1, h=QH):
    """一摞石块(每块棱边倒角，叠起来有缝)。"""
    n = max(1, int(round((z1 - z0) / h)))
    for i in range(n):
        B(a, x0, x1, y0, y1, z0 + (z1 - z0) * i / n, z0 + (z1 - z0) * (i + 1) / n, STONE, bevel=0.012)


def leaf(a):
    """一扇门扇：合页边在 x=0，宽沿+x，厚沿y。边梃、冒头比门芯板两面各凸1.3厘米，铁合页带再凸1.3厘米。"""
    W, Z0, Z1 = 1.49, FL + 0.03, 3.43
    B(a, 0.01, W - 0.01, -0.022, 0.022, Z0 + 0.01, Z1 - 0.01, WOOD)
    for x0, x1 in ((0, 0.17), (W - 0.17, W)):
        B(a, x0, x1, -0.035, 0.035, Z0, Z1, WOOD, bevel=0.004)
    for z0, z1 in ((Z0, Z0 + 0.26), (1.72, 1.90), (Z1 - 0.18, Z1)):
        B(a, 0.17, W - 0.17, -0.035, 0.035, z0, z1, WOOD, bevel=0.004)
    for z in (0.75, 1.95, 3.10):
        B(a, -0.015, 0.55, -0.048, 0.048, z - 0.035, z + 0.035, IRON, bevel=0.004)
    for s in (1, -1):
        a.cyl((W - 0.085, s * 0.035, 1.5), (W - 0.085, s * 0.058, 1.5), 0.035, "Brass", seg=12)
        a.tube([(W - 0.085 + 0.07 * math.cos(t * math.pi / 8), s * 0.066, 1.43 + 0.07 * math.sin(t * math.pi / 8)) for t in range(16)], 0.008, "Brass", seg=6, closed=True)


def pew(a, x0, y0, y1):
    """一条长椅：占 x0..x0+0.5(靠背在东侧，人朝西坐)，y0..y1。"""
    z = FL
    side = [(0.0, 0.0), (0.50, 0.0), (0.50, 0.92), (0.47, 0.98), (0.41, 0.98), (0.38, 0.92), (0.36, 0.62), (0.10, 0.58), (0.03, 0.52), (0.0, 0.44)]
    for yc in (y0 + 0.025, y1 - 0.025):
        a.prism([(x0 + px, z + pz) for px, pz in side], 0.05, PEW, plane="xz", offset=yc, bevel=0.006, seg=1)
    B(a, x0 + 0.02, x0 + 0.40, y0 + 0.04, y1 - 0.04, z + 0.40, z + 0.44, PEW, bevel=0.006)              # 座板
    B(a, x0 + 0.40, x0 + 0.44, y0 + 0.04, y1 - 0.04, z + 0.30, z + 0.90, PEW, bevel=0.004)              # 靠背板
    B(a, x0 + 0.385, x0 + 0.455, y0 + 0.04, y1 - 0.04, z + 0.90, z + 0.94, WOOD, bevel=0.006)           # 靠背压顶
    B(a, x0 + 0.03, x0 + 0.055, y0 + 0.04, y1 - 0.04, z + 0.30, z + 0.40, PEW, bevel=0.004)             # 座板下的挡板
    for k in (1, 2):
        ym = y0 + (y1 - y0) * k / 3
        B(a, x0 + 0.07, x0 + 0.40, ym - 0.02, ym + 0.02, z, z + 0.40, PEW, bevel=0.004)                 # 中间的撑板
    a.hit(x0, x0 + 0.5, y0, y1, z, z + 0.98)


def bookshelf(a, x0, x1):
    y0, y1, z0, z1 = -HY + T, -HY + T + 0.32, FL, 2.5
    wal = "Walnut"
    B(a, x0, x0 + 0.03, y0, y1, z0, z1 - 0.03, wal, bevel=0.003)
    B(a, x1 - 0.03, x1, y0, y1, z0, z1 - 0.03, wal, bevel=0.003)
    B(a, x0, x1, y0, y1 + 0.01, z1 - 0.03, z1, wal, bevel=0.003)
    B(a, x0 + 0.03, x1 - 0.03, y0, y0 + 0.012, z0 + 0.08, z1 - 0.03, "WalnutDark")
    B(a, x0 + 0.03, x1 - 0.03, y0, y1 - 0.012, z0, z0 + 0.08, wal)
    tops = [z0 + 0.08 + 0.40 * k for k in range(5)]
    for zt in tops[1:]:
        B(a, x0 + 0.03, x1 - 0.03, y0 + 0.012, y1 - 0.01, zt - 0.025, zt, wal, bevel=0.002)
    books = ["LeatherBrown", "LeatherRed", "LeatherGreen", "CottonNavy"]
    for lvl, zb in enumerate(tops):
        room = (tops[lvl + 1] - 0.025 if lvl + 1 < len(tops) else z1 - 0.03) - zb
        x = x0 + 0.04
        while x < x1 - 0.09:
            wd = a.rnd.uniform(0.028, 0.06)
            if a.rnd.random() < 0.08:
                x += a.rnd.uniform(0.05, 0.14)          # 空一段
                continue
            h = min(room - 0.02, a.rnd.uniform(0.20, 0.31))
            d = a.rnd.uniform(0.17, 0.24)
            B(a, x, x + wd, y0 + 0.012, y0 + 0.012 + d, zb, zb + h, a.rnd.choice(books))
            x += wd
    a.hit(x0, x1, y0, y1 + 0.01, z0, z1)


@prop("SM_Landmark_Hall", "sample_static", keep_origin=True, nanite=False)
def landmark_hall(a):
    """钟楼会堂：24×15 的砖石会堂(大厅+侧室)，东北角一座 21 米高的钟楼。"""
    a.cut = 0.8

    # ---------------------------------------------------------------- 台基、地面、门前台阶(嵌在台基凹口里)
    notch = [(-0.5, HY), (-0.5, 6.6), (-5.5, 6.6), (-5.5, HY)]
    with cut(a, 3.0):
        a.prism([(-HX, -HY), (HX, -HY), (HX, HY)] + notch + [(-HX, HY)], 0.25, GRAN, plane="xy", offset=0.125, bevel=0)
        for x0, x1, y0, y1 in ((-HX, -5.5, HY - T, HY), (-0.5, HX, HY - T, HY), (-HX, HX, -HY, -HY + T), (-HX, -HX + T, -HY + T, HY - T),
                               (HX - T, HX, -HY + T, HY - T), (PW0, PW1, -HY + T, HY - T)):
            B(a, x0, x1, y0, y1, 0.25, FL, GRAN)                                   # 墙脚下的一圈石面(门槛处露出来)
        B(a, -5.5, -0.5, 6.6, 7.05, 0, FL, GRAN)                                   # 上一级(和室内地面齐平)
        B(a, -5.5, -0.5, 7.05, HY, 0, 0.15, GRAN)                                  # 下一级
        for x0, x1 in ((-5.5, -4.5), (-1.5, -0.5)):
            B(a, x0, x1, 7.05, HY, 0.15, FL, GRAN)                                 # 门洞两侧墙垛下面补平
    a.prism([(-HX + T, -HY + T), (PW0, -HY + T), (PW0, HY - T), (-0.5, HY - T), (-0.5, 6.6), (-5.5, 6.6), (-5.5, HY - T), (-HX + T, HY - T)],
            0.05, "Plank", plane="xy", offset=0.275, bevel=0, grain="x")
    B(a, PW1, HX - T, -HY + T, HY - T, 0.25, FL, "Plank", grain="x")

    # ---------------------------------------------------------------- 北墙(正门、3个高窗、钟楼北面)
    with a.at((0, HY, 0)):
        wins = [win_arch(a, u) for u in (-9.5, -6.5, 2.3)]
        tw = tower_face(a, 9.5)
        door = [(-1.5, FL), (-1.5, 3.5)] + arc(-3.0, 3.5, 1.5, 0, 180, 16)[1:-1] + [(-4.5, 3.5), (-4.5, FL)]
        sweep(a, door, stone_prof(T + 0.02, 0.2), STONE, closed=False)
        dn = offset_path(door, 0.2, closed=False)[::-1]
        sheet(a, -REC, [(-HX + T, FL)] + dn + [(HX - T, FL), (HX - T, BAND_Z), (TX0, BAND_Z), (TX0, CAPZ), (-HX + T, CAPZ)], wins + tw, BRICK)
        sheet(a, -T, [(-HX + T, FL)] + dn + [(PW0, FL), (PW0, CAPZ), (-HX + T, CAPZ)], wins, PLASTER, out=False)
        sheet(a, -T, rect_path(PW1, HX - T, FL, 3.6), [], PLASTER, out=False)
        # 门上的半圆亮子：横档、木框、3根辐条、玻璃
        B(a, -4.52, -1.48, -0.21, -0.09, 3.44, 3.54, WOOD, bevel=0.004)
        sweep(a, half_disc(-3.0, 3.5, 1.5), WOODP, WOOD)
        sweep(a, half_disc(-3.0, 3.5, 0.24, 8), [(-0.05, -0.19), (0, -0.19), (0, -0.12), (-0.05, -0.12)], WOOD)
        a.prism(arc(-3.0, 3.5, 1.47, 1.2, 178.8, 16), 0.008, GLASS, plane="xz", offset=-0.155, bevel=0)
        for th in (-45, 0, 45):
            s, c = math.sin(math.radians(th)), math.cos(math.radians(th))
            a.box((-3.0 - s * 0.84, -0.155, 3.5 + c * 0.84), (0.045, 0.05, 1.24), WOOD, rot=(0, -th, 0), bevel=0)
        base(a, -HX + T, -4.7)
        base(a, -1.3, TX0)
        base(a, TX0 + 0.3, HX - T)
        quoins(a, -HX + T, 1)
        quoins(a, HX - T, -1)
        cornice(a, -HX, TX0)

    # ---------------------------------------------------------------- 南墙(4个高窗)。转180°：u = -x
    with a.at((0, -HY, 0), (0, 0, 180)):
        wins = [win_arch(a, -x) for x in (-9.5, -5.1, -0.7, 3.65)]
        sheet(a, -REC, rect_path(-HX + T, HX - T, FL, CAPZ), wins, BRICK)
        sheet(a, -T, rect_path(-PW0, HX - T, FL, CAPZ), wins, PLASTER, out=False)
        sheet(a, -T, rect_path(-HX + T, -PW1, FL, 3.6), [], PLASTER, out=False)
        base(a, -HX + T, HX - T)
        quoins(a, -HX + T, 1)
        quoins(a, HX - T, -1)
        cornice(a, -HX, HX)

    yi = HY - T
    zu = lambda y: roof_z(y) - RT                                                  # 屋面板的底

    def gable(dz):
        return [(-yi, FL), (yi, FL), (yi, roof_z(yi) - dz), (0, RIDGE - dz), (-yi, roof_z(yi) - dz)]

    # ---------------------------------------------------------------- 西山墙(玫瑰窗)。转90°：u = y
    with a.at((-HX, 0, 0), (0, 0, 90)):
        rz = [rose(a, 0.0, 6.2)]
        sheet(a, -REC, gable(0.15), rz, BRICK)
        sheet(a, -T, gable(0.13), rz, PLASTER, out=False)
        base(a, -yi, yi)
        quoins(a, -yi, 1)
        quoins(a, yi, -1)
        e = 7.12                                                                   # 山墙顺着屋面的一道石带(到檐口石为止)
        a.prism([(e, zu(e)), (0, zu(0)), (-e, zu(e)), (-e, zu(e) - 0.25), (0, zu(0) - 0.25), (e, zu(e) - 0.25)], 0.05, STONE, plane="xz", offset=-0.025, bevel=0)

    # ---------------------------------------------------------------- 东山墙(侧室2个小窗、钟楼东面)。转-90°：u = -y
    with a.at((HX, 0, 0), (0, 0, -90)):
        wins = [win_rect(a, 4.6, 1.3, 2.5, 0.9), win_rect(a, 1.0, 1.3, 2.5, 0.9)]
        tw = tower_face(a, -5.0)
        outer = [(-yi, FL), (yi, FL), (yi, roof_z(yi) - 0.15), (0, RIDGE - 0.15), (-TY0, roof_z(TY0) - 0.15), (-TY0, BAND_Z), (-yi, BAND_Z)]
        sheet(a, -REC, outer, wins + tw, BRICK)
        sheet(a, -T, rect_path(-yi, yi, FL, 3.6), wins, PLASTER, out=False)
        base(a, -yi, -TY0 - 0.3)
        base(a, -TY0, yi)
        quoins(a, -yi, 1)
        quoins(a, yi, -1)
        e = 7.12
        a.prism([(e, zu(e)), (0, zu(0)), (-TY0, zu(TY0)), (-TY0, zu(TY0) - 0.25), (0, zu(0) - 0.25), (e, zu(e) - 0.25)], 0.05, STONE, plane="xz", offset=-0.025, bevel=0)

    # ---------------------------------------------------------------- 钟楼南面、西面(只有屋面以上露出来)
    with a.at(((TX0 + TX1) / 2, TY0, 0), (0, 0, 180)):
        sheet(a, -REC, rect_path(-2.35, 2.35, 8.3, BAND_Z), tower_face(a, 0.0), BRICK)
    with a.at((TX0, (TY0 + TY1) / 2, 0), (0, 0, 90)):
        sheet(a, -REC, rect_path(-2.35, 2.35, 6.0, BAND_Z), tower_face(a, 0.0), BRICK)

    # ---------------------------------------------------------------- 隔墙(门洞 y -0.8..0.8，z 到 2.7；没有门扇)。转90°：u = y，+y朝大厅
    with a.at((PW0, 0, 0), (0, 0, 90)):
        dp = [(0.8, FL), (0.8, 2.7), (-0.8, 2.7), (-0.8, FL)]
        sweep(a, dp, [(0, -T - 0.02), (0.1, -T - 0.02), (0.1, 0.02), (0, 0.02)], WOOD, closed=False)
        hole = [(-0.8, FL), (-0.8, 2.7), (0.8, 2.7), (0.8, FL)]
        sheet(a, 0, [(-yi, FL)] + hole + [(yi, FL), (yi, roof_z(yi) - 0.13), (0, RIDGE - 0.13), (-yi, roof_z(yi) - 0.13)], [], PLASTER)
        sheet(a, -T, [(-yi, FL)] + hole + [(yi, FL), (yi, 3.6), (-yi, 3.6)], [], PLASTER, out=False)

    # ---------------------------------------------------------------- 转角柱(一摞石块)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1 = sorted((sx * HX, sx * (HX - T)))
            y0, y1 = sorted((sy * HY, sy * (HY - T)))
            B(a, x0, x1, y0, y1, FL, 0.9, STONE, bevel=0.012)
            stack(a, x0, x1, y0, y1, 0.9, CAPZ)
    stack(a, TX1 - T, TX1, TY1 - T, TY1, CAPZ, BAND_Z)                              # 东北角一直升到塔顶
    B(a, TX0, TX0 + 0.3, TY1 - 0.2, TY1, FL, 0.9, STONE, bevel=0.012)               # 钟楼西北角：檐口以下是贴在北墙上的壁柱
    stack(a, TX0, TX0 + 0.3, TY1 - 0.2, TY1, 0.9, CAPZ)
    stack(a, TX0, TX0 + 0.3, TY1 - T, TY1, CAPZ, BAND_Z)
    stack(a, TX0, TX0 + 0.3, TY0, TY0 + 0.3, 8.2, BAND_Z)                           # 钟楼西南角(屋面以上)
    B(a, TX1 - 0.2, TX1, TY0, TY0 + 0.3, FL, 0.9, STONE, bevel=0.012)               # 钟楼东南角：屋面以下是贴在东墙上的壁柱
    stack(a, TX1 - 0.2, TX1, TY0, TY0 + 0.3, 0.9, 8.4)
    stack(a, TX1 - T, TX1, TY0, TY0 + 0.3, 8.4, BAND_Z)

    # ---------------------------------------------------------------- 屋面(瓦一皮一皮搭接的锯齿截面)、屋脊、泛水
    NC, LIFT = 24, 0.035
    DY = HY / NC

    def tiles(y_end):
        """从南檐口翻过屋脊到北坡 y_end 的瓦面折线 [(y, z)]。"""
        p = []
        for k in range(NC):
            p += [(-HY + k * DY, roof_z(-HY + k * DY) + LIFT), (-HY + (k + 1) * DY, roof_z(-HY + (k + 1) * DY))]
        k = 0
        while (k + 1) * DY <= y_end + 1e-6:
            p += [(k * DY, roof_z(k * DY)), ((k + 1) * DY, roof_z((k + 1) * DY) + LIFT)]
            k += 1
        return [q for i, q in enumerate(p) if i == 0 or (Vector(q) - Vector(p[i - 1])).length > 1e-6]

    yk = HY - RT / SLOPE                                                           # 屋面板底在这里碰到檐口石顶
    xa = TX0 + 0.1                                                                 # 北坡在钟楼西面里面一点收住
    a.prism([(-HY, EAVE)] + tiles(HY) + [(HY, EAVE), (yk, EAVE), (0, RIDGE - RT), (-yk, EAVE)], xa + HX, ROOF, plane="yz", offset=(xa - HX) / 2, bevel=0, grain="x")
    a.prism([(-HY, EAVE)] + tiles(TY0) + [(TY0, roof_z(TY0) - RT), (0, RIDGE - RT), (-yk, EAVE)], HX - xa, ROOF, plane="yz", offset=(xa + HX) / 2, bevel=0, grain="x")
    a.cyl((-HX, 0, 9.58), (HX, 0, 9.58), 0.09, "StoneDark", seg=10)
    B(a, TX0 + 0.3, TX1 - 0.3, TY0 - 0.05, TY0 + 0.06, 8.42, 8.64, "MetalDark")     # 钟楼南面和屋面交接处的泛水
    a.box((TX0 - 0.015, 5.0, roof_z(5.0) + 0.09), (0.09, 4.5, 0.24), "MetalDark", rot=(-PITCH, 0, 0), bevel=0)

    # ---------------------------------------------------------------- 大厅的木屋架(4榀)、檩条、望板；侧室平吊顶
    hall_len, hall_mid = PW0 + HX - T, (PW0 - HX + T) / 2
    a.prism([(yi, zd(yi) + 0.07), (0, zd(0) + 0.07), (-yi, zd(yi) + 0.07), (-yi, zd(yi)), (0, zd(0)), (yi, zd(yi))], hall_len, "PlankDark", plane="yz", offset=hall_mid, bevel=0, grain="x")
    for i in range(1, 5):
        x = -HX + T + hall_len * i / 5
        B(a, x - 0.11, x + 0.11, -yi, yi, 5.98, 6.24, WOOD, bevel=0.01)                                     # 下弦(拉梁)
        a.prism([(yi, zd(yi) + 0.04), (0, zd(0) + 0.04), (-yi, zd(yi) + 0.04), (-yi, zd(yi) - 0.22), (0, zd(0) - 0.22), (yi, zd(yi) - 0.22)],
                0.18, WOOD, plane="yz", offset=x, bevel=0.008, seg=1)                                       # 上弦(人字梁)
        B(a, x - 0.07, x + 0.07, -0.09, 0.09, 6.2, zd(0) - 0.1, WOOD, bevel=0.008)                          # 中柱
        for s in (1, -1):
            a.prism([(s * 0.05, 6.30), (s * 0.05, 6.52), (s * 3.7, 7.80), (s * 3.7, 7.58)], 0.10, WOOD, plane="yz", offset=x, bevel=0.006, seg=1)   # 斜撑
    for y in (2.4, 4.8):
        for s in (1, -1):
            a.box((hall_mid, s * y, zd(y) - 0.083), (hall_len, 0.14, 0.18), WOOD, bevel=0.008, seg=1, rot=(-s * PITCH, 0, 0))
    B(a, -HX + T, PW0, -0.06, 0.06, zd(0) - 0.25, zd(0), WOOD, bevel=0.008)
    B(a, PW1, HX - T, -yi, yi, 3.6, 3.7, PLASTER)

    # ---------------------------------------------------------------- 钟楼顶：石檐、四坡尖顶(瓦)、风向标
    B(a, TX0, TX1, TY0, TY1, BAND_Z, TOWER_Z, STONE, bevel=0.02)
    cx, cy, rb, n = (TX0 + TX1) / 2, (TY0 + TY1) / 2, 2.5 * math.sqrt(2), 16
    prof = []
    for i in range(n):
        prof += [(rb * (1 - i / n), TOWER_Z + (SPIRE_Z - TOWER_Z) * i / n), (max(rb * (1 - (i + 1) / n) - 0.05, 0), TOWER_Z + (SPIRE_Z - TOWER_Z) * (i + 1) / n)]
    a.lathe(prof, ROOF, seg=4, matrix=Matrix.Translation((cx, cy, 0)) @ Matrix.Rotation(math.radians(45), 4, "Z"), smooth=30.0)
    a.cyl((cx, cy, SPIRE_Z - 0.35), (cx, cy, 22.3), 0.03, IRON, seg=8)
    a.sphere((cx, cy, SPIRE_Z + 0.12), 0.13, "Brass", seg=12)
    a.sphere((cx, cy, 22.3), 0.05, "Brass", seg=8)
    a.rod((cx - 0.4, cy, 21.6), (cx + 0.4, cy, 21.6), 0.012, IRON)
    a.rod((cx, cy - 0.4, 21.6), (cx, cy + 0.4, 21.6), 0.012, IRON)
    a.prism([(cx - 0.5, 21.93), (cx + 0.25, 21.93), (cx + 0.25, 21.86), (cx + 0.48, 21.96), (cx + 0.25, 22.06), (cx + 0.25, 21.99), (cx - 0.5, 21.99), (cx - 0.64, 22.07), (cx - 0.64, 21.85)],
            0.012, IRON, plane="xz", offset=cy, bevel=0)

    with cut(a, 0.6):
        # ------------------------------------------------------------ 正门的两扇门扇：向内开90°，固定贴在门洞两侧
        for x in (-4.56, -1.44):
            with a.at((x, 7.16, 0), (0, 0, -90)):
                leaf(a)

        # ------------------------------------------------------------ 大厅：讲台、讲桌、6排长椅(北列在正门前断开一排)
        B(a, -HX + T, -8.73, -6.17, 6.17, FL, 0.56, PEW, bevel=0.004)
        B(a, -HX + T, -8.70, -6.20, 6.20, 0.56, 0.60, WOOD, bevel=0.008)
        a.hit(-HX + T, -8.7, -6.2, 6.2, FL, 0.60)
        lx = -9.3
        B(a, lx - 0.25, lx + 0.25, -0.32, 0.32, 0.60, 0.66, WOOD, bevel=0.006)
        a.prism([(lx - 0.14, 0.66), (lx + 0.16, 0.66), (lx + 0.16, 1.72), (lx - 0.14, 1.625)], 0.48, PEW, plane="xz", offset=0, bevel=0.006, seg=1)
        B(a, lx + 0.16, lx + 0.175, -0.17, 0.17, 0.85, 1.45, WOOD, bevel=0.004)
        a.box((lx - 0.02, 0, 1.68), (0.50, 0.62, 0.035), WOOD, rot=(0, -18, 0), bevel=0.005, seg=1)
        a.hit(lx - 0.27, lx + 0.27, -0.32, 0.32, 0.60, 1.78)
        for i in range(6):
            x0 = -7.5 + 2.0 * i
            pew(a, x0, -6.2, -1.2)
            if i != 2:                                                             # 第3排北半条正对正门(x -4.5..-1.5)，不放
                pew(a, x0, 1.2, 6.2)

        # ------------------------------------------------------------ 侧室：办公桌、椅子、靠南墙的两组书架
        wal = "Walnut"
        B(a, 8.58, 9.42, -3.85, -2.15, 1.02, 1.06, wal, bevel=0.006)
        for y0, y1 in ((-3.80, -3.35), (-2.65, -2.20)):
            B(a, 8.62, 9.38, y0, y1, 0.36, 1.02, wal, bevel=0.004)
            B(a, 8.64, 9.36, y0 + 0.02, y1 - 0.02, FL, 0.36, "WalnutDark")
            for k in range(3):
                B(a, 9.38, 9.392, y0 + 0.03, y1 - 0.03, 0.40 + 0.205 * k, 0.585 + 0.205 * k, wal, bevel=0.003)
                a.knob((9.392, (y0 + y1) / 2, 0.4925 + 0.205 * k), "Brass", r=0.013, normal="+x")
        B(a, 8.66, 8.68, -3.35, -2.65, 0.50, 1.02, wal)
        a.hit(8.58, 9.42, -3.85, -2.15, FL, 1.06)
        B(a, 9.72, 10.14, -3.21, -2.79, 0.75, 0.79, PEW, bevel=0.006)              # 椅子(朝西，对着桌子)
        for x0 in (9.73, 10.09):
            for y0 in (-3.20, -2.84):
                B(a, x0, x0 + 0.04, y0, y0 + 0.04, FL, 0.75, PEW, bevel=0.004)
        for y0 in (-3.21, -2.83):
            B(a, 10.10, 10.14, y0, y0 + 0.04, 0.79, 1.27, PEW, bevel=0.004)
        for z0, z1 in ((0.95, 1.03), (1.14, 1.24)):
            B(a, 10.105, 10.135, -3.18, -2.82, z0, z1, PEW, bevel=0.004)
        bookshelf(a, 7.4, 8.8)
        bookshelf(a, 8.8, 10.2)

    # ---------------------------------------------------------------- 碰撞：墙按门洞分段，门洞留空
    a.hit(-HX, -4.5, HY - T, HY, FL, EAVE)                  # 北墙：正门西侧
    a.hit(-1.5, HX, HY - T, HY, FL, EAVE)                   # 北墙：正门东侧
    a.hit(-4.5, -1.5, HY - T, HY, 3.5, EAVE)                # 北墙：正门上方(z≥3.5，亮子算墙)
    a.hit(-HX, HX, -HY, -HY + T, FL, EAVE)                  # 南墙
    a.hit(-HX, -HX + T, -HY + T, HY - T, FL, EAVE)          # 西墙
    a.hit(HX - T, HX, -HY + T, HY - T, FL, EAVE)            # 东墙
    a.hit(PW0, PW1, -HY + T, -0.8, FL, EAVE)                # 隔墙：门洞南侧
    a.hit(PW0, PW1, 0.8, HY - T, FL, EAVE)                  # 隔墙：门洞北侧
    a.hit(PW0, PW1, -0.8, 0.8, 2.7, EAVE)                   # 隔墙：门洞上方(z≥2.7)
    a.hit(-HX, HX, -HY, 6.6, 0, FL)                         # 台基：凹口以南整块
    a.hit(-HX, -5.5, 6.6, HY, 0, FL)                        # 台基：凹口西侧
    a.hit(-0.5, HX, 6.6, HY, 0, FL)                         # 台基：凹口东侧
    a.hit(-5.5, -0.5, 6.6, 7.05, 0, FL)                     # 踏步：上一级
    a.hit(-5.5, -0.5, 7.05, HY, 0, 0.15)                    # 踏步：下一级
    a.hit(-HX, HX, -HY, HY, EAVE, RIDGE)                    # 屋顶
    a.hit(TX0, TX1, TY0, TY1, EAVE, SPIRE_Z)                # 钟楼

    if os.environ.get("LANDMARK_CUT"):
        bmesh.ops.bisect_plane(a.bm, geom=a.bm.verts[:] + a.bm.edges[:] + a.bm.faces[:], plane_co=(0, 0, 3.5), plane_no=(0, 0, 1), clear_outer=True)
        a.hits = [h for h in a.hits if h[1][2] < 4.0]
