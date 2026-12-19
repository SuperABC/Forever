# 中型坦克(Sample mod 的 vehicle_tank)：自己设计的二战后期~冷战初期风格，焊接车体 + 铸造圆弧炮塔，替换下载的 T-34-85。
#   SKM_Tank_Medium        骨骼网格。原点 = 车体中心在地面的投影，履带底 z=0，车头 +X，建模 +Y = 左(UE -Y)。
#   SM_Tank_Medium_Lamps   灯罩(两个前大灯 Head、两个尾灯 Tail)，和车身同一个原点，由坦克蓝图当 Lamps 组件挂上。
# 骨骼沿用 Forever_Mod/Sample/UE/Sample/Scripts/TANK.md 的约定(蓝图生成脚本按这些名字驱动)：
#   root
#   ├ turret(座圈中心，绕 z 转) ─ gun(耳轴，绕 y 俯仰) ─ muzzle(炮口)
#   │   └ seat_passenger_1/2/3(炮手、车长、装填手：跟炮塔转)
#   ├ seat_driver
#   ├ exhaust_l / exhaust_r(两根排气管口)
#   ├ wheel_l_0..6 / wheel_r_0..6(从前到后：诱导轮、5 个负重轮、主动轮；轴是骨骼局部 y)
#   └ track_l_00..71 / track_r_00..71(每块履带板一根，序号沿"前进时板的运动方向"递增，00 在上面一段正中)
# 履带板骨骼要带旋转(UE 侧 SetBoneChainPhase 是相邻骨骼参考姿势的插值，不带旋转的话板绕过首尾轮时不会跟着转)，
# 而 flib 导出的骨骼只有平移，所以 make_props.py 跑完退出时本文件的 _finish_rig() 会：
#   1. 改写 <out>/SKM_Tank_Medium.glb：给 track_* 骨骼节点补上旋转和对应的逆绑定矩阵(网格不变)；
#   2. 写 <out>/rig.json(格式同原来的 Saved/TankRig/rig.json，给 make_tank_physics.py / make_tank_blueprints.py 读)；
#   3. 在 props.json 这一件里加 "physics"(三个盒：车体参与模拟，炮塔、炮管跟随动画)，import_rigs.py 直接按它建物理资产。
# 履带一圈 72 块、节距 17.2 厘米(诱导轮的前后位置是按这个周长解出来的)，和蓝图脚本里的 TRACK_LINK_PITCH 一致。
import atexit
import bisect
import json
import math
import os
import struct
import sys

import bmesh
from mathutils import Vector

from flib import frame
from props import prop

NAME = "SKM_Tank_Medium"
PAINT, DARK, TRACK, STEEL, RUBBER, RUST, CANVAS, OPTIC = "TankPaint", "TankPaintDark", "TankTrack", "TankSteel", "Rubber", "TankExhaust", "TankCanvas", "TankOptic"

# ------------------------------------------------------------------ 尺寸(米)
HW, ROOF, BELLY = 1.03, 1.45, 0.42                    # 车体半宽、顶面高、车底高
HULL_POLY = [(2.50, 0.42), (3.02, 0.93), (2.99, 0.99), (2.03, 1.45), (-2.74, 1.45), (-2.78, 1.38), (-2.70, 0.60), (-2.50, 0.42)]   # 侧面轮廓(x, z)
GL_TOP, GL_ANG = (2.03, 1.45), math.degrees(math.atan2(0.46, 0.96))   # 首上装甲：上沿、与水平面的夹角(25.6°)
FENDER_Z = 1.014                                      # 挡泥板上表面
TRACK_Y, TRACK_W = 1.32, 0.50                         # 履带中线、宽
PITCH, LINKS, STRIDE = 0.172, 72, 2                   # 节距、每侧板数、骨骼链步长(同原来的 T-34 流程)
PLATE_HALF, GROUSER = 0.02, 0.025                     # 板厚的一半(销轴线在板厚中间)、着地筋高
ROAD_R, ROAD_Z = 0.413, 0.48                          # 负重轮半径、轮心高(= 蓝图里的物理轮半径 48cm：0.415 + 板厚 0.04 + 筋 0.025)
ROAD_X = (1.92, 1.00, 0.08, -0.84, -1.76)
ROAD_RP = 0.415 + PLATE_HALF                          # 销轴线绕负重轮的半径
SPROCKET_X, SPROCKET_Z, SPROCKET_TEETH = -2.60, 0.585, 12
SPROCKET_RP = SPROCKET_TEETH * PITCH / (2 * math.pi)  # 主动轮节圆半径 0.3285：每块板正好对一个齿
IDLER_Z, IDLER_RP = 0.625, 0.29
PIVOT = (0.20, 0.0, 1.50)                             # 炮塔座圈中心(座圈上沿)
T_AF, T_AR, T_BW = 1.10, 1.30, 1.10                   # 炮塔外形：前半长、后半长、半宽(最鼓的那一圈)
T_RINGS = [(0.93, 1.52), (0.985, 1.62), (1.0, 1.78), (0.985, 1.95), (0.94, 2.10), (0.86, 2.24), (0.76, 2.34), (0.66, 2.40)]   # (缩放, 高)
T_ROOF = 2.40
TRUN = (0.88, 0.0, 1.98)                              # 耳轴：炮塔局部 x(相对座圈中心)、世界 z
MANTLET_R, BARREL_LEN = 0.32, 4.32                    # 防盾半径、耳轴到炮口
CUPOLA, LOADER = (-0.22, -0.40), (-0.25, 0.42)        # 指挥塔、装填手舱盖(炮塔局部 x, y)
HEAD_C = (2.535, 0.80, 1.32)                          # 前大灯灯碗底部中心(左；右边 y 取反)，朝 +X
TAIL_C = (-2.93, 1.50, 1.075)                         # 尾灯灯碗底部中心，朝 -X
HEAD_R, HEAD_D, TAIL_R, TAIL_D = 0.09, 0.13, 0.042, 0.07
EXHAUST = (-3.10, 1.37, 1.10)
RIG = {}


# ------------------------------------------------------------------ 履带走向
def _hull(points):
    pts = sorted(set(points))

    def cross(o, p, q):
        return (p[0] - o[0]) * (q[1] - o[1]) - (p[1] - o[1]) * (q[0] - o[0])
    lower, upper = [], []
    for p in pts:
        while len(lower) >= 2 and cross(lower[-2], lower[-1], p) <= 0:
            lower.pop()
        lower.append(p)
    for p in reversed(pts):
        while len(upper) >= 2 and cross(upper[-2], upper[-1], p) <= 0:
            upper.pop()
        upper.append(p)
    return lower[:-1] + upper[:-1]


class Loop:
    """销轴线：所有轮子(半径加到销轴线)的凸包，顺着"上面向前、前面向下、底下向后"的方向走。"""

    def __init__(self, idler_x):
        circles = [(idler_x, IDLER_Z, IDLER_RP)] + [(x, ROAD_Z, ROAD_RP) for x in ROAD_X] + [(SPROCKET_X, SPROCKET_Z, SPROCKET_RP)]
        pts = []
        for cx, cz, r in circles:
            pts += [(cx + r * math.cos(math.tau * i / 720), cz + r * math.sin(math.tau * i / 720)) for i in range(720)]
        self.h = _hull(pts)[::-1]
        self.cum = [0.0]
        n = len(self.h)
        for i in range(n):
            p, q = self.h[i], self.h[(i + 1) % n]
            self.cum.append(self.cum[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
        self.length = self.cum[-1]

    def at(self, s):
        s %= self.length
        i = min(bisect.bisect_right(self.cum, s) - 1, len(self.h) - 1)
        p, q = self.h[i], self.h[(i + 1) % len(self.h)]
        t = (s - self.cum[i]) / max(self.cum[i + 1] - self.cum[i], 1e-9)
        return p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t

    def start(self, x):
        """上面一段上横坐标为 x 的那一点的弧长。"""
        n = len(self.h)
        for i in range(n):
            p, q = self.h[i], self.h[(i + 1) % n]
            if p[1] > 0.85 and q[1] > 0.85 and p[0] <= x <= q[0] and q[0] > p[0]:
                return self.cum[i] + (x - p[0]) / (q[0] - p[0]) * (self.cum[i + 1] - self.cum[i])
        raise RuntimeError("no top run at x=%s" % x)


def _solve_track():
    lo, hi = 2.3, 3.0                                   # 诱导轮越靠前周长越长：二分到周长正好 = 板数 × 节距
    for _ in range(40):
        mid = (lo + hi) / 2
        if Loop(mid).length < LINKS * PITCH:
            lo = mid
        else:
            hi = mid
    idler_x = (lo + hi) / 2
    loop = Loop(idler_x)
    s0 = loop.start((idler_x + SPROCKET_X) / 2)
    poses = []
    for k in range(LINKS):
        s = s0 + k * PITCH
        x, z = loop.at(s)
        (x0, z0), (x1, z1) = loop.at(s - 0.004), loop.at(s + 0.004)
        poses.append((x, z, -math.degrees(math.atan2(z1 - z0, x1 - x0))))   # 绕 +Y 转这么多度后，局部 x = 行进方向、局部 z = 朝外
    phase = 0.0
    for k in range(LINKS):                              # 主动轮的齿对准板与板之间的缝
        x, z = loop.at(s0 + (k + 0.5) * PITCH)
        if x < SPROCKET_X and abs(math.hypot(x - SPROCKET_X, z - SPROCKET_Z) - SPROCKET_RP) < 0.001:
            phase = math.degrees(math.atan2(z - SPROCKET_Z, x - SPROCKET_X)) % (360.0 / SPROCKET_TEETH)
            break
    return idler_x, poses, phase, loop.length


IDLER_X, LINK_POSES, TOOTH_PHASE, LOOP_LENGTH = _solve_track()


# ------------------------------------------------------------------ 小工具
def hb(a, x0, x1, y0, y1, z0, z1, mat):
    """不倒角的硬边盒(12 个三角形)。"""
    a.span(x0, x1, y0, y1, z0, z1, mat, bevel=0, smooth=30.0)


def pb(a, x0, x1, y0, y1, z0, z1, mat=PAINT, bevel=0.006):
    """一段倒角的小件盒。"""
    a.span(x0, x1, y0, y1, z0, z1, mat, bevel=bevel, seg=1)


def lat(a, prof, mat, origin, axis, seg=24, smooth=40.0, rings=False):
    """车削：prof=[(半径, 沿轴的距离)]，轴从 origin 指向 axis。"""
    a.lathe(prof, mat, seg=seg, matrix=frame(Vector(origin), Vector(axis)), smooth=smooth, rings=rings)


def rod(a, p0, p1, r, mat, seg=6, smooth=70.0):
    """不倒角的细圆杆/螺栓头。"""
    p0, p1 = Vector(p0), Vector(p1)
    a.lathe([(0, 0), (r, 0), (r, (p1 - p0).length), (0, (p1 - p0).length)], mat, seg=seg, matrix=frame(p0, p1 - p0), smooth=smooth, rings=False)


def loft(a, rows, mat, smooth=50.0):
    """一串等点数的闭合环连成壳，两头封口。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    n = len(rows[0])
    vs = [[bm.verts.new(p) for p in r] for r in rows]
    dist = [0.0]
    for A, B in zip(rows, rows[1:]):
        dist.append(dist[-1] + (Vector(B[0]) - Vector(A[0])).length)
    step = max(sum((Vector(r[(i + 1) % n]) - Vector(r[i])).length for i in range(n)) for r in rows) / n
    for k in range(len(rows) - 1):
        for i in range(n):
            j = (i + 1) % n
            f = bm.faces.new([vs[k][i], vs[k][j], vs[k + 1][j], vs[k + 1][i]])
            for l, (u, v) in zip(f.loops, [(i, dist[k]), (i + 1, dist[k]), (i + 1, dist[k + 1]), (i, dist[k + 1])]):
                l[uv].uv = (u * step, v)
    for ring in (vs[0], vs[-1]):
        f = bm.faces.new(ring)
        for l in f.loops:
            l[uv].uv = (l.vert.co.x, l.vert.co.y)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    a.merge(bm, mat, smooth)


def t_out(phi, s):
    """炮塔外形(超椭圆，后半截更长)在缩放 s 下、方位角 phi 处的 (x, y)，炮塔局部坐标。"""
    c, sn = math.cos(phi), math.sin(phi)
    e = 2 / 2.4
    return (T_AF if c >= 0 else T_AR) * s * math.copysign(abs(c) ** e, c), T_BW * s * math.copysign(abs(sn) ** e, sn)


def lamp_cup(a, back, d, r, depth, mat=PAINT):
    """灯碗：开口朝 x 的 d 方向(±1)，back=碗底中心。碗里是空的，灯罩(另一个网格)嵌在碗口。"""
    lat(a, [(0, 0), (r * 0.7, 0), (r, depth * 0.3), (r, depth), (r * 0.87, depth), (r * 0.85, depth * 0.72), (0, depth * 0.62)], mat, back, (d, 0, 0), seg=20)


def lamp_lens(a, back, d, r, depth, mat):
    """灯罩：一块实心的凸镜片，嵌在灯碗口里，后面离碗底有两三厘米。"""
    lat(a, [(0, depth * 0.80), (r * 0.84, depth * 0.80), (r * 0.84, depth * 0.95), (r * 0.5, depth * 1.03), (0, depth * 1.05)], mat, back, (d, 0, 0), seg=20, smooth=60.0)


def periscope(a, x, y, z0, ang=0.0, w=0.15, d=0.09, h=0.075):
    """潜望镜：外壳 + 镜片(实心块，比外壳前脸凸出 6 毫米) + 遮檐。朝局部 +X，ang=绕 z 转的度数。"""
    with a.at((x, y, z0), rot=(0, 0, ang)):
        pb(a, -d / 2, d / 2, -w / 2, w / 2, -0.01, h, bevel=0.006)
        a.span(d / 2 - 0.03, d / 2 + 0.006, -w / 2 + 0.02, w / 2 - 0.02, h * 0.34, h - 0.018, OPTIC, bevel=0.002, seg=1)
        pb(a, -d / 2 - 0.008, d / 2 + 0.022, -w / 2 - 0.007, w / 2 + 0.007, h - 0.004, h + 0.012, bevel=0.004)


# ------------------------------------------------------------------ 行走机构
def track_link(a):
    """一块履带板。局部坐标：x=行进方向，y=横向，z=朝外(着地面)；原点在销轴线上、板的正中。左右对称。"""
    a.prism([(-0.066, -0.02), (0.066, -0.02), (0.066, 0.012), (0.058, 0.02), (-0.058, 0.02), (-0.066, 0.012)], TRACK_W, TRACK, plane="xz", bevel=0)
    for sx in (-1, 1):                                   # 两道着地筋
        a.prism([(sx * 0.014, 0.016), (sx * 0.056, 0.016), (sx * 0.049, 0.02 + GROUSER), (sx * 0.021, 0.02 + GROUSER)], TRACK_W - 0.03, TRACK, plane="xz", bevel=0)
    a.prism([(-0.040, -0.016), (0.040, -0.016), (0.014, -0.105), (-0.014, -0.105)], 0.044, TRACK, plane="xz", bevel=0)   # 导向齿(从两片轮盘中间过)
    for y0, y1 in ((0.19, 0.244), (0.03, 0.11), (-0.11, -0.03), (-0.244, -0.19)):   # 销耳：搭到下一块板上，中间空出主动轮齿的位置
        hb(a, 0.060, 0.112, y0, y1, -0.017, 0.017, TRACK)
    rod(a, (0.086, -0.03, 0), (0.086, 0.03, 0), 0.013, STEEL)


def tracks(a):
    cut, a.cut = a.cut, 9.0                              # 履带板很小，不用为遮蔽采样再切开
    for s, side in ((1, "l"), (-1, "r")):
        for k, (x, z, ang) in enumerate(LINK_POSES):
            name = "track_%s_%02d" % (side, k)
            a.joint(name, (x, s * TRACK_Y, z))
            with a.bone(name), a.at((x, s * TRACK_Y, z), rot=(0, ang, 0)):
                track_link(a)
    a.cut = cut


def road_wheel(a, c, s):
    """负重轮：两片带胶圈的碟形轮盘，中间留导向齿的缝。c=轮心(在履带中线上)，s=+1 左 / -1 右，轮毂盖朝外。"""
    ax = (0, s, 0)
    outer = [(0.105, 0.046), (0.20, 0.072), (0.33, 0.056), (0.358, 0.056), (0.358, 0.204), (0.335, 0.204), (0.30, 0.165), (0.17, 0.128), (0.135, 0.150),
             (0.125, 0.212), (0.092, 0.245), (0.0, 0.255)]
    inner = [(0.10, -0.212)] + [(r, -h) for r, h in reversed(outer[:-2])]
    lat(a, outer, PAINT, c, ax)
    lat(a, inner, PAINT, c, ax)
    for h0, h1 in ((0.05, 0.21), (-0.21, -0.05)):
        lat(a, [(0.350, h0 + 0.010), (ROAD_R - 0.015, h0), (ROAD_R, h0 + 0.014), (ROAD_R, h1 - 0.014), (ROAD_R - 0.015, h1), (0.350, h1 - 0.010)], RUBBER, c, ax)
    lat(a, [(0, -0.24), (0.105, -0.24), (0.105, 0.05), (0, 0.05)], DARK, c, ax, seg=16)
    for i in range(6):
        t = math.tau * i / 6
        p = Vector((c[0] + 0.152 * math.cos(t), c[1], c[2] + 0.152 * math.sin(t)))
        rod(a, p + Vector(ax) * 0.130, p + Vector(ax) * 0.158, 0.013, PAINT)


def idler_wheel(a, c, s):
    """诱导轮：全钢的双片轮，比负重轮小。"""
    ax = (0, s, 0)
    R = IDLER_RP - PLATE_HALF - 0.002
    outer = [(0.07, 0.046), (0.14, 0.066), (R - 0.033, 0.056), (R, 0.058), (R, 0.20), (R - 0.028, 0.20), (R - 0.053, 0.15), (0.12, 0.12), (0.095, 0.14),
             (0.09, 0.20), (0.065, 0.225), (0.0, 0.232)]
    inner = [(0.07, -0.20)] + [(r, -h) for r, h in reversed(outer[:-2])]
    lat(a, outer, PAINT, c, ax)
    lat(a, inner, PAINT, c, ax)
    lat(a, [(0, -0.26), (0.07, -0.26), (0.07, 0.05), (0, 0.05)], DARK, c, ax, seg=12)
    for i in range(6):
        t = math.tau * (i + 0.5) / 6
        p = Vector((c[0] + 0.17 * math.cos(t), c[1], c[2] + 0.17 * math.sin(t)))
        rod(a, p + Vector(ax) * 0.125, p + Vector(ax) * 0.152, 0.012, PAINT)


def sprocket_wheel(a, c, s):
    """主动轮：轮鼓 + 两圈齿(齿从板与板之间的缝里穿出来)。"""
    ax = (0, s, 0)
    lat(a, [(0, -0.20), (0.17, -0.20), (0.19, -0.18), (0.19, 0.18), (0.17, 0.205), (0.11, 0.215), (0.10, 0.25), (0.06, 0.265), (0, 0.27)], PAINT, c, ax)
    step = 360.0 / SPROCKET_TEETH
    gear = []
    for i in range(SPROCKET_TEETH):
        for r, off in ((0.300, -5.0), (0.340, -2.4), (0.340, 2.4), (0.300, 5.0), (0.300, step / 2)):
            t = math.radians(TOOTH_PHASE + i * step + off)
            gear.append((r * math.cos(t), r * math.sin(t)))
    with a.at(c):
        for hy in (-0.15, 0.15):
            a.prism(gear, 0.03, STEEL, plane="xz", offset=s * hy, bevel=0)
    for i in range(8):
        t = math.tau * i / 8
        p = Vector((c[0] + 0.14 * math.cos(t), c[1], c[2] + 0.14 * math.sin(t)))
        rod(a, p + Vector(ax) * 0.200, p + Vector(ax) * 0.226, 0.013, PAINT)


def running_gear(a):
    wheels = [("idler", IDLER_X, IDLER_Z, IDLER_RP)] + [("road", x, ROAD_Z, ROAD_R) for x in ROAD_X] + [("sprocket", SPROCKET_X, SPROCKET_Z, SPROCKET_RP)]
    RIG["wheels"] = []
    for s, side in ((1, "l"), (-1, "r")):
        for i, (kind, x, z, radius) in enumerate(wheels):
            name = "wheel_%s_%d" % (side, i)
            c = (x, s * TRACK_Y, z)
            a.joint(name, c)
            RIG["wheels"].append((name, radius))
            with a.bone(name):
                {"idler": idler_wheel, "road": road_wheel, "sprocket": sprocket_wheel}[kind](a, c, s)
        # 固定在车体上的：平衡肘、侧减速器、诱导轮曲臂
        for x in ROAD_X:
            a.box((x + 0.14, s * 1.058, 0.58), (0.36, 0.045, 0.09), DARK, bevel=0.01, seg=1, rot=(0, 144.5, 0))
            lat(a, [(0, 0), (0.075, 0), (0.075, 0.07), (0, 0.07)], DARK, (x + 0.28, s * 1.02, 0.68), (0, s, 0), seg=12)
        lat(a, [(0, 0), (0.25, 0), (0.25, 0.06), (0.21, 0.10), (0, 0.10)], PAINT, (SPROCKET_X, s * 1.015, SPROCKET_Z), (0, s, 0), seg=20)
        lat(a, [(0, 0), (0.11, 0), (0.11, 0.04), (0.09, 0.06), (0, 0.06)], PAINT, (IDLER_X, s * 1.015, IDLER_Z), (0, s, 0), seg=16)
        a.box((IDLER_X - 0.16, s * 1.05, IDLER_Z + 0.03), (0.34, 0.04, 0.10), DARK, bevel=0.01, seg=1, rot=(0, 10, 0))


# ------------------------------------------------------------------ 车体
def stow_box(a, x0, x1, y0=1.08, y1=1.56, h=0.28):
    """挡泥板上的工具箱：箱体、扣盖、盖上两道加强筋、外侧两个搭扣。"""
    z0, z1 = FENDER_Z - 0.004, FENDER_Z + h
    a.span(x0, x1, y0, y1, z0, z1 - 0.02, PAINT, bevel=0.010, seg=1)
    a.span(x0 - 0.008, x1 + 0.008, y0 - 0.008, y1 + 0.008, z1 - 0.045, z1, PAINT, bevel=0.008, seg=1)
    for xr in (x0 + (x1 - x0) * 0.3, x0 + (x1 - x0) * 0.7):
        pb(a, xr - 0.02, xr + 0.02, y0 + 0.03, y1 - 0.03, z1 - 0.004, z1 + 0.007, bevel=0.003)
    for xl in (x0 + 0.16, x1 - 0.16):
        pb(a, xl - 0.02, xl + 0.02, y1 + 0.004, y1 + 0.022, z1 - 0.11, z1 - 0.015, STEEL, bevel=0.003)


def fuel_tank(a, x0, x1, y0=1.09, y1=1.55, h=0.23):
    """挡泥板上的扁油箱：圆角箱体、两道箍带、加油口。"""
    z0, z1 = FENDER_Z - 0.004, FENDER_Z + h
    a.span(x0, x1, y0, y1, z0, z1, PAINT, bevel=0.035, seg=3)
    for x in (x0 + 0.2, x1 - 0.2):
        a.tube([(x, y0 - 0.006, z0), (x, y1 + 0.006, z0), (x, y1 + 0.006, z1 + 0.006), (x, y0 - 0.006, z1 + 0.006)], None, DARK, closed=True, fillet=0.04, flat=(0.04, 0.004))
    a.cyl(((x0 + x1) / 2, y0 + 0.14, z1 - 0.005), ((x0 + x1) / 2, y0 + 0.14, z1 + 0.03), 0.05, PAINT, seg=12)


def hull_side(a, left):
    """一侧(在 y 取反的镜像坐标系里调，所以这里只写 +Y 一侧)：挡泥板和上面的东西、排气、车灯灯碗。"""
    # 挡泥板：一整张弯板(前后翻下去的挡泥叶)，外沿折边
    a.prism([(-3.053, 0.80), (-2.995, 1.0), (2.857, 1.0), (3.043, 0.80), (3.057, 0.80), (2.864, FENDER_Z), (-3.006, FENDER_Z), (-3.067, 0.80)],
            0.565, PAINT, plane="xz", offset=1.3025, bevel=0.003, seg=1)
    pb(a, -2.99, 2.85, 1.578, 1.598, 0.962, 1.008, bevel=0.003)
    for x in ((2.25, 0.68, -0.95, -1.97) if left else (2.25, 0.80, -0.45, -1.97)):   # 挡泥板撑角
        a.prism([(1.02, FENDER_Z - 0.004), (1.02, 1.17), (1.21, FENDER_Z - 0.004)], 0.012, PAINT, plane="yz", offset=x, bevel=0.002, seg=1)
    if left:
        stow_box(a, 0.75, 1.95)
        stow_box(a, -1.84, -1.00, h=0.24)
        # 随车工具：铁锹、撬棍
        rod(a, (-0.86, 1.20, 1.055), (0.16, 1.20, 1.055), 0.017, "Oak", seg=8)
        a.span(0.15, 0.42, 1.11, 1.29, 1.044, 1.051, STEEL, bevel=0.002, seg=1)
        rod(a, (-0.80, 1.42, 1.045), (0.52, 1.42, 1.045), 0.012, STEEL, seg=8)
        for x in (-0.55, -0.05):
            pb(a, x - 0.02, x + 0.02, 1.165, 1.235, FENDER_Z - 0.004, 1.082, DARK, bevel=0.004)
        for x in (-0.60, 0.30):
            pb(a, x - 0.02, x + 0.02, 1.39, 1.45, FENDER_Z - 0.004, 1.066, DARK, bevel=0.004)
    else:
        fuel_tank(a, 0.90, 1.90)
        fuel_tank(a, -0.30, 0.70)
        a.tube([(0.90, 1.14, 1.20), (0.70, 1.14, 1.20)], 0.012, DARK, seg=6)      # 两个油箱之间的油管
        a.tube([(-0.30, 1.14, 1.20), (-0.42, 1.14, 1.20), (-0.42, 1.02, 1.20)], 0.012, DARK, seg=6, fillet=0.03)
        stow_box(a, -1.84, -0.60, h=0.24)
    # 排气：车体侧面出来的管 -> 挡泥板上的消音器 -> 尾管
    lat(a, [(0, 0), (0.07, 0), (0.105, 0.04), (0.105, 0.76), (0.07, 0.80), (0, 0.80)], RUST, (-2.90, 1.30, 1.135), (1, 0, 0), seg=16)
    a.tube([(-1.92, 1.00, 1.22), (-1.92, 1.30, 1.22), (-2.12, 1.30, 1.135)], 0.04, RUST, seg=10, fillet=0.07)
    a.tube([(-2.86, 1.30, 1.135), (-3.00, 1.30, 1.135), EXHAUST], 0.036, RUST, seg=10, fillet=0.05)
    for x in (-2.75, -2.25):
        pb(a, x - 0.02, x + 0.02, 1.20, 1.40, FENDER_Z - 0.004, 1.06, bevel=0.004)
    a.joint("exhaust_l" if left else "exhaust_r", EXHAUST)
    # 前大灯：灯碗 + 支柱 + 护栏
    hx, hy, hz = HEAD_C
    lamp_cup(a, HEAD_C, 1, HEAD_R, HEAD_D)
    a.cyl((hx + 0.04, hy, 1.15), (hx + 0.04, hy, hz - HEAD_R + 0.012), 0.028, PAINT, seg=10)
    a.tube([(2.70, hy - 0.125, 1.11), (2.70, hy - 0.125, 1.44), (2.70, hy + 0.125, 1.44), (2.70, hy + 0.125, 1.11)], 0.009, PAINT, seg=6, fillet=0.05)
    for sy in (-1, 1):
        a.tube([(2.70, hy + sy * 0.125, 1.42), (2.36, hy + sy * 0.125, 1.28)], 0.009, PAINT, seg=6)
    # 尾灯：挡泥板尾端的小灯碗
    tx, ty, tz = TAIL_C
    lamp_cup(a, TAIL_C, -1, TAIL_R, TAIL_D)
    pb(a, tx - 0.005, tx + 0.03, ty - 0.03, ty + 0.03, FENDER_Z - 0.004, tz - TAIL_R + 0.01, bevel=0.004)
    # 首下牵引钩(钩口朝上)、车尾牵引钩
    hook = [(-0.01, -0.06), (0.05, -0.07), (0.11, -0.04), (0.125, 0.02), (0.095, 0.065), (0.05, 0.07), (0.04, 0.035), (0.07, 0.03), (0.08, -0.005), (0.05, -0.025), (-0.01, -0.02)]
    with a.at((2.76, 0.62, 0.675), rot=(0, 45.4, 0)):
        a.prism(hook, 0.05, PAINT, plane="xz", bevel=0.004, seg=1)
    with a.at((-2.712, 0.78, 0.72), rot=(0, 5.9, 180)):
        a.prism(hook, 0.05, PAINT, plane="xz", bevel=0.004, seg=1)
    # 车尾外挂油桶(横放)：桶身两道滚箍、两道箍带、托架
    o = (-3.03, 0.09, 1.17)
    lat(a, [(0, 0.018), (0.21, 0.018), (0.21, 0.0), (0.235, 0.0), (0.235, 0.29), (0.247, 0.30), (0.247, 0.32), (0.235, 0.33), (0.235, 0.59), (0.247, 0.60),
            (0.247, 0.62), (0.235, 0.63), (0.235, 0.92), (0.21, 0.92), (0.21, 0.902), (0, 0.902)], PAINT, o, (0, 1, 0), seg=24)
    lat(a, [(0, 0.90), (0.03, 0.90), (0.03, 0.925), (0, 0.925)], STEEL, (o[0] + 0.12, o[1], o[2] + 0.08), (0, 1, 0), seg=8)   # 桶口塞
    for h in (0.15, 0.77):
        lat(a, [(0.236, h - 0.02), (0.243, h - 0.02), (0.243, h + 0.02), (0.236, h + 0.02)], DARK, o, (0, 1, 0), seg=24)
        pb(a, -2.86, -2.74, o[1] + h - 0.02, o[1] + h + 0.02, 0.95, 1.38, bevel=0.004)
    # 发动机舱侧面的进气格栅：底板 + 四边框 + 斜百叶
    hb(a, -2.04, -1.26, 0.51, 0.97, 1.44, 1.462, DARK)
    for y0, y1 in ((0.50, 0.53), (0.95, 0.98)):
        pb(a, -2.05, -1.25, y0, y1, 1.44, 1.49, bevel=0.003)
    for x0, x1 in ((-2.05, -2.02), (-1.28, -1.25)):
        pb(a, x0, x1, 0.53, 0.95, 1.44, 1.49, bevel=0.003)
    for i in range(10):
        a.box((-1.975 + 0.071 * i, 0.74, 1.474), (0.06, 0.42, 0.005), PAINT, bevel=0, rot=(0, -28, 0), smooth=30.0)
    a.cyl((-1.18, 0.75, 1.44), (-1.18, 0.75, 1.478), 0.05, PAINT, seg=12)       # 加油/加水口盖


def hull(a):
    a.prism(HULL_POLY, 2 * HW, PAINT, plane="xz", bevel=0.015, seg=2)
    for s in (1, -1):
        with a.at(scale=(1, s, 1)):
            hull_side(a, s > 0)
    # 座圈(固定在车体上，上沿 z=1.50，炮塔底面从 1.52 开始，留 2 厘米缝)
    lat(a, [(1.0, 1.44), (1.0, 1.48), (0.975, 1.50), (0.90, 1.50)], PAINT, (PIVOT[0], 0, 0), (0, 0, 1), seg=40)
    # 驾驶员舱盖(左前)：圆盖 + 铰链 + 把手 + 两个潜望镜
    dx, dy = 1.68, 0.50
    lat(a, [(0.26, 1.44), (0.26, 1.472), (0.245, 1.485), (0, 1.488)], PAINT, (dx, dy, 0), (0, 0, 1), seg=24)
    pb(a, dx - 0.33, dx - 0.23, dy - 0.07, dy + 0.07, 1.44, 1.478, bevel=0.005)
    rod(a, (dx - 0.30, dy - 0.10, 1.478), (dx - 0.30, dy + 0.10, 1.478), 0.014, STEEL, seg=8)
    a.handle((dx + 0.08, dy, 1.487), 0.12, STEEL, axis="y", out=0.025, r=0.007, normal="+z")
    for y in (0.38, 0.62):
        periscope(a, 1.985, y, ROOF)
    lat(a, [(0.09, 1.44), (0.09, 1.465), (0.12, 1.475), (0.12, 1.49), (0.07, 1.505), (0, 1.508)], PAINT, (1.72, -0.50, 0), (0, 0, 1), seg=16)   # 车体通风帽
    # 首上装甲上的东西：在"原点=上沿、x 沿斜面向下、z=外法线"的坐标系里摆
    with a.at((GL_TOP[0], 0, GL_TOP[1]), rot=(0, GL_ANG, 0)):
        pb(a, 0.28, 0.294, -0.97, 0.97, -0.005, 0.075, bevel=0.003)                 # 防浪板
        for y in (-0.6, 0.0, 0.6):
            a.prism([(0.294, -0.005), (0.294, 0.06), (0.36, -0.005)], 0.012, PAINT, plane="xz", offset=y, bevel=0.002, seg=1)
        # 机枪球座(右前)
        c = Vector((0.52, -0.47, 0.035))
        lat(a, [(0.17, -0.01), (0.17, 0.025), (0.14, 0.05), (0.10, 0.05)], PAINT, (c.x, c.y, 0), (0, 0, 1), seg=24)
        a.sphere(c, 0.115, PAINT, seg=16)
        d = Vector((math.cos(math.radians(GL_ANG)), 0, math.sin(math.radians(GL_ANG))))   # 世界 +X 在这个坐标系里的方向
        rod(a, c + d * 0.08, c + d * 0.26, 0.024, DARK, seg=8)
        rod(a, c + d * 0.24, c + d * 0.42, 0.013, DARK, seg=6)
        # 备用履带板：五块横着排，两道垫条托着，一根压条压住
        cut, a.cut = a.cut, 9.0
        for i in range(5):
            with a.at((0.79, -0.16 + PITCH * i, 0.045), rot=(0, 0, 90)):
                track_link(a)
        a.cut = cut
        for x0, x1 in ((0.60, 0.63), (0.95, 0.98)):
            pb(a, x0, x1, -0.25, 0.655, -0.005, 0.03, bevel=0.003)
        pb(a, 0.775, 0.805, -0.25, 0.64, 0.092, 0.104, STEEL, bevel=0.003)
        for y0, y1 in ((-0.258, -0.235), (0.625, 0.648)):                         # 压条两头的支脚(右边那只从销耳中间的空当落到装甲上)
            pb(a, 0.765, 0.815, y0, y1, -0.005, 0.098, bevel=0.003)
    # 发动机舱盖(中间的检修盖)、车尾散热格栅
    pb(a, -2.05, -1.25, -0.42, 0.42, 1.44, 1.475, bevel=0.008)
    for y in (-0.25, 0.25):
        a.handle((-1.42, y, 1.474), 0.12, STEEL, axis="y", out=0.028, r=0.007, normal="+z")
    for x in (-1.85, -1.45):
        rod(a, (x - 0.06, -0.428, 1.474), (x + 0.06, -0.428, 1.474), 0.015, STEEL, seg=8)
    hb(a, -2.67, -2.16, -0.94, 0.94, 1.44, 1.458, DARK)
    for x0, x1 in ((-2.68, -2.65), (-2.18, -2.15)):
        pb(a, x0, x1, -0.95, 0.95, 1.44, 1.488, bevel=0.003)
    for y0, y1 in ((-0.95, -0.92), (0.92, 0.95), (-0.015, 0.015)):
        pb(a, -2.65, -2.18, y0, y1, 1.44, 1.488, bevel=0.003)
    for sy in (-1, 1):
        for i in range(12):
            y = sy * (0.055 + 0.075 * i)
            hb(a, -2.65, -2.18, y - 0.006, y + 0.006, 1.452, 1.474, PAINT)
        for x in (-2.53, -2.415, -2.30):
            hb(a, x - 0.006, x + 0.006, min(sy * 0.015, sy * 0.92), max(sy * 0.015, sy * 0.92), 1.468, 1.482, PAINT)
    # 车尾拖钩座
    pb(a, -2.80, -2.70, -0.07, 0.07, 0.62, 0.74, bevel=0.008)
    rod(a, (-2.775, -0.10, 0.68), (-2.775, 0.10, 0.68), 0.02, STEEL, seg=8)
    a.joint("seat_driver", (1.58, 0.50, 0.75))


# ------------------------------------------------------------------ 炮塔
def gun(a):
    """耳轴为原点：防盾(绕耳轴轴线的圆柱，俯仰时在炮塔开口里原地转)、炮管(根部套筒、抽烟器、炮口箍)、并列机枪。"""
    lat(a, [(0, 0), (MANTLET_R - 0.03, 0), (MANTLET_R, 0.03), (MANTLET_R, 0.77), (MANTLET_R - 0.03, 0.80), (0, 0.80)], PAINT, (0, -0.40, 0), (0, 1, 0), seg=32)
    L = BARREL_LEN
    lat(a, [(0, 0.10), (0.21, 0.10), (0.21, 0.31), (0.19, 0.37), (0.145, 0.47), (0.125, 0.74), (0.105, 0.78), (0.09, 0.80), (0.076, 3.02), (0.10, 3.06), (0.112, 3.10),
            (0.112, 3.52), (0.10, 3.56), (0.074, 3.60), (0.070, L - 0.14), (0.082, L - 0.12), (0.082, L), (0.052, L), (0.052, L - 0.22), (0, L - 0.22)],
        PAINT, (0, 0, 0), (1, 0, 0), seg=20, rings=True)
    rod(a, (0.24, -0.20, 0.06), (0.40, -0.20, 0.06), 0.018, DARK, seg=8)          # 并列机枪
    lat(a, [(0, 0.24), (0.034, 0.24), (0.034, 0.335), (0.022, 0.335), (0.022, 0.31), (0, 0.31)], PAINT, (0, 0.20, 0.10), (1, 0, 0), seg=10)   # 直瞄镜口
    a.joint("muzzle", (L, 0, 0), parent="gun")


def turret(a, yaw=0.0, pitch=0.0):
    a.joint("turret", PIVOT)
    with a.at((PIVOT[0], 0, 0), rot=(0, 0, yaw)), a.bone("turret"):
        n = 56
        rows = [[(*t_out(math.tau * k / n, s), z) for k in range(n)] for s, z in [(0.5, T_RINGS[0][1])] + T_RINGS + [(0.42, T_ROOF + 0.008), (0.18, T_ROOF + 0.012)]]
        loft(a, rows, PAINT)
        for sy in (-1, 1):                               # 防盾两侧的耳轴护颊
            a.span(0.62, 1.12, min(sy * 0.41, sy * 0.55), max(sy * 0.41, sy * 0.55), 1.72, 2.24, PAINT, bevel=0.03, seg=2)
        # 指挥塔：塔座、一圈观察镜、舱盖、铰链、把手
        cx, cy = CUPOLA
        lat(a, [(0.33, 2.36), (0.33, 2.42), (0.30, 2.45), (0.30, 2.545), (0.285, 2.56), (0, 2.56)], PAINT, (cx, cy, 0), (0, 0, 1), seg=28)
        lat(a, [(0.262, 2.552), (0.262, 2.580), (0.22, 2.605), (0, 2.615)], PAINT, (cx, cy, 0), (0, 0, 1), seg=28)
        for ang in (-110, -66, -22, 22, 66, 110):
            with a.at((cx, cy, 2.50), rot=(0, 0, ang)):
                pb(a, 0.27, 0.325, -0.06, 0.06, -0.028, 0.028, bevel=0.005)
                a.span(0.30, 0.331, -0.045, 0.045, -0.014, 0.014, OPTIC, bevel=0.002, seg=1)
        pb(a, cx - 0.33, cx - 0.22, cy - 0.07, cy + 0.07, 2.555, 2.598, bevel=0.005)
        rod(a, (cx - 0.30, cy - 0.10, 2.598), (cx - 0.30, cy + 0.10, 2.598), 0.014, STEEL, seg=8)
        a.handle((cx + 0.08, cy, 2.609), 0.13, STEEL, axis="y", out=0.028, r=0.007, normal="+z")
        # 装填手舱盖
        lx, ly = LOADER
        lat(a, [(0.27, 2.385), (0.27, 2.425), (0.255, 2.44), (0, 2.445)], PAINT, (lx, ly, 0), (0, 0, 1), seg=24)
        pb(a, lx - 0.07, lx + 0.07, ly + 0.22, ly + 0.31, 2.37, 2.428, bevel=0.005)
        rod(a, (lx - 0.10, ly + 0.275, 2.428), (lx + 0.10, ly + 0.275, 2.428), 0.014, STEEL, seg=8)
        a.handle((lx, ly - 0.10, 2.443), 0.13, STEEL, axis="x", out=0.028, r=0.007, normal="+z")
        # 观察镜：炮手(右前)、装填手(左前)
        periscope(a, 0.40, -0.38, T_ROOF, w=0.16, d=0.10, h=0.10)
        periscope(a, 0.22, 0.44, T_ROOF, ang=20)
        # 通风帽、天线
        lat(a, [(0.11, 2.39), (0.11, 2.43), (0.15, 2.44), (0.15, 2.465), (0.10, 2.49), (0, 2.495)], PAINT, (-0.72, -0.02, 0), (0, 0, 1), seg=18)
        ant = (-0.62, 0.38)
        lat(a, [(0.05, 2.39), (0.05, 2.42), (0.03, 2.46), (0.022, 2.52), (0, 2.52)], PAINT, (ant[0], ant[1], 0), (0, 0, 1), seg=12)
        rod(a, (ant[0], ant[1], 2.515), (ant[0], ant[1], 2.60), 0.014, DARK, seg=8)
        a.cyl((ant[0], ant[1], 2.595), (ant[0], ant[1], 3.50), 0.006, DARK, r2=0.003, seg=6, bevel=0.0005)
        # 吊环(四个)、两侧扶手
        for deg in (40, 140, -140, -40):
            x, y = t_out(math.radians(deg), 0.84)
            with a.at((x, y, 2.245), rot=(0, 0, deg + 90)):
                a.tube([(-0.045, 0, -0.03), (-0.045, 0, 0.055), (0.045, 0, 0.055), (0.045, 0, -0.03)], 0.011, PAINT, seg=6, fillet=0.03)
        for sg in (1, -1):
            pts = []
            for k in range(9):
                phi = sg * math.radians(52 + 76 * k / 8)
                x, y = t_out(phi, 1.0)
                d = math.hypot(x, y)
                pts.append((x * (1 + 0.055 / d), y * (1 + 0.055 / d), 1.80))
                if k in (0, 4, 8):
                    x0, y0 = t_out(phi, 0.97)
                    rod(a, (x0, y0, 1.80), pts[-1], 0.010, PAINT)
            a.tube(pts, 0.011, PAINT, seg=6)
        # 炮塔尾部捆的帆布卷：托板、帆布、两道绑带
        lat(a, [(0, 0), (0.09, 0), (0.105, 0.02), (0.108, 0.30), (0.10, 0.5), (0.108, 0.72), (0.105, 0.98), (0.09, 1.0), (0, 1.0)], CANVAS, (-1.41, -0.50, 1.79), (0, 1, 0), seg=16)
        for y in (-0.28, 0.28):
            lat(a, [(0.109, -0.018), (0.117, -0.018), (0.117, 0.018), (0.109, 0.018)], DARK, (-1.41, y, 1.79), (0, 1, 0), seg=16)
            pb(a, -1.50, -1.22, y - 0.02, y + 0.02, 1.655, 1.685, bevel=0.004)
        # 乘员定位骨骼(跟炮塔转)
        a.joint("seat_passenger_1", (0.35, -0.40, 1.25), parent="turret")      # 炮手
        a.joint("seat_passenger_2", (cx + 0.02, cy, 1.50), parent="turret")    # 车长
        a.joint("seat_passenger_3", (lx, ly, 1.30), parent="turret")           # 装填手
        a.joint("gun", TRUN, parent="turret")
        with a.at(TRUN, rot=(0, -pitch, 0)), a.bone("gun"):
            gun(a)


# ------------------------------------------------------------------ 登记
@prop(NAME, "sample_vehicle", keep_origin=True)
def tank(a, pose=(0.0, 0.0)):
    """中型坦克。pose=(炮塔方位角, 炮管仰角)度，只给预览核对转动用，导出时是 (0, 0)。"""
    turret(a, *pose)
    hull(a)
    running_gear(a)
    tracks(a)
    RIG["built"] = tuple(pose) == (0.0, 0.0)


@prop("SM_Tank_Medium_Lamps", "sample_static", keep_origin=True, nanite=False)
def tank_lamps(a):
    """灯罩：两个前大灯(Head)、两个尾灯(Tail)，嵌在车身的灯碗口里。"""
    a.no_hit()
    for s in (1, -1):
        with a.at(scale=(1, s, 1)):
            lamp_lens(a, HEAD_C, 1, HEAD_R, HEAD_D, "Head")
            lamp_lens(a, TAIL_C, -1, TAIL_R, TAIL_D, "Tail")


# ------------------------------------------------------------------ 配套数据(make_props.py 退出时写)
def _patch_glb(path):
    """给 track_* 骨骼补旋转：建模坐标里绕 +Y 转 θ = glTF 坐标(x, z, -y)里绕 +Z 转 -θ。骨骼都直接挂在 root(原点、无旋转)下。"""
    data = open(path, "rb").read()
    jlen = struct.unpack_from("<I", data, 12)[0]
    js = json.loads(data[20:20 + jlen])
    blob = bytearray(data[20 + jlen + 8:])
    skin = js["skins"][0]
    acc = js["accessors"][skin["inverseBindMatrices"]]
    base = js["bufferViews"][acc["bufferView"]]["byteOffset"] + acc.get("byteOffset", 0)
    count = 0
    for j, index in enumerate(skin["joints"]):
        node = js["nodes"][index]
        if not node["name"].startswith("track_"):
            continue
        th = math.radians(LINK_POSES[int(node["name"][-2:])][2])
        c, s = math.cos(th), math.sin(th)
        node["rotation"] = [0.0, 0.0, -math.sin(th / 2), math.cos(th / 2)]
        t = node["translation"]
        rt = [[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]            # R = [[c, s, 0], [-s, c, 0], [0, 0, 1]] 的转置
        ti = [-(rt[i][0] * t[0] + rt[i][1] * t[1] + rt[i][2] * t[2]) for i in range(3)]
        m = [rt[0][0], rt[1][0], rt[2][0], 0.0, rt[0][1], rt[1][1], rt[2][1], 0.0, rt[0][2], rt[1][2], rt[2][2], 0.0, ti[0], ti[1], ti[2], 1.0]   # 列主序
        struct.pack_into("<16f", blob, base + 64 * j, *m)
        count += 1
    text = json.dumps(js).encode()
    text += b" " * ((4 - len(text) % 4) % 4)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 28 + len(text) + len(blob)) + struct.pack("<II", len(text), 0x4E4F534A) + text + struct.pack("<II", len(blob), 0x004E4942) + bytes(blob))
    return count


def _finish_rig():
    if os.path.basename(sys.argv[0]) != "make_props.py" or not RIG.get("built") or len(sys.argv) < 2:
        return
    out = sys.argv[1]
    glb, catalog = os.path.join(out, NAME + ".glb"), os.path.join(out, "props.json")
    if not (os.path.exists(glb) and os.path.exists(catalog)):
        return
    report = json.load(open(catalog))
    info = report.get(NAME)
    if not info:
        return
    patched = _patch_glb(glb)
    cm = lambda v: [round(x * 100.0, 2) for x in v]
    joints = {j["name"]: j["pos"] for j in info["joints"]}          # 已经是 UE 轴向(y 取反)，米
    bounds = info["bone_bounds"]
    # 三个碰撞盒(UE 轴向，米)：车体含行走机构、底面抬到车底；炮塔=炮塔骨骼上的几何(不算天线)；炮管=防盾前沿到炮口
    tb = bounds["turret"]
    gx0, gx1 = PIVOT[0] + TRUN[0] + MANTLET_R, PIVOT[0] + TRUN[0] + BARREL_LEN
    boxes = {
        "root": ([min(info["min"][0], bounds["root"][0][0]), -1.60, BELLY], [bounds["root"][1][0], 1.60, 1.50]),
        "turret": (tb[0], [tb[1][0], tb[1][1], 2.63]),
        "gun": ([gx0, -0.115, TRUN[2] - 0.115], [gx1, 0.115, TRUN[2] + 0.115]),
    }
    rig = {
        "collision": {k: {"center": [round((lo[i] + hi[i]) * 50.0, 1) for i in range(3)], "half_extent": [round((hi[i] - lo[i]) * 50.0, 1) for i in range(3)]} for k, (lo, hi) in boxes.items()},
        "bones": {n: cm(p) for n, p in joints.items() if not n.startswith("track")},
        "wheels": [{"bone": n, "position": cm(joints[n]), "radius": round(r * 100.0, 2)} for n, r in RIG["wheels"]],
        "track_links_per_side": LINKS, "track_stride": STRIDE, "track_link_pitch": round(PITCH * 100.0, 3),
        "bbox": {"min": [round(v * 100.0, 1) for v in info["min"]], "max": [round(v * 100.0, 1) for v in info["max"]]},
        "body_bbox": {"min": [round(v * 100.0, 1) for v in bounds["root"][0]], "max": [round(v * 100.0, 1) for v in bounds["root"][1]]},
        "materials": info["materials"],
    }
    json.dump(rig, open(os.path.join(out, "rig.json"), "w", encoding="utf-8"), indent=1)
    info["physics"] = [{"bone": k, "min": [round(v, 4) for v in lo], "max": [round(v, 4) for v in hi], "follow": k != "root"} for k, (lo, hi) in boxes.items()]
    json.dump(report, open(catalog, "w"), indent=1, sort_keys=True)
    print("tank rig: %d track bones rotated, idler x=%.4f, loop %.4f m = %d x %.4f, tooth phase %.2f deg -> rig.json, props.json physics" % (
        patched, IDLER_X, LOOP_LENGTH, LINKS, LOOP_LENGTH / LINKS, TOOTH_PHASE))


atexit.register(_finish_rig)
