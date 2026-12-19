# 门(骨骼网格，类别 door)：住宅入户门、别墅双开入户门、室内房门、办公室门、露台门、建筑入口双开门、园区铁艺大门、别墅车库上掀门。
# 坐标和通用约定不同：洞口宽度沿 X，厚度沿 Y，高度沿 Z；包围盒在 X、Y 上以原点为中心，底面 z=0；门扇关着时在 y=0 平面，人从 ±Y 穿过。
# 每扇门按标称洞口尺寸建模，外框正好撑满洞口(运行时按参考姿势包围盒缩放去贴门洞，见 Source/Forever/Element/DoorComponent.md)。
#
# 门是双向开的(OpenSide=±1)，所以门扇都做成"中轴门"：
#   转轴(骨骼)在门扇厚度正中(y=0)、离合页边半个门厚的地方，合页边做成以转轴为圆心的半圆。
#   这样往哪边转 90° 门扇都不会切进门框(合页边和框之间始终是 GAP 那条缝)；转轴正好在合页边上的话，半个门厚会转进框里。
#   车库门同理：门板顶边是半圆，转轴(骨骼 panel)在顶边往下半个板厚处。
#   门扇表面凸出来的东西(踢板、闭门器、压筋)离转轴都在 9cm 以外(大于门框半厚)，转到 90° 时落在框外面。
#   跨过门扇和门框之间那条缝的只有和转轴同心的轴销(转起来不变形)。
# 单开门的门扇都以 x=0 为中心(人沿洞口中线走)，合页在门扇的 -X 边。Room/Office/Terrace 两侧各一条窄侧板/侧窗、上面亮子；
#   Home(住宅入户门，洞口 1.2×2.4)只有一圈门套加一扇门扇。
# 碰撞：a.hit 只写固定部分(绑 root)：通道两侧、通道上方；门扇活动的通道空着，门扇的碰撞由导入时按骨骼包围盒另算。
# 不叠层：贴在大面上的小件都做成凸出 5mm 以上的实体块，做不到的(合页轴套、锁体面板、地弹簧盖板、玻璃防撞条)把底面在那里
#   让出缺口/分段，两种材料并排。门缝只有 4mm，放不下 5mm 厚的东西，所以框上不做合页片和锁扣板。
# 自查：环境变量 DOOR_OPEN=角度 时门扇按这个角度转开再出图/查穿插(只用来看，不要拿它导出的 glb 去导入)。
import math
import os
import types
from contextlib import contextmanager

import bmesh
from mathutils import Matrix

import flib
import props
from props import prop

GAP = 0.004          # 门扇和框之间的缝
CUT = 0.42           # 大面的切分间距(门的面都很大，比家具切得稀，省三角形)
OPEN = float(os.environ.get("DOOR_OPEN", "0"))


# ------------------------------------------------------------------ 公用件
def begin(a):
    a.cut = CUT
    try:                                                 # props.glass 登记的玻璃在 Blender 预览里是不透明的：只在预览材质上补上透明度
        for name, g in props.GLASS.items():
            if name.startswith("Door"):
                flib.bl_material(name).node_tree.nodes["Principled BSDF"].inputs["Alpha"].default_value = g["opacity"]
    except Exception:
        pass


@contextmanager
def swing(a, name, pivot, axis="z"):
    """登记骨骼 name(位置 pivot)，里面加的部件都绑它。DOOR_OPEN 非 0 时把这些部件绕骨骼转开(自查用)。"""
    a.joint(name, pivot)
    rot = [0.0, 0.0, 0.0]
    rot["xyz".index(axis)] = OPEN
    with a.bone(name), a.at(pivot, tuple(rot)), a.at((-pivot[0], -pivot[1], -pivot[2])):
        yield


def bar(a, x0, x1, z0, z1, d, mat, bevel=0.003, **kw):
    """XZ 平面里的一根料，厚度(Y)是 ±d。"""
    kw.setdefault("seg", 1)
    a.span(min(x0, x1), max(x0, x1), -d, d, z0, z1, mat, bevel=bevel, **kw)


def pad(a, x0, x1, z0, z1, face, s, proud, mat, bevel=0.001):
    """贴在 y=s*face 这个面上的一块实体(埋进去 2mm，凸出 proud)。s=+1/-1。"""
    a.span(x0, x1, min(s * (face - 0.002), s * (face + proud)), max(s * (face - 0.002), s * (face + proud)), z0, z1, mat, bevel=bevel, seg=1)


def plate(a, x0, x1, z0, z1, t, mat, holes=(), grain="z", bevel=0.002, round_=None, K=8):
    """带矩形洞/缺口的平板(厚度沿 Y，±t/2)。holes=[(x0,x1,z0,z1)]，贴着边的洞就是缺口。
    round_="x0"/"z1"：这条边做成半圆(圆心在边上，半径 t/2，往外鼓)，和板是同一块皮。"""
    xs = sorted({x0, x1, *[h[0] for h in holes], *[h[1] for h in holes]})
    zs = sorted({z0, z1, *[h[2] for h in holes], *[h[3] for h in holes]})

    def solid(i, j):
        if not (0 <= i < len(xs) - 1 and 0 <= j < len(zs) - 1):
            return False
        cx, cz = (xs[i] + xs[i + 1]) / 2, (zs[j] + zs[j + 1]) / 2
        return not any(h[0] < cx < h[1] and h[2] < cz < h[3] for h in holes)
    bm = bmesh.new()
    V = {}

    def v(i, j, s):
        if (i, j, s) not in V:
            V[(i, j, s)] = bm.verts.new((xs[i], s * t / 2, zs[j]))
        return V[(i, j, s)]

    def arc(i, j, k):
        if k in (0, K):
            return v(i, j, 1 if k == 0 else -1)
        if ("a", i, j, k) not in V:
            c, s_ = t / 2 * math.cos(math.pi * k / K), t / 2 * math.sin(math.pi * k / K)
            V[("a", i, j, k)] = bm.verts.new((xs[i] - s_, c, zs[j]) if round_ == "x0" else (xs[i], c, zs[j] + s_))
        return V[("a", i, j, k)]
    for i in range(len(xs) - 1):
        for j in range(len(zs) - 1):
            if not solid(i, j):
                continue
            bm.faces.new([v(i, j, 1), v(i + 1, j, 1), v(i + 1, j + 1, 1), v(i, j + 1, 1)])
            bm.faces.new([v(i, j, -1), v(i, j + 1, -1), v(i + 1, j + 1, -1), v(i + 1, j, -1)])
            for di, dj, p, q in ((-1, 0, (i, j), (i, j + 1)), (1, 0, (i + 1, j), (i + 1, j + 1)), (0, -1, (i, j), (i + 1, j)), (0, 1, (i, j + 1), (i + 1, j + 1))):
                if solid(i + di, j + dj):
                    continue
                if (round_ == "x0" and di == -1 and i == 0) or (round_ == "z1" and dj == 1 and j == len(zs) - 2):
                    for k in range(K):
                        bm.faces.new([arc(*p, k), arc(*p, k + 1), arc(*q, k + 1), arc(*q, k)])
                    if not solid(i - abs(dj), j - abs(di)):         # 半圆棱的两头封口
                        bm.faces.new([arc(*p, k) for k in range(K + 1)])
                    if not solid(i + abs(dj), j + abs(di)):
                        bm.faces.new([arc(*q, k) for k in range(K + 1)])
                else:
                    bm.faces.new([v(*p, 1), v(*q, 1), v(*q, -1), v(*p, -1)])
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bevel > 1e-5:
        edges = [e for e in bm.edges if len(e.link_faces) == 2 and e.calc_face_angle(0) > 0.5]
        bmesh.ops.bevel(bm, geom=edges, offset=bevel, segments=1, profile=0.5, affect="EDGES", clamp_overlap=True)
    a.slices(bm)
    bm.normal_update()
    a.box_uv(bm, grain)
    a.merge(bm, mat, 35.0)


def glazing(a, x0, x1, z0, z1, glass, mat, bd, bead=0.014, gt=0.008, gasket=None, band=None):
    """一格玻璃：玻璃片四边埋进框里，四周一圈压条(两面通的，±bd)，gasket=胶条材质。
    band=(z0, z1, 材质)：中间镶一条别的玻璃(防撞条)，三片上下并排，不是贴在玻璃上。"""
    rows = [(z0 - 0.008, z1 + 0.008, glass)]
    if band:
        rows = [(z0 - 0.008, band[0], glass), (band[0], band[1], band[2]), (band[1], z1 + 0.008, glass)]
    for p, q, m in rows:
        a.span(x0 - 0.008, x1 + 0.008, -gt / 2, gt / 2, p, q, m, bevel=0)
    bar(a, x0 - 0.002, x0 + bead, z0 - 0.002, z1 + 0.002, bd, mat, bevel=0.002, grain="z")
    bar(a, x1 - bead, x1 + 0.002, z0 - 0.002, z1 + 0.002, bd, mat, bevel=0.002, grain="z")
    bar(a, x0 + bead - 0.002, x1 - bead + 0.002, z0 - 0.002, z0 + bead, bd - 0.0015, mat, bevel=0.002, grain="x")
    bar(a, x0 + bead - 0.002, x1 - bead + 0.002, z1 - bead, z1 + 0.002, bd - 0.0015, mat, bevel=0.002, grain="x")
    if gasket:
        g, d = 0.005, gt / 2 + 0.005
        bar(a, x0 + bead - 0.001, x0 + bead + g, z0 + bead - 0.001, z1 - bead + 0.001, d, gasket, bevel=0.0015)
        bar(a, x1 - bead - g, x1 - bead + 0.001, z0 + bead - 0.001, z1 - bead + 0.001, d, gasket, bevel=0.0015)
        bar(a, x0 + bead + g - 0.001, x1 - bead - g + 0.001, z0 + bead - 0.001, z0 + bead + g, d - 0.0008, gasket, bevel=0.0015)
        bar(a, x0 + bead + g - 0.001, x1 - bead - g + 0.001, z1 - bead - g, z1 - bead + 0.001, d - 0.0008, gasket, bevel=0.0015)


def raised_panel(a, x0, x1, z0, z1, mat, d, m=0.034, base=0.006):
    """凸起的镶板：薄芯板四边埋进框档，中间一块四周斜下去的板心。d=板心半厚。"""
    a.span(x0 - 0.006, x1 + 0.006, -base, base, z0 - 0.006, z1 + 0.006, mat, bevel=0, grain="z")
    a.span(x0 + m, x1 - m, -d, d, z0 + m, z1 - m, mat, bevel=min(0.010, d - base - 0.001), seg=1, grain="z")


def wood_frame(a, W, H, jw, d, mat, lip=0.035, proud=0.008):
    """木门套：两根立框 + 上框，外沿一圈高出来的线脚。外轮廓正好 W×H。里面那层的外边埋在线脚里。"""
    for s in (-1, 1):
        bar(a, s * (W / 2 - lip + 0.004), s * (W / 2 - jw), 0, H - lip + 0.004, d, mat, grain="z")
        bar(a, s * W / 2, s * (W / 2 - lip), 0, H, d + proud, mat, bevel=0.005, seg=2, grain="z")
    bar(a, -(W / 2 - jw) - 0.002, W / 2 - jw + 0.002, H - jw, H - lip + 0.004, d - 0.002, mat, grain="x")
    bar(a, -(W / 2 - lip) - 0.002, W / 2 - lip + 0.002, H - lip, H, d + proud - 0.001, mat, bevel=0.005, seg=2, grain="x")


def tube_frame(a, W, H, jw, d, mat, hw=None):
    """金属方管框：两根立框 + 上框。"""
    hw = hw or jw
    for s in (-1, 1):
        bar(a, s * W / 2, s * (W / 2 - jw), 0, H, d, mat, bevel=0.004, grain="z")
    bar(a, -(W / 2 - jw) - 0.002, W / 2 - jw + 0.002, H - hw, H, d - 0.002, mat, bevel=0.004, grain="x")


def sill(a, x0, x1, left, right, h, mat, grooves=(), gw=0.008, gd=0.003):
    """门槛：沿 X 拉伸的断面。left/right=两侧从地面到顶面的折点[(y,z)…](y 从外到里)，顶面高 h，grooves=顶面防滑槽的 y。"""
    pts = list(left)
    for g in sorted(grooves):
        pts += [(g - gw / 2 - gd, h), (g - gw / 2, h - gd), (g + gw / 2, h - gd), (g + gw / 2 + gd, h)]
    pts += list(right)
    a.prism(pts, x1 - x0, mat, plane="yz", offset=(x0 + x1) / 2, bevel=0.001, seg=1, grain="x")


def hinge_stile(a, xp, x1, zb, zt, r, mat, zs=(), h=0.11, hmat="Steel", bevel=0.003, more=()):
    """合页一侧的门梃(从转轴到 x1)：以转轴为圆心的半圆棱 + 几节合页轴套(zs=各轴套的底高)。
    轴套那几段门梃让出缺口、半圆棱断开，轴套和门梃并排不叠。more=门梃上另外要开的洞。"""
    rr = r + 0.0015
    e = math.sqrt(rr * rr - r * r) + 0.0015
    plate(a, xp, x1, zb, zt, 2 * r, mat, holes=[(xp, xp + e, z, z + h) for z in zs] + list(more), bevel=bevel, round_="x0")
    prof = [(0, 0), (rr - 0.002, 0), (rr, 0.002)]
    for k in (1, 2):
        z = h * k / 3
        prof += [(rr, z - 0.0015), (rr - 0.0013, z), (rr, z + 0.0015)]
    prof += [(rr, h - 0.002), (rr - 0.002, h), (0, h)]
    for z in zs:
        a.lathe(prof, hmat, seg=14, center=(xp, 0, z), rings=False)


def lock_notches(xe, locks):
    return [(xe - 0.006, xe, z - h / 2, z + h / 2) for z, h in locks]


def lock_faces(a, xe, r, locks, mat="Steel"):
    """锁边上的锁体面板：嵌在门梃边上的缺口里(整个门厚)，比门梃的面低半毫米。locks=[(中心高, 高)]。"""
    for z, h in locks:
        a.span(xe - 0.008, xe - 0.0005, -(r - 0.0005), r - 0.0005, z - h / 2, z + h / 2, mat, bevel=0.0004, seg=1)


def lock_stile(a, x0, xe, zb, zt, r, mat, locks=(), lmat="Steel", bevel=0.003):
    """锁一侧的门梃 + 锁体面板。"""
    plate(a, x0, xe, zb, zt, 2 * r, mat, holes=lock_notches(xe, locks), bevel=bevel)
    lock_faces(a, xe, r, locks, lmat)


def panel_leaf(a, xp, xe, zb, zt, t, mat, pmat, rails, ncol=2, sw=0.12, mw=0.10, zs=(), hh=0.11, hmat="Steel", locks=()):
    """框档镶板门扇。xp=转轴(合页边在 xp-t/2)，xe=锁边。rails=[(z0,z1)]从下到上的横档(含上下冒头)，每两根横档之间 ncol 块镶板。"""
    r = t / 2
    xh = xp - r
    hinge_stile(a, xp, xh + sw, zb, zt, r, mat, zs, hh, hmat)
    lock_stile(a, xe - sw, xe, zb, zt, r, mat, locks, hmat)
    x0, x1 = xh + sw, xe - sw
    for k, (z0, z1) in enumerate(rails):
        bar(a, x0 - 0.002, x1 + 0.002, z0 + (0.001 if k == 0 else 0), z1 - (0.001 if k == len(rails) - 1 else 0), r - 0.0015, mat, grain="x")
    cw = (x1 - x0 - (ncol - 1) * mw) / ncol
    for (_, za), (zc, _) in zip(rails, rails[1:]):
        for k in range(ncol):
            p = x0 + k * (cw + mw)
            if k:
                bar(a, p - mw, p, za - 0.002, zc + 0.002, r - 0.003, mat, grain="z")
            raised_panel(a, p, p + cw, za, zc, pmat, r - 0.007)


def glass_leaf(a, xp, xe, zb, zt, t, mat, sw=0.075, top=0.075, bottom=0.12, gt=0.012, zs=(), locks=(), band=None):
    """金属框玻璃门扇。返回玻璃格的范围(x0,x1,z0,z1)。"""
    r = t / 2
    xh = xp - r
    hinge_stile(a, xp, xh + sw, zb, zt, r, mat, zs, bevel=0.004)
    lock_stile(a, xe - sw, xe, zb, zt, r, mat, locks, bevel=0.004)
    bar(a, xh + sw - 0.002, xe - sw + 0.002, zb + 0.001, zb + bottom, r - 0.0015, mat, grain="x")
    bar(a, xh + sw - 0.002, xe - sw + 0.002, zt - top, zt - 0.001, r - 0.0015, mat, grain="x")
    g = (xh + sw, xe - sw, zb + bottom, zt - top)
    glazing(a, *g, "DoorGlass", mat, r - 0.005, bead=0.012, gt=gt, gasket="Rubber", band=band)
    return g


def lever_set(a, x, z, t, toward, mat="Steel", plate_=(0.046, 0.24), rose=None, key="Brass"):
    """两面各一套下压把手 + 锁芯。x,z=把手轴；toward=把手往 +X(1) 还是 -X(-1) 伸。plate_=长条面板(宽,高)；rose=圆座半径(给了就用圆座)。"""
    for s in (-1, 1):
        yf = s * t / 2
        zk = z - (0.078 if rose else 0.095)
        if rose:
            a.cyl((x, yf - s * 0.002, z), (x, yf + s * 0.008, z), rose, mat, seg=18, bevel=0.002)
            a.cyl((x, yf - s * 0.002, zk), (x, yf + s * 0.006, zk), rose * 0.8, mat, seg=16, bevel=0.002)
        else:
            a.box((x, yf + s * 0.0025, z - 0.035), (plate_[0], 0.009, plate_[1]), mat, bevel=0.003, seg=1)
        a.cyl((x, yf + s * 0.005, z), (x, yf + s * 0.024, z), 0.013, mat, seg=14)
        a.tube([(x, yf + s * 0.02, z), (x, yf + s * 0.054, z), (x + toward * 0.125, yf + s * 0.054, z)], 0.0095, mat, seg=10, fillet=0.016)
        a.cyl((x, yf + s * 0.004, zk), (x, yf + s * 0.0125, zk), 0.0105, key, seg=12, bevel=0.0015)
        a.box((x, yf + s * 0.0125, zk), (0.0035, 0.004, 0.011), "Black", bevel=0.0005, seg=1)


def pull_bar(a, x, z0, z1, t, out=0.065, r=0.015, mat="Chrome"):
    """两面各一根竖长拉手(对穿安装)。"""
    for s in (-1, 1):
        yb = s * (t / 2 + out)
        a.cyl((x, yb, z0), (x, yb, z1), r, mat, seg=14, bevel=0.003)
        for z in (z0 + 0.13, z1 - 0.13):
            a.cyl((x, s * (t / 2 - 0.001), z), (x, yb, z), r * 0.62, mat, seg=10)
            a.cyl((x, s * (t / 2 - 0.002), z), (x, s * (t / 2 + 0.006), z), r * 1.25, mat, seg=12, bevel=0.0015)


def key_rose(a, x, z, t, mat="Steel", w=0.034, h=0.085):
    """两面各一块小锁面板 + 锁芯。"""
    for s in (-1, 1):
        yf = s * t / 2
        a.box((x, yf + s * 0.002, z), (w, 0.008, h), mat, bevel=0.002, seg=1)
        a.cyl((x, yf + s * 0.003, z), (x, yf + s * 0.0115, z), 0.0105, "Brass", seg=12, bevel=0.0015)
        a.box((x, yf + s * 0.0115, z), (0.0035, 0.004, 0.011), "Black", bevel=0.0005, seg=1)


def closer(a, xp, zt, t, side=-1):
    """闭门器机身 + 摇臂(绑门扇，装在 side 那一面的上角)。机身离转轴 11cm 以外，开到 90° 时在框外面。"""
    yf = side * t / 2
    x0 = xp + 0.11
    a.span(x0, x0 + 0.24, min(yf - side * 0.002, yf + side * 0.046), max(yf - side * 0.002, yf + side * 0.046), zt - 0.108, zt - 0.046, "Alu", bevel=0.006, seg=2)
    a.span(x0 + 0.236, x0 + 0.247, min(yf - side * 0.002, yf + side * 0.040), max(yf - side * 0.002, yf + side * 0.040), zt - 0.102, zt - 0.052, "PlasticDark", bevel=0.002, seg=1)
    xs, ys = x0 + 0.07, yf + side * 0.024
    a.cyl((xs, ys, zt - 0.048), (xs, ys, zt - 0.020), 0.011, "Steel", seg=12)
    a.tube([(xs, ys, zt - 0.027), (xs + 0.36, side * (abs(yf) + 0.050), zt - 0.027)], None, "Steel", flat=(0.018, 0.005))
    a.cyl((xs + 0.36, side * (abs(yf) + 0.050), zt - 0.032), (xs + 0.36, side * (abs(yf) + 0.050), zt - 0.008), 0.007, "Steel", seg=10)


def closer_track(a, xp, zr0, db, side=-1):
    """闭门器滑轨(绑 root，装在门上横档 side 那一面，整个在门扇顶边以上)。db=横档半厚。"""
    a.span(xp + 0.14, xp + 0.66, min(side * (db - 0.002), side * (db + 0.018)), max(side * (db - 0.002), side * (db + 0.018)), zr0 + 0.014, zr0 + 0.040, "Alu", bevel=0.003, seg=1)


def peephole(a, x, z, t):
    """猫眼：+Y 面是大一圈的广角镜头，-Y 面是目镜。外圈是个环，镜片在环里面(不叠在环底上)。"""
    for s, r in ((1, 0.017), (-1, 0.013)):
        m = flib.frame((x, s * (t / 2 - 0.002), z), (0, s, 0))
        a.lathe([(r * 0.5, 0), (r, 0), (r, 0.005), (r * 0.8, 0.008), (r * 0.62, 0.008), (r * 0.56, 0)], "Brass", seg=18, matrix=m, rings=False)
        a.lathe([(0, 0), (r * 0.58, 0), (r * 0.58, 0.005), (r * 0.35, 0.0068), (0, 0.0074)], "GlossBlack", seg=14, matrix=m, rings=False)


def framed_plate(a, x0, x1, z0, z1, face, s, mat, field, proud=0.007, border=0.007):
    """小牌子：四根边条围着一块芯板，并排镶嵌。face=所在面的 |y|，s=朝 +Y(1) 还是 -Y(-1)。"""
    pad(a, x0, x0 + border, z0, z1, face, s, proud, mat)
    pad(a, x1 - border, x1, z0, z1, face, s, proud, mat)
    pad(a, x0 + border - 0.002, x1 - border + 0.002, z0, z0 + border, face, s, proud - 0.0008, mat)
    pad(a, x0 + border - 0.002, x1 - border + 0.002, z1 - border, z1, face, s, proud - 0.0008, mat)
    pad(a, x0 + border - 0.002, x1 - border + 0.002, z0 + border - 0.002, z1 - border + 0.002, face, s, proud - 0.002, field, bevel=0.0005)


def bolt_head(a, p, normal, r=0.004, mat="Steel"):
    a.lathe([(0, -r * 0.3), (r, -r * 0.3), (r, r * 0.35), (r * 0.75, r * 0.7), (0, r * 0.8)], mat, seg=8, matrix=flib.frame(p, normal), rings=False)


def centered(W, H, jw, mw, lw, r, zb, lh, th=0.07):
    """单开门的分格：门扇以 x=0 为中心，两边各一根中梃 + 一条侧板，上面一排亮子。"""
    L = types.SimpleNamespace(xj=-W / 2 + jw, xr=W / 2 - jw, zh=H - jw, xh=-lw / 2, xe=lw / 2, xp=-lw / 2 + r, zb=zb, zt=zb + lh)
    L.xa1 = L.xh - GAP                      # 合页一侧中梃朝门扇的面
    L.xa0 = L.xa1 - mw
    L.xb0 = L.xe + GAP                      # 锁一侧中梃朝门扇的面
    L.xb1 = L.xb0 + mw
    L.zr0 = L.zt + GAP                      # 门上横档
    L.zr1 = L.zr0 + th
    L.side = [(L.xj, L.xa0), (L.xb1, L.xr)]
    L.top = [L.side[0], (L.xa1, L.xb0), L.side[1]]
    return L


def center_frame(a, L, D, mat, z0=0.0, bevel=0.003):
    """两根中梃(通到上框) + 三段门上横档。"""
    for x0, x1 in ((L.xa0, L.xa1), (L.xb0, L.xb1)):
        bar(a, x0, x1, z0, L.zh + 0.002, D - 0.003, mat, bevel=bevel, grain="z")
    for x0, x1 in L.top:
        bar(a, x0 - 0.002, x1 + 0.002, L.zr0, L.zr1, D - 0.006, mat, bevel=bevel, grain="x")


def fixed_hits(a, W, H, D, x0, x1, ztop):
    """固定部分的碰撞(绑 root)：通道两侧从洞口边到通道边、整个高度各一块；通道上方到洞顶一块。
    门扇活动的通道(x0~x1、ztop 以下)空着。厚度=框厚 ±D。"""
    a.hit(-W / 2, x0, -D, D, 0.0, H)
    a.hit(x1, W / 2, -D, D, 0.0, H)
    a.hit(x0, x1, -D, D, ztop, H)


# ------------------------------------------------------------------ 住宅入户门
@prop("SKM_Door_Home", "door", keep_origin=True)
def door_home(a):
    """住宅入户门 1.2×2.4：只有一圈木门套 + 一扇深色实木镶板门扇(1.0×2.278)，没有侧板、亮子、闭门器。骨骼 leaf。"""
    begin(a)
    W, H, JW, D, T = 1.2, 2.4, 0.096, 0.07, 0.05
    R = T / 2
    FR, ST, PN = "Ebony", "WalnutDark", "Walnut"
    xj, xr = -W / 2 + JW, W / 2 - JW                                                # 立框朝门扇的面
    xh, xe = xj + GAP, xr - GAP                                                     # 门扇合页边、锁边
    xp = xh + R
    zb = 0.022
    zt = H - JW - GAP
    wood_frame(a, W, H, JW, D, FR)
    sill(a, xj - 0.002, xr + 0.002, [(-0.068, 0), (-0.052, 0.016)], [(0.052, 0.016), (0.068, 0)], 0.016, "Steel", grooves=(-0.03, 0.0, 0.03))      # 门槛
    a.hit(-W / 2, xj, -D, D, 0.0, H)                                                # 碰撞：门框左、右、上三条，门扇通道空着
    a.hit(xr, W / 2, -D, D, 0.0, H)
    a.hit(xj, xr, -D, D, H - JW, H)
    zs = (zb + 0.20, zb + 1.08, zb + 1.96)
    zl = zb + 1.03
    with swing(a, "leaf", (xp, 0, 0)):
        rails = [(zb, zb + 0.22), (zb + 0.95, zb + 1.10), (zt - 0.14, zt)]
        panel_leaf(a, xp, xe, zb, zt, T, ST, PN, rails, ncol=2, sw=0.13, mw=0.11, zs=zs, hmat="Brass", locks=[(zl - 0.035, 0.22), (zl + 0.20, 0.09)])
        for s in (-1, 1):                                                           # 踢脚铜板(凸出 5mm 的实块，离转轴 9cm 以外)
            pad(a, xh + 0.12, xe - 0.12, zb + 0.03, zb + 0.19, R, s, 0.005, "Brass")
            for x in (xh + 0.145, xe - 0.145):
                for z in (zb + 0.05, zb + 0.17):
                    bolt_head(a, (x, s * (R + 0.005), z), (0, s, 0), 0.0035, "Brass")
        peephole(a, 0.0, zb + 1.50, T - 0.006)
        framed_plate(a, -0.05, 0.05, zb + 1.63, zb + 1.70, R - 0.003, 1, "Brass", "LacBlack")                 # 门牌(+Y 面，空白)
        lever_set(a, xe - 0.065, zl, T, -1, mat="Brass", key="Steel")
        key_rose(a, xe - 0.065, zl + 0.20, T, mat="Brass", w=0.046, h=0.07)                                  # 上面的保险锁


# ------------------------------------------------------------------ 别墅双开入户门
@prop("SKM_Door_HomeDouble", "door", keep_origin=True)
def door_home_double(a):
    """别墅入户双开门 2.0×3.0：一圈深色木门套，两扇实木镶板门扇(各约 0.9×2.45)，上面两块实木亮子。骨骼 leaf_l(-X)、leaf_r(+X)。"""
    begin(a)
    W, H, JW, D, T = 2.0, 3.0, 0.096, 0.07, 0.05
    R = T / 2
    FR, ST, PN = "Ebony", "WalnutDark", "Walnut"
    xj = -W / 2 + JW                                                                # 左立框朝门扇的面
    xh, xe = xj + GAP, -0.0025                                                      # 左扇合页边、锁边(两扇中间留 5mm)
    xp = xh + R
    zb = 0.022
    zt = 2.47
    zr0, zr1 = zt + GAP, zt + GAP + 0.08                                            # 门上横档
    wood_frame(a, W, H, JW, D, FR)
    sill(a, xj - 0.002, -xj + 0.002, [(-0.068, 0), (-0.052, 0.016)], [(0.052, 0.016), (0.068, 0)], 0.016, "Steel", grooves=(-0.03, 0.0, 0.03))      # 门槛
    bar(a, xj - 0.002, -xj + 0.002, zr0, zr1, D - 0.006, FR, grain="x")
    bar(a, -0.02, 0.02, zr1 - 0.002, H - JW + 0.002, D - 0.008, FR, grain="z")       # 亮子中竖档
    for x0, x1 in ((xj, -0.02), (0.02, -xj)):                                       # 实木亮子
        raised_panel(a, x0, x1, zr1, H - JW, PN, 0.020, m=0.06)
    fixed_hits(a, W, H, D, xj, -xj, zr0)
    zs = (zb + 0.22, zb + 1.20, zb + 2.20)
    zl = zb + 1.03
    for sg in (1, -1):
        with a.at(scale=(sg, 1, 1)):
            with swing(a, "leaf_l" if sg > 0 else "leaf_r", (xp, 0, 0)):
                rails = [(zb, zb + 0.24), (zb + 0.96, zb + 1.12), (zt - 0.16, zt)]
                panel_leaf(a, xp, xe, zb, zt, T, ST, PN, rails, ncol=1, sw=0.14, mw=0.11, zs=zs, hmat="Brass", locks=[(zl - 0.035, 0.22)] if sg > 0 else [])
                for q in (-1, 1):                                                   # 踢脚铜板
                    pad(a, xh + 0.12, xe - 0.10, zb + 0.03, zb + 0.19, R, q, 0.005, "Brass")
                if sg > 0:
                    lever_set(a, xe - 0.065, zl, T, -1, mat="Brass", key="Steel")
                else:
                    pull_bar(a, xe - 0.06, zl - 0.25, zl + 0.25, T, out=0.06, r=0.014, mat="Brass")   # 另一扇只有拉手(平时插销固定，开门时两扇一起开)


# ------------------------------------------------------------------ 室内房门
@prop("SKM_Door_Room", "door", keep_origin=True)
def door_room(a):
    """室内房门 2.0×3.0：浅色木六格镶板门扇 0.95×2.2 居中，两侧实板侧板，上面实板亮子。骨骼 leaf。"""
    begin(a)
    W, H, JW, MW, D, T = 2.0, 3.0, 0.08, 0.08, 0.065, 0.042
    R = T / 2
    FR, ST, PN = "LacWhite", "Birch", "OakPale"
    L = centered(W, H, JW, MW, 0.95, R, 0.008, 2.20)
    xp, xe, zb, zt = L.xp, L.xe, L.zb, L.zt
    wood_frame(a, W, H, JW, D, FR, proud=0.007)
    center_frame(a, L, D, FR)
    for x0, x1 in L.top:                                                            # 实板亮子
        raised_panel(a, x0, x1, L.zr1, L.zh, PN, 0.020, m=0.045)
    for x0, x1 in L.side:                                                           # 侧板：下冒头 + 两块实板(中档和门的锁档对齐)
        bar(a, x0 - 0.002, x1 + 0.002, 0, 0.10, D - 0.006, FR, grain="x")
        raised_panel(a, x0, x1, 0.10, zb + 0.75, PN, 0.020, m=0.045)
        bar(a, x0 - 0.002, x1 + 0.002, zb + 0.75, zb + 0.90, D - 0.006, FR, grain="x")
        raised_panel(a, x0, x1, zb + 0.90, L.zr0, PN, 0.020, m=0.045)
    fixed_hits(a, W, H, D, L.xa1, L.xb0, L.zr0)
    zs = (zb + 0.20, zb + 1.05, zb + 1.90)
    zl = zb + 1.00
    with swing(a, "leaf", (xp, 0, 0)):
        rails = [(zb, zb + 0.19), (zb + 0.75, zb + 0.90), (zb + 1.70, zb + 1.80), (zt - 0.12, zt)]
        panel_leaf(a, xp, xe, zb, zt, T, ST, PN, rails, ncol=2, sw=0.11, mw=0.10, zs=zs, hh=0.10, locks=[(zl, 0.16)])
        lever_set(a, xe - 0.055, zl, T, -1, rose=0.026, key="Steel")


# ------------------------------------------------------------------ 办公室门
@prop("SKM_Door_Office", "door", keep_origin=True)
def door_office(a):
    """办公室门 2.0×3.0：铝框，平板木门 1.0×2.25 居中，带竖条玻璃视窗和不锈钢长拉手，两侧磨砂侧窗，上面亮子。骨骼 leaf。"""
    begin(a)
    W, H, JW, MW, D, T = 2.0, 3.0, 0.07, 0.07, 0.06, 0.045
    R = T / 2
    FR, WD = "Alu", "Oak"
    L = centered(W, H, JW, MW, 1.00, R, 0.008, 2.25)
    xh, xp, xe, zb, zt = L.xh, L.xp, L.xe, L.zb, L.zt
    tube_frame(a, W, H, JW, D, FR)
    center_frame(a, L, D, FR)
    for x0, x1 in L.top:                                                            # 亮子
        glazing(a, x0, x1, L.zr1, L.zh, "DoorGlass", FR, D - 0.022, gasket="Rubber")
    zq = zb + 1.00
    for x0, x1 in L.side:                                                           # 侧窗：下冒头 + 两格磨砂玻璃
        bar(a, x0 - 0.002, x1 + 0.002, 0, 0.10, D - 0.006, FR, grain="x")
        glazing(a, x0, x1, 0.10, zq - 0.02, "GlassFrost", FR, D - 0.022, gasket="Rubber")
        bar(a, x0 - 0.002, x1 + 0.002, zq - 0.02, zq + 0.02, D - 0.008, FR, grain="x")
        glazing(a, x0, x1, zq + 0.02, L.zr0, "GlassFrost", FR, D - 0.022, gasket="Rubber")
    xn = (L.xb0 + L.xb1) / 2                                                        # 锁一侧中梃上的门牌(+Y 面，空白)
    framed_plate(a, xn - 0.027, xn + 0.027, 1.50, 1.68, D - 0.003, 1, "Steel", "PlasticWhite")
    closer_track(a, xp, L.zr0, D - 0.006)
    fixed_hits(a, W, H, D, L.xa1, L.xb0, L.zr0)
    zs = (zb + 0.20, zb + 1.07, zb + 1.94)
    zl = zb + 0.56
    with swing(a, "leaf", (xp, 0, 0)):
        hx0, hx1, hz0, hz1 = xe - 0.34, xe - 0.20, zb + 0.72, zb + 1.95
        hinge_stile(a, xp, xe, zb, zt, R, WD, zs, more=[(hx0, hx1, hz0, hz1)] + lock_notches(xe, [(zl, 0.18)]), bevel=0.002)      # 整块平板门扇
        lock_faces(a, xe, R, [(zl, 0.18)])
        a.span(hx0 - 0.004, hx1 + 0.004, -0.004, 0.004, hz0 - 0.004, hz1 + 0.004, "DoorGlass", bevel=0)          # 视窗玻璃 + 不锈钢压条(凸出 5mm 以上)
        d = R + 0.006
        bar(a, hx0 - 0.014, hx0 + 0.005, hz0 - 0.014, hz1 + 0.014, d, "Steel", bevel=0.002, grain="z")
        bar(a, hx1 - 0.005, hx1 + 0.014, hz0 - 0.014, hz1 + 0.014, d, "Steel", bevel=0.002, grain="z")
        bar(a, hx0 + 0.003, hx1 - 0.003, hz0 - 0.014, hz0 + 0.005, d - 0.001, "Steel", bevel=0.002, grain="x")
        bar(a, hx0 + 0.003, hx1 - 0.003, hz1 - 0.005, hz1 + 0.014, d - 0.001, "Steel", bevel=0.002, grain="x")
        for s in (-1, 1):                                                           # 踢脚钢板
            pad(a, xh + 0.12, xe - 0.12, zb + 0.02, zb + 0.22, R, s, 0.005, "Steel")
        pull_bar(a, xe - 0.085, zb + 0.74, zb + 1.64, T, out=0.06, r=0.014)
        key_rose(a, xe - 0.045, zl, T)
        closer(a, xp, zt, T)


# ------------------------------------------------------------------ 露台门
@prop("SKM_Door_Terrace", "door", keep_origin=True)
def door_terrace(a):
    """露台门 2.0×3.0：深灰铝框全玻璃单开门 0.95×2.35 居中，两侧固定玻璃，上面亮子，铝门槛。骨骼 leaf。"""
    begin(a)
    W, H, JW, MW, D, T = 2.0, 3.0, 0.075, 0.075, 0.06, 0.05
    R = T / 2
    FR = "MetalDark"
    zs0 = 0.018                                                                     # 门槛顶
    L = centered(W, H, JW, MW, 0.95, R, zs0 + 0.006, 2.35)
    xp, xe, zb, zt = L.xp, L.xe, L.zb, L.zt
    tube_frame(a, W, H, JW, D, FR)
    sill(a, L.xj - 0.002, L.xr + 0.002, [(-0.058, 0), (-0.058, 0.009), (-0.034, zs0)], [(0.034, zs0), (0.058, 0.009), (0.058, 0)], zs0, "Alu", grooves=(-0.018, 0.018), gw=0.006, gd=0.002)     # 门槛
    center_frame(a, L, D, FR, z0=zs0 - 0.004, bevel=0.004)
    for x0, x1 in L.top:                                                            # 亮子
        glazing(a, x0, x1, L.zr1, L.zh, "DoorGlass", FR, D - 0.022, gt=0.012, gasket="Rubber")
    for x0, x1 in L.side:                                                           # 固定玻璃：下冒头和门扇下冒头齐平；门槛侧面一个排水孔盖
        bar(a, x0 - 0.002, x1 + 0.002, zs0 - 0.002, zb + 0.12, D - 0.006, FR, bevel=0.004, grain="x")
        glazing(a, x0, x1, zb + 0.12, L.zr0, "DoorGlass", FR, D - 0.022, gt=0.012, gasket="Rubber")
        for x in ((x0 + x1) / 2 - 0.09, (x0 + x1) / 2 + 0.09):
            for s in (-1, 1):
                a.span(x - 0.02, x + 0.02, min(s * 0.056, s * 0.063), max(s * 0.056, s * 0.063), 0.002, 0.007, "PlasticDark", bevel=0.001, seg=1)
    a.cyl((xp, 0, zs0 - 0.004), (xp, 0, zb + 0.012), 0.010, "Steel", seg=12)        # 下轴销、上轴销(和转轴同心，跨过缝也不穿帮)
    a.cyl((xp, 0, zt - 0.012), (xp, 0, L.zr0 + 0.006), 0.010, "Steel", seg=12)
    fixed_hits(a, W, H, D, L.xa1, L.xb0, L.zr0)
    zs = (zb + 0.22, zb + 1.12, zb + 2.02)
    zl = zb + 1.00
    with swing(a, "leaf", (xp, 0, 0)):
        glass_leaf(a, xp, xe, zb, zt, T, FR, zs=zs, locks=[(zl - 0.035, 0.22)])
        lever_set(a, xe - 0.0375, zl, T, -1, plate_=(0.034, 0.23))


# ------------------------------------------------------------------ 建筑入口双开门
@prop("SKM_Door_Entrance", "door", keep_origin=True)
def door_entrance(a):
    """建筑入口 4.0×3.0：不锈钢框玻璃双开门(每扇 1.4×2.4) + 两侧固定玻璃 + 亮子 + 石门槛。骨骼 leaf_l(-X)、leaf_r(+X)。"""
    begin(a)
    W, H, JW, D, T = 4.0, 3.0, 0.08, 0.07, 0.05
    R = T / 2
    FR = "Steel"
    tube_frame(a, W, H, JW, D, FR)
    xj, zh = -W / 2 + JW, H - JW
    LW, LH = 1.40, 2.40
    xe = -0.0025                                                                    # 左扇锁边(两扇中间留 5mm)
    xh = xe - LW
    xp = xh + R
    xm1 = xh - GAP                                                                  # 左中梃朝门扇的面
    xm0 = xm1 - 0.08
    zs0 = 0.012                                                                     # 门槛顶
    zb = zs0 + 0.006
    zt = zb + LH
    zr0 = zt + GAP
    zr1 = zr0 + 0.08
    band = (1.07, 1.17, "GlassFrost")                                               # 玻璃腰线上的磨砂防撞条
    c0, c1 = xp - 0.07, xp + 0.25                                                   # 地弹簧盖板在门槛里占的一段
    sl, sr = [(-0.088, 0), (-0.078, zs0)], [(0.078, zs0), (0.088, 0)]
    sill(a, c1, -c1, sl, sr, zs0, "GraniteDark")                                    # 门槛(石)：中段
    bar(a, xj - 0.002, -xj + 0.002, zr0, zr1, D - 0.003, FR, bevel=0.004, grain="x")                       # 通长横档
    fixed_hits(a, W, H, D, xm1, -xm1, zr0)
    for x0, x1 in ((xj, xm0), (xm1, -0.02), (0.02, -xm1), (-xm0, -xj)):                                    # 亮子四格
        glazing(a, x0, x1, zr1, zh, "DoorGlass", FR, D - 0.026, gt=0.012, gasket="Rubber")
    bar(a, -0.02, 0.02, zr1 - 0.002, zh + 0.002, D - 0.008, FR, grain="z")                                 # 亮子中竖档
    for s in (1, -1):
        with a.at(scale=(s, 1, 1)):
            sill(a, xj - 0.002, c0, sl, sr, zs0, "GraniteDark")                                            # 门槛两头
            sill(a, c0, c1, [(-0.088, 0), (-0.078, zs0 + 0.0008)], [(0.078, zs0 + 0.0008), (0.088, 0)], zs0 + 0.0008, "Chrome")     # 地弹簧盖板(和石门槛并排)
            for bx in (c0 + 0.02, c1 - 0.02):
                for by in (-0.05, 0.05):
                    bolt_head(a, (bx, by, zs0 + 0.0008), (0, 0, 1), 0.004, "Steel")
            bar(a, xm0, xm1, zs0 - 0.004, zr0 + 0.002, D - 0.006, FR, bevel=0.004, grain="z")              # 中梃
            bar(a, xm0, xm1, zr1 - 0.002, zh + 0.002, D - 0.008, FR, grain="z")                            # 亮子竖档
            bar(a, xj - 0.002, xm0 + 0.002, zs0 - 0.002, zb + 0.20, D - 0.009, FR, grain="x")              # 侧窗下冒头
            glazing(a, xj, xm0, zb + 0.20, zr0, "DoorGlass", FR, D - 0.026, gt=0.012, gasket="Rubber", band=band)
            a.cyl((xp, 0, zs0 - 0.002), (xp, 0, zb + 0.012), 0.011, "Steel", seg=12)                       # 下轴销、上轴销(和转轴同心)
            a.cyl((xp, 0, zt - 0.012), (xp, 0, zr0 + 0.006), 0.011, "Steel", seg=12)
            with swing(a, "leaf_l" if s > 0 else "leaf_r", (xp, 0, 0)):
                zk = zb + 0.36
                glass_leaf(a, xp, xe, zb, zt, T, FR, sw=0.09, top=0.09, bottom=0.20, locks=[(zk, 0.16)], band=band)
                for q in (-1, 1):                                                                          # 下冒头的踢板
                    pad(a, xp + 0.095, xe - 0.094, zb + 0.025, zb + 0.175, R - 0.0015, q, 0.005, "Chrome")
                pull_bar(a, xe - 0.045, zb + 0.55, zb + 1.75, T, out=0.07, r=0.016)
                key_rose(a, xe - 0.045, zk, T, w=0.036, h=0.08)


# ------------------------------------------------------------------ 园区铁艺大门
def s_scroll(w, h, n=12, turn=1.3 * math.pi):
    """竖着的 S 形卷草中心线(回旋线：曲率和弧长成正比)，放进 w×h 的格子里，返回 [(x,z)]，中心在原点。"""
    fine, pts, x, z = 400, [], 0.0, 0.0
    path = [(0.0, 0.0)]
    for i in range(fine):
        s = -1 + 2 * (i + 0.5) / fine
        th = turn * s * s
        x += math.cos(th) * 2 / fine
        z += math.sin(th) * 2 / fine
        path.append((x, z))
    for k in range(n):
        s = math.sin((k / (n - 1) - 0.5) * math.pi)                 # 两头密
        pts.append(path[int(round((s + 1) / 2 * fine))])
    ang = math.pi / 2 - math.atan2(pts[-1][1] - pts[0][1], pts[-1][0] - pts[0][0])     # 首尾连线转到竖直
    c, s_ = math.cos(ang), math.sin(ang)
    pts = [(p * c - q * s_, p * s_ + q * c) for p, q in pts]
    x0, x1 = min(p[0] for p in pts), max(p[0] for p in pts)
    z0, z1 = min(p[1] for p in pts), max(p[1] for p in pts)
    return [((p - (x0 + x1) / 2) * w / (x1 - x0), (q - (z0 + z1) / 2) * h / (z1 - z0)) for p, q in pts]


def gate_half(a, name, IR, GD):
    """大门的一半(按左半写：门柱在 -X 端，门扇从转轴伸到中线)。"""
    xp, xe = -3.71, -0.01
    # ---- 门柱(root)：混凝土基座、方柱、柱脚、腰线、柱帽、圆球
    a.span(-4.0, -3.62, -0.13, 0.13, 0.0, 0.10, "StoneDark", bevel=0.012, seg=2)
    a.span(-3.975, -3.77, -0.1025, 0.1025, 0.090, 2.244, IR, bevel=0.006, seg=1, grain="z")
    a.span(-3.99, -3.755, -0.1175, 0.1175, 0.098, 0.22, IR, bevel=0.012, seg=2)
    a.span(-3.985, -3.76, -0.1125, 0.1125, 1.18, 1.24, IR, bevel=0.008, seg=1)
    a.span(-3.999, -3.746, -0.1265, 0.1265, 2.238, 2.285, IR, bevel=0.010, seg=2)
    cx = -3.8725
    a.lathe([(0, -0.004), (0.168, -0.004), (0.168, 0.008), (0.03, 0.085), (0.03, 0.10), (0, 0.10)], IR, seg=4, matrix=Matrix.Translation((cx, 0, 2.283)) @ Matrix.Rotation(math.pi / 4, 4, "Z"), rings=False, smooth=30)
    a.sphere((cx, 0, 2.283 + 0.10 + 0.05), 0.058, GD, seg=14)
    for z in (0.50, 1.52):                                                          # 门轴抱箍(和转轴同心)
        a.span(-3.774, xp - 0.02, -0.026, 0.026, z + 0.008, z + 0.052, IR, bevel=0.004, seg=1)
        a.cyl((xp, 0, z), (xp, 0, z + 0.06), 0.054, IR, seg=16, bevel=0.004)
    a.cyl((xp, 0, 0.096), (xp, 0, 0.121), 0.056, IR, seg=16, bevel=0.004)         # 下轴承座
    # ---- 门扇
    with swing(a, name, (xp, 0, 0)):
        def ztop(x):
            u = (x - xp) / (xe - xp)
            return 1.88 + 0.36 * u * u
        a.cyl((xp, 0, 0.118), (xp, 0, 2.02), 0.04, IR, seg=14, bevel=0.004)         # 门轴管 + 顶上的球
        a.cyl((xp, 0, 2.016), (xp, 0, 2.05), 0.022, IR, seg=10)
        a.sphere((xp, 0, 2.088), 0.045, GD, seg=12)
        a.span(xp, xe - 0.012, -0.02, 0.02, 0.16, 0.21, IR, bevel=0.004, seg=1)     # 下横档
        xb = xe - 0.05
        a.span(xb, xe, -0.024, 0.024, 0.13, 2.30, IR, bevel=0.004, seg=1, grain="z")                # 中缝立梃 + 尖顶(最高点正好 2.6)
        a.lathe([(0, -0.004), (0.028, -0.004), (0.028, 0.018), (0.012, 0.034), (0.012, 0.058), (0.029, 0.125), (0.012, 0.25), (0, 0.30)], GD, seg=8, center=(xe - 0.025, 0, 2.30), rings=False, smooth=50)
        for z in (0.95, 1.30):                                                      # 两根腰档
            a.span(xp, xb + 0.004, -0.018, 0.018, z - 0.0125, z + 0.0125, IR, bevel=0.003, seg=1)
        xs = [xp + 0.02 + (xb + 0.004 - xp - 0.02) * k / 12 for k in range(13)]     # 上面两根弧形横档
        for dz in (0.0, -0.15):
            a.tube([(x, 0, ztop(x) + dz) for x in xs], None, IR, flat=(0.036, 0.026))
        n = 24
        xa = xp + 0.04
        sp = (xb - xa) / (n + 1)
        px = [xa + sp * (i + 1) for i in range(n)]
        spear = [(0, 0), (0.017, 0), (0.017, 0.010), (0.008, 0.020), (0.021, 0.060), (0, 0.14)]
        for x in px:                                                                # 竖栏杆(方钢，棱朝前后) + 矛头
            zc = ztop(x) + 0.12
            a.lathe([(0, 0), (0.0115, 0), (0.0115, zc - 0.20), (0, zc - 0.20)], IR, seg=4, center=(x, 0, 0.20), smooth=30, rings=False)
            a.lathe(spear, GD, seg=4, center=(x, 0, zc - 0.004), rings=False, smooth=50)
        edges = [xa] + px + [xb]
        sc = s_scroll(sp - 0.024, 0.325)
        for i in range(n + 1):                                                      # 腰档之间的 S 形卷草、弧形横档之间的圆环
            xm = (edges[i] + edges[i + 1]) / 2
            if i < n:
                f = 1 if i % 2 == 0 else -1
                a.tube([(xm + f * p, 0, 1.125 + q) for p, q in sc], None, IR, flat=(0.014, 0.005))
            zc = ztop(xm) - 0.075
            a.tube([(xm + 0.057 * math.cos(math.tau * k / 10), 0, zc + 0.057 * math.sin(math.tau * k / 10)) for k in range(10)], 0.006, IR, seg=4, closed=True)
        a.span(xb - 0.118, xb + 0.004, -0.032, 0.032, 1.04, 1.21, IR, bevel=0.006, seg=2)       # 锁盒 + 两面把手
        lever_set(a, xb - 0.06, 1.15, 0.064, -1, mat="Brass", rose=0.022, key="Steel")
        xd, yd = xe - 0.025, -0.036                                                 # 地插销(-Y 面)
        a.tube([(xd, yd, 0.05), (xd, yd, 0.72), (xd, yd - 0.05, 0.72)], 0.008, "Steel", seg=8, fillet=0.015)
        for z in (0.26, 0.60):
            a.span(xd - 0.016, xd + 0.016, yd - 0.013, -0.022, z - 0.02, z + 0.02, IR, bevel=0.003, seg=1)
        xw = xe - 0.32                                                              # 门扇外端的支撑轮(轮轴沿门扇方向，绕转轴滚)
        a.cyl((xw - 0.014, 0, 0.05), (xw + 0.014, 0, 0.05), 0.05, "Rubber", seg=16, bevel=0.006)
        a.cyl((xw - 0.024, 0, 0.05), (xw + 0.024, 0, 0.05), 0.012, "Steel", seg=10)
        for s in (-1, 1):
            a.span(xw + s * 0.0195 - 0.0025, xw + s * 0.0195 + 0.0025, -0.016, 0.016, 0.04, 0.164, IR, bevel=0.001, seg=1)


@prop("SKM_Door_Gate", "door", keep_origin=True)
def door_gate(a):
    """园区大门 8.0×2.6：铁艺双开栅栏门，两侧门柱算在 8.0 以内，没有门楣。骨骼 leaf_l(-X)、leaf_r(+X) 在各自门轴。"""
    begin(a)
    IR, GD = "CastIron", "Gold"
    for s, name in ((1, "leaf_l"), (-1, "leaf_r")):
        with a.at(scale=(s, 1, 1)):
            gate_half(a, name, IR, GD)
    a.span(-0.07, 0.07, -0.06, 0.06, 0.0, 0.03, "Galvanized", bevel=0.006, seg=1)   # 中间地面上的门挡
    for s in (-1, 1):                                                               # 碰撞：两根门柱(基座到柱帽)。门扇跟骨骼走，另算
        a.hit(min(s * 4.0, s * 3.746), max(s * 4.0, s * 3.746), -0.13, 0.13, 0.0, 2.285)


# ------------------------------------------------------------------ 别墅车库门
@prop("SKM_Door_Garage", "door", keep_origin=True)
def door_garage(a):
    """别墅车库门 4.0×3.0：整块上掀门板(横向压筋、一排小窗、底部密封条、拉手) + 两侧导轨和门框。骨骼 panel 在门板顶边。"""
    begin(a)
    W, H, JW, HW, D, T = 4.0, 3.0, 0.10, 0.12, 0.08, 0.05
    R = T / 2
    FR, PM = "MetalDark", "MetalWhite"
    tube_frame(a, W, H, JW, D, FR, hw=HW)
    pw = W / 2 - JW - 0.03                                                          # 门板半宽
    zb = 0.03
    zt = H - HW - GAP
    za = zt - R                                                                     # 转轴高度
    for s in (-1, 1):                                                               # 两侧导轨(槽口朝门板，槽边在门板边以外)
        xf = s * (W / 2 - JW)
        a.span(min(xf + s * 0.002, xf - s * 0.006), max(xf + s * 0.002, xf - s * 0.006), -0.042, 0.042, 0.001, H - HW + 0.002, "Galvanized", bevel=0.001, seg=1, grain="z")
        for y in (-0.045, 0.045):
            a.span(min(xf + s * 0.002, xf - s * 0.025), max(xf + s * 0.002, xf - s * 0.025), y - 0.005, y + 0.005, 0.001, H - HW - 0.001, "Galvanized", bevel=0.0015, seg=1, grain="z")
        for z in (0.35, 1.45, 2.45):                                                # 导轨固定螺栓
            for y in (-0.025, 0.025):
                bolt_head(a, (xf - s * 0.006, y, z), (-s, 0, 0), 0.006, "Steel")
        a.span(min(xf + s * 0.002, xf - s * 0.024), max(xf + s * 0.002, xf - s * 0.024), -0.03, 0.03, za - 0.03, za + 0.027, "Galvanized", bevel=0.003, seg=1)   # 轴座
    xt = W / 2 - JW - 0.025                                                         # 碰撞：两侧立框连导轨(到槽边)整个高度，顶框一条；门板通道空着
    a.hit(-W / 2, -xt, -D, D, 0.0, H)
    a.hit(xt, W / 2, -D, D, 0.0, H)
    a.hit(-xt, xt, -D, D, H - HW, H)
    with swing(a, "panel", (0, 0, za), axis="x"):
        n = 6                                                                       # 一排小窗
        wz0, wz1, ww = 2.14, 2.38, 0.36
        pitch = (2 * pw - 0.20) / n
        holes = [(-pw + 0.10 + pitch * (i + 0.5) - ww / 2, -pw + 0.10 + pitch * (i + 0.5) + ww / 2, wz0, wz1) for i in range(n)]
        plate(a, -pw, pw, zb + 0.044, za, T, PM, holes=holes, grain="x", round_="z1")                       # 门板(顶边半圆)
        for s in (-1, 1):                                                           # 顶角轴销(和转轴同心，伸进轴座)
            a.cyl((s * (pw - 0.01), 0, za), (s * (pw + 0.026), 0, za), 0.012, "Steel", seg=12)
        nb = 10                                                                     # 横向压筋：一条条凸起 6mm 的横带(两面通)
        b0, b1 = 0.095, 2.065
        bp = (b1 - b0) / nb
        bands = [(b0 + bp * k + 0.016, b0 + bp * (k + 1) - 0.016) for k in range(nb)] + [(2.455, 2.585), (2.615, 2.745)]
        for z0, z1 in bands:
            bar(a, -pw + 0.04, pw - 0.04, z0, z1, R + 0.006, PM, bevel=0.006, seg=2, grain="x")
        for hx0, hx1, hz0, hz1 in holes:                                            # 小窗：玻璃 + 窗套
            a.span(hx0 - 0.003, hx1 + 0.003, -0.003, 0.003, hz0 - 0.003, hz1 + 0.003, "DoorGlass", bevel=0)
            d = R + 0.007
            bar(a, hx0 - 0.022, hx0 + 0.006, hz0 - 0.022, hz1 + 0.022, d, FR, bevel=0.003, grain="z")
            bar(a, hx1 - 0.006, hx1 + 0.022, hz0 - 0.022, hz1 + 0.022, d, FR, bevel=0.003, grain="z")
            bar(a, hx0 + 0.004, hx1 - 0.004, hz0 - 0.022, hz0 + 0.006, d - 0.001, FR, bevel=0.003, grain="x")
            bar(a, hx0 + 0.004, hx1 - 0.004, hz1 - 0.006, hz1 + 0.022, d - 0.001, FR, bevel=0.003, grain="x")
        bar(a, -pw + 0.001, pw - 0.001, zb, zb + 0.05, R + 0.006, "Alu", bevel=0.003, grain="x")             # 底边铝条(门板下沿埋在里面) + 密封胶条
        a.span(-pw + 0.004, pw - 0.004, -0.015, 0.015, 0.004, zb + 0.004, "Rubber", bevel=0.006, seg=2, grain="x")
        kb = bands[4]                                                               # 门锁装在第 5 条横带上：外面(+Y)T 形把手，里面(-Y)转盘和两根锁杆
        zk = (kb[0] + kb[1]) / 2
        F = R + 0.006                                                               # 横带的面
        for s in (-1, 1):
            pad(a, -0.055, 0.055, zk - 0.055, zk + 0.055, F, s, 0.006, "Steel", bevel=0.004)
        a.cyl((0, F + 0.004, zk + 0.012), (0, F + 0.040, zk + 0.012), 0.011, "Steel", seg=12)
        a.cyl((-0.06, F + 0.036, zk + 0.012), (0.06, F + 0.036, zk + 0.012), 0.009, "Steel", seg=10, bevel=0.003)
        a.cyl((0, F + 0.004, zk - 0.03), (0, F + 0.011, zk - 0.03), 0.009, "Brass", seg=10)
        a.cyl((0, -(F + 0.004), zk), (0, -(F + 0.016), zk), 0.030, "Steel", seg=16, bevel=0.003)
        a.box((0, -(F + 0.019), zk), (0.075, 0.010, 0.016), "Steel", bevel=0.002, seg=1)
        for s in (-1, 1):
            a.cyl((s * 0.028, -(F + 0.012), zk), (s * (pw - 0.012), -(F + 0.012), zk), 0.005, "Galvanized", seg=8)
            for x in (0.55, 1.25, pw - 0.08):
                pad(a, s * x - 0.014, s * x + 0.014, zk - 0.013, zk + 0.013, F, -1, 0.021, "Galvanized", bevel=0.002)
        hb = bands[1]                                                               # 底部提手(两面)，装在第 2 条横带上
        for x in (-0.9, 0.9):
            for s, nrm in ((1, "+y"), (-1, "-y")):
                a.handle((x, s * (F - 0.002), (hb[0] + hb[1]) / 2), 0.18, "Steel", axis="x", out=0.036, r=0.006, normal=nrm)
