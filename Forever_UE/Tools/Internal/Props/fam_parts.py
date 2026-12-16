# 建筑部件：楼梯、坡道、电梯轿厢(Source/Forever/Element/BuildingElement.cpp 按 layout 矩形和层高非均匀缩放摆放)。
# 建模坐标(米)：+Y=开口(UE的-Y)，原点在底面中心；按真实参考尺寸建，导出时缩成单位方块(见 props.py)。
# 宽(X)和长(Y)必须正好铺满参考尺寸；高度按层高缩放，栏杆可以高出层高(伸进上一层)，轿厢只占下面一截。
#   折返楼梯：第一跑在 x>0 半边，从开口(y=+L/2，z=0)往里上到最里面的中间平台；第二跑在 x<0 半边折返回开口，顶面 z=H。
#   直跑楼梯：整个宽度一跑，从开口(y=+L/2，z=0)上到最里面(y=-L/2，z=H)。
#   坡道：开口一侧(y=+L/2)最低，最里面(y=-L/2)高一整层(实心楔形，和旧资产一样)。
#   轿厢：地板、顶板、左右和里面三面墙，开口一侧敞开。
# 楼梯按级数分三档(Basic building_style::StairMesh 按层高选)：_22(层高≤4.5m)、_34(4.5~6.5m)、_52(>6.5m)。
# 不许有朝向相同、离得很近又互相盖住的两个面(2026-12-16 用户：楼梯整段闪)。网格缩成单位方块再按层高拉伸，
# 几毫米的叠层缩完基本重合，远看就闪。所以防滑条、踏面、边线、分隔条一律做成和旁边的面"并排镶嵌"(同厚、只共一条边)，
# 不叠在别的面上；凸出来的东西至少2厘米。
import math

from props import prop
import materials

materials.mat("EpoxyGrey", "Gloss", "7f858b", rough=1.6)
materials.mat("EpoxyGreen", "Gloss", "4e7a5e", rough=1.6)

BANDS = {22: 4.0, 34: 5.5, 52: 8.5}           # 级数 -> 参考层高
RAIL_H = 1.0                                  # 扶手高(从踏步前沿量)
# 踏面板厚：本体台阶顶面比踏面低这么多，踏面板正好压在本体上(本体顶面和踏面板底面重合、朝向相反，被踏面板盖住)。
TREAD = 0.03
NOSING = 0.05                                 # 防滑条宽：镶在踏面板最前面，和踏面板同厚

# 楼梯风格：tread 踏面，body 踏步本体/梯段底板，nosing 防滑条(None=没有)，landing 平台面，
#   rail 栏杆类型 bars(竖杆)/glass(玻璃栏板)/pipe(两道钢管)/spindle(车木立柱)，post 立柱/竖杆，hand 扶手，glass 玻璃
STYLES = {
    "Residence": dict(tread="Quartz", body="LacWhite", nosing="SteelDark", landing="Quartz", rail="bars", post="MetalWhite", hand="Oak"),
    "Office": dict(tread="Granite", body="GraniteDark", nosing="Steel", landing="Granite", rail="glass", post="Steel", hand="Steel", glass="Glass"),
    "Commerce": dict(tread="StoneWarm", body="StoneWarm", nosing="Brass", landing="Marble", rail="bars", post="Chrome", hand="Chrome"),
    "Villa": dict(tread="Oak", body="LacWhite", nosing=None, landing="Oak", rail="spindle", post="LacWhite", hand="Walnut"),
    "Industrial": dict(tread="Concrete", body="Concrete", nosing="MetalYellow", landing="Concrete", rail="pipe", post="MetalYellow", hand="MetalYellow"),
    "LineResidence": dict(tread="StoneGrey", body="Concrete", nosing="SteelDark", landing="StoneGrey", rail="bars", post="MetalDark", hand="MetalDark"),
    "LineVilla": dict(tread="Walnut", body="LacWhite", nosing=None, landing="Walnut", rail="glass", post="Steel", hand="Walnut", glass="Glass"),
    "LinePublic": dict(tread="Granite", body="GraniteDark", nosing="Steel", landing="Granite", rail="glass", post="Steel", hand="Steel", glass="GlassBlue"),
}


def flight(a, st, x0, x1, ya, yb, z0, rise, n, rail_x, last_top=True):
    """一跑楼梯：从 y=ya(底) 到 y=yb，每级高 rise。
    last_top=True：n 个踏面，最后一级顶面就是本跑终点(上一层)；False：n-1 个踏面，第 n 级是后面的平台。"""
    steps = n if last_top else n - 1
    run = (yb - ya) / steps                      # 带符号
    sgn = 1 if yb > ya else -1
    xc, w = (x0 + x1) / 2, x1 - x0
    top = z0 + rise * steps
    dz = 0.22                                    # 梯段底板厚
    # 本体：上面锯齿形踏步，下面斜底板(底端不低于 z0)，沿X拉伸
    poly = [(ya, z0)]
    for k in range(steps):
        y = ya + run * k
        poly += [(y, z0 + rise * (k + 1) - TREAD), (y + run, z0 + rise * (k + 1) - TREAD)]   # 本体台阶顶面低一个踏面板厚，踏面板压在上面
    poly += [(yb, max(z0, top - rise - dz)), (ya + run, z0)]
    if sgn < 0:
        poly = list(reversed(poly))
    a.prism(poly, w, st["body"], plane="yz", offset=xc, bevel=0.004)
    for k in range(steps):                       # 踏面板(前沿略伸出，防滑条镶在最前面) + 每级一块碰撞盒
        y = ya + run * k
        zt = z0 + rise * (k + 1)
        # 前沿伸出2.5cm压住下一级踢面；第一级在矩形边上不伸出(前脸和本体第一级踢面上下相接、不重叠)。踏面板和本体同宽。
        yf = y - sgn * 0.025 if k > 0 else y
        if st["nosing"]:
            yn = yf + sgn * NOSING
            a.span(x0, x1, *sorted((yf, yn)), zt - TREAD, zt, st["nosing"], bevel=0.003)
            a.span(x0, x1, *sorted((yn, y + run)), zt - TREAD, zt, st["tread"], bevel=0.003)
        else:
            a.span(x0, x1, *sorted((yf, y + run)), zt - TREAD, zt, st["tread"], bevel=0.004)
        h0, h1 = sorted((y, y + run))
        a.hit(x0, x1, h0, h1, max(0.0, zt - 0.35), zt)
    if rail_x is not None:
        balustrade(a, st, rail_x, ya, run, steps, z0, rise)


def balustrade(a, st, x, ya, run, steps, z0, rise):
    """沿梯段的栏杆。梯段从 y=ya 起共 steps 级，每级进深 run(带符号)，第 k 级踏面顶 z0+rise*(k+1)。
    扶手顺着各级踏面前沿连成的斜线；立柱、竖杆、玻璃夹、钢管立柱都按台阶摆：立在某一级的中段，
    底部插在踏面板厚度正中(离踏面上下表面各半个板厚)，离踢面、踏面前沿至少3厘米，不和任何面贴得很近。"""
    kind = st["rail"]
    sgn = 1 if run > 0 else -1
    r = abs(run)
    yb = ya + run * steps
    za, zb = z0 + rise, z0 + rise * steps

    def line(y):                                 # 各级踏面前沿连线(斜率 rise/级进深)的高度
        return za + abs(y - ya) * rise / r

    def foot(y):                                 # 立在 y 处的竖件底部：所在那级踏面板厚度正中
        k = min(steps - 1, max(0, int(abs(y - ya) / r)))
        return z0 + rise * (k + 1) - TREAD / 2

    def at(k, f):                                # 第 k 级里、从前沿往里 f(0~1) 处的 y
        return ya + run * (k + f)

    inset = min(0.09, r / 2)                     # 两端立柱：第一级和最后一级里离前后边 inset
    y0, y1 = ya + sgn * inset, yb - sgn * inset
    hand_r = 0.03 if st["hand"] in ("Oak", "Walnut") else 0.022
    a.tube([(x, y0, line(y0) + RAIL_H), (x, y1, line(y1) + RAIL_H)], hand_r, st["hand"], seg=12)
    for y in (y0, y1):                           # 两端立柱
        if kind == "spindle":
            a.span(x - 0.04, x + 0.04, y - 0.04, y + 0.04, foot(y), line(y) + RAIL_H + 0.08, st["post"], bevel=0.008)
        else:
            a.rod((x, y, foot(y)), (x, y, line(y) + RAIL_H), 0.025, st["post"], seg=12)
    if kind in ("bars", "spindle"):
        m = max(1, round(r / (0.11 if kind == "bars" else 0.14)))   # 每级几根，均匀摆在这一级中段
        for k in range(steps):
            for i in range(m):
                f = (i + 0.5) / m
                y = at(k, f)
                if abs(y - y0) < 0.07 or abs(y - y1) < 0.07 or (y - y0) * sgn < 0 or (y1 - y) * sgn < 0:
                    continue                     # 让开两端立柱
                if (f * r < 0.03) or ((1 - f) * r < 0.055):
                    continue                     # 离本级踢面、下一级踏面前沿太近
                if kind == "bars":
                    a.span(x - 0.008, x + 0.008, y - 0.008, y + 0.008, foot(y), line(y) + RAIL_H - 0.02, st["post"], bevel=0.002)
                else:
                    h = line(y) + RAIL_H - 0.02 - foot(y)   # 车木立柱按这一处的高度整体拉长
                    prof = [(0, 0), (0.022, 0), (0.022, 0.08), (0.016, 0.12), (0.02, 0.5), (0.014, 0.8), (0.018, 0.96), (0.0, 0.98)]
                    a.lathe([(rr, z * h / 0.98) for rr, z in prof], st["post"], seg=10, center=(x, y, foot(y)))
    elif kind == "glass":
        poly = [(ya, za + 0.05), (yb, zb + 0.05), (yb, zb + RAIL_H - 0.08), (ya, za + RAIL_H - 0.08)]
        poly = [(y0 if y == ya else y1, z + (line(y0) - za if y == ya else line(y1) - zb)) for (y, z) in poly]
        if sgn < 0:
            poly = list(reversed(poly))
        a.prism(poly, 0.016, st["glass"], plane="yz", offset=x, bevel=0.002)
        n = max(1, round(abs(y1 - y0) / 1.4))
        for i in range(n + 1):                   # 玻璃夹：比玻璃两面各厚出2.2厘米
            y = y0 + (y1 - y0) * i / n
            z = line(y)
            a.span(x - 0.03, x + 0.03, y - 0.03, y + 0.03, z + 0.08, z + 0.16, st["post"], bevel=0.004)
    elif kind == "pipe":
        a.tube([(x, y0, line(y0) + RAIL_H * 0.5), (x, y1, line(y1) + RAIL_H * 0.5)], 0.018, st["hand"], seg=10)
        n = max(1, round(abs(y1 - y0) / 1.5))
        for i in range(1, n):                    # 中间立柱立在最近那一级的中间
            k = min(steps - 1, int(abs(y0 + (y1 - y0) * i / n - ya) / r))
            y = at(k, 0.5)
            a.rod((x, y, foot(y)), (x, y, line(y) + RAIL_H), 0.022, st["post"], seg=10)


def stair_return(style, risers):
    st = STYLES[style]
    W, L, H = 4.0, 6.0, BANDS[risers]

    def build(a):
        rise = H / risers
        n1 = risers // 2
        n2 = risers - n1
        land = 1.5                               # 最里面的平台进深
        yo, yi = L / 2, -L / 2 + land            # 梯段从开口 yo 到平台边 yi
        gap = 0.10
        # 第一跑(x>0)：n1 级，最后一级就是平台(高 rise*n1)
        rail = gap / 2 + 0.07                    # 内侧栏杆离梯段侧面7厘米(立柱侧面离梯段侧面至少3厘米)
        flight(a, st, gap / 2, W / 2, yo, yi, 0.0, rise, n1, rail_x=rail, last_top=False)
        zl = rise * n1
        a.span(-W / 2, W / 2, -L / 2, yi, zl - 0.25, zl - TREAD, st["body"], bevel=0.004)         # 平台板
        a.span(-W / 2, W / 2, -L / 2, yi, zl - TREAD, zl, st["landing"], bevel=0.004)            # 平台面(和平台板同大，压在上面)
        a.hit(-W / 2, W / 2, -L / 2, yi, zl - 0.25, zl)
        # 第二跑(x<0)：从平台边折返回开口，n2 级，最后一级顶面 z=H
        flight(a, st, -W / 2, -gap / 2, yi, yo, zl, rise, n2, rail_x=-rail, last_top=True)
        # 平台边上连接两跑内侧栏杆的一小段(两跑扶手在平台这头的端点)
        y_end = yi - (-1) * min(0.09, (yo - yi) / (n1 - 1) / 2)
        a.tube([(rail, y_end, zl - rise + RAIL_H), (-rail, yi + min(0.09, (yo - yi) / n2 / 2), zl + RAIL_H)], 0.022 if st["hand"] not in ("Oak", "Walnut") else 0.03, st["hand"], seg=10)
    build.__doc__ = "折返楼梯 %s %d级" % (style, risers)
    return build, (W, L, H)


def stair_line(style, risers):
    st = STYLES["Line" + style]
    W = 4.0
    L = {22: 6.0, 34: 8.0, 52: 10.0}[risers]
    H = BANDS[risers]

    def build(a):
        rise = H / risers
        side = 0.08                              # 栏杆离梯段侧面8厘米(立柱侧面离梯段侧面至少3厘米)
        flight(a, st, -W / 2, W / 2, L / 2, -L / 2, 0.0, rise, risers, rail_x=None, last_top=True)
        for x in (-W / 2 + side, W / 2 - side):   # 两侧栏杆
            balustrade(a, st, x, L / 2, -L / risers, risers, 0.0, rise)
    build.__doc__ = "直跑楼梯 %s %d级" % (style, risers)
    return build, (W, L, H)


for _style in ("Residence", "Office", "Commerce", "Villa", "Industrial"):
    for _n in BANDS:
        _fn, _size = stair_return(_style, _n)
        prop("SM_Stair_Return_%s_%d" % (_style, _n), "part", unit=_size)(_fn)
for _style in ("Residence", "Villa", "Public"):
    for _n in BANDS:
        _fn, _size = stair_line(_style, _n)
        prop("SM_Stair_Line_%s_%d" % (_style, _n), "part", unit=_size)(_fn)


# -------------------------------------------------------------------- 坡道
def ramp(style):
    W, L, H = 8.0, 12.0, 4.0
    body, top, edge, rail = {"Concrete": ("Concrete", "Concrete", "LacYellow", None),
                             "Epoxy": ("Concrete", "EpoxyGrey", "GlossWhite", "Steel")}[style]
    slope = H / L
    tilt = math.atan(slope)
    ang = -math.degrees(tilt)                    # 绕X转：+Y方向往下(开口一侧低)
    length = math.hypot(L, H)
    nrm = (0.0, math.sin(tilt), math.cos(tilt))  # 坡面法线

    def build(a):
        def strip(x, w, h, mat, ln=None):
            """立在坡面上的一条(路缘)：沿坡长 ln(默认全长)，宽 w，高 h。"""
            a.box((x, nrm[1] * h / 2, H / 2 + nrm[2] * h / 2), (w, (ln or length) - 0.04, h), mat, bevel=0.003, rot=(ang, 0, 0))
        if top == body:
            a.prism([(L / 2, 0.0), (-L / 2, H), (-L / 2, 0.0)], W, body, plane="yz", offset=0.0, bevel=0.01)
        else:
            # 面层不叠在本体上：本体斜面整体往下让出 skin 厚，面层是夹在两条斜线之间的一片，沿X分段镶进白色边线。
            skin = 0.03
            d = skin / slope                     # 让出 skin 后本体斜面在低端落地点往里缩的距离
            a.prism([(L / 2 - d, 0.0), (-L / 2, H - skin), (-L / 2, 0.0)], W, body, plane="yz", offset=0.0, bevel=0.01)
            layer = [(L / 2, 0.0), (-L / 2, H), (-L / 2, H - skin), (L / 2 - d, 0.0)]
            cuts = [-W / 2]
            for x in (-W / 2 + 0.45, W / 2 - 0.45):
                cuts += [x - 0.06, x + 0.06]
            cuts.append(W / 2)
            for i in range(len(cuts) - 1):       # 面层、边线、面层……交替
                x0, x1 = cuts[i], cuts[i + 1]
                a.prism(layer, x1 - x0, edge if i % 2 else top, plane="yz", offset=(x0 + x1) / 2, bevel=0.003)
        for x in (-W / 2 + 0.16, W / 2 - 0.16):  # 两侧路缘
            strip(x, 0.3, 0.15, edge if rail is None else body, ln=length - 0.3)
        if rail is None:                          # 混凝土坡道：横向防滑凸条(凸出2厘米)
            n = int(length / 0.35)
            for i in range(1, n):
                t = i / n
                y, z = L / 2 - L * t, H * t
                a.box((0.0, y + nrm[1] * 0.01, z + nrm[2] * 0.01), (W - 0.8, 0.05, 0.02), body, bevel=0.003, rot=(ang, 0, 0))
        else:                                     # 环氧坡道：两侧钢护栏
            for x in (-W / 2 + 0.16, W / 2 - 0.16):
                pts = []
                for i in range(7):
                    y = L / 2 - 0.3 - (L - 0.6) * i / 6
                    z = (L / 2 - y) * slope + 0.15
                    a.rod((x, y, z), (x, y, z + 0.9), 0.03, rail, seg=10)
                    pts.append((x, y, z + 0.9))
                a.tube(pts, 0.03, rail, seg=10)
                a.tube([(p[0], p[1], p[2] - 0.45) for p in pts], 0.022, rail, seg=10)
    build.__doc__ = "坡道 " + style
    return build, (W, L, H)


for _style in ("Concrete", "Epoxy"):
    _fn, _size = ramp(_style)
    prop("SM_Ramp_" + _style, "part", unit=_size, complex_collision=True)(_fn)


# -------------------------------------------------------------------- 轿厢
CABINS = {
    "Residence": dict(size=(2.6, 2.6, 4.0), floor="StoneGrey", wall="Steel", lower=None, ceil="MetalWhite", light="LightPanel", hand="Steel", glass=None),
    "Office": dict(size=(2.8, 2.8, 4.0), floor="Marble", wall="Walnut", lower=None, ceil="MetalDark", light="LightPanel", hand="Steel", glass=None, mirror=True, strips="Steel"),
    "Glass": dict(size=(2.8, 2.8, 4.0), floor="Granite", wall=None, lower="Steel", ceil="MetalGrey", light="LightPanel", hand="Chrome", glass="Glass"),
    "Public": dict(size=(3.6, 3.6, 4.0), floor="Galvanized", wall="SteelDark", lower=None, ceil="MetalWhite", light="LightCool", hand="Steel", glass=None),
}


def cabin(style):
    c = CABINS[style]
    W, L, H = c["size"]

    def build(a):
        t = 0.06
        ch = 2.6                                  # 轿厢净高(上面是机房/井道，到层高的顶)
        a.span(-W / 2, W / 2, -L / 2, L / 2, 0.0, 0.10, "SteelDark", bevel=0.005)              # 底座
        a.span(-W / 2 + t, W / 2 - t, -L / 2 + t, L / 2, 0.10, 0.12, c["floor"], bevel=0.003)   # 地面
        a.span(-W / 2, W / 2, -L / 2, L / 2, ch, ch + 0.12, "MetalGrey", bevel=0.005)           # 顶板
        # 吊顶：中间灯板和四周吊顶板同厚并排(灯板镶在吊顶里，不叠在吊顶下面)
        cx0, cx1, cy0, cy1 = -W / 2 + t, W / 2 - t, -L / 2 + t, L / 2 - 0.02
        lx0, lx1, ly0, ly1 = -W / 2 + 0.5, W / 2 - 0.5, -L / 2 + 0.5, L / 2 - 0.5
        a.span(lx0, lx1, ly0, ly1, ch - 0.02, ch, c["light"], bevel=0.002)
        for (x0, x1, y0, y1) in ((cx0, lx0, cy0, cy1), (lx1, cx1, cy0, cy1), (lx0, lx1, cy0, ly0), (lx0, lx1, ly1, cy1)):
            a.span(x0, x1, y0, y1, ch - 0.02, ch, c["ceil"], bevel=0.002)
        # 三面墙互不重叠：左右墙全长，里面墙夹在两墙之间。墙从底座顶面起。
        walls = [(-W / 2, -W / 2 + t, -L / 2, L / 2), (W / 2 - t, W / 2, -L / 2, L / 2), (-W / 2 + t, W / 2 - t, -L / 2, -L / 2 + t)]

        def wall_piece(x0, x1, y0, y1, z0, z1, mat, bevel):
            """一面墙：木饰面墙按0.7米竖向分块，块间镶不锈钢分隔条(同厚并排)。"""
            if not c.get("strips") or mat != c["wall"]:
                a.span(x0, x1, y0, y1, z0, z1, mat, bevel=bevel)
                return
            along_x = (x1 - x0) > (y1 - y0)
            u0, u1 = (x0, x1) if along_x else (y0, y1)
            n = max(2, round((u1 - u0) / 0.7))
            cuts = [u0]
            for i in range(1, n):
                u = u0 + (u1 - u0) * i / n
                cuts += [u - 0.012, u + 0.012]
            cuts.append(u1)
            for i in range(len(cuts) - 1):
                m = c["strips"] if i % 2 else mat
                if along_x:
                    a.span(cuts[i], cuts[i + 1], y0, y1, z0, z1, m, bevel=0.002)
                else:
                    a.span(x0, x1, cuts[i], cuts[i + 1], z0, z1, m, bevel=0.002)
        for (x0, x1, y0, y1) in walls:
            if c["glass"]:
                a.span(x0, x1, y0, y1, 0.10, 0.45, c["lower"], bevel=0.003)
                a.span(x0 + 0.02, x1 - 0.02, y0 + 0.02, y1 - 0.02, 0.45, ch, c["glass"], bevel=0.002)
            else:
                wall_piece(x0, x1, y0, y1, 0.10, ch, c["wall"], 0.003)
        if c["glass"]:                            # 金属框立柱(比墙两面各凸出3厘米)
            for x in (-W / 2 + t / 2, W / 2 - t / 2):
                for y in (-L / 2 + t / 2, L / 2 - t / 2):
                    a.span(x - 0.06, x + 0.06, y - 0.06, y + 0.06, 0.10, ch, c["lower"], bevel=0.006)
        if c.get("mirror"):                       # 里面墙上半截镜面(凸出墙面2厘米)
            a.span(-W / 2 + 0.4, W / 2 - 0.4, -L / 2 + t, -L / 2 + t + 0.02, 1.0, ch - 0.25, "Mirror", bevel=0.003)
        hz = 0.92                                 # 扶手：里面墙和两侧
        a.tube([(-W / 2 + t + 0.06, L / 2 - 0.5, hz), (-W / 2 + t + 0.06, -L / 2 + t + 0.06, hz), (W / 2 - t - 0.06, -L / 2 + t + 0.06, hz), (W / 2 - t - 0.06, L / 2 - 0.5, hz)],
               0.02, c["hand"], seg=10, fillet=0.08)
        for x in (-W / 2 + t, W / 2 - t):          # 门框(开口一侧的两根立柱)
            a.span(min(x, x + (0.10 if x < 0 else -0.10)), max(x, x + (0.10 if x < 0 else -0.10)), L / 2 - 0.10, L / 2, 0.12, ch, "Steel", bevel=0.004)
    build.__doc__ = "电梯轿厢 " + style
    return build, (W, L, H)


for _style in CABINS:
    _fn, _size = cabin(_style)
    prop("SM_Cabin_" + _style, "part", unit=_size, complex_collision=True)(_fn)
