# 摩天轮(Sample mod 的景点建筑)：不转的支架和站台、转轮、三种颜色的轿厢，一共 5 个静态网格。
# 坐标：米，+Z上。转轮在 XZ 平面，转轴沿 Y。"前" = +Y(和钟楼会堂 fam_landmark.py 的正门同一侧；导入 UE 后 Y 取反)。
# 原点：Base = 轮心正下方的地面；Wheel = 轮心；Gondola = 吊点(挂在转轮横轴上的那一点)。
# 尺寸对应：轮心高 33.5，吊点半径 30(18 个吊点，每 20° 一个) -> 最低吊点高 3.5；轿厢地板顶面在吊点下 2.90 -> 高 0.60 = 站台台面。
import math

from mathutils import Matrix

from props import prop

AXLE_Z = 33.5              # 轮心高度
R = 30.0                   # 轮辋半径(也是吊点半径)
RY = 1.5                   # 两圈轮辋在 y=±1.5
LEG_Y = 3.2                # 两片 A 字支架所在的 y
FOOT_X = 13.5
LEG_R = 0.40
DECK = 0.60                # 站台台面高
DY0, DY1, DX = 1.15, 6.5, 6.0
WHITE = "FerrisWhite"
ALONG_Y = Matrix.Rotation(-math.pi / 2, 4, "X")     # 车削件的轴(局部 Z)转到 +Y


def ring_y(a, r0, r1, y0, y1, mat, z=0.0, seg=32):
    """沿 Y 的空心圆筒(内半径 r0，外半径 r1)，轴过 (0, *, z)。"""
    a.lathe([(r0, y0), (r1, y0), (r1, y1), (r0, y1), (r0, y0)], mat, seg=seg,
            matrix=Matrix.Translation((0, 0, z)) @ ALONG_Y, rings=False)


def leg_x(z):
    """支架斜腿轴线在高度 z 处的 |x|。"""
    return FOOT_X * (1 - z / AXLE_Z)


# ------------------------------------------------------------------ 支架和站台(不转)
@prop("SM_Ferris_Base", "sample_static", keep_origin=True)
def ferris_base(a):
    a.cut = 1.6
    for sy in (-1, 1):
        y = sy * LEG_Y
        for sx in (-1, 1):
            # 混凝土墩；斜腿从墩子里起，顶端插进轴承座(两条腿在座里不相碰，免得侧面叠在一起)
            a.box((sx * FOOT_X, y, 0.20), (2.4, 2.4, 0.40), "Concrete", bevel=0.04, seg=1)
            p0, p1 = (sx * leg_x(0.35), y, 0.35), (sx * leg_x(AXLE_Z - 1.3), y, AXLE_Z - 1.3)
            a.cyl(p0, p1, LEG_R, WHITE, seg=16, bevel=0.015)
            a.hit_capsule(p0, p1, LEG_R)
            a.hit(sx * FOOT_X - 1.2, sx * FOOT_X + 1.2, y - 1.2, y + 1.2, 0, 0.40)
        levels = (6.5, 13.0, 19.5, 26.0)
        for z, r in zip(levels, (0.24, 0.22, 0.20, 0.18)):              # 横撑
            a.rod((-leg_x(z), y, z), (leg_x(z), y, z), r, WHITE, seg=10)
        for z0, z1 in zip(levels, levels[1:]):                          # 交叉斜撑(两根粗细不同，交叉处不叠面)
            a.rod((-leg_x(z0), y, z0), (leg_x(z1), y, z1), 0.125, WHITE, seg=8)
            a.rod((leg_x(z0), y, z0), (-leg_x(z1), y, z1), 0.095, WHITE, seg=8)
        # 轴承座：圆鼓 + 外侧的深色端盖
        ring_y(a, 0.45, 1.50, y - 0.50, y + 0.50, WHITE, z=AXLE_Z, seg=32)
        ring_y(a, 0.45, 0.90, min(sy * 3.65, sy * 3.82), max(sy * 3.65, sy * 3.82), "MetalDark", z=AXLE_Z, seg=24)
    a.cyl((0, -3.95, AXLE_Z), (0, 3.95, AXLE_Z), 0.50, "SteelDark", seg=24, bevel=0.03)       # 主轴

    # ---------------- 上客站台(只在前侧)
    n = 18
    pitch = (DY1 - DY0) / n
    for i in range(n):                                                  # 台面木板，板缝 1 厘米
        y0 = DY0 + i * pitch
        a.span(-DX, DX, y0, y0 + pitch - (0.01 if i < n - 1 else 0.0), 0.54, DECK, "Plank", bevel=0.006, seg=1, grain="x")
    for x in (-5.7, -3.8, -1.9, 0.0, 1.9, 3.8, 5.7):                    # 板下的龙骨和立柱
        a.span(x - 0.05, x + 0.05, 1.22, 6.40, 0.42, 0.54, "MetalDark", bevel=0)
        for y in (1.32, 3.85):
            a.span(x - 0.06, x + 0.06, y - 0.06, y + 0.06, 0.0, 0.42, "MetalDark", bevel=0)
    for sx in (-1, 1):                                                  # 两侧和外沿的裙板(朝轮子的内侧敞开)
        a.span(min(sx * 5.92, sx * 5.97), max(sx * 5.92, sx * 5.97), 1.20, 6.47, 0.02, 0.54, "MetalGrey", bevel=0)
    a.span(-5.92, 5.92, 6.42, 6.47, 0.02, 0.54, "MetalGrey", bevel=0)
    a.hit(-DX, DX, DY0, DY1, 0.0, DECK)

    # 台阶：4 个踢面(每级高 0.15、深 0.30)，整个侧面轮廓一次拉伸
    a.prism([(6.5, 0.0), (7.4, 0.0), (7.4, 0.15), (7.1, 0.15), (7.1, 0.30), (6.8, 0.30), (6.8, 0.45), (6.5, 0.45)],
            4.0, "Concrete", plane="yz", bevel=0.008, seg=1, grain="x")
    for i in range(3):
        a.hit(-2.0, 2.0, 6.5 + i * 0.30, 6.8 + i * 0.30, 0.0, 0.45 - i * 0.15)

    # 栏杆：高 1.1，外沿(让开台阶口)和左右两侧
    top, mid = DECK + 1.1 - 0.045, DECK + 0.55
    for sx in (-1, 1):
        x, y = sx * 5.93, 6.42
        for z, r in ((top, 0.045), (mid, 0.022)):
            a.tube([(sx * 2.02, y, z), (x, y, z), (x, 1.22, z)], r, WHITE, seg=8, fillet=0.10)
        for px in (2.05, 3.30, 4.55):
            a.span(sx * px - 0.03, sx * px + 0.03, y - 0.03, y + 0.03, DECK, top, WHITE, bevel=0)
        for py in (1.25, 2.52, 3.80, 5.10, 6.30):
            a.span(x - 0.03, x + 0.03, py - 0.03, py + 0.03, DECK, top, WHITE, bevel=0)
        a.hit(min(sx * 2.0, sx * 5.97), max(sx * 2.0, sx * 5.97), y - 0.04, y + 0.04, DECK, DECK + 1.1)
        a.hit(x - 0.04, x + 0.04, 1.20, 6.46, DECK, DECK + 1.1)


# ------------------------------------------------------------------ 转轮(原点在轮心)
def polar(r, deg, y):
    t = math.radians(deg)
    return (r * math.cos(t), y, r * math.sin(t))


@prop("SM_Ferris_Wheel", "sample_static", keep_origin=True)
def ferris_wheel(a):
    a.ground = False
    a.no_hit()
    a.cut = 4.8
    # 轮毂：空心圆筒套在主轴外面，两端各一圈接辐条的法兰
    ring_y(a, 0.70, 1.60, -1.70, 1.70, WHITE, seg=36)
    for s in (-1, 1):
        ring_y(a, 1.55, 2.00, s * RY - 0.135, s * RY + 0.135, "MetalRed", seg=36)
    for s in (-1, 1):
        y = s * RY
        # 外轮辋、辋内弦杆、内环(半径, 杆半径, 截面段数, 圆周段数)。侧面里的杆件粗细都不一样，交叉处不叠面
        for radius, r, seg, n in ((R, 0.165, 8, 144), (27.6, 0.105, 6, 144), (18.0, 0.12, 6, 72)):
            a.tube([polar(radius, i * 360 / n, y) for i in range(n)], r, WHITE, seg=seg, closed=True)
        for k in range(36):                                             # 辐条
            a.rod(polar(1.75, k * 10, y), polar(R, k * 10, y), 0.075, WHITE, seg=6)
        for k in range(72):                                             # 轮辋和弦杆之间的之字腹杆
            r0, r1 = (27.6, R) if k % 2 == 0 else (R, 27.6)
            a.rod(polar(r0, k * 5, y), polar(r1, (k + 1) * 5, y), 0.048, WHITE, seg=5)
    for k in range(18):
        # 吊点横轴：中段(套轿厢轴套的轴颈)收细到 0.072，两边 0.09
        a.lathe([(0, -RY), (0.09, -RY), (0.09, -0.30), (0.072, -0.30), (0.072, 0.30), (0.09, 0.30), (0.09, RY), (0, RY)], "SteelDark", seg=10,
                matrix=Matrix.Translation(polar(R, k * 20, 0)) @ ALONG_Y, rings=False)
        a.rod(polar(R, k * 20 + 10, -RY), polar(R, k * 20 + 10, RY), 0.0825, WHITE, seg=8)     # 吊点之间的横杆
    # 两侧面之间的交叉拉杆只放在内环上(轮辋处轿厢要在两圈中间转过，不能有斜杆)
    for k in range(36):
        a.rod(polar(18.0, k * 10, -RY), polar(18.0, k * 10, RY), 0.075, WHITE, seg=6)
        s = 1 if k % 2 == 0 else -1
        a.rod(polar(18.0, k * 10, -s * RY), polar(18.0, (k + 1) * 10, s * RY), 0.045, WHITE, seg=5)


# ------------------------------------------------------------------ 轿厢(原点在吊点)
FZ = -2.90                 # 地板顶面
CZ = -0.45                 # 吊顶底面
SILL = FZ + 1.0            # 下半实心面板的上沿
HEAD = -0.59               # 窗顶(上面是檐板)


def gondola(a, paint):
    a.ground = False
    a.cut = 1.3

    def box(x0, x1, y0, y1, z0, z1, mat, **kw):
        kw.setdefault("bevel", 0)
        kw.setdefault("seg", 1)
        a.span(min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), z0, z1, mat, **kw)

    # 吊架：套在横轴上的空心轴套 + 两根人字吊臂
    ring_y(a, 0.08, 0.12, -0.25, 0.25, "SteelDark", seg=20)
    for s in (-1, 1):
        a.rod((s * 0.10, 0, 0.0), (s * 0.88, 0, -0.31), 0.04, WHITE, seg=8)
        box(s * 0.80, s * 0.96, -0.08, 0.08, -0.34, -0.25, "MetalDark")        # 吊臂脚下的座板(下半截埋在顶里)

    # 厢底(漆面) + 深色防滑地垫
    a.prism([(-1.1, -0.85), (-1.0, -0.95), (1.0, -0.95), (1.1, -0.85), (1.1, 0.85), (1.0, 0.95), (-1.0, 0.95), (-1.1, 0.85)],
            0.08, paint, plane="xy", offset=-2.96, bevel=0.012, seg=1)
    a.prism([(-1.04, -0.89), (1.04, -0.89), (1.04, 0.88), (0.5, 0.88), (0.5, 0.95), (-0.5, 0.95), (-0.5, 0.88), (-1.04, 0.88)],
            0.02, "RubberGrey", plane="xy", offset=-2.91, bevel=0)
    # 弧顶
    arc = [(1.1 - 2.2 * i / 10, -0.36 + 0.16 * math.sin(math.pi * i / 10)) for i in range(11)]
    a.prism([(-1.1, CZ), (1.1, CZ)] + arc, 1.9, paint, plane="xz", bevel=0.02, seg=1, grain="x")
    # 四角立柱
    for sx in (-1, 1):
        for sy in (-1, 1):
            box(sx * 1.01, sx * 1.10, sy * 0.86, sy * 0.95, -2.92, CZ, paint, bevel=0.028, seg=2)

    # 左右两面：下面板、腰线、中梃、两块玻璃、檐板
    for s in (-1, 1):
        box(s * 1.04, s * 1.09, -0.86, 0.86, -2.92, SILL, paint)
        box(s * 1.03, s * 1.10, -0.86, 0.86, SILL, SILL + 0.06, WHITE)
        box(s * 1.03, s * 1.10, -0.86, 0.86, HEAD, CZ, paint)
        box(s * 1.045, s * 1.085, -0.02, 0.02, SILL + 0.06, HEAD, WHITE)
        for y0, y1 in ((-0.86, -0.02), (0.02, 0.86)):
            box(s * 1.059, s * 1.071, y0, y1, SILL + 0.06, HEAD, "Glass")
    # 后面(门对面)：同样的做法，两根中梃
    box(-1.01, 1.01, -0.94, -0.89, -2.92, SILL, paint)
    box(-1.01, 1.01, -0.95, -0.88, SILL, SILL + 0.06, WHITE)
    box(-1.01, 1.01, -0.95, -0.88, HEAD, CZ, paint)
    for x in (-0.34, 0.34):
        box(x - 0.02, x + 0.02, -0.935, -0.895, SILL + 0.06, HEAD, WHITE)
    for x0, x1 in ((-1.01, -0.36), (-0.32, 0.32), (0.36, 1.01)):
        box(x0, x1, -0.921, -0.909, SILL + 0.06, HEAD, "Glass")
    # 前面：门洞宽 1.0、高 2.25，没有门扇、没有门槛；两侧是窄墙
    for s in (-1, 1):
        box(s * 0.50, s * 0.56, 0.88, 0.95, -2.92, FZ + 2.25, WHITE)          # 门框立边
        box(s * 0.56, s * 1.01, 0.89, 0.94, -2.92, SILL, paint)
        box(s * 0.56, s * 1.01, 0.88, 0.95, SILL, SILL + 0.06, WHITE)
        box(s * 0.56, s * 1.01, 0.909, 0.921, SILL + 0.06, HEAD, "Glass")
        box(s * 0.56, s * 1.01, 0.89, 0.94, HEAD, CZ, paint)                  # 门框两侧的檐板
    box(-0.56, 0.56, 0.88, 0.95, FZ + 2.25, HEAD, WHITE)                     # 门框上沿
    box(-0.56, 0.56, 0.89, 0.94, HEAD, CZ, paint)                            # 门楣

    # 长凳：靠 ±X 两面墙，座深 0.40、座面高 0.45
    for s in (-1, 1):
        box(s * 0.64, s * 1.035, -0.82, 0.82, FZ + 0.39, FZ + 0.45, "Oak", bevel=0.01, grain="y")
        box(s * 0.985, s * 1.028, -0.82, 0.82, FZ + 0.58, FZ + 0.92, "Oak", bevel=0.01, grain="y")
        for y in (-0.66, 0.66):
            box(s * 0.70, s * 0.76, y - 0.03, y + 0.03, FZ, FZ + 0.39, "MetalDark")
            box(s * 1.01, s * 1.045, y - 0.025, y + 0.025, FZ + 0.39, FZ + 0.80, "MetalDark")   # 靠背的撑条

    # 碰撞：除了门洞，整个厢体封死
    a.hit(-1.1, 1.1, -0.95, 0.95, -3.0, FZ)                  # 地板
    a.hit(-1.1, 1.1, -0.95, 0.95, CZ, -0.25)                 # 顶
    a.hit(-1.1, 1.1, -0.95, -0.87, FZ, CZ)                   # 后墙
    for s in (-1, 1):
        a.hit(min(s * 1.02, s * 1.10), max(s * 1.02, s * 1.10), -0.95, 0.95, FZ, CZ)          # 左右墙
        a.hit(min(s * 0.50, s * 1.10), max(s * 0.50, s * 1.10), 0.87, 0.95, FZ, CZ)           # 门洞两侧前墙
        a.hit(min(s * 0.64, s * 1.035), max(s * 0.64, s * 1.035), -0.82, 0.82, FZ, FZ + 0.45)  # 长凳
    a.hit(-0.50, 0.50, 0.87, 0.95, FZ + 2.25, CZ)            # 门楣


for _color in ("Red", "Yellow", "Blue"):
    prop("SM_Ferris_Gondola_" + _color, "sample_static", keep_origin=True)(lambda a, paint="Ferris" + _color: gondola(a, paint))
