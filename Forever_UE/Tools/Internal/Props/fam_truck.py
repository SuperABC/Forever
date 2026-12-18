# 卡车和公交：5 款中型卡车(共用同一个平头驾驶室和两轴底盘，换上装) + 1 款城市公交，每辆一个骨骼网格 SKM_<名字> 和一个灯罩网格 SM_<名字>_Lamps。
# 坐标(米)：车头朝 +X，+Y 是左侧(左舵，司机在 +Y)，轮底 z=0，原点在车身包围盒中心的地面投影。
# 建模时先用"造车坐标"(前轴中心 x=0)，最后整体沿 X 平移到包围盒中心；同一底盘的 5 款卡车平移量相同，所以轮骨坐标也相同。
# 骨骼：root + Phys_Wheel_FL/FR/BL/BR(在轮心；后轴双胎两个轮子绑同一根，骨骼在两胎中间) + 座位定位骨骼(没有部件)。其余全部绑 root。
# 不许叠层：朝向相同又互相盖住的两个面至少隔 5 毫米(贴在面上的件一律做成凸出 6 毫米以上的实体块)，用 asset_work/coplanar.py 检查。
# 调试：环境变量 TRUCK_DEBUG=noglass,noroof 可以去掉玻璃/车顶看内饰(只影响预览，出成品时不要设)。
import math
import os

import bmesh
from mathutils import Matrix, Vector

from flib import facing, frame, rounded_rect
from props import prop

DEBUG = os.environ.get("TRUCK_DEBUG", "")
GLASS = "VehicleGlass"
TAU = 2 * math.pi


# ------------------------------------------------------------------ 公用小工具
class cut:
    """with cut(a, 间距): 里面的大面按这个间距切(默认 0.16 太密，车身大板用不着)。"""

    def __init__(self, a, v):
        self.a, self.v = a, v

    def __enter__(self):
        self.old, self.a.cut = self.a.cut, self.v

    def __exit__(self, *_):
        self.a.cut = self.old


def mirror(a, s):
    """with mirror(a, -1): 里面的部件关于 XZ 平面镜像(右侧)。"""
    return a.at(scale=(1, s, 1))


def sb(a, x0, x1, y0, y1, z0, z1, mat, bevel=0.004, **kw):
    """小件用的倒角盒(倒角只切一段，省面)。"""
    a.span(min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), min(z0, z1), max(z0, z1), mat, bevel=bevel, seg=1, **kw)


def arc(cx, cz, r, a0, a1, n):
    """圆弧上的点(度)。"""
    return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cz + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def loft(a, rings, mat, closed=False, caps=True, smooth=40.0):
    """一串等点数的环连成皮。closed=首尾相接；caps=两头封口。"""
    rows = [[Vector(p) for p in r] for r in rings]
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
            for l in f.loops:
                l[uv].uv = (l.vert.co.y + ou, l.vert.co.z + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, smooth)


def nut(a, c, axis, r, h, mat="Steel"):
    """六角螺母/螺栓头(18 个三角形)。"""
    a.lathe([(r, 0), (r, h), (0, h)], mat, seg=6, matrix=frame(c, axis), smooth=20, rings=False)


def lens(a, c, w, h, face, mat, depth=0.008):
    """灯罩：朝 face 的一小块(正面 + 四个侧面，没有背面)。c=正面中心，w=横向宽，h=另一个方向的高。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    q = [(-w / 2, -h / 2), (w / 2, -h / 2), (w / 2, h / 2), (-w / 2, h / 2)]
    F = [bm.verts.new((0, y, z)) for y, z in q]
    B = [bm.verts.new((-depth, y * 1.04, z * 1.04)) for y, z in q]
    bm.faces.new(F)
    for i in range(4):
        j = (i + 1) % 4
        bm.faces.new([B[i], B[j], F[j], F[i]])
    for f in bm.faces:
        for l in f.loops:
            l[uv].uv = (l.vert.co.y, l.vert.co.z)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bm.faces[0].normal.x < 0 if bm.faces.ensure_lookup_table() is None else False:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    a.merge(bm, mat, 30.0, Matrix.Translation(c) @ facing(face))


# ------------------------------------------------------------------ 轮子(绕 axis 的旋转体，axis 指向车外)
def tire(a, c, axis, R, W, seg=24, grooves=True):
    h, Rr = W / 2, R * 0.60
    side = [(Rr - 0.012, h - 0.055), (Rr + 0.035, h - 0.012), (R * 0.82, h), (R - 0.05, h - 0.005), (R - 0.014, h - 0.028), (R, h - 0.05)]
    prof = [(r, -z) for r, z in side]
    if grooves:
        for g in (-0.04, 0.04):
            prof += [(R, g - 0.014), (R - 0.014, g - 0.007), (R - 0.014, g + 0.007), (R, g + 0.014)]
    prof += [(r, z) for r, z in reversed(side)]
    a.lathe(prof, "Rubber", seg=seg, matrix=frame(c, axis), smooth=50, rings=False)


def rim_front(a, c, axis, R, W, mat, seg=24):
    """前轮外侧：浅轮辋 + 凸出的轮毂 + 一圈螺母。"""
    h, Rr, k = W / 2, R * 0.60, R / 0.45
    m = frame(c, axis)
    a.lathe([(Rr + 0.030, h - 0.040), (Rr + 0.030, h - 0.008), (Rr + 0.018, h - 0.003), (Rr + 0.004, h - 0.012), (Rr - 0.02, h - 0.04), (Rr - 0.035, h - 0.095),
             (0.125 * k, h - 0.105), (0.115 * k, h - 0.01), (0.085 * k, h + 0.025), (0, h + 0.03)], mat, seg=seg, matrix=m, smooth=40, rings=False)
    for i in range(10):
        t = TAU * i / 10
        nut(a, m @ Vector((0.168 * k * math.cos(t), 0.168 * k * math.sin(t), h - 0.103)), axis, 0.016, 0.03)


def rim_deep(a, c, axis, R, W, mat, seg=24):
    """后轴外侧轮：深碟形轮辋，半轴头在碟底伸出来。"""
    h, Rr, k = W / 2, R * 0.60, R / 0.45
    m = frame(c, axis)
    a.lathe([(Rr + 0.030, h - 0.040), (Rr + 0.030, h - 0.008), (Rr + 0.018, h - 0.003), (Rr + 0.004, h - 0.012), (Rr - 0.015, h - 0.04), (Rr - 0.03, -h + 0.075),
             (0.20 * k, -h + 0.05), (0.125 * k, -h + 0.05), (0.115 * k, -h + 0.17), (0.085 * k, -h + 0.20), (0, -h + 0.205)], mat, seg=seg, matrix=m, smooth=40, rings=False)
    for i in range(10):
        t = TAU * i / 10
        nut(a, m @ Vector((0.165 * k * math.cos(t), 0.165 * k * math.sin(t), -h + 0.052)), axis, 0.016, 0.03)


def rim_back(a, c, axis, R, W, mat="TruckChassis", seg=20):
    """轮子朝车里的一面：轮辋内侧 + 制动鼓。"""
    h, Rr, k = W / 2, R * 0.60, R / 0.45
    a.lathe([(0, -h + 0.02), (0.19 * k, -h + 0.02), (0.20 * k, -h + 0.10), (Rr - 0.02, -h + 0.10), (Rr + 0.004, -h + 0.012), (Rr + 0.03, -h + 0.003), (Rr + 0.03, -h + 0.04)],
            mat, seg=seg, matrix=frame(c, axis), smooth=40, rings=False)


def wheel(a, c, s, R, W, rim, kind):
    """kind: front(单胎) / outer(双胎外侧) / inner(双胎内侧)。s=+1 左侧。"""
    axis = (0, s, 0)
    if kind == "inner":
        tire(a, c, axis, R, W, seg=20, grooves=False)
        rim_back(a, c, axis, R, W)
        return
    tire(a, c, axis, R, W)
    if kind == "front":
        rim_front(a, c, axis, R, W, rim)
        rim_back(a, c, axis, R, W)
    else:
        rim_deep(a, c, axis, R, W, rim)


# ------------------------------------------------------------------ 内饰公用件
def soft_seat(a, x, y, z0, mat, back_h=0.62, width=0.48):
    """司机/副驾的软座：底座(z0 起) + 坐垫 + 靠背 + 头枕。返回坐垫上表面高度。"""
    sb(a, x - 0.19, x + 0.21, y - 0.19, y + 0.19, z0, z0 + 0.20, "PlasticBlack", bevel=0.02)       # 减震底座
    sb(a, x - 0.22, x + 0.24, y - 0.21, y + 0.21, z0 + 0.17, z0 + 0.215, "PlasticDark", bevel=0.012)
    zc = z0 + 0.215
    a.cushion((x + 0.03, y, zc + 0.055), (0.50, width, 0.12), mat, puff=0.018, round_=0.04, wrinkle=0.002, res=0.09)
    a.cushion((x - 0.235, y, zc + 0.08 + back_h / 2), (0.11, width - 0.02, back_h), mat, puff=0.015, round_=0.04, wrinkle=0.002, rot=(0, -10, 0), res=0.09)
    top = zc + 0.08 + back_h
    a.rod((x - 0.29, y - 0.06, top - 0.04), (x - 0.305, y - 0.06, top + 0.08), 0.007, "Steel", seg=6)
    a.rod((x - 0.29, y + 0.06, top - 0.04), (x - 0.305, y + 0.06, top + 0.08), 0.007, "Steel", seg=6)
    with a.at((x - 0.315, y, top + 0.13), rot=(0, -10, 0)):
        a.span(-0.045, 0.045, -0.135, 0.135, -0.085, 0.085, mat, bevel=0.03, seg=2)                 # 头枕
    sb(a, x - 0.05, x + 0.05, y - 0.27, y - 0.235, zc + 0.01, zc + 0.14, "PlasticBlack", bevel=0.01)   # 安全带锁扣座
    sb(a, x - 0.02, x + 0.02, y - 0.262, y - 0.243, zc + 0.14, zc + 0.19, "PlasticRed", bevel=0.004)
    return zc + 0.115


def steering(a, c, tilt, r, col):
    """方向盘：c=盘心，tilt=盘面轴线从竖直往后仰的角度(度)，r=盘半径，col=转向柱长。"""
    with a.at(c, rot=(0, -tilt, 0)):
        a.tube([(r * math.cos(TAU * i / 18), r * math.sin(TAU * i / 18), 0) for i in range(18)], 0.016, "PlasticBlack", seg=8, closed=True)
        a.cyl((0, 0, -0.045), (0, 0, 0.012), 0.06, "PlasticBlack", seg=14, bevel=0.01)
        for ang in (0, 180, 270):
            t = math.radians(ang)
            with a.at((0, 0, -0.012), rot=(0, 0, ang)):
                sb(a, 0.04, r - 0.008, -0.02, 0.02, -0.008, 0.008, "PlasticDark", bevel=0.005)
        a.cyl((0, 0, -col), (0, 0, -0.04), 0.035, "PlasticBlack", seg=10)
        a.rod((0, 0.03, -0.09), (0.02, 0.19, -0.075), 0.008, "PlasticBlack", seg=6)       # 灯光/雨刷拨杆
        a.rod((0, -0.03, -0.09), (0.02, -0.19, -0.075), 0.008, "PlasticBlack", seg=6)


# ================================================================== 中型卡车：共用尺寸(造车坐标，前轴中心 x=0)
T_R, T_W = 0.45, 0.26            # 轮半径、胎宽
T_WB = 3.90                      # 轴距
T_YF = 0.95                      # 前轮中心 y
T_YRO, T_YRI = 1.04, 0.73        # 后轴外胎、内胎中心 y
T_YR = (T_YRO + T_YRI) / 2       # 后轮骨骼 y
T_XF, T_XR = 1.328, -5.826       # 最前(前牌照)、最后(后防护栏反光块)
T_SHIFT = -(T_XF + T_XR) / 2     # 造车坐标 -> 成品坐标的平移
CW = 1.10                        # 驾驶室半宽
CXF, CXB = 1.25, -0.65           # 驾驶室前脸、后围
ZFL = 1.05                       # 驾驶室地板面
ZBELT, ZWT = 1.615, 2.40         # 腰线、车窗上沿
ZRF = 2.58                       # 车顶
ARCH = 0.54                      # 前轮拱半径
BX0, BX1 = -0.80, -5.78          # 上装前端、后端
BW = 1.20                        # 上装半宽
BZ = 1.00                        # 上装底面
SEAT_Y = 0.60                    # 座椅中心 y
LAMP_HEAD = dict(x=1.265, y=0.775, z=1.00, w=0.19, h=0.21)      # 大灯反光碗正面(灯罩再凸出 6 毫米)
LAMP_TAIL = dict(x=-5.808, z=0.83, h=0.13, tail=(1.005, 0.17), red=(0.825, 0.15))


def apillar_x(z):
    """A 柱中心线(也是风挡玻璃所在的斜面)在高度 z 处的 x。"""
    return 1.18 - 0.2414 * (z - 1.58)


def truck_wheels(a, rim="MetalWhite"):
    for n, s in (("FL", 1), ("FR", -1)):
        a.joint("Phys_Wheel_" + n, (0, s * T_YF, T_R))
        with a.bone("Phys_Wheel_" + n):
            wheel(a, (0, s * T_YF, T_R), s, T_R, T_W, rim, "front")
    for n, s in (("BL", 1), ("BR", -1)):
        a.joint("Phys_Wheel_" + n, (-T_WB, s * T_YR, T_R))
        with a.bone("Phys_Wheel_" + n):
            wheel(a, (-T_WB, s * T_YRO, T_R), s, T_R, T_W, rim, "outer")
            wheel(a, (-T_WB, s * T_YRI, T_R), s, T_R, T_W, rim, "inner")


def cab_side(a, paint):
    """驾驶室一侧(按左侧写，右侧镜像)：翼子板、踏步、车门、A 柱、后侧围、后视镜。"""
    yo, yi = CW, CW - 0.045
    # 门槛以下：翼子板 + 轮拱，前面给踏步留缺口
    s0 = math.degrees(math.asin((0.62 - T_R) / ARCH))
    poly = [(CXB, 1.043), (1.09, 1.043), (1.09, 0.90), (0.60, 0.90), (0.60, 0.62)] + arc(0, T_R, ARCH, s0, 180 - s0, 14) + [(CXB, 0.62)]
    a.prism(poly, 0.045, paint, plane="xz", offset=yo - 0.0225, bevel=0.004)
    a.tube([(x, yo - 0.005, z) for x, z in arc(0, T_R, ARCH + 0.007, s0 - 4, 184 - s0, 16)], None, "PlasticBlack", flat=(0.06, 0.03))       # 轮眉
    for x in (-0.585, 0.565):                                                                   # 轮舱前后壁
        sb(a, x, x + 0.02, 0.50, yi + 0.01, 0.60, 1.01, "PlasticBlack")
    sb(a, -0.612, -0.60, 0.62, yo - 0.02, 0.24, 0.62, "Rubber", bevel=0.003)                    # 前轮挡泥胶皮
    # 踏步：两级防滑踏板 + 背板 + 侧板
    sb(a, 0.60, 1.10, yo - 0.31, yo - 0.28, 0.36, 0.93, "PlasticBlack")
    sb(a, 0.62, 1.08, yo - 0.28, yo - 0.005, 0.37, 0.40, "GrilleDark", bevel=0.006)
    sb(a, 0.62, 1.08, yo - 0.28, yo - 0.03, 0.67, 0.70, "GrilleDark", bevel=0.006)
    for x in (0.60, 1.08):
        sb(a, x, x + 0.02, yo - 0.28, yo - 0.01, 0.36, 0.72, "PlasticBlack")
    # 车门：下半截门板 + 窗框 + 玻璃 + 三角窗立柱
    with cut(a, 0.45):
        a.span(-0.215, 1.075, yi, yo, 1.058, ZBELT, paint, bevel=0.006, seg=1)
    A, B, C, D = (-0.19, 1.642), (1.05, 1.642), (1.05 - 0.2427 * (ZWT - 1.642), ZWT), (-0.19, ZWT)
    a.tube([(x, yo - 0.0225, z) for x, z in (A, B, C, D)], None, paint, flat=(0.045, 0.05), closed=True, fillet=0.045)
    if "noglass" not in DEBUG:
        a.prism([A, B, C, D], 0.008, GLASS, plane="xz", offset=yo - 0.022, bevel=0)
    sb(a, 0.70, 0.725, yo - 0.04, yo - 0.005, 1.665, ZWT - 0.023, "PlasticBlack", bevel=0.003)
    sb(a, -0.20, 1.06, yo - 0.01, yo + 0.012, 1.20, 1.25, "PlasticBlack", bevel=0.005)          # 防擦条
    sb(a, -0.17, 0.0, yo - 0.01, yo + 0.007, 1.40, 1.50, "PlasticBlack", bevel=0.004)           # 门把手
    sb(a, -0.155, -0.015, yo, yo + 0.03, 1.435, 1.465, "Chrome", bevel=0.008)
    a.cyl((0.04, yo - 0.005, 1.45), (0.04, yo + 0.008, 1.45), 0.012, "Steel", seg=8)
    # 门洞四周的黑胶条(门缝里露出来的就是它)
    sb(a, -0.228, 1.088, yo - 0.058, yo - 0.02, 1.035, 1.065, "Rubber", bevel=0.002)
    sb(a, -0.236, -0.206, yo - 0.058, yo - 0.02, 1.04, 2.44, "Rubber", bevel=0.002)
    sb(a, -0.228, 0.90, yo - 0.058, yo - 0.02, 2.418, 2.448, "Rubber", bevel=0.002)
    sb(a, 1.068, 1.096, yo - 0.058, yo - 0.02, 1.04, 1.64, "Rubber", bevel=0.002)
    a.tube([(1.085, yo - 0.039, 1.60), (0.883, yo - 0.039, 2.435)], None, "Rubber", flat=(0.038, 0.03))
    # A 柱(圆管，正好落在前脸圆角上) + 柱和车门之间的填板
    a.tube([(apillar_x(1.56), yo - 0.06, 1.56), (apillar_x(2.46), yo - 0.06, 2.46)], 0.055, paint, seg=10)
    a.prism([(1.098, 1.60), (apillar_x(1.60), 1.60), (apillar_x(2.44), 2.44), (0.894, 2.44)], 0.03, paint, plane="xz", offset=yo - 0.03, bevel=0.003)
    # 后侧围 + 上车扶手 + 进气格栅
    with cut(a, 0.45):
        a.span(CXB, -0.228, yi, yo, 1.058, 2.44, paint, bevel=0.006, seg=1)
    sb(a, CXB + 0.012, -0.24, yo - 0.01, yo + 0.012, 1.20, 1.25, "PlasticBlack", bevel=0.005)
    a.handle((-0.32, yo, 1.80), 0.55, "PlasticBlack", axis="z", out=0.045, r=0.012, normal="+y")
    sb(a, -0.60, -0.40, yo - 0.01, yo + 0.008, 1.34, 1.58, "GrilleDark", bevel=0.004)
    # 内饰板：门内板 + 扶手 + 内拉手，后侧围内衬
    sb(a, -0.20, 1.05, yo - 0.08, yo - 0.05, 1.07, 1.61, "PlasticGrey", bevel=0.01)
    sb(a, -0.05, 0.48, yo - 0.14, yo - 0.07, 1.40, 1.45, "PlasticDark", bevel=0.012)
    a.handle((0.62, yo - 0.08, 1.50), 0.14, "PlasticBlack", axis="x", out=0.03, r=0.009, normal="-y")
    sb(a, 0.30, 0.90, yo - 0.105, yo - 0.07, 1.10, 1.24, "PlasticDark", bevel=0.01)             # 储物格
    sb(a, CXB + 0.04, -0.235, yo - 0.08, yo - 0.05, 1.065, 2.40, "PlasticGrey", bevel=0.01)
    # 后视镜：C 形支架 + 主镜 + 下面的广角镜
    my = yo + 0.20
    a.tube([(1.10, yo - 0.01, 2.26), (1.16, my, 2.26), (1.16, my, 1.70), (1.10, yo - 0.01, 1.70)], 0.014, "PlasticBlack", seg=8, fillet=0.05)
    sb(a, 1.13, 1.19, my - 0.10, my + 0.10, 1.88, 2.24, "PlasticBlack", bevel=0.02)
    sb(a, 1.122, 1.15, my - 0.085, my + 0.085, 1.90, 2.22, "Mirror", bevel=0.003)
    sb(a, 1.135, 1.19, my - 0.09, my + 0.09, 1.71, 1.85, "PlasticBlack", bevel=0.02)
    sb(a, 1.127, 1.15, my - 0.075, my + 0.075, 1.725, 1.835, "Mirror", bevel=0.003)


def truck_cab(a, paint, bumper="PlasticDark"):
    """平头驾驶室外壳(共用)。"""
    for s in (1, -1):
        with mirror(a, s):
            cab_side(a, paint)
    yc = CW - 0.025
    # 前脸：绕过两个圆角的一圈板，上面是格栅、检修盖、大灯座
    with cut(a, 0.5):
        a.tube([(1.095, yc, 1.1925), (1.225, yc, 1.1925), (1.225, -yc, 1.1925), (1.095, -yc, 1.1925)], None, paint, flat=(0.05, 0.785), fillet=0.10)
    sb(a, 1.24, 1.257, -0.56, 0.56, 0.88, 1.17, "GrilleDark", bevel=0.005)
    for z in (0.94, 1.02, 1.10):
        sb(a, 1.248, 1.268, -0.54, 0.54, z - 0.012, z + 0.012, "PlasticBlack", bevel=0.004)
    sb(a, 1.24, 1.262, -0.24, 0.24, 1.195, 1.235, "Chrome", bevel=0.006)                       # 格栅上沿的亮条(不放标志)
    with cut(a, 0.6):
        a.span(1.24, 1.258, -0.96, 0.96, 1.27, 1.555, paint, bevel=0.008, seg=1)                # 前检修盖
    sb(a, 1.212, 1.262, -0.99, 0.99, 1.565, 1.60, "PlasticBlack", bevel=0.006)                   # 风挡下沿的黑色通风罩
    for s in (1, -1):
        with mirror(a, s):
            sb(a, 1.24, 1.258, 0.63, 0.97, 0.87, 1.13, "PlasticBlack", bevel=0.01)              # 大灯座
            h = LAMP_HEAD
            sb(a, 1.25, h["x"], h["y"] - h["w"] / 2, h["y"] + h["w"] / 2, h["z"] - h["h"] / 2, h["z"] + h["h"] / 2, "Chrome", bevel=0.004)
            sb(a, 1.25, 1.265, 0.885, 0.955, 0.895, 1.105, "PlasticOrange", bevel=0.004)        # 转向灯
            a.lathe([(0.058, 0.0), (0.058, 0.056), (0.041, 0.056)], "PlasticBlack", seg=12, matrix=frame((1.27, 0.70, 0.60), (1, 0, 0)), rings=False)   # 雾灯圈
            a.cyl((1.28, 0.70, 0.60), (T_XF, 0.70, 0.60), 0.042, "Chrome", seg=12)
            sb(a, 1.20, 1.30, 0.30, 0.62, 0.775, 0.79, "GrilleDark", bevel=0.004)               # 保险杠上面的防滑踏板
    # 保险杠 + 空白牌照 + 拖车钩
    with cut(a, 0.5):
        a.tube([(1.10, CW - 0.02, 0.60), (1.285, CW - 0.02, 0.60), (1.285, -(CW - 0.02), 0.60), (1.10, -(CW - 0.02), 0.60)], None, bumper, flat=(0.07, 0.36), fillet=0.12)
    sb(a, 1.31, T_XF, -0.22, 0.22, 0.52, 0.66, "PlasticWhite", bevel=0.003)
    sb(a, 1.31, 1.326, -0.46, -0.30, 0.46, 0.53, "PlasticBlack", bevel=0.006)                   # 进气口
    sb(a, 1.31, 1.326, 0.30, 0.46, 0.46, 0.53, "PlasticBlack", bevel=0.006)
    a.tube([(1.29, -0.40, 0.70), (1.319, -0.40, 0.70), (1.319, -0.34, 0.70), (1.29, -0.34, 0.70)], 0.009, "MetalYellow", seg=6, fillet=0.015)
    # 风挡 + 雨刷
    z0, z1 = 1.585, 2.45
    L = math.hypot(apillar_x(z1) - apillar_x(z0), z1 - z0)
    tilt = math.degrees(math.atan2(apillar_x(z1) - apillar_x(z0), z1 - z0))
    with a.at((apillar_x(z0), 0, z0), rot=(0, tilt, 0)):
        if "noglass" not in DEBUG:
            with cut(a, 0.5):
                a.span(-0.004, 0.004, -(CW - 0.07), CW - 0.07, 0, L, GLASS, bevel=0.001, seg=1)
        for yp, yb in ((0.50, 0.12), (-0.38, -0.76)):
            a.cyl((0.0, yp, 0.0), (0.035, yp, 0.0), 0.016, "PlasticBlack", seg=8)
            a.rod((0.028, yp, 0.0), (0.03, yb + 0.02, 0.085), 0.006, "PlasticBlack", seg=6)
            sb(a, 0.008, 0.024, yb - 0.30, yb + 0.30, 0.075, 0.095, "Rubber", bevel=0.003)
    # 车顶(略大一圈，像压着流水槽) + 加强筋 + 示宽灯座 + 遮阳檐
    if "noroof" not in DEBUG:
        with cut(a, 0.45):
            a.span(CXB - 0.02, 1.035, -(CW + 0.006), CW + 0.006, 2.405, ZRF, paint, bevel=0.045, seg=3)
        for y in (-0.42, 0, 0.42):
            sb(a, -0.52, 0.80, y - 0.07, y + 0.07, ZRF - 0.01, ZRF + 0.012, paint, bevel=0.008)
            sb(a, 0.86, 0.975, y - 0.055, y + 0.055, ZRF - 0.01, ZRF + 0.032, "PlasticBlack", bevel=0.008)
        with a.at((1.065, 0, 2.435), rot=(0, 14, 0)):
            sb(a, -0.10, 0.11, -(CW - 0.04), CW - 0.04, -0.011, 0.011, "PlasticBlack", bevel=0.006)
        sb(a, CXB + 0.05, 0.95, -(CW - 0.08), CW - 0.08, 2.36, 2.41, "LinenGrey", bevel=0.01)   # 顶棚内衬
        sb(a, 0.20, 0.34, -0.09, 0.09, 2.335, 2.37, "PlasticWhite", bevel=0.008)                # 顶灯
        for y in (SEAT_Y, -SEAT_Y):
            with a.at((0.90, y, 2.335), rot=(0, 20, 0)):
                sb(a, -0.07, 0.07, -0.20, 0.20, -0.009, 0.009, "PlasticGrey", bevel=0.005)      # 遮阳板
    # 后围：四块板围出后窗
    xb0, xb1, yw = CXB - 0.008, CXB + 0.034, CW - 0.012
    with cut(a, 0.5):
        a.span(xb0, xb1, -yw, yw, 1.00, 1.78, paint, bevel=0.004, seg=1)
        a.span(xb0, xb1, -yw, yw, 2.26, 2.50, paint, bevel=0.004, seg=1)
        for s in (1, -1):
            a.span(xb0, xb1, min(s * 0.48, s * yw), max(s * 0.48, s * yw), 1.78, 2.26, paint, bevel=0.004, seg=1)
    if "noglass" not in DEBUG:
        a.span(CXB + 0.008, CXB + 0.016, -0.50, 0.50, 1.76, 2.28, GLASS, bevel=0.001, seg=1)
    a.tube([(CXB - 0.004, 0.48, 1.78), (CXB - 0.004, 0.48, 2.26), (CXB - 0.004, -0.48, 2.26), (CXB - 0.004, -0.48, 1.78)], None, "Rubber", flat=(0.024, 0.03), closed=True, fillet=0.04)
    for z in (1.25, 1.55):
        sb(a, xb0 - 0.012, xb0 + 0.01, -0.95, 0.95, z - 0.03, z + 0.03, paint, bevel=0.008)     # 后围加强筋
    # 进气道(右后角) + 蘑菇头
    sb(a, CXB - 0.115, CXB - 0.025, -0.96, -0.74, 1.05, 2.32, "PlasticBlack", bevel=0.02)
    a.cyl((CXB - 0.07, -0.85, 2.30), (CXB - 0.07, -0.85, 2.40), 0.05, "PlasticBlack", seg=10)
    a.lathe([(0.0, 0.0), (0.10, 0.0), (0.105, 0.03), (0.07, 0.075), (0.0, 0.085)], "PlasticBlack", seg=12, center=(CXB - 0.07, -0.85, 2.39), rings=False)
    # 地板 + 发动机(驾驶室下面，从轮舱和车底能看到)
    with cut(a, 0.5):
        a.span(CXB + 0.01, 1.21, -(CW - 0.02), CW - 0.02, 1.00, ZFL, "TruckChassis", bevel=0.004, seg=1)
        a.span(-0.45, 0.95, -0.36, 0.36, 0.52, 0.98, "CastIron", bevel=0.03, seg=1)
    sb(a, -0.20, 0.60, -0.20, 0.20, 0.36, 0.53, "TruckChassis", bevel=0.03)                      # 油底壳
    sb(a, -1.05, -0.44, -0.19, 0.19, 0.50, 0.82, "CastIron", bevel=0.04)                         # 变速箱
    sb(a, 1.02, 1.10, -0.44, 0.44, 0.46, 0.98, "GrilleDark", bevel=0.006)                        # 水箱


def cab_interior(a, seat="TruckSeat"):
    """驾驶室内饰 + 两个座位骨骼。"""
    zm = ZFL + 0.012
    sb(a, CXB + 0.06, 1.16, -(CW - 0.09), CW - 0.09, ZFL - 0.01, zm, "Rubber", bevel=0.003)      # 脚垫
    a.span(CXB + 0.05, 0.52, -0.25, 0.25, ZFL - 0.01, 1.30, "PlasticDark", bevel=0.035, seg=2)   # 发动机罩(中间鼓包)
    a.rod((0.36, 0.08, 1.29), (0.33, 0.13, 1.56), 0.011, "Steel", seg=8)                         # 挡把
    a.sphere((0.33, 0.13, 1.585), 0.032, "PlasticBlack", seg=10)
    a.cyl((0.36, 0.08, 1.295), (0.355, 0.09, 1.36), 0.035, "Rubber", r2=0.018, seg=10)
    a.rod((0.05, -0.10, 1.30), (0.20, -0.10, 1.42), 0.012, "PlasticBlack", seg=8)                # 手刹
    sb(a, -0.30, -0.02, -0.16, 0.16, 1.29, 1.325, "PlasticBlack", bevel=0.01)                    # 杂物盘
    # 仪表台(断面沿 Y 拉通) + 仪表罩 + 中控 + 出风口
    a.prism([(1.21, 1.22), (1.21, 1.60), (0.98, 1.60), (0.80, 1.54), (0.76, 1.36), (0.86, 1.22)], 2 * (CW - 0.085), "PlasticDark", plane="xz", bevel=0.012)
    sb(a, 0.80, 1.02, SEAT_Y - 0.21, SEAT_Y + 0.21, 1.55, 1.70, "PlasticBlack", bevel=0.03)      # 仪表罩
    with a.at((0.795, SEAT_Y, 1.625), rot=(0, 12, 0)):
        sb(a, -0.012, 0.012, -0.17, 0.17, -0.05, 0.05, "Black", bevel=0.003)
        for y in (-0.085, 0.085):
            a.cyl((-0.008, y, 0), (-0.02, y, 0), 0.04, "PlasticWhite", seg=12)
            a.cyl((-0.016, y, 0), (-0.026, y, 0), 0.008, "PlasticRed", seg=6)
    sb(a, 0.735, 0.80, -0.20, 0.20, 1.30, 1.55, "PlasticBlack", bevel=0.012)                     # 中控
    sb(a, 0.725, 0.76, -0.16, 0.16, 1.44, 1.52, "Black", bevel=0.004)
    for y in (-0.12, 0.0, 0.12):
        a.cyl((0.74, y, 1.37), (0.715, y, 1.37), 0.022, "PlasticGrey", seg=10)
    for y in (-0.92, -0.32, 0.32, 0.92):
        with a.at((0.785, y, 1.50), rot=(0, 16, 0)):
            sb(a, -0.012, 0.012, -0.07, 0.07, -0.03, 0.03, "GrilleDark", bevel=0.003)
    sb(a, 0.748, 0.775, -0.88, -0.36, 1.37, 1.44, "PlasticGrey", bevel=0.006)                    # 手套箱拉手槽
    steering(a, (0.60, SEAT_Y, 1.66), 30, 0.22, 0.38)
    for y, w in ((SEAT_Y - 0.14, 0.05), (SEAT_Y - 0.03, 0.05), (SEAT_Y + 0.10, 0.04)):           # 离合、刹车、油门
        with a.at((1.02, y, zm + 0.09), rot=(0, 35, 0)):
            sb(a, -0.008, 0.008, -w / 2, w / 2, -0.05, 0.05, "Rubber", bevel=0.003)
        a.rod((1.03, y, zm + 0.10), (1.15, y, zm + 0.24), 0.007, "Steel", seg=6)
    sb(a, CXB + 0.03, CXB + 0.06, -(CW - 0.09), CW - 0.09, ZFL, 1.74, "TruckSeat", bevel=0.01)   # 后围软包
    for name, s in (("seat_driver", 1), ("seat_passenger_1", -1)):
        top = soft_seat(a, 0.08, s * SEAT_Y, zm - 0.004, seat)
        a.joint(name, (0.04, s * SEAT_Y, top))


def truck_chassis(a, guards=True, frame_mat="TruckChassis"):
    """两轴底盘(共用)：大梁、车桥、板簧、传动轴、油箱、电瓶箱、气罐、排气、侧护栏、后挡泥板、备胎、后防护栏、尾灯座。"""
    fm = frame_mat
    with cut(a, 0.9):
        for s in (1, -1):
            a.span(-5.74, 1.05, s * 0.43 - 0.04, s * 0.43 + 0.04, 0.62, 0.84, fm, bevel=0.006, seg=1)                    # 大梁
    for x in (0.90, -0.80, -2.05, -3.15, -4.65):
        sb(a, x - 0.04, x + 0.04, -0.395, 0.395, 0.66, 0.80, fm, bevel=0.008)                    # 横梁
    sb(a, -5.78, -5.70, -0.475, 0.475, 0.60, 0.86, fm, bevel=0.01)                               # 尾横梁
    a.cyl((-5.775, 0, 0.70), (-5.80, 0, 0.70), 0.035, "Steel", seg=10)                          # 拖车销
    # 前桥(工字梁) + 板簧 + 减震 + 横拉杆
    a.cyl((0, -0.76, T_R), (0, 0.76, T_R), 0.045, fm, seg=10)
    a.rod((-0.16, -0.62, T_R - 0.06), (-0.16, 0.62, T_R - 0.06), 0.018, "Steel", seg=6)
    for s in (1, -1):
        for x, half in ((0.0, 0.62), (-T_WB, 0.72)):
            for k in range(3):
                sb(a, x - half + 0.13 * k, x + half - 0.13 * k, s * 0.43 - 0.038, s * 0.43 + 0.038, 0.565 - 0.02 * (k + 1), 0.565 - 0.02 * k + 0.006, "CastIron", bevel=0.004)
            sb(a, x - 0.05, x + 0.05, s * 0.43 - 0.05, s * 0.43 + 0.05, T_R, 0.585, fm, bevel=0.008)             # U 形螺栓座
            for e in (-1, 1):
                sb(a, x + e * half - 0.03, x + e * half + 0.03, s * 0.43 - 0.03, s * 0.43 + 0.03, 0.55, 0.63, fm, bevel=0.006)   # 吊耳
        a.rod((0.14, s * 0.52, T_R - 0.02), (0.22, s * 0.50, 0.80), 0.022, "MetalYellow", seg=8)                          # 前减震
    # 后桥 + 差速器 + 传动轴
    a.cyl((-T_WB, -0.62, T_R), (-T_WB, 0.62, T_R), 0.065, fm, seg=12)
    a.sphere((-T_WB, 0, T_R), 0.19, fm, seg=14, scale=(1.05, 0.9, 1.0))
    a.cyl((-T_WB + 0.16, 0, T_R + 0.01), (-T_WB + 0.30, 0, T_R + 0.03), 0.075, fm, r2=0.055, seg=10)
    a.cyl((-1.04, 0, 0.62), (-T_WB + 0.29, 0, T_R + 0.03), 0.04, "Steel", seg=10)
    # 油箱(左) + 绑带 + 加油口 + 支架
    a.span(-1.95, -1.00, 0.53, 1.12, 0.40, 0.86, "Alu", bevel=0.075, seg=3)
    for x in (-1.72, -1.23):
        a.span(x - 0.025, x + 0.025, 0.522, 1.128, 0.392, 0.868, "MetalBlack", bevel=0.079, seg=2)
        sb(a, x - 0.03, x + 0.03, 0.47, 0.56, 0.74, 0.82, fm, bevel=0.006)
    a.cyl((-1.12, 1.02, 0.85), (-1.12, 1.02, 0.90), 0.045, "Alu", seg=12)
    a.cyl((-1.12, 1.02, 0.895), (-1.12, 1.02, 0.925), 0.055, "PlasticBlack", seg=12, bevel=0.006)
    # 储气罐(左，油箱后面)
    for y, z in ((0.66, 0.70), (0.92, 0.70)):
        a.lathe([(0, 0), (0.07, 0.01), (0.105, 0.05), (0.105, 0.55), (0.07, 0.59), (0, 0.60)], "MetalBlack", seg=14, matrix=frame((-2.75, y, z), (1, 0, 0)), rings=False)
        for x in (-2.62, -2.28):
            a.cyl((x - 0.015, y, z), (x + 0.015, y, z), 0.113, "Steel", seg=14, bevel=0.003)
    sb(a, -2.50, -2.40, 0.47, 1.00, 0.80, 0.84, fm, bevel=0.006)
    # 电瓶箱(右) + 盖子 + 搭扣 + 踏板
    sb(a, -1.50, -1.00, -1.10, -0.56, 0.46, 0.84, "MetalBlack", bevel=0.012)
    sb(a, -1.51, -0.99, -1.112, -0.55, 0.80, 0.87, "MetalBlack", bevel=0.012)
    for x in (-1.38, -1.12):
        sb(a, x - 0.02, x + 0.02, -1.122, -1.09, 0.70, 0.82, "Steel", bevel=0.004)
    sb(a, -1.40, -1.10, -1.11, -1.09, 0.52, 0.62, "PlasticYellow", bevel=0.003)                  # 警示铭牌(空白)
    sb(a, -1.30, -1.20, -0.58, -0.47, 0.72, 0.80, fm, bevel=0.006)
    # 消声器(右) + 隔热罩 + 进排气管
    a.lathe([(0, 0), (0.10, 0.0), (0.15, 0.04), (0.15, 0.76), (0.10, 0.80), (0, 0.80)], "Galvanized", seg=16, matrix=frame((-2.50, -0.80, 0.64), (1, 0, 0)), rings=False)
    for x in (-2.33, -1.87):
        a.cyl((x - 0.02, -0.80, 0.64), (x + 0.02, -0.80, 0.64), 0.158, "SteelDark", seg=16, bevel=0.003)
        sb(a, x - 0.03, x + 0.03, -0.80, -0.47, 0.76, 0.82, fm, bevel=0.006)
    a.tube([(-0.95, -0.30, 0.60), (-1.35, -0.42, 0.56), (-1.55, -0.80, 0.64), (-1.72, -0.80, 0.64)], 0.04, "SteelDark", seg=8, fillet=0.10)
    a.tube([(-2.48, -0.80, 0.64), (-2.78, -0.80, 0.64), (-2.95, -0.98, 0.50), (-3.02, -1.13, 0.44)], 0.04, "SteelDark", seg=8, fillet=0.10)
    a.cyl((-3.00, -1.09, 0.455), (-3.035, -1.165, 0.425), 0.048, "Chrome", seg=10)              # 尾管口
    # 侧防护栏(两道横杆 + 立柱 + 伸出来的支臂)
    if guards:
        for s in (1, -1):
            with mirror(a, s):
                with cut(a, 0.9):
                    for z in (0.47, 0.67):
                        a.span(-3.28, -0.92, 1.135, 1.17, z, z + 0.10, "Alu", bevel=0.008, seg=1)
                for x in (-3.10, -2.10, -1.10):
                    sb(a, x - 0.025, x + 0.025, 1.095, 1.135, 0.47, 0.93, fm, bevel=0.006)
                    sb(a, x - 0.02, x + 0.02, 0.47, 1.10, 0.875, 0.925, fm, bevel=0.006)
    # 后轮挡泥板(圆弧) + 支杆 + 挡泥胶皮
    for s in (1, -1):
        with mirror(a, s):
            a.tube([(x, 0.895, z) for x, z in arc(-T_WB, T_R, 0.53, 6, 174, 14)], None, "PlasticBlack", flat=(0.59, 0.012))
            for dx in (-0.36, 0.36):
                a.rod((-T_WB + dx, 0.47, 0.80), (-T_WB + dx, 0.66, 0.845), 0.014, fm, seg=6)
            sb(a, -T_WB - 0.60, -T_WB - 0.588, 0.62, 1.17, 0.20, 0.52, "Rubber", bevel=0.003)
    # 备胎(平放在后悬下面) + 托架
    tire(a, (-4.95, 0, 0.47), (0, 0, -1), T_R, T_W, seg=20, grooves=False)
    rim_back(a, (-4.95, 0, 0.47), (0, 0, -1), T_R, T_W, "MetalWhite", seg=16)
    for x in (-5.17, -4.73):
        sb(a, x - 0.025, x + 0.025, -0.47, 0.47, 0.29, 0.335, fm, bevel=0.006)
        for s in (1, -1):
            a.rod((x, s * 0.43, 0.31), (x, s * 0.43, 0.64), 0.012, "Steel", seg=6)
    # 后防护栏 + 红白反光块 + 支架
    with cut(a, 0.9):
        a.span(-5.82, -5.74, -1.15, 1.15, 0.44, 0.56, "MetalWhite", bevel=0.01, seg=1)
    for i in range(6):
        y = -1.05 + 0.42 * i
        sb(a, T_XR, -5.80, y - 0.085, y + 0.085, 0.455, 0.545, "PlasticRed", bevel=0.003)
    for s in (1, -1):
        sb(a, -5.775, -5.69, s * 0.43 - 0.035, s * 0.43 + 0.035, 0.50, 0.63, fm, bevel=0.006)
        a.prism([(-5.70, 0.62), (-5.42, 0.62), (-5.70, 0.50)], 0.012, fm, plane="xz", offset=s * 0.43, bevel=0.002)
    # 尾灯座(挂在上装尾梁下面)：外侧位置灯、中间刹车灯、内侧转向灯(橙)；灯罩在 _Lamps 网格里
    t = LAMP_TAIL
    for s in (1, -1):
        with mirror(a, s):
            sb(a, -5.80, -5.70, 0.60, 1.12, 0.74, 0.92, "PlasticBlack", bevel=0.012)
            sb(a, -5.76, -5.72, 0.80, 0.92, 0.91, 1.005, fm, bevel=0.004)
            for (yc, w), m in ((t["tail"], "PlasticRed"), (t["red"], "PlasticRed"), ((0.675, 0.10), "PlasticOrange")):
                sb(a, t["x"], -5.79, yc - w / 2, yc + w / 2, t["z"] - t["h"] / 2, t["z"] + t["h"] / 2, m, bevel=0.004)
    sb(a, -5.80, -5.775, -0.22, 0.22, 0.62, 0.76, "PlasticWhite", bevel=0.003)                   # 后牌照(空白)


def subframe(a, x0=BX1 + 0.06, x1=BX0, mat="TruckChassis"):
    """上装的副梁和横撑(避开后轮挡泥板)。"""
    with cut(a, 0.9):
        for s in (1, -1):
            a.span(x0, x1, s * 0.43 - 0.045, s * 0.43 + 0.045, 0.84, 0.94, mat, bevel=0.006, seg=1)
    x = x1 - 0.20
    while x > x0:
        if abs(x + T_WB) > 0.66:
            sb(a, x - 0.03, x + 0.03, -(BW - 0.04), BW - 0.04, 0.94, BZ + 0.01, mat, bevel=0.005)
        x -= 0.52


def rear_doors(a, x, yh, z0, z1, mat, rods=2, metal="Galvanized", hinges=4):
    """后双开门(关着)：门扇外表面在 x(朝 -X)，门洞半宽 yh、高 z0~z1。锁杆、把手、锁座、铰链。"""
    sb(a, x + 0.022, x + 0.05, -yh, yh, z0, z1, "Rubber", bevel=0.002)                           # 门缝里露出来的密封条
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.6):
                a.span(x, x + 0.035, 0.007, yh - 0.008, z0 + 0.008, z1 - 0.008, mat, bevel=0.006, seg=1)
            for k in range(rods):
                y = yh * ((0.24, 0.72)[k] if rods == 2 else 0.5)
                a.cyl((x - 0.022, y, z0 - 0.045), (x - 0.022, y, z1 + 0.045), 0.013, metal, seg=8)
                for z in (z0 - 0.05, z1 + 0.012):                                               # 锁座
                    sb(a, x - 0.042, x + 0.02, y - 0.035, y + 0.035, z, z + 0.038, metal, bevel=0.004)
                for z in (z0 + 0.22, (z0 + z1) / 2 + 0.25, z1 - 0.22):                           # 导向座
                    sb(a, x - 0.04, x + 0.0, y - 0.028, y + 0.028, z - 0.02, z + 0.02, metal, bevel=0.004)
                hz = z0 + 0.50
                sb(a, x - 0.046, x - 0.032, y - 0.30, y + 0.012, hz - 0.016, hz + 0.016, metal, bevel=0.004)     # 把手
                sb(a, x - 0.036, x + 0.0, y - 0.31, y - 0.25, hz - 0.035, hz + 0.035, metal, bevel=0.004)        # 把手扣
            for i in range(hinges):
                z = z0 + 0.16 + (z1 - z0 - 0.32) * i / (hinges - 1)
                sb(a, x - 0.02, x + 0.012, yh - 0.11, yh + 0.07, z - 0.045, z + 0.045, metal, bevel=0.004)
                a.cyl((x - 0.012, yh + 0.005, z - 0.055), (x - 0.012, yh + 0.005, z + 0.055), 0.013, metal, seg=8)


# ------------------------------------------------------------------ 上装
def body_box(a):
    """厢式货车：铝合金厢体，竖筋，侧面一块空白广告板，后双开门。"""
    zt, pan, fr = 3.30, "TruckBoxPanel", "Alu"
    subframe(a)
    with cut(a, 0.62):
        a.span(BX1 + 0.03, BX0 - 0.015, -(BW - 0.015), BW - 0.015, BZ, zt - 0.02, pan, bevel=0.004, seg=1)
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.9):
                a.span(BX1 + 0.085, BX0, BW - 0.04, BW, BZ, BZ + 0.14, fr, bevel=0.008, seg=1)   # 下边梁
                a.span(BX1 + 0.085, BX0, BW - 0.04, BW, zt - 0.10, zt, fr, bevel=0.008, seg=1)   # 上边梁
                a.span(BX0 - 0.07, BX0, BW - 0.07, BW + 0.004, BZ + 0.145, zt - 0.105, fr, bevel=0.01, seg=1)   # 前角柱
                a.span(BX1 + 0.005, BX1 + 0.08, 1.10, BW + 0.004, BZ - 0.02, zt + 0.004, "TruckChassis", bevel=0.008, seg=1)   # 后门框立柱
                x = BX0 - 0.60
                while x > BX1 + 0.3:                                                             # 厢板竖筋
                    sb(a, x - 0.02, x + 0.02, BW - 0.03, BW - 0.005, BZ + 0.145, zt - 0.105, pan, bevel=0.006)
                    x -= 0.61
                # 空白广告板：垫高的一块白板 + 铝边框
                a.span(-4.95, -1.60, BW - 0.01, BW + 0.004, 1.50, 2.80, "PlasticWhite", bevel=0.003, seg=1)
                for z in (1.50, 2.80):
                    sb(a, -4.97, -1.58, BW - 0.008, BW + 0.012, z - 0.02, z + 0.02, fr, bevel=0.004)
                for x in (-4.95, -1.60):
                    sb(a, x - 0.02, x + 0.02, BW - 0.008, BW + 0.012, 1.52, 2.78, fr, bevel=0.004)
                # 示廓灯座(前上角朝前、后上角朝后)
                sb(a, BX0 - 0.012, BX0 + 0.02, 0.96, 1.08, zt - 0.085, zt - 0.035, "PlasticBlack", bevel=0.006)
                sb(a, BX1 - 0.012, BX1 + 0.02, 0.90, 1.02, zt - 0.10, zt - 0.05, "PlasticBlack", bevel=0.006)
    with cut(a, 0.9):
        a.span(BX0 - 0.04, BX0, -(BW - 0.075), BW - 0.075, zt - 0.10, zt, fr, bevel=0.008, seg=1)       # 前上横梁
        a.span(BX0 - 0.04, BX0, -(BW - 0.075), BW - 0.075, BZ, BZ + 0.14, fr, bevel=0.008, seg=1)       # 前下横梁
        a.span(BX1 + 0.005, BX1 + 0.08, -1.10, 1.10, zt - 0.14, zt + 0.004, "TruckChassis", bevel=0.008, seg=1)   # 后门楣
        a.span(BX1 + 0.005, BX1 + 0.08, -1.10, 1.10, BZ - 0.02, BZ + 0.11, "TruckChassis", bevel=0.008, seg=1)    # 后门槛
    rear_doors(a, BX1, 1.10, BZ + 0.11, zt - 0.14, pan)
    sb(a, BX1 + 0.0, BX1 + 0.05, -0.75, 0.75, BZ - 0.075, BZ - 0.02, "GrilleDark", bevel=0.006)          # 尾部上车踏板


BODY_LAMPS = {}     # 上装自己的示廓灯：名字 -> [(正面中心, 宽, 高, 朝向)]
BODY_LAMPS["box"] = [((BX0 + 0.026, s * 1.02, 3.24), 0.09, 0.03, "+x") for s in (1, -1)] + [((BX1 - 0.018, s * 0.96, 3.225), 0.09, 0.03, "-x") for s in (1, -1)]


def truck_lamps(a, extra=()):
    """卡车灯罩：大灯 Head、位置灯 Tail、刹车灯 Red、示廓灯 Green。都比骨骼网格上的灯座凸出 6 毫米。"""
    a.no_hit()
    with a.at((T_SHIFT, 0, 0)):
        h, t = LAMP_HEAD, LAMP_TAIL
        for s in (1, -1):
            lens(a, (h["x"] + 0.006, s * h["y"], h["z"]), h["w"] - 0.012, h["h"] - 0.012, "+x", "Head")
            lens(a, (t["x"] - 0.006, s * t["tail"][0], t["z"]), t["tail"][1] - 0.012, t["h"] - 0.012, "-x", "Tail")
            lens(a, (t["x"] - 0.006, s * t["red"][0], t["z"]), t["red"][1] - 0.012, t["h"] - 0.012, "-x", "Red")
        for y in (-0.42, 0, 0.42):
            lens(a, (0.981, y, ZRF + 0.011), 0.09, 0.026, "+x", "Green")
        for c, w, hh, face in extra:
            lens(a, c, w, hh, face, "Green")


def truck(name, body, paint, lamps, doc, rim="MetalWhite", bumper="PlasticDark", guards=True):
    def build(a):
        a.cut = 0.32
        with a.at((T_SHIFT, 0, 0)):
            truck_wheels(a, rim)
            truck_cab(a, paint, bumper)
            cab_interior(a)
            truck_chassis(a, guards)
            body(a)
    build.__doc__ = doc
    prop("SKM_" + name, "vehicle", keep_origin=True)(build)

    def lamp(a):
        truck_lamps(a, BODY_LAMPS.get(lamps, ()))
    lamp.__doc__ = name + " 的灯罩"
    prop("SM_" + name + "_Lamps", "vehicle_static", keep_origin=True, nanite=False)(lamp)


def body_reefer(a):
    """冷藏车：圆角的白色保温厢体，不锈钢门框和下边梁，右侧一扇小门，厢体前端上方是制冷机组。"""
    zt, pan, fr = 3.40, "TruckReeferWhite", "Steel"
    subframe(a)
    with cut(a, 0.62):
        a.span(BX1 + 0.03, BX0, -BW, BW, BZ, zt, pan, bevel=0.035, seg=2)
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.9):
                a.span(BX1 + 0.09, BX0 - 0.04, BW - 0.02, BW + 0.008, BZ - 0.012, BZ + 0.12, fr, bevel=0.006, seg=1)          # 不锈钢下边梁
                a.span(BX1 + 0.005, BX1 + 0.08, 1.08, BW + 0.007, BZ - 0.02, zt + 0.007, fr, bevel=0.008, seg=1)             # 后门框立柱
            sb(a, BX0 - 0.012, BX0 + 0.02, 0.96, 1.08, zt - 0.115, zt - 0.065, "PlasticBlack", bevel=0.006)                  # 示廓灯座
            sb(a, BX1 - 0.012, BX1 + 0.02, 0.90, 1.02, zt - 0.10, zt - 0.05, "PlasticBlack", bevel=0.006)
            for x in (BX0 - 0.10, BX1 + 0.16):                                                                             # 四个下角的排水嘴
                a.cyl((x, BW - 0.06, BZ - 0.06), (x, BW - 0.06, BZ + 0.01), 0.016, "PlasticBlack", seg=6)
    with cut(a, 0.9):
        a.span(BX1 + 0.005, BX1 + 0.08, -1.08, 1.08, zt - 0.14, zt + 0.007, fr, bevel=0.008, seg=1)
        a.span(BX1 + 0.005, BX1 + 0.08, -1.08, 1.08, BZ - 0.02, BZ + 0.11, fr, bevel=0.008, seg=1)
    rear_doors(a, BX1, 1.08, BZ + 0.11, zt - 0.14, pan, rods=1, metal="Steel", hinges=5)
    sb(a, BX1 + 0.0, BX1 + 0.05, -0.75, 0.75, BZ - 0.075, BZ - 0.02, "GrilleDark", bevel=0.006)
    with cut(a, 0.9):                                                  # 蓝色腰线饰条(实心，凸出 8 毫米；右侧让开小门)
        a.span(BX1 + 0.12, BX0 - 0.06, BW - 0.01, BW + 0.008, 1.22, 1.36, "TruckPaintBlue", bevel=0.004, seg=1)
        for x0, x1 in ((BX1 + 0.12, -2.42), (-1.40, BX0 - 0.06)):
            a.span(x0, x1, -(BW + 0.008), -(BW - 0.01), 1.22, 1.36, "TruckPaintBlue", bevel=0.004, seg=1)
    # 右侧小门：凸出的门扇 + 铰链 + 把手
    with mirror(a, -1):
        with cut(a, 0.6):
            a.span(-2.40, -1.50, BW - 0.01, BW + 0.014, 1.14, 2.96, pan, bevel=0.01, seg=1)
        for z in (1.40, 2.05, 2.70):
            sb(a, -1.53, -1.42, BW - 0.005, BW + 0.03, z - 0.05, z + 0.05, fr, bevel=0.005)
        sb(a, -2.34, -2.27, BW + 0.004, BW + 0.034, 1.80, 2.10, fr, bevel=0.006)
        sb(a, -2.36, -2.25, BW + 0.004, BW + 0.024, 1.70, 1.78, fr, bevel=0.006)
    # 制冷机组：外壳、正面格栅和百叶、两侧散热窗、检修盖、空白铭牌、下来的管线
    ux = BX0 + 0.50
    a.span(BX0 - 0.02, ux, -0.86, 0.86, 2.66, 3.36, "PlasticWhite", bevel=0.07, seg=3)
    sb(a, BX0 + 0.02, ux - 0.02, -0.84, 0.84, 2.625, 2.70, "PlasticBlack", bevel=0.02)
    sb(a, ux - 0.01, ux + 0.012, -0.70, 0.70, 2.98, 3.28, "GrilleDark", bevel=0.006)
    for z in (3.03, 3.10, 3.17, 3.24):
        sb(a, ux, ux + 0.024, -0.68, 0.68, z - 0.011, z + 0.011, "PlasticBlack", bevel=0.004)
    sb(a, ux - 0.01, ux + 0.01, -0.22, 0.22, 2.78, 2.88, "PlasticGrey", bevel=0.004)
    for s in (1, -1):
        sb(a, BX0 + 0.10, BX0 + 0.40, s * 0.85, s * 0.872, 2.90, 3.20, "GrilleDark", bevel=0.005)
    sb(a, BX0 + 0.08, BX0 + 0.42, -0.60, 0.60, 3.34, 3.372, "PlasticWhite", bevel=0.008)
    a.tube([(BX0 + 0.04, 0.55, 2.68), (BX0 + 0.04, 0.55, 1.30), (BX0 + 0.04, 0.44, 0.95)], 0.022, "PlasticBlack", seg=6, fillet=0.06)
    a.tube([(BX0 + 0.04, 0.47, 2.68), (BX0 + 0.04, 0.47, 1.40), (BX0 + 0.04, 0.40, 1.0)], 0.012, "Copper", seg=6, fillet=0.05)


def crate(a, x0, x1, y0, y1, z0, z1):
    """钉着木条的货箱。"""
    t, w = 0.022, 0.08
    with cut(a, 0.7):
        a.span(x0 + t, x1 - t, y0 + t, y1 - t, z0, z1 - t, "Plywood", bevel=0.003, seg=1)
    for y in (y0, y1 - t):                                           # 两个长面：上下横条 + 两头竖条
        sb(a, x0, x1, y, y + t, z0, z0 + w, "Plank", bevel=0.003)
        sb(a, x0, x1, y, y + t, z1 - t - w, z1 - t, "Plank", bevel=0.003)
        for x in (x0, x1 - w):
            sb(a, x, x + w, y, y + t, z0 + w, z1 - t - w, "Plank", bevel=0.003)
    for x in (x0, x1 - t):                                           # 两个端面：上下横条
        sb(a, x, x + t, y0 + t, y1 - t, z0, z0 + w, "Plank", bevel=0.003)
        sb(a, x, x + t, y0 + t, y1 - t, z1 - t - w, z1 - t, "Plank", bevel=0.003)
    n = max(2, round((x1 - x0) / 0.45))
    for i in range(n + 1):                                           # 盖板上的压条
        x = x0 + (x1 - x0 - w) * i / n
        sb(a, x, x + w, y0, y1, z1 - t, z1, "Plank", bevel=0.003)


def strap(a, x, pts, mat="CanvasRed"):
    """绑带：在 x 处沿 yz 平面里的折线走，带一个棘轮。"""
    a.tube([(x, y, z) for y, z in pts], None, mat, flat=(0.006, 0.05), fillet=0.04)
    y, z = pts[0]
    sb(a, x - 0.035, x + 0.035, y - 0.03, y + 0.022, z + 0.12, z + 0.24, "Steel", bevel=0.006)


def body_flatbed(a):
    """平板货车：木地板、三面低栏板(每侧两块)、带网格的前挡板，绑好的两只木箱和一捆钢管。"""
    pan, fm = "TruckDeckGrey", "TruckChassis"
    subframe(a)
    zd = BZ + 0.095                                                  # 木地板面
    with cut(a, 0.9):
        a.span(BX1, BX0, -BW, BW, BZ, BZ + 0.07, fm, bevel=0.006, seg=1)
        for i in range(8):
            y = -1.16 + 0.29 * i
            a.span(BX1 + 0.05, BX0 - 0.09, y + 0.003, y + 0.287, BZ + 0.05, zd, "Plank", bevel=0.004, seg=1, grain="x")
    xm = (BX0 + BX1) / 2
    z0, z1 = 1.10, 1.50

    def board(x0, x1):
        """一块侧栏板(左侧，外表面在 y=BW-0.005)。"""
        with cut(a, 0.9):
            a.span(x0, x1, BW - 0.04, BW - 0.005, z0, z1 - 0.035, pan, bevel=0.004, seg=1)
            a.span(x0, x1, BW - 0.048, BW + 0.003, z1 - 0.04, z1, pan, bevel=0.006, seg=1)      # 上沿
            for z in (1.19, 1.33):
                a.span(x0 + 0.03, x1 - 0.03, BW - 0.012, BW + 0.004, z - 0.028, z + 0.028, pan, bevel=0.008, seg=1)   # 压筋
        for k in range(3):
            x = x0 + (x1 - x0) * (0.12 + 0.38 * k)
            sb(a, x - 0.04, x + 0.04, BW - 0.02, BW + 0.012, BZ + 0.03, z0 + 0.045, fm, bevel=0.005)                 # 铰链
            a.cyl((x - 0.05, BW + 0.004, z0 - 0.012), (x + 0.05, BW + 0.004, z0 - 0.012), 0.013, "Steel", seg=6)
    for s in (1, -1):
        with mirror(a, s):
            board(xm + 0.048, BX0 - 0.108)
            board(BX1 + 0.088, xm - 0.048)
            for x0, x1 in ((xm - 0.04, xm + 0.04), (BX1, BX1 + 0.08)):                           # 中立柱、后角柱
                sb(a, x0, x1, BW - 0.055, BW, BZ + 0.07, z1 + 0.02, fm, bevel=0.006)
                for e in (x0 - 0.035, x1 + 0.035) if x0 > BX1 else (x1 + 0.035,):                # 栏板锁扣
                    sb(a, e - 0.03, e + 0.03, BW - 0.01, BW + 0.02, z1 - 0.14, z1 - 0.06, "Steel", bevel=0.004)
    # 后栏板
    with cut(a, 0.9):
        a.span(BX1 + 0.005, BX1 + 0.04, -(BW - 0.062), BW - 0.062, z0, z1 - 0.035, pan, bevel=0.004, seg=1)
        a.span(BX1 - 0.003, BX1 + 0.048, -(BW - 0.062), BW - 0.062, z1 - 0.04, z1, pan, bevel=0.006, seg=1)
        for z in (1.19, 1.33):
            a.span(BX1 - 0.004, BX1 + 0.012, -(BW - 0.10), BW - 0.10, z - 0.028, z + 0.028, pan, bevel=0.008, seg=1)
    for y in (-0.80, 0.0, 0.80):
        sb(a, BX1 - 0.012, BX1 + 0.02, y - 0.04, y + 0.04, BZ + 0.03, z0 + 0.045, fm, bevel=0.005)
    # 前挡板：四根立柱 + 下半截钢板 + 上半截网格 + 上横梁
    zh = 2.72
    for y in (-(BW - 0.04), -0.40, 0.40, BW - 0.04):
        sb(a, BX0 - 0.085, BX0, y - 0.04, y + 0.04, BZ + 0.07, zh - 0.08, fm, bevel=0.006)
    with cut(a, 0.6):
        a.span(BX0 - 0.06, BX0 - 0.025, -(BW - 0.07), BW - 0.07, z0, 1.92, pan, bevel=0.004, seg=1)
        a.span(BX0 - 0.05, BX0 - 0.035, -(BW - 0.07), BW - 0.07, 1.92, zh - 0.05, "Grille", bevel=0.002, seg=1)
    with cut(a, 0.9):
        a.span(BX0 - 0.095, BX0 + 0.01, -BW, BW, zh - 0.08, zh, fm, bevel=0.01, seg=1)
        a.span(BX0 - 0.07, BX0 - 0.015, -(BW - 0.07), BW - 0.07, 1.89, 1.95, fm, bevel=0.006, seg=1)
    # 货：两只木箱(各一道绑带) + 垫木上的一捆钢管(两道绑带)
    crate(a, -2.10, -1.02, -1.02, -0.06, zd, zd + 0.86)
    strap(a, -1.56, [(-1.14, zd), (-1.045, zd + 0.875), (-0.035, zd + 0.875), (0.04, zd)])
    crate(a, -1.96, -1.08, 0.14, 1.00, zd, zd + 0.66)
    strap(a, -1.52, [(0.07, zd), (0.115, zd + 0.675), (1.025, zd + 0.675), (1.12, zd)])
    px0, plen, pr = -5.50, 3.05, 0.10
    for x in (-5.15, -4.0, -2.85):
        sb(a, x - 0.05, x + 0.05, -0.56, 0.56, zd - 0.005, zd + 0.08, "Plank", bevel=0.005)
        for s in (1, -1):
            a.prism([(s * 0.44, zd + 0.08), (s * 0.56, zd + 0.08), (s * 0.455, zd + 0.17)], 0.08, "Plank", plane="yz", offset=x, bevel=0.003)
    zr = zd + 0.08 + pr
    for row, n in enumerate((4, 3, 2)):
        for i in range(n):
            c = (px0, (i - (n - 1) / 2) * pr * 2.02, zr + row * pr * 1.75)
            m = frame(c, (1, 0, 0))
            a.lathe([(pr - 0.014, 0), (pr, 0), (pr, plen), (pr - 0.014, plen)], "Galvanized", seg=12, matrix=m, rings=False)
            a.lathe([(0, 0.03), (pr - 0.012, 0.03)], "Black", seg=12, matrix=m, rings=False)
            a.lathe([(pr - 0.012, plen - 0.03), (0, plen - 0.03)], "Black", seg=12, matrix=m, rings=False)
    top = zr + 2 * pr * 1.75 + pr + 0.012
    for x in (-4.75, -3.25):
        strap(a, x, [(-0.60, zd), (-0.52, zr + 0.06), (-0.22, top), (0.22, top), (0.52, zr + 0.06), (0.60, zd)])


def body_dump(a):
    """自卸车：带加强筋的翻斗、上翻式后栏板、伸到驾驶室上方的护檐、前置液压缸。"""
    pan, fm = "TruckDumpOrange", "TruckChassis"
    x0, x1, yw = -5.70, -1.05, 1.13                                   # 斗后端、前端、侧板外表面
    with cut(a, 0.9):
        for s in (1, -1):
            a.span(-5.62, -0.95, s * 0.43 - 0.05, s * 0.43 + 0.05, 0.84, 0.92, fm, bevel=0.006, seg=1)                 # 副车架
            a.span(x0 + 0.10, x1 - 0.06, s * 0.43 - 0.05, s * 0.43 + 0.05, 0.925, 1.03, pan, bevel=0.006, seg=1)      # 斗底纵梁
    x = x1 - 0.30
    while x > x0:
        if abs(x + T_WB) > 0.66:
            sb(a, x - 0.03, x + 0.03, -(yw - 0.02), yw - 0.02, 0.95, 1.03, pan, bevel=0.005)                          # 斗底横筋
        x -= 0.50
    with cut(a, 0.6):
        a.span(x0, x1 - 0.012, -(yw - 0.006), yw - 0.006, 1.02, 1.10, pan, bevel=0.006, seg=1)                        # 斗底
        a.span(x1 - 0.04, x1, -(yw - 0.006), yw - 0.006, 1.10, 2.70, pan, bevel=0.006, seg=1)                         # 前板
    for y in (-0.60, 0.0, 0.60):
        sb(a, x1 - 0.005, x1 + 0.04, y - 0.04, y + 0.04, 1.14, 2.62, pan, bevel=0.008)                                # 前板竖筋
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.6):
                a.span(x0, x1 - 0.006, yw - 0.04, yw, 1.09, 2.00, pan, bevel=0.004, seg=1)                            # 侧板
            with cut(a, 0.9):
                a.span(x0 + 0.008, x1 + 0.008, yw - 0.012, yw + 0.035, 1.00, 1.14, pan, bevel=0.01, seg=1)                    # 下边梁
                a.span(x0 + 0.008, x1 + 0.008, yw - 0.07, yw + 0.045, 1.96, 2.07, pan, bevel=0.012, seg=1)                    # 上边梁
                a.span(x0 + 0.10, x1 - 0.10, yw - 0.006, yw + 0.02, 1.52, 1.58, pan, bevel=0.008, seg=1)             # 腰筋
            for i in range(9):
                x = x0 + 0.22 + (x1 - x0 - 0.44) * i / 8
                a.prism([(yw - 0.006, 1.14), (yw + 0.045, 1.14), (yw + 0.018, 1.96), (yw - 0.006, 1.96)], 0.07, pan, plane="yz", offset=x, bevel=0.004)   # 侧板竖筋(下宽上窄)
            a.prism([(x1 - 0.04, 2.07), (x1 - 0.04, 2.66), (x1 - 1.25, 2.07)], 0.04, pan, plane="xz", offset=yw - 0.03, bevel=0.004)                  # 前板到侧板的三角板
            a.prism([(x1, 2.66), (x1 + 0.38, 2.66), (x1, 2.28)], 0.03, pan, plane="xz", offset=0.70, bevel=0.003)                                       # 护檐下面的撑板
            # 后栏板铰座 + 销子
            sb(a, x0 - 0.085, x0 + 0.09, yw - 0.055, yw + 0.03, 2.076, 2.15, fm, bevel=0.008)
            a.cyl((x0 - 0.045, yw - 0.09, 2.112), (x0 - 0.045, yw + 0.05, 2.112), 0.02, "Steel", seg=8)
            sb(a, x0 - 0.10, x0 + 0.05, yw - 0.20, yw - 0.12, 1.03, 1.16, fm, bevel=0.008)                            # 后栏板下锁钩
            sb(a, x0 - 0.065, x0 - 0.025, yw - 0.11, yw - 0.065, 2.0, 2.15, fm, bevel=0.006)                          # 后栏板吊耳
    # 护檐：顶板 + 前沿折边 + 三道筋
    with cut(a, 0.5):
        a.span(x1 - 0.048, 0.38, -(yw - 0.02), yw - 0.02, 2.66, 2.71, pan, bevel=0.006, seg=1)
    sb(a, 0.35, 0.386, -(yw - 0.014), yw - 0.014, 2.61, 2.717, pan, bevel=0.006)
    for y in (-0.62, 0.0, 0.62):
        sb(a, x1 - 0.03, 0.33, y - 0.035, y + 0.035, 2.69, 2.735, pan, bevel=0.008)
    # 后栏板(顶上铰接)：面板 + 四周和中间的筋
    with cut(a, 0.6):
        a.span(x0 - 0.05, x0 - 0.006, -yw, yw, 1.11, 2.06, pan, bevel=0.006, seg=1)
    for z in (1.16, 1.58, 2.0):
        sb(a, x0 - 0.085, x0 - 0.044, -(yw - 0.03), yw - 0.03, z - 0.04, z + 0.04, pan, bevel=0.008)
    for y in (-(yw - 0.07), -0.36, 0.36, yw - 0.07):
        sb(a, x0 - 0.079, x0 - 0.044, y - 0.04, y + 0.04, 1.20, 1.96, pan, bevel=0.008)
    # 翻转轴
    a.cyl((-5.50, -0.60, 0.975), (-5.50, 0.60, 0.975), 0.035, "Steel", seg=10)
    for s in (1, -1):
        sb(a, -5.57, -5.43, s * 0.43 - 0.062, s * 0.43 + 0.062, 0.86, 1.0, fm, bevel=0.01)
    # 前置液压缸：底座、缸筒、活塞杆、上铰耳、油管、液压油箱
    cx = -0.86
    sb(a, cx - 0.08, cx + 0.08, -0.14, 0.14, 0.80, 0.91, fm, bevel=0.01)
    a.cyl((cx, 0, 0.90), (cx, 0, 1.96), 0.085, "MetalBlack", seg=14)
    for z in (0.93, 1.93):
        a.cyl((cx, 0, z), (cx, 0, z + 0.045), 0.097, "Steel", seg=14, bevel=0.004)
    a.cyl((cx, 0, 1.95), (cx, 0, 2.20), 0.062, "Chrome", seg=12)
    a.cyl((cx, -0.075, 2.23), (cx, 0.075, 2.23), 0.052, fm, seg=12)
    for s in (1, -1):
        sb(a, x1 - 0.01, cx + 0.06, s * 0.10 - 0.014, s * 0.10 + 0.014, 2.14, 2.34, pan, bevel=0.006)
    a.tube([(cx, 0.08, 1.02), (cx, 0.26, 1.0), (cx, 0.52, 0.96), (cx, 0.60, 0.98)], 0.014, "Rubber", seg=6, fillet=0.05)
    sb(a, -0.98, -0.74, 0.52, 0.96, 0.87, 1.22, "MetalBlack", bevel=0.02)
    a.cyl((-0.86, 0.74, 1.215), (-0.86, 0.74, 1.26), 0.04, "PlasticYellow", seg=10)
    sb(a, -0.90, -0.82, 0.47, 0.56, 0.74, 0.88, fm, bevel=0.006)


def body_tanker(a, paint="TruckPaintRed"):
    """油罐车：椭圆截面罐体、加强箍、顶部防溢槽里两个人孔和走道、折叠栏杆、左侧爬梯、两侧软管筒、尾部管阀箱。"""
    skin, fm = "TruckTankSilver", "TruckChassis"
    ay, bz, zc = 1.16, 0.80, 1.90                                     # 椭圆半轴、中心高
    x0, x1 = -5.56, -0.90                                             # 罐后端、前端
    top = zc + bz
    subframe(a)

    def ring(x, k, n=32):
        return [(x, ay * k * math.cos(TAU * i / n), zc + bz * k * math.sin(TAU * i / n)) for i in range(n)]
    cap = [(0.0, 0.30), (0.03, 0.62), (0.09, 0.84), (0.17, 0.95), (0.27, 1.0)]
    rings = [ring(x1 - d, k) for d, k in cap]
    n = 7
    rings += [ring(x1 - 0.27 + (x0 + 0.27 - (x1 - 0.27)) * i / n, 1.0) for i in range(1, n)]
    rings += [ring(x0 + d, k) for d, k in reversed(cap)]
    loft(a, rings, skin, smooth=40)
    for x in (x1 - 0.30, -2.07, -3.23, -4.39, x0 + 0.30):                # 加强箍
        loft(a, [ring(x - 0.035, 0.99), ring(x - 0.035, 1.013), ring(x + 0.035, 1.013), ring(x + 0.035, 0.99)], paint, caps=False, smooth=30)
    for x in (-1.40, -2.65, -4.85):                                    # 鞍座
        poly = [(-0.72, 0.94), (0.72, 0.94)] + [(ay * 0.985 * math.cos(math.radians(t)), zc + bz * 0.985 * math.sin(math.radians(t))) for t in range(-38, -143, -13)]
        a.prism(poly, 0.06, fm, plane="yz", offset=x, bevel=0.004)
    # 顶部防溢槽 + 走道格栅 + 人孔
    ta, tb = x0 + 0.55, x1 - 0.55
    with cut(a, 0.9):
        for s in (1, -1):
            a.span(ta, tb, s * 0.43 - 0.012, s * 0.43 + 0.012, top - 0.07, top + 0.12, "Alu", bevel=0.004, seg=1)
    for x in (ta, tb):
        sb(a, x - 0.012, x + 0.012, -0.418, 0.418, top - 0.02, top + 0.12, "Alu", bevel=0.004)
    holes = (-2.15, -4.25)
    for xa, xb in ((ta + 0.03, holes[1] - 0.34), (holes[1] + 0.34, holes[0] - 0.34), (holes[0] + 0.34, tb - 0.03)):
        sb(a, xa, xb, -0.36, 0.36, top + 0.02, top + 0.045, "Grille", bevel=0.004)
    for x in holes:
        a.cyl((x, 0, top - 0.04), (x, 0, top + 0.10), 0.27, "Alu", seg=20, bevel=0.006)
        a.lathe([(0.29, 0.0), (0.29, 0.03), (0.20, 0.06), (0.0, 0.07)], skin, seg=20, center=(x, 0, top + 0.10), rings=False)
        for i in range(6):
            t = TAU * (i + 0.5) / 6
            nut(a, (x + 0.275 * math.cos(t), 0.275 * math.sin(t), top + 0.125), (0, 0, 1), 0.018, 0.03)
        a.handle((x, 0, top + 0.168), 0.16, "Steel", axis="x", out=0.035, r=0.008, normal="+z")
        a.cyl((x + 0.14, 0.12, top + 0.14), (x + 0.14, 0.12, top + 0.21), 0.025, "Steel", seg=8)       # 呼吸阀
    # 折叠栏杆(走道左边)
    a.tube([(ta, 0.47, top + 0.36), (tb, 0.47, top + 0.36)], 0.014, "Steel", seg=6)
    xs = [ta + (tb - ta) * i / 4 for i in range(5)]
    for x in xs:
        a.rod((x, 0.47, top - 0.08), (x, 0.47, top + 0.36), 0.012, "Steel", seg=6)
    # 左侧爬梯(从罐侧一直弯到防溢槽边)
    def side(t, off=0.04):
        return ((ay + off) * math.cos(math.radians(t)), zc + (bz + off) * math.sin(math.radians(t)))
    path = [(1.195, 0.62), (1.195, 1.80)] + [side(t) for t in (8, 20, 32, 44, 56, 66)]
    lx = -5.02
    for dx in (-0.19, 0.19):
        a.tube([(lx + dx, y, z) for y, z in path], 0.016, "Steel", seg=6, fillet=0.03)
    for y, z in [(1.195, 0.72 + 0.27 * i) for i in range(5)] + [side(t) for t in (14, 28, 42, 56)]:
        a.rod((lx - 0.19, y, z), (lx + 0.19, y, z), 0.011, "Steel", seg=6)
    for dx in (-0.19, 0.19):
        a.rod((lx + dx, 1.195, 1.13), (lx + dx, 0.95, 1.13), 0.012, fm, seg=6)                     # 梯脚支杆
    # 两侧软管筒 + 托架
    for s in (1, -1):
        with mirror(a, s):
            m = frame((-3.25, 1.04, 1.135), (1, 0, 0))
            a.lathe([(0, 0), (0.095, 0), (0.095, 2.0), (0, 2.0)], "Alu", seg=12, matrix=m, rings=False)
            a.lathe([(0.103, -0.02), (0.103, 0.05)], "PlasticBlack", seg=12, matrix=m, rings=False)
            a.lathe([(0, -0.02), (0.103, -0.02)], "PlasticBlack", seg=12, matrix=m, rings=False)
            for x in (-3.0, -1.5):
                sb(a, x - 0.02, x + 0.02, 0.92, 1.16, 1.012, 1.06, fm, bevel=0.005)
    # 尾部管阀箱：箱体 + 两扇门 + 把手 + 侧面空白危险品牌
    with cut(a, 0.6):
        a.span(BX1, -5.28, -1.15, 1.15, 1.02, 1.56, paint, bevel=0.012, seg=1)
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.6):
                a.span(BX1 - 0.014, BX1 + 0.01, 0.012, 1.10, 1.06, 1.52, "Alu", bevel=0.006, seg=1)
            sb(a, BX1 - 0.036, BX1 - 0.008, 0.07, 0.11, 1.20, 1.38, "Steel", bevel=0.006)
            for z in (1.14, 1.44):
                sb(a, BX1 - 0.026, BX1 + 0.0, 1.07, 1.14, z - 0.035, z + 0.035, "Steel", bevel=0.004)
            sb(a, -5.68, -5.38, 1.144, 1.158, 1.16, 1.44, "PlasticOrange", bevel=0.003)
    # 灭火器(左前)
    a.cyl((-1.06, 1.02, 1.012), (-1.06, 1.02, 1.40), 0.065, "MetalRed", seg=10, bevel=0.01)
    a.cyl((-1.06, 1.02, 1.40), (-1.06, 1.02, 1.46), 0.022, "PlasticBlack", seg=6)
    sb(a, -1.10, -1.02, 0.93, 1.10, 1.18, 1.22, fm, bevel=0.004)


BODY_LAMPS["reefer"] = [((BX0 + 0.026, s * 1.02, 3.31), 0.09, 0.03, "+x") for s in (1, -1)] + [((BX1 - 0.018, s * 0.96, 3.325), 0.09, 0.03, "-x") for s in (1, -1)]

truck("Truck_Box", body_box, "TruckPaintBlue", "box", "厢式货车")
truck("Truck_Flatbed", body_flatbed, "TruckPaintGreen", "flatbed", "平板货车")
truck("Truck_Dump", body_dump, "TruckPaintOrange", "dump", "自卸车")
truck("Truck_Tanker", body_tanker, "TruckPaintRed", "tanker", "油罐车")
truck("Truck_Reefer", body_reefer, "TruckPaintWhite", "reefer", "冷藏车")


# ================================================================== 城市公交(造车坐标：前轴中心 x=0)
# 低地板：前门到中门后面是低地板(0.40)，再上两级到后平台(0.80，盖住后桥和发动机)。前门、中门在右侧(-Y)，司机在左前。
B_R, B_W = 0.48, 0.28            # 轮半径、胎宽
B_WB = 5.30                      # 轴距
B_YF = 1.08                      # 前轮中心 y
B_YRO, B_YRI = 1.08, 0.76        # 后轴外胎、内胎
B_YR = (B_YRO + B_YRI) / 2
BH = 1.25                        # 车身半宽
B_XF, B_XR = 2.458, -8.05        # 最前(前牌照)、最后(后保险杠)
B_SHIFT = -(B_XF + B_XR) / 2
B_ZL, B_ZH = 0.40, 0.80          # 低地板面、后平台面
B_W0, B_W1 = 1.12, 2.28          # 侧窗下沿、上沿
B_ZR = 2.85                      # 车顶
B_ARCH = 0.58                    # 轮拱半径
B_XS0, B_XS1 = -7.86, 2.09       # 侧围后端、前端
DOORS = ((1.05, 2.15), (-3.95, -2.75))        # 前门、中门(右侧)的 x 范围
B_AISLE = 0.33                   # 扶手/立杆的 y
BUS_HEAD = dict(x=2.44, y=0.76, z=0.77, w=0.20, h=0.16)
BUS_TAIL = dict(x=-8.042, y=0.98, w=0.16, h=0.12, tail=0.98, red=0.84)
# 乘客座椅：(x, y, 地板高)。顺序就是 seat_passenger_1…N 的顺序
BUS_SEATS = ([(x, y, B_ZL) for x in (-1.25, -2.00, -2.75) for y in (0.53, 0.97)] + [(x, y, B_ZL) for x in (-1.25, -2.00) for y in (-0.53, -0.97)]
             + [(x, y, B_ZH) for x in (-5.15, -5.95) for y in (0.53, 0.97)] + [(x, y, B_ZH) for x in (-5.15, -5.95) for y in (-0.53, -0.97)]
             + [(-7.58, y, B_ZH) for y in (0.88, 0.44, 0.0, -0.44, -0.88)])
BUS_STANDS = [(0.30, 0.0), (-1.00, 0.0), (-2.00, 0.0), (-3.00, 0.0), (-3.55, 0.72), (-3.40, -0.62)]


def roof_profile(inset=0.0, z0=B_W1, n=6):
    """车顶断面外轮廓(从左下逆时针到右下…其实是 +Y 侧下端 -> 顶 -> -Y 侧下端)。inset=往里缩多少。"""
    r, yc, zc = 0.28 - inset, BH - 0.28, 2.57
    pts = [(BH - inset, z0), (BH - inset, zc)]
    pts += [(yc + r * math.cos(math.radians(t)), zc + r * math.sin(math.radians(t))) for t in [90 * i / n for i in range(1, n + 1)]]
    pts += [(-yc + r * math.cos(math.radians(t)), zc + r * math.sin(math.radians(t))) for t in [90 + 90 * i / n for i in range(n)]]
    pts += [(-(BH - inset), zc), (-(BH - inset), z0)]
    return pts


def bus_wheels(a, rim="Alu"):
    for n, s in (("FL", 1), ("FR", -1)):
        a.joint("Phys_Wheel_" + n, (0, s * B_YF, B_R))
        with a.bone("Phys_Wheel_" + n):
            wheel(a, (0, s * B_YF, B_R), s, B_R, B_W, rim, "front")
    for n, s in (("BL", 1), ("BR", -1)):
        a.joint("Phys_Wheel_" + n, (-B_WB, s * B_YR, B_R))
        with a.bone("Phys_Wheel_" + n):
            wheel(a, (-B_WB, s * B_YRO, B_R), s, B_R, B_W, rim, "outer")
            wheel(a, (-B_WB, s * B_YRI, B_R), s, B_R, B_W, rim, "inner")


def bus_lower(a, x0, x1, body, skirt):
    """一段窗下侧围(按左侧写)：上半截车身色(带轮拱缺口) + 下半截裙板 + 轮眉。"""
    s0 = math.degrees(math.asin((0.62 - B_R) / B_ARCH))
    half = B_ARCH * math.cos(math.radians(s0))
    axles = [ax for ax in (0.0, -B_WB) if x0 < ax - half and ax + half < x1]
    poly = [(x0, B_W0), (x1, B_W0), (x1, 0.62)]
    for ax in axles:
        poly += arc(ax, B_R, B_ARCH, s0, 180 - s0, 12)
    poly += [(x0, 0.62)]
    with cut(a, 0.6):
        a.prism(poly, 0.05, body, plane="xz", offset=BH - 0.025, bevel=0.004)
        edges = [x0] + [e for ax in reversed(axles) for e in (ax - 0.56, ax + 0.56)] + [x1]
        for xa, xb in zip(edges[0::2], edges[1::2]):
            a.span(xa, xb, BH - 0.05, BH, 0.30, 0.62, skirt, bevel=0.004, seg=1)
            a.span(xa + 0.01, xb - 0.01, BH - 0.012, BH + 0.012, 0.60, 0.645, "PlasticBlack", bevel=0.006, seg=1)     # 防擦条
    for ax in axles:
        a.tube([(x, BH - 0.005, z) for x, z in arc(ax, B_R, B_ARCH + 0.007, -18, 198, 18)], None, "PlasticBlack", flat=(0.06, 0.03))


def bus_windows(a, xs, hopper=True):
    """一串侧窗(按左侧写)：xs=立柱中心，相邻两根之间一块玻璃；立柱是玻璃后面的黑柱。"""
    for x in xs[1:-1]:
        sb(a, x - 0.04, x + 0.04, BH - 0.05, BH - 0.014, B_W0, B_W1, "PlasticBlack", bevel=0.003)
    for xa, xb in zip(xs, xs[1:]):
        if "noglass" not in DEBUG:
            with cut(a, 0.7):
                a.span(xa + 0.006, xb - 0.006, BH - 0.008, BH, B_W0 + 0.006, B_W1 - 0.006, GLASS, bevel=0.002, seg=1)
        if hopper:
            sb(a, xa + 0.04, xb - 0.04, BH - 0.045, BH - 0.016, 1.93, 1.96, "PlasticBlack", bevel=0.003)    # 上悬窗的横档


def bus_door(a, x0, x1, skirt):
    """一樘双扇玻璃门(关着，按左侧写，用的时候镜像到右侧)：门框条、玻璃、腰档、内拉手、中缝胶条、门楣、门槛。"""
    xm = (x0 + x1) / 2
    for xa, xb in ((x0 + 0.004, xm - 0.006), (xm + 0.006, x1 - 0.004)):
        pts = [(xa + 0.0225, 0.3825), (xb - 0.0225, 0.3825), (xb - 0.0225, 2.2375), (xa + 0.0225, 2.2375)]
        a.tube([(x, BH - 0.0225, z) for x, z in pts], None, "PlasticBlack", flat=(0.035, 0.045), closed=True, fillet=0.03)
        if "noglass" not in DEBUG:
            with cut(a, 0.7):
                a.span(xa + 0.02, xb - 0.02, BH - 0.027, BH - 0.019, 0.40, 2.22, GLASS, bevel=0.001, seg=1)
        sb(a, xa + 0.05, xb - 0.05, BH - 0.04, BH - 0.011, 1.095, 1.135, "PlasticBlack", bevel=0.003)
        hx = xb - 0.09 if xa < xm - 0.1 else xa + 0.09
        a.handle((hx, BH - 0.027, 1.30), 0.55, "BusRail", axis="z", out=0.05, r=0.012, normal="-y")
    sb(a, xm - 0.009, xm + 0.009, BH - 0.05, BH - 0.012, 0.37, 2.25, "Rubber", bevel=0.003)
    sb(a, x0, x1, BH - 0.05, BH - 0.012, 2.245, B_W1, "PlasticBlack", bevel=0.003)
    sb(a, x0, x1, BH - 0.05, BH, 0.30, 0.355, skirt, bevel=0.004)
    sb(a, x0 + 0.02, x1 - 0.02, BH - 0.15, BH - 0.052, B_ZL - 0.008, B_ZL + 0.008, "MetalYellow", bevel=0.003)   # 门口黄色警示条


def bus_part_shell(a, body="BusPaintCream", skirt="BusPaintTeal"):
    """公交外壳：车顶、侧围、车窗、前后脸、车门、后视镜、空调包。"""
    # 车顶(连两侧窗上的顶边梁一起拉通)：断面是一个开口朝下的壳
    if "noroof" not in DEBUG:
        with cut(a, 0.6):
            a.prism(roof_profile() + list(reversed(roof_profile(0.05))), 2.20 - (B_XS0 - 0.01), body, plane="yz", offset=(2.20 + B_XS0 - 0.01) / 2, bevel=0.003)
    # 左侧：整条侧围 + 七块大窗
    bus_lower(a, B_XS0, B_XS1, body, skirt)
    bus_windows(a, [-7.945, -6.70, -5.20, -3.70, -2.20, -0.70], hopper=True)
    bus_windows(a, [-0.70, 0.80, 2.30], hopper=False)
    for s in (1, -1):
        for x0, x1 in ((-0.74, -0.66),) if s > 0 else ():
            sb(a, x0, x1, BH - 0.05, BH - 0.014, B_W0, B_W1, "PlasticBlack", bevel=0.003)
        sb(a, -7.96, -7.84, min(s * (BH - 0.05), s * (BH - 0.014)), max(s * (BH - 0.05), s * (BH - 0.014)), B_W0, B_W1, "PlasticBlack", bevel=0.003)   # 最后一块窗后面的角柱
    # 右侧：三段侧围、两樘门、门柱和窗
    with mirror(a, -1):
        bus_lower(a, B_XS0, DOORS[1][0] - 0.02, body, skirt)
        bus_lower(a, DOORS[1][1] + 0.02, DOORS[0][0] - 0.02, body, skirt)
        bus_windows(a, [-7.945, -6.70, -5.20, DOORS[1][0] - 0.02], hopper=True)
        bus_windows(a, [DOORS[1][1] + 0.02, -0.85, DOORS[0][0] - 0.02], hopper=True)
        for x0, x1 in ((DOORS[1][0] - 0.06, DOORS[1][0]), (DOORS[1][1], DOORS[1][1] + 0.06), (DOORS[0][0] - 0.06, DOORS[0][0]), (DOORS[0][1], 2.28)):
            sb(a, x0, x1, BH - 0.056, BH - 0.014, 0.36, B_W1, "PlasticBlack", bevel=0.003)                 # 门柱
        for x0, x1 in DOORS:
            bus_door(a, x0, x1, skirt)
    # 前脸：下面一圈面罩 + 保险杠 + 黑色 A 柱 + 风挡 + 带路牌的前额
    yc = BH - 0.03
    xl, xr = B_XS1, DOORS[0][1] + 0.01
    with cut(a, 0.6):
        a.tube([(xl, yc, 0.84), (2.39, yc, 0.84), (2.39, -yc, 0.84), (xr, -yc, 0.84)], None, body, flat=(0.06, 0.56), fillet=0.14)
        a.tube([(xl, yc - 0.005, 0.42), (2.405, yc - 0.005, 0.42), (2.405, -(yc - 0.005), 0.42), (xr, -(yc - 0.005), 0.42)], None, "PlasticDark", flat=(0.09, 0.28), fillet=0.14)
    for s in (1, -1):
        a.cyl((2.33, s * (BH - 0.08), B_W0 - 0.02), (2.33, s * (BH - 0.08), 2.44), 0.07, "PlasticBlack", seg=12)
    if "noglass" not in DEBUG:
        with cut(a, 0.7):
            a.span(2.378, 2.386, -(BH - 0.09), BH - 0.09, B_W0, 2.44, GLASS, bevel=0.001, seg=1)
    sb(a, 2.365, 2.432, -(BH - 0.13), BH - 0.13, B_W0 - 0.02, B_W0 + 0.02, "PlasticBlack", bevel=0.006)   # 风挡下沿
    fore = roof_profile(z0=2.42)
    if "noroof" not in DEBUG:
        a.prism(fore, 0.20, body, plane="yz", offset=2.30, bevel=0.03)
        a.prism(roof_profile(z0=2.30), 0.15, body, plane="yz", offset=B_XS0 - 0.085, bevel=0.03)          # 后额
    sb(a, 2.39, 2.412, -0.86, 0.86, 2.50, 2.76, "GlossBlack", bevel=0.006)                                # 前电子路牌(空白)
    sb(a, 2.385, 2.418, -0.89, 0.89, 2.47, 2.50, "PlasticBlack", bevel=0.006)
    for s in (1, -1):
        with mirror(a, s):
            sb(a, 2.39, 2.412, 1.00, 1.12, 2.46, 2.50, "PlasticBlack", bevel=0.006)                       # 示廓灯座
            h = BUS_HEAD
            sb(a, 2.41, 2.432, 0.60, 1.04, 0.66, 0.88, "PlasticBlack", bevel=0.015)                       # 大灯座
            sb(a, 2.42, h["x"], h["y"] - h["w"] / 2, h["y"] + h["w"] / 2, h["z"] - h["h"] / 2, h["z"] + h["h"] / 2, "Chrome", bevel=0.004)
            sb(a, 2.42, 2.44, 0.89, 1.00, 0.69, 0.85, "PlasticOrange", bevel=0.004)
            a.cyl((2.42, 0.40, 0.42), (2.458, 0.40, 0.42), 0.045, "Chrome", seg=12)                       # 雾灯
            # 后视镜：从前额伸出来的弯臂 + 镜壳 + 镜片
            a.tube([(2.33, BH - 0.02, 2.52), (2.36, BH + 0.19, 2.46), (2.36, BH + 0.19, 2.20)], 0.016, "PlasticBlack", seg=8, fillet=0.06)
            sb(a, 2.33, 2.39, BH + 0.10, BH + 0.28, 1.80, 2.22, "PlasticBlack", bevel=0.02)
            sb(a, 2.322, 2.35, BH + 0.115, BH + 0.265, 1.82, 2.20, "Mirror", bevel=0.003)
    sb(a, 2.44, B_XF, -0.22, 0.22, 0.35, 0.49, "PlasticWhite", bevel=0.003)                               # 前牌照(空白)
    for yp, yb in ((0.62, 0.50), (-0.30, -0.42)):                                                         # 雨刷
        a.cyl((2.38, yp, B_W0 + 0.01), (2.442, yp, B_W0 + 0.01), 0.018, "PlasticBlack", seg=8)
        a.rod((2.425, yp, B_W0 + 0.01), (2.41, yb, B_W0 + 0.52), 0.007, "PlasticBlack", seg=6)
        sb(a, 2.392, 2.408, yb - 0.012, yb + 0.012, B_W0 + 0.20, B_W0 + 0.86, "Rubber", bevel=0.003)
    # 后脸：下围一圈 + 保险杠 + 发动机舱盖 + 尾灯座 + 后窗四周 + 圆角柱 + 后路牌
    with cut(a, 0.6):
        a.tube([(B_XS0, yc, 0.82), (-7.99, yc, 0.82), (-7.99, -yc, 0.82), (B_XS0, -yc, 0.82)], None, body, flat=(0.06, 0.60), fillet=0.10)
        a.tube([(B_XS0, yc - 0.005, 0.40), (-8.005, yc - 0.005, 0.40), (-8.005, -(yc - 0.005), 0.40), (B_XS0, -(yc - 0.005), 0.40)], None, "PlasticDark", flat=(0.09, 0.24), fillet=0.10)
        a.span(-8.034, -8.0, -0.80, 0.80, 0.60, 1.07, body, bevel=0.008, seg=1)                           # 发动机舱盖
    sb(a, -8.044, -8.02, -0.60, 0.60, 0.64, 0.84, "GrilleDark", bevel=0.005)
    sb(a, -8.044, -8.02, -0.22, 0.22, 0.90, 1.03, "PlasticWhite", bevel=0.003)                            # 后牌照(空白)
    xw0, xw1 = -8.015, -7.965
    yw = BH - 0.07
    with cut(a, 0.6):
        a.span(xw0, xw1, -yw, yw, B_W0, 1.36, body, bevel=0.004, seg=1)
        a.span(xw0, xw1, -yw, yw, 2.20, 2.30, body, bevel=0.004, seg=1)
        for s in (1, -1):
            a.span(xw0, xw1, min(s * 0.90, s * yw), max(s * 0.90, s * yw), 1.36, 2.20, body, bevel=0.004, seg=1)
    if "noglass" not in DEBUG:
        a.span(-7.994, -7.986, -0.92, 0.92, 1.34, 2.22, GLASS, bevel=0.001, seg=1)
    sb(a, -8.032, -8.0, -0.56, 0.56, 2.40, 2.66, "GlossBlack", bevel=0.006)                               # 后电子路牌(空白)
    t = BUS_TAIL
    for s in (1, -1):
        with mirror(a, s):
            a.cyl((-7.95, BH - 0.07, B_W0 - 0.02), (-7.95, BH - 0.07, 2.32), 0.07, body, seg=12)          # 后圆角柱
            sb(a, -8.032, -8.0, 0.86, 1.10, 0.62, 1.08, "PlasticBlack", bevel=0.012)                      # 尾灯座：上位置灯、中刹车灯、下转向灯
            for z, m in ((t["tail"], "PlasticRed"), (t["red"], "PlasticRed"), (0.70, "PlasticOrange")):
                sb(a, t["x"], -8.02, t["y"] - t["w"] / 2, t["y"] + t["w"] / 2, z - t["h"] / 2, z + t["h"] / 2, m, bevel=0.004)
            sb(a, -8.032, -8.0, 1.00, 1.12, 2.36, 2.40, "PlasticBlack", bevel=0.006)                      # 后示廓灯座
    # 裙板上的检修盖、油箱口、发动机舱侧格栅、排气管
    for s in (1, -1):
        with mirror(a, s):
            with cut(a, 0.7):
                a.span(-2.10, -0.90, BH - 0.01, BH + 0.007, 0.34, 0.585, skirt, bevel=0.006, seg=1)
            a.cyl((-1.02, BH, 0.46), (-1.02, BH + 0.014, 0.46), 0.018, "Steel", seg=8)
            sb(a, -7.60, -6.90, BH - 0.01, BH + 0.008, 0.68, 1.02, "GrilleDark", bevel=0.005)
    a.cyl((-4.30, BH - 0.004, 0.86), (-4.30, BH + 0.008, 0.86), 0.09, "PlasticBlack", seg=14, bevel=0.004)
    a.cyl((-7.90, 0.80, 0.22), (-8.046, 0.80, 0.21), 0.04, "SteelDark", seg=8)
    # 车顶：空调包(两个风机、两侧进风格栅) + 两个天窗
    if "noroof" not in DEBUG:
        a.span(-4.30, -1.50, -0.90, 0.90, B_ZR - 0.01, 3.10, "PlasticWhite", bevel=0.08, seg=3)
        for x in (-3.55, -2.25):
            a.cyl((x, 0, 3.09), (x, 0, 3.112), 0.36, "GrilleDark", seg=20, bevel=0.004)
            a.cyl((x, 0, 3.10), (x, 0, 3.124), 0.08, "PlasticBlack", seg=10)
        for s in (1, -1):
            sb(a, -4.05, -1.75, s * 0.89, s * 0.912, 2.93, 3.03, "GrilleDark", bevel=0.005)
        for x in (0.60, -6.30):
            a.span(x, x + 0.80, -0.36, 0.36, B_ZR - 0.01, B_ZR + 0.04, "PlasticGrey", bevel=0.015, seg=1)
            sb(a, x + 0.05, x + 0.75, -0.31, 0.31, B_ZR + 0.03, B_ZR + 0.055, "PlasticWhite", bevel=0.01)


def bus_seat(a, x, y, zf, shell="BusSeatShell", pad="BusSeatPad", handle=0):
    """一个乘客座(朝 +X)：座盆、坐垫、靠背、靠垫，handle=±1 时在靠背顶上靠过道的一侧加拉手。返回坐垫上表面高度。"""
    a.span(x - 0.20, x + 0.22, y - 0.21, y + 0.21, zf + 0.40, zf + 0.45, shell, bevel=0.022, seg=2)
    sb(a, x - 0.16, x + 0.20, y - 0.18, y + 0.18, zf + 0.43, zf + 0.468, pad, bevel=0.012)
    with a.at((x - 0.205, y, zf + 0.44), rot=(0, -12, 0)):
        a.span(-0.025, 0.025, -0.21, 0.21, 0.0, 0.52, shell, bevel=0.022, seg=2)
        sb(a, 0.0, 0.042, -0.17, 0.17, 0.07, 0.44, pad, bevel=0.012)
        if handle:
            ya = handle * 0.20
            a.tube([(0, ya, 0.50), (0, ya, 0.58), (0, ya - handle * 0.14, 0.58), (0, ya - handle * 0.14, 0.50)], 0.012, "BusRail", seg=6, fillet=0.03)
    return zf + 0.468


def pole(a, x, y, z0, z1, button=False):
    """立杆(黄色)，可带下车按钮。"""
    a.cyl((x, y, z0), (x, y, z1), 0.017, "BusRail", seg=8)
    if button:
        sb(a, x - 0.028, x + 0.028, y - 0.03, y + 0.03, 1.42 + (z0 - B_ZL), 1.50 + (z0 - B_ZL), "PlasticYellow", bevel=0.008)
        a.cyl((x, y, 1.46 + (z0 - B_ZL)), (x + 0.04, y, 1.46 + (z0 - B_ZL)), 0.014, "PlasticRed", seg=8)


def bus_part_floor(a):
    """地板、台阶、后平台、轮舱罩、车桥。"""
    hx, hy = 0.66, 0.52                                               # 前轮舱罩：x 半长、内壁 y
    low = [(-4.10, -1.20), (-hx, -1.20), (-hx, -hy), (hx, -hy), (hx, -1.20), (2.36, -1.20), (2.36, 1.20), (hx, 1.20), (hx, hy), (-hx, hy), (-hx, 1.20), (-4.10, 1.20)]
    rx0, rx1, ry = -B_WB - 0.66, -B_WB + 0.66, 0.56
    high = [(-7.97, -1.20), (rx0, -1.20), (rx0, -ry), (rx1, -ry), (rx1, -1.20), (-4.40, -1.20), (-4.40, 1.20), (rx1, 1.20), (rx1, ry), (rx0, ry), (rx0, 1.20), (-7.97, 1.20)]
    with cut(a, 0.7):
        a.prism(low, 0.07, "BusFloor", plane="xy", offset=B_ZL - 0.035, bevel=0.003)
        a.prism(high, B_ZH - 0.33, "BusFloor", plane="xy", offset=(B_ZH + 0.33) / 2, bevel=0.003)
        a.span(-4.40, -4.10, -1.20, 1.20, 0.33, 0.60, "BusFloor", bevel=0.003, seg=1)                     # 中间一级台阶
    for x, z in ((-4.10, 0.60), (-4.40, B_ZH)):                                                           # 台阶黄色防滑条
        sb(a, x - 0.06, x + 0.008, -1.19, 1.19, z - 0.012, z + 0.007, "MetalYellow", bevel=0.003)
    for s in (1, -1):
        with mirror(a, s):
            # 前轮舱罩(四块板围出空腔，前轮打方向不会碰到)
            with cut(a, 0.7):
                a.span(-hx, hx, hy, 1.205, 1.00, 1.04, "PlasticDark", bevel=0.004, seg=1)
                a.span(-hx, hx, hy, hy + 0.04, 0.33, 1.00, "PlasticDark", bevel=0.004, seg=1)
                for x in (-hx, hx - 0.04):
                    a.span(x, x + 0.04, hy + 0.04, 1.205, 0.33, 1.00, "PlasticDark", bevel=0.004, seg=1)
                # 后轮舱罩
                a.span(rx0, rx1, ry, 1.205, 0.98, 1.02, "PlasticDark", bevel=0.004, seg=1)
                a.span(rx0, rx1, ry, ry + 0.04, 0.33, 0.98, "PlasticDark", bevel=0.004, seg=1)
                for x in (rx0, rx1 - 0.04):
                    a.span(x, x + 0.04, ry + 0.04, 1.205, 0.33, 0.98, "PlasticDark", bevel=0.004, seg=1)
            a.cyl((0, hy + 0.02, B_R), (0, B_YF - 0.18, B_R), 0.055, "TruckChassis", seg=10)             # 前桥轴头
            a.cyl((-B_WB, ry + 0.02, B_R), (-B_WB, B_YRI - 0.10, B_R), 0.07, "TruckChassis", seg=10)
    sb(a, -0.07, 0.07, -hy - 0.03, hy + 0.03, 0.22, 0.325, "TruckChassis", bevel=0.01)                    # 下沉式前桥
    sb(a, -B_WB - 0.25, -B_WB + 0.25, -0.35, 0.35, 0.20, 0.325, "TruckChassis", bevel=0.04)               # 后桥主减速器
    sb(a, -7.80, -6.20, -0.60, 0.60, 0.24, 0.325, "CastIron", bevel=0.03)                                 # 发动机油底
    for s in (1, -1):                                                                                     # 车底纵梁
        with cut(a, 0.9):
            a.span(-4.0, 1.9, s * 0.40 - 0.04, s * 0.40 + 0.04, 0.25, 0.318, "TruckChassis", bevel=0.006, seg=1)


def bus_part_interior(a):
    """车内：司机区(座椅、驾驶台、方向盘、隔栏)、投币箱、乘客座椅、立杆和横扶手、吊环、站立区靠垫、顶棚风道和灯。"""
    zl = B_ZL
    # 司机区地台 + 座椅 + 驾驶台 + 侧操纵台
    with cut(a, 0.7):
        a.span(0.70, 2.30, 0.26, 1.195, zl - 0.01, 0.56, "PlasticDark", bevel=0.006, seg=1)
    sx, sy = 1.22, 0.74
    sb(a, sx - 0.15, sx + 0.17, sy - 0.16, sy + 0.16, 0.55, 0.65, "PlasticBlack", bevel=0.02)
    top = soft_seat(a, sx, sy, 0.64, "TruckSeat", back_h=0.66)
    a.joint("seat_driver", (sx - 0.04, sy, top))
    a.prism([(2.35, 0.55), (2.35, 1.14), (2.05, 1.14), (1.90, 1.08), (1.86, 0.92), (1.98, 0.55)], 0.92, "PlasticDark", plane="xz", offset=0.73, bevel=0.012)
    sb(a, 1.86, 2.04, sy - 0.22, sy + 0.22, 1.09, 1.21, "PlasticBlack", bevel=0.03)                       # 仪表罩
    with a.at((1.852, sy, 1.15), rot=(0, 14, 0)):
        sb(a, -0.012, 0.012, -0.18, 0.18, -0.04, 0.04, "Black", bevel=0.003)
        for y in (-0.09, 0.09):
            a.cyl((-0.008, y, 0), (-0.02, y, 0), 0.034, "PlasticWhite", seg=12)
    steering(a, (1.74, sy, 1.27), 22, 0.23, 0.46)
    sb(a, 0.95, 1.86, 1.03, 1.195, 0.55, 1.02, "PlasticDark", bevel=0.015)                                # 左侧操纵台(开关门按钮)
    for i, m in enumerate(("PlasticRed", "PlasticGreen", "PlasticYellow", "PlasticWhite")):
        a.cyl((1.30 + 0.09 * i, 1.10, 1.015), (1.30 + 0.09 * i, 1.10, 1.035), 0.02, m, seg=8)
    a.rod((1.62, 1.10, 1.01), (1.66, 1.08, 1.12), 0.009, "PlasticBlack", seg=6)
    for y, w in ((sy - 0.05, 0.06), (sy + 0.12, 0.05)):                                                   # 刹车、油门
        with a.at((1.94, y, 0.66), rot=(0, 35, 0)):
            sb(a, -0.008, 0.008, -w / 2, w / 2, -0.06, 0.06, "Rubber", bevel=0.003)
    # 司机隔栏：背后一面半高隔板 + 上面玻璃，过道一侧一扇半高小门 + 两根立杆
    with cut(a, 0.7):
        a.span(0.70, 0.735, 0.26, 1.195, 0.57, 1.32, "PlasticGrey", bevel=0.006, seg=1)
        if "noglass" not in DEBUG:
            a.span(0.713, 0.721, 0.28, 1.19, 1.32, 1.95, GLASS, bevel=0.001, seg=1)
        a.span(0.745, 1.60, 0.26, 0.29, 0.58, 1.30, "PlasticGrey", bevel=0.006, seg=1)
    sb(a, 0.70, 0.735, 0.26, 1.195, 1.95, 1.99, "Alu", bevel=0.006)
    a.tube([(0.76, 0.275, 1.36), (1.62, 0.275, 1.36)], 0.015, "BusRail", seg=6)
    pole(a, 0.7175, 0.243, zl, 2.81)
    pole(a, 1.64, 0.275, 0.55, 1.40)
    # 投币箱(前门里面，挨着司机小门) + 刷卡机
    a.cyl((1.86, 0.10, zl), (1.86, 0.10, 0.98), 0.045, "MetalGrey", seg=10)
    sb(a, 1.74, 1.98, -0.03, 0.23, 0.97, 1.30, "MetalGrey", bevel=0.015)
    sb(a, 1.80, 1.92, 0.04, 0.16, 1.29, 1.312, "Black", bevel=0.004)
    sb(a, 1.80, 1.92, -0.042, -0.02, 1.08, 1.20, "PlasticBlack", bevel=0.004)
    a.rod((1.70, -0.02, 1.25), (1.66, -0.06, 1.42), 0.012, "MetalGrey", seg=6)
    with a.at((1.655, -0.065, 1.46), rot=(0, 0, 35)):
        sb(a, -0.05, 0.05, -0.02, 0.02, -0.07, 0.07, "PlasticYellow", bevel=0.008)
    # 乘客座椅(两人一排的共用一根横梁和一条腿) + 座位骨骼
    for i, (x, y, zf) in enumerate(BUS_SEATS):
        bench = x < -7.0
        aisle = abs(y) < 0.7 and not bench
        top = bus_seat(a, x, y, zf, handle=(-1 if y > 0 else 1) if aisle else 0)
        a.joint("seat_passenger_%d" % (i + 1), (x - 0.03, y, top))
        if aisle:
            s = 1 if y > 0 else -1
            sb(a, x - 0.06, x + 0.06, min(s * 0.33, s * 1.20), max(s * 0.33, s * 1.20), zf + 0.355, zf + 0.405, "Alu", bevel=0.008)
            sb(a, x - 0.03, x + 0.03, min(s * 0.33, s * 0.39), max(s * 0.33, s * 0.39), zf - 0.01, zf + 0.36, "Alu", bevel=0.006)
    with cut(a, 0.7):
        a.span(-7.96, -7.32, -1.195, 1.195, B_ZH - 0.01, B_ZH + 0.40, "PlasticDark", bevel=0.01, seg=1)   # 后排座下面的发动机罩
    # 横扶手(低地板段低一些，后平台段高一些) + 吊杆 + 吊环
    for s in (1, -1):
        y = s * B_AISLE
        a.tube([(0.72, y, 2.25), (-4.22, y, 2.25)], 0.016, "BusRail", seg=8)
        a.tube([(-4.50, y, 2.56), (-7.25, y, 2.56)], 0.016, "BusRail", seg=8)
        for x in (0.0, -1.60, -3.50):
            a.rod((x, y, 2.25), (x, y, 2.81), 0.012, "BusRail", seg=6)
        for x in (-5.55, -6.80):
            a.rod((x, y, 2.56), (x, y, 2.81), 0.012, "BusRail", seg=6)
        for x in (-0.35, -0.95, -2.35, -2.95, -3.75):
            sb(a, x - 0.014, x + 0.014, y - 0.004, y + 0.004, 2.08, 2.245, "PlasticGrey", bevel=0.002)
            a.tube([(x + 0.05 * math.cos(TAU * k / 6), y, 2.02 + 0.05 * math.sin(TAU * k / 6)) for k in range(6)], 0.007, "PlasticGrey", seg=5, closed=True)
    # 立杆：轮舱后、门边、站立区、平台口
    pole(a, -0.72, B_AISLE, zl, 2.25, button=True)
    pole(a, -0.72, -B_AISLE, zl, 2.25)
    pole(a, -3.08, B_AISLE, zl, 2.25)
    pole(a, -4.04, B_AISLE, zl, 2.25, button=True)
    pole(a, -2.68, -B_AISLE, zl, 2.25, button=True)
    pole(a, -4.02, -B_AISLE, zl, 2.25)
    pole(a, -2.70, -1.02, zl, 2.50)
    pole(a, -4.00, -1.02, zl, 2.50)
    pole(a, 0.95, -1.02, zl, 2.50)
    for s in (1, -1):
        pole(a, -4.48, s * B_AISLE, B_ZH, 2.56)
        pole(a, -6.38, s * B_AISLE, B_ZH, 2.56, button=s > 0)
    # 站立区(中门对面)：靠垫 + 横杆
    sb(a, -3.98, -3.14, 1.10, 1.195, 1.08, 1.34, "BusSeatPad", bevel=0.035)
    a.tube([(-3.14, 1.19, 0.98), (-3.14, 1.08, 0.98), (-3.98, 1.08, 0.98), (-3.98, 1.19, 0.98)], 0.016, "BusRail", seg=8, fillet=0.05)
    # 前轮舱罩上的行李挡杆
    for s in (1, -1):
        a.tube([(-0.60, s * 0.56, 1.03), (-0.60, s * 0.56, 1.20), (0.60, s * 0.56, 1.20), (0.60, s * 0.56, 1.03)], 0.014, "BusRail", seg=6, fillet=0.05)
    # 顶棚两侧风道 + 中间灯带
    if "noroof" not in DEBUG:
        for s in (1, -1):
            with mirror(a, s):
                with cut(a, 0.9):
                    a.prism([(1.205, 2.30), (1.205, 2.50), (0.78, 2.795), (0.78, 2.70)], 2.15 - (B_XS0 + 0.01), "PlasticWhite", plane="yz", offset=(2.15 + B_XS0 + 0.01) / 2, bevel=0.003)
        for x0, x1 in ((0.2, -1.6), (-2.0, -3.8), (-4.6, -6.4)):
            sb(a, x0, x1, -0.13, 0.13, 2.775, 2.82, "PlasticWhite", bevel=0.008)
    for i, (x, y) in enumerate(BUS_STANDS):
        a.joint("stand_%d" % (i + 1), (x, y, zl))


def bus_lamps(a):
    a.no_hit()
    with a.at((B_SHIFT, 0, 0)):
        h, t = BUS_HEAD, BUS_TAIL
        for s in (1, -1):
            lens(a, (h["x"] + 0.006, s * h["y"], h["z"]), h["w"] - 0.012, h["h"] - 0.012, "+x", "Head")
            lens(a, (t["x"] - 0.006, s * t["y"], t["tail"]), t["w"] - 0.012, t["h"] - 0.012, "-x", "Tail")
            lens(a, (t["x"] - 0.006, s * t["y"], t["red"]), t["w"] - 0.012, t["h"] - 0.012, "-x", "Red")
            lens(a, (2.418, s * 1.06, 2.48), 0.09, 0.026, "+x", "Green")
            lens(a, (-8.038, s * 1.06, 2.38), 0.09, 0.026, "-x", "Green")


@prop("SKM_Bus_City", "vehicle", keep_origin=True)
def bus_city(a):
    """城市公交：10.5 米低地板，右侧前门和中门，23 个乘客座。"""
    a.cut = 0.4
    with a.at((B_SHIFT, 0, 0)):
        bus_wheels(a)
        bus_part_shell(a)
        bus_part_floor(a)
        bus_part_interior(a)


prop("SM_Bus_City_Lamps", "vehicle_static", keep_origin=True, nanite=False)(bus_lamps)
