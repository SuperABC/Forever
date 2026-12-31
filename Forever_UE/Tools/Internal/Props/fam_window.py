# 建筑的窗(装进墙上的洞口)。运行时按洞口非均匀缩放：宽对洞宽(X)、高对洞高(Z)，厚度(Y)不变。
# 坐标：洞口宽沿X，墙厚沿Y(+Y=室外，导入UE后是-Y)，高沿Z；X、Y以原点为中心，窗台面 z=0。墙厚0.10。
# 每种窗按标称洞口建模，外框正好撑满洞口(X∈[-W/2,W/2]，Z∈[0,H]，没有任何东西伸出这个范围)；
# 可拼接的(Shop/Station/Corridor)两端 x=±W/2 是一样的平切面，两侧各半根竖梃，沿墙按模数宽度重复摆。
# 有半透明玻璃，所以都不开 Nanite；三角形要省(数量大)：框料用截面沿矩形扫一圈(四角45°拼接)，不用倒角盒子堆。
import math

import bmesh
from mathutils import Vector

import flib
from flib import AXES, dirvec, frame
from props import prop

F_W, F_S, F_D = "WindowFrameWhite", "WindowFrameSilver", "WindowFrameDark"
G, GT = "WindowGlass", "WindowGlassTint"
RUB, HW = "Rubber", "Steel"
C = 0.003            # 框料棱边的倒角
WALL = 0.10


# ------------------------------------------------------------------ 公用件
def ring(a, x0, x1, z0, z1, prof, mat, smooth=50.0, step=None):
    """矩形框：截面 prof=[(d, y)] 沿矩形(x0..x1, z0..z1)扫一圈，四角45°拼接。
    d=从矩形外缘往里的距离(负=往外)，y=墙厚方向。长边每隔step加一圈顶点(存遮蔽)。"""
    step = step or a.cut
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    corners = [(x0, z0, 1, 1), (x1, z0, -1, 1), (x1, z1, -1, -1), (x0, z1, 1, -1)]
    secs, side = [], []
    for i in range(4):
        cx, cz, sx, sz = corners[i]
        nx, nz, tx, tz = corners[(i + 1) % 4]
        A = [Vector((cx + sx * d, y, cz + sz * d)) for d, y in prof]
        B = [Vector((nx + tx * d, y, nz + tz * d)) for d, y in prof]
        k = max(1, int(math.ceil((abs(nx - cx) + abs(nz - cz)) / step - 0.3)))
        for j in range(k):
            secs.append([bm.verts.new(p.lerp(q, j / k)) for p, q in zip(A, B)])
            side.append(i)
    n = len(prof)
    V = [0.0]
    for k in range(n):
        p, q = prof[k], prof[(k + 1) % n]
        V.append(V[-1] + math.hypot(q[0] - p[0], q[1] - p[1]))
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    for s in range(len(secs)):
        A, B = secs[s], secs[(s + 1) % len(secs)]
        ax = 0 if side[s] % 2 == 0 else 2
        for k in range(n):
            k2 = (k + 1) % n
            f = bm.faces.new([A[k], A[k2], B[k2], B[k]])
            for l, v in zip(f.loops, (V[k], V[k + 1], V[k + 1], V[k])):
                l[uv].uv = (l.vert.co[ax] + ou, v + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, smooth)


def cham(w, y0, y1, c=C):
    """宽w(以0为中心)、y0..y1 的矩形截面，四角倒角。[(d, y)]"""
    h = w / 2
    return [(-h, y0 + c), (-h + c, y0), (h - c, y0), (h, y0 + c), (h, y1 - c), (h - c, y1), (-h + c, y1), (-h, y1 - c)]


def rect(w, y0, y1, c=C):
    """ring用的截面：外缘d=0不倒角，里侧两条棱倒角。"""
    return [(0, y0), (w - c, y0), (w, y0 + c), (w, y1 - c), (w - c, y1), (0, y1)]


def vbar(a, x, z0, z1, prof, mat):
    """竖梃：截面 prof=[(dx, y)]，两头平切。"""
    a.prism([(x + d, y) for d, y in prof], z1 - z0, mat, plane="xy", offset=(z0 + z1) / 2, bevel=0, grain="z", smooth=50.0)


def hbar(a, z, x0, x1, prof, mat):
    """横梃：截面 prof=[(dz, y)]，两头平切。"""
    a.prism([(y, z + d) for d, y in prof], x1 - x0, mat, plane="yz", offset=(x0 + x1) / 2, bevel=0, grain="x", smooth=50.0)


def xbar(a, poly, x0, x1, mat):
    """沿X通长的型材：poly=[(y, z)]，两头平切(可拼接的窗用)。"""
    a.prism(poly, x1 - x0, mat, plane="yz", offset=(x0 + x1) / 2, bevel=0, grain="x", smooth=50.0)


def pane(a, x0, x1, z0, z1, yc, mat=G, t=0.008):
    """一片玻璃(薄盒，不切分)。"""
    cut, a.cut = a.cut, 99.0
    a.span(x0, x1, yc - t / 2, yc + t / 2, z0, z1, mat, bevel=0)
    a.cut = cut


def glaze(a, x0, x1, z0, z1, mat, glass=G, yc=0.0, lip=0.012, yo=0.030, yi=-0.030, gt=0.008):
    """在净洞口(x0..x1, z0..z1，四周是框料的内侧面)里装一块玻璃：室外侧挡口、室内侧斜面压条、两面胶条、玻璃。
    yo/yi=挡口和压条的外表面(要比框料表面缩进几毫米，形成台阶)。"""
    g, e, bl = gt / 2, 0.003, lip + 0.002
    ring(a, x0, x1, z0, z1, [(-e, yc + g - 0.001), (lip, yc + g - 0.001), (lip, yo - C), (lip - C, yo), (-e, yo)], mat)
    ring(a, x0, x1, z0, z1, [(-e, yi), (lip * 0.45, yi), (bl, yc - g - 0.004), (bl, yc - g + 0.001), (-e, yc - g + 0.001)], mat)
    # 胶条：楔形，背面贴着挡口/压条的里沿，尖角埋进玻璃1毫米
    ring(a, x0, x1, z0, z1, [(lip, yc + g + 0.004), (lip + 0.005, yc + g - 0.001), (lip, yc + g - 0.001)], RUB)
    ring(a, x0, x1, z0, z1, [(bl, yc - g - 0.004), (bl + 0.005, yc - g + 0.001), (bl, yc - g + 0.001)], RUB)
    pane(a, x0 - 0.008, x1 + 0.008, z0 - 0.008, z1 + 0.008, yc, glass, gt)


def lever(a, x, z, y, s=-1, ang=0.0, mat=HW):
    """执手：底座贴在 y 面上，往 s 方向伸出(-1=室内)；ang=绕Y轴转的角度(0=手柄朝下，90=朝-X)。"""
    with a.at((x, y, z), rot=(0, ang, 0)):
        a.box((0, s * 0.004, 0), (0.030, 0.010, 0.074), mat, bevel=0.003, seg=1)
        a.cyl((0, s * 0.008, 0), (0, s * 0.034, 0), 0.0095, mat, seg=10)
        a.box((0, s * 0.038, -0.046), (0.021, 0.013, 0.125), mat, bevel=0.005, seg=2)


def hinge(a, x, z, y, axis="z", length=0.085, r=0.007, mat=HW):
    """合页：一根轴筒加两头的小帽。"""
    d, p = AXES[axis], Vector((x, y, z))
    a.cyl(p - d * length / 2, p + d * length / 2, r, mat, seg=8, bevel=0.0015)
    for s in (-1, 1):
        a.cyl(p + d * s * length / 2, p + d * s * (length / 2 + 0.006), r * 0.6, mat, seg=6, bevel=0.001)


def stud(a, pos, normal, r=0.005, h=0.003, mat=HW, seg=6):
    """螺钉帽/铆钉头(尖顶，没有和底面平行的面)。"""
    a.lathe([(r, -0.001), (r, h * 0.4), (0, h)], mat, seg=seg, matrix=frame(pos, dirvec(normal)), smooth=60.0, rings=False)


def drain(a, x, z, y, mat, s=1):
    """排水孔盖：贴在 y 面上(s=1朝室外)，凸出7毫米。"""
    a.box((x, y + s * 0.003, z), (0.036, 0.008, 0.013), mat, bevel=0.002, seg=1)


def sill_out(a, x0, x1, y0, y1, mat, h=0.030, bevel=0.002):
    """室外窗台板/披水：从 y0(贴着窗框)往外坡到 y1，前沿滴水。"""
    a.prism([(y0, 0.0), (y0, h), (y1 - 0.010, h - 0.013), (y1, h - 0.015), (y1, 0.005), (y1 - 0.006, 0.005), (y1 - 0.006, 0.0)], x1 - x0, mat,
            plane="yz", offset=(x0 + x1) / 2, bevel=bevel, seg=1, grain="x", smooth=50.0)


def sill_in(a, x0, x1, y0, y1, mat, h=0.030, bevel=0.002):
    """室内窗台板：y0 贴着窗框，往室内(-Y)伸到 y1，前沿圆角。"""
    a.prism([(y0, 0.0), (y0, h), (y1 + 0.008, h), (y1 + 0.002, h - 0.003), (y1, h - 0.009), (y1, 0.009), (y1 + 0.002, 0.003), (y1 + 0.008, 0.0)], x1 - x0, mat,
            plane="yz", offset=(x0 + x1) / 2, bevel=bevel, seg=1, grain="x", smooth=50.0)


def opening_hit(a, W, H):
    a.hit(-W / 2, W / 2, -WALL / 2, WALL / 2, 0.0, H)


# ------------------------------------------------------------------ 公寓窗
@prop("SM_Window_Apartment", "window", keep_origin=True)
def apartment(a):
    """公寓窗 2.0×2.0：白色塑钢，中竖梃分两扇(左固定、右内平开带执手)，上面一条横亮子；室外披水、室内窗台板。"""
    W, H = 2.0, 2.0
    a.cut, a.ground = 0.5, False
    fw, mw, zt = 0.055, 0.050, 1.47
    xl, xr = -W / 2 + fw, W / 2 - fw
    ring(a, -W / 2, W / 2, 0, H, rect(fw, -0.040, 0.040), F_W)                                   # 外框
    hbar(a, zt, xl - 0.002, xr + 0.002, cham(mw, -0.038, 0.038), F_W)                            # 横梃
    vbar(a, 0.0, fw - 0.002, zt - mw / 2 + 0.002, cham(mw, -0.036, 0.036), F_W)                  # 竖梃
    glaze(a, xl, -mw / 2, fw, zt - mw / 2, F_W)                                                  # 左：固定玻璃
    glaze(a, xl, xr, zt + mw / 2, H - fw, F_W)                                                   # 上亮子
    # 右：内平开扇，室内侧搭在外框上
    sx0, sx1, sz0, sz1 = mw / 2 - 0.010, xr + 0.010, fw - 0.010, zt - mw / 2 + 0.010
    sw, sa, sb, sf = 0.060, -0.062, 0.024, -0.041
    ring(a, sx0, sx1, sz0, sz1, [(0, sf), (0.012, sf), (0.012, sb), (sw - C, sb), (sw, sb - C), (sw, sa + C), (sw - C, sa), (C, sa), (0, sa + C)], F_W)
    ring(a, sx0, sx1, sz0, sz1, [(0.002, -0.0425), (0.009, -0.0425), (0.009, -0.0355), (0.002, -0.0355)], RUB)   # 扇和框之间的密封胶条
    glaze(a, sx0 + sw, sx1 - sw, sz0 + sw, sz1 - sw, F_W, yc=-0.012, yo=0.016, yi=-0.054)
    lever(a, sx0 + 0.030, 0.80, sa)                                                              # 执手(靠中梃)
    for z in (0.24, 0.75, 1.26):                                                                 # 合页(靠边框)
        a.box((sx1 + 0.010, -0.046, z), (0.018, 0.014, 0.075), HW, bevel=0.002, seg=1)
        hinge(a, sx1 + 0.003, z, sa + 0.003)
    for x in (-0.62, -0.28, 0.30, 0.66):                                                         # 排水孔盖
        drain(a, x, 0.043, 0.040, F_W)
    sill_out(a, -W / 2, W / 2, 0.040, 0.110, "Alu")
    sill_in(a, -W / 2, W / 2, -0.040, -0.110, "Quartz")
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 推拉窗
def track_frame(a, W, H, fw, yd, fl, fin, wall, mat):
    """推拉窗外框：截面是两道槽(中间一道隔筋)。fl=槽底到外缘，wall=槽壁内侧的y。"""
    ring(a, -W / 2, W / 2, 0, H, [(0, -yd), (fw - C, -yd), (fw, -yd + C), (fw, -wall), (fl, -wall), (fl, -fin), (fw - 0.006, -fin), (fw - 0.006, fin),
                                 (fl, fin), (fl, wall), (fw, wall), (fw, yd - C), (fw - C, yd), (0, yd)], mat)


def crescent(a, x, z, y, s=1, mat=HW):
    """月牙锁：装在室内那扇的边梃上(贴 y 面，朝-Y)，月牙朝 s 方向搭到相邻的扇上。"""
    a.box((x, y - 0.003, z), (0.026, 0.008, 0.076), mat, bevel=0.002, seg=1)
    a.cyl((x, y - 0.006, z), (x, y - 0.022, z), 0.009, mat, seg=10)
    R = 0.023
    arc = [(x + s * R * math.cos(math.radians(t)), z + R * math.sin(math.radians(t))) for t in range(-90, 91, 20)]
    a.prism(arc + [(x - s * 0.004, z + R), (x - s * 0.004, z - R)], 0.005, mat, plane="xz", offset=y - 0.0145, bevel=0.001, seg=1, smooth=50.0)
    a.box((x - s * 0.006, y - 0.022, z - 0.040), (0.013, 0.008, 0.040), mat, bevel=0.003, seg=1)   # 拨柄


@prop("SM_Window_Sliding", "window", keep_origin=True)
def sliding(a):
    """推拉大窗 3.0×2.0：银色铝细框，三扇(两边在外轨、中间在内轨)，月牙锁，室外披水、室内窗台板。"""
    W, H = 3.0, 2.0
    a.cut, a.ground = 0.5, False
    fw, yd, fl, fin, wall = 0.050, 0.046, 0.030, 0.003, 0.040
    track_frame(a, W, H, fw, yd, fl, fin, wall, F_S)
    sw, st, yt = 0.044, 0.030, 0.0215
    zb, ztop, xe, xm = fl + 0.006, H - fl - 0.006, W / 2 - fl - 0.006, 0.50

    def sash(x0, x1, yc):
        ring(a, x0, x1, zb, ztop, rect(sw, yc - st / 2, yc + st / 2), F_S)
        glaze(a, x0 + sw, x1 - sw, zb + sw, ztop - sw, F_S, yc=yc, lip=0.008, yo=yc + 0.011, yi=yc - 0.011, gt=0.006)
    sash(-xe, -xm + sw / 2, yt)
    sash(xm - sw / 2, xe, yt)
    sash(-xm - sw / 2, xm + sw / 2, -yt)
    for yc in (yt, -yt):                                                                         # 下轨
        a.span(-W / 2 + fl - 0.002, W / 2 - fl + 0.002, yc - 0.002, yc + 0.002, fl - 0.002, zb + 0.004, HW, bevel=0)
    for s in (-1, 1):
        a.span(s * xm - 0.013, s * xm + 0.013, -0.008, 0.008, zb + 0.012, ztop - 0.012, RUB, bevel=0)   # 搭接处的毛条
        crescent(a, s * (xm - 0.003), 1.00, -yt - st / 2, s)
        a.box((s * xm, -yt - st / 2 - 0.003, 0.80), (0.015, 0.008, 0.110), RUB, bevel=0.002, seg=1)   # 中扇的拉手条(凸出7毫米)
        for z in (0.058, H - 0.058):                                                             # 防撞块
            a.box((s * (W / 2 - fl - 0.004), -yt, z), (0.010, 0.022, 0.030), RUB, bevel=0.002, seg=1)
    for x in (-1.05, -0.35, 0.35, 1.05):
        drain(a, x, 0.040, yd, F_S)
    sill_out(a, -W / 2, W / 2, yd, 0.110, F_S)
    sill_in(a, -W / 2, W / 2, -yd, -0.110, "Quartz")
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 阳台落地窗
@prop("SM_Window_Balcony", "window", keep_origin=True)
def balcony(a):
    """阳台落地窗 3.0×2.9：白色粗框，两扇落地推拉玻璃门(左扇外轨、右扇内轨)，中间搭接处室内外各一根拉手。"""
    W, H = 3.0, 2.9
    a.cut = 0.5
    fw, yd, fl, fin, wall = 0.060, 0.050, 0.036, 0.004, 0.043
    track_frame(a, W, H, fw, yd, fl, fin, wall, F_W)
    sw, st, yt = 0.080, 0.034, 0.0235
    zb, ztop, xe = fl + 0.006, H - fl - 0.006, W / 2 - fl - 0.006

    def leaf(x0, x1, yc):
        ya, yb = yc - st / 2, yc + st / 2
        ring(a, x0, x1, zb, ztop, [(0, ya), (sw - 0.012, ya), (sw - 0.012, ya + 0.004), (sw - C, ya + 0.004), (sw, ya + 0.004 + C),
                                  (sw, yb - 0.004 - C), (sw - C, yb - 0.004), (sw - 0.012, yb - 0.004), (sw - 0.012, yb), (0, yb)], F_W)
        glaze(a, x0 + sw, x1 - sw, zb + sw, ztop - sw, F_W, yc=yc, lip=0.012, yo=yc + 0.0095, yi=yc - 0.0095, gt=0.008)
    leaf(-xe, sw / 2, yt)
    leaf(-sw / 2, xe, -yt)
    for yc in (yt, -yt):                                                                         # 不锈钢下轨
        a.span(-W / 2 + fl - 0.002, W / 2 - fl + 0.002, yc - 0.003, yc + 0.003, fl - 0.002, zb + 0.004, HW, bevel=0)
    a.span(-0.022, 0.022, -0.008, 0.008, zb + 0.012, ztop - 0.012, RUB, bevel=0)                 # 搭接处的毛条
    for s in (-1, 1):                                                                            # 拉手：室内(右扇)、室外(左扇)
        y = s * (yt + st / 2)
        n = "+y" if s > 0 else "-y"
        a.handle((0, y, 1.05), 0.36, HW, axis="z", out=0.050, r=0.009, normal=n)
        for z in (0.87, 1.23):
            a.cyl((0, y - s * 0.006, z), (0, y + s * 0.007, z), 0.017, HW, seg=12)
        a.box((0, y + s * 0.003, 0.74), (0.034, 0.008, 0.090), HW, bevel=0.003, seg=1)            # 锁面板(凸出7毫米)
        a.cyl((0, y + s * 0.006, 0.755), (0, y + s * 0.014, 0.755), 0.011, HW, seg=10)
        if s < 0:
            a.box((0, y - 0.019, 0.755), (0.008, 0.010, 0.030), HW, bevel=0.002, seg=1)          # 室内旋钮
        for z in (zb + 0.030, ztop - 0.030):                                                     # 滑轮/防脱调节孔盖
            stud(a, (0.0, y, z), n, r=0.006, h=0.004, mat=RUB)
            stud(a, (-s * (xe - 0.040), y, z), n, r=0.006, h=0.004, mat=RUB)
        for z in (0.075, H - 0.075):                                                             # 防撞块
            a.box((s * (W / 2 - fl - 0.004), s * yt, z), (0.010, 0.024, 0.040), RUB, bevel=0.002, seg=1)
    for x in (-1.10, -0.40, 0.40, 1.10):
        drain(a, x, 0.024, yd, F_W)
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 办公楼带形窗
@prop("SM_Window_Office", "window", keep_origin=True)
def office(a):
    """办公楼带形窗 4.0×2.0：深灰细框，4格等宽镀膜玻璃，第3格是外开上悬扇(室内下沿有执手)。"""
    W, H = 4.0, 2.0
    a.cut, a.ground = 0.5, False
    fw, yd, mw = 0.050, 0.045, 0.045
    ring(a, -W / 2, W / 2, 0, H, rect(fw, -yd, yd), F_D)
    cw = (W - 2 * fw - 3 * mw) / 4
    xs = [-W / 2 + fw + i * (cw + mw) for i in range(4)]
    for x0 in xs[1:]:
        vbar(a, x0 - mw / 2, fw - 0.002, H - fw + 0.002, cham(mw, -0.043, 0.043), F_D)
        for z in (fw + 0.030, H - fw - 0.030):                                                   # 梃端连接件的盖板
            a.box((x0 - mw / 2, -0.047, z), (mw - 0.012, 0.008, 0.044), F_D, bevel=0.002, seg=1)
            stud(a, (x0 - mw / 2, -0.051, z), "-y", r=0.004, h=0.003)
    for i, x0 in enumerate(xs):
        if i != 2:
            glaze(a, x0, x0 + cw, fw, H - fw, F_D, GT, yo=0.035, yi=-0.035)
            drain(a, x0 + cw / 2, 0.041, yd, F_D)
            continue
        ex, sw = 0.008, 0.048                                                                    # 上悬扇：室外侧搭在框上
        sx0, sx1, sz0, sz1 = x0 - ex, x0 + cw + ex, fw - ex, H - fw + ex
        ring(a, sx0, sx1, sz0, sz1, [(0, 0.0465), (0, 0.060 - C), (C, 0.060), (sw - C, 0.060), (sw, 0.060 - C), (sw, -0.030 + C), (sw - C, -0.030), (0.010, -0.030), (0.010, 0.0465)], F_D)
        ring(a, sx0, sx1, sz0, sz1, [(0.002, 0.0425), (0.008, 0.0425), (0.008, 0.0475), (0.002, 0.0475)], RUB)
        glaze(a, sx0 + sw, sx1 - sw, sz0 + sw, sz1 - sw, F_D, GT, yc=0.014, yo=0.052, yi=-0.022)
        xc = x0 + cw / 2
        lever(a, xc + 0.02, sz0 + 0.030, -0.030, ang=90.0)
        for dx in (-0.30, 0.30):                                                                 # 顶上的合页
            a.box((xc + dx, 0.049, sz1 + 0.019), (0.070, 0.008, 0.030), HW, bevel=0.002, seg=1)
            hinge(a, xc + dx, sz1 + 0.005, 0.056, axis="x", length=0.080, r=0.006)
    sill_out(a, -W / 2, W / 2, yd, 0.110, F_D)
    sill_in(a, -W / 2, W / 2, -yd, -0.110, "QuartzGrey")
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 商店橱窗(可拼接，模数3.0)
@prop("SM_Window_Shop", "window", keep_origin=True)
def shop(a):
    """商店橱窗模数 3.0×3.0：0.3高石材勒脚、大玻璃、0.4高灯箱带；两侧各半根竖梃，x=±1.5 平切可拼接。"""
    W, H = 3.0, 3.0
    a.cut = 0.5
    zp, zb, hm = 0.30, 2.60, 0.025
    x0, x1 = -W / 2, W / 2
    # 勒脚：芯 + 每米一块石板(板缝6毫米，模数两端各留半条缝)
    xbar(a, [(-0.042, 0.0), (0.042, 0.0), (0.042, 0.274), (-0.042, 0.274)], x0, x1, F_D)
    for i in range(3):
        s0 = x0 + i * 1.0 + 0.003
        for y0, y1 in ((0.042, 0.056), (-0.056, -0.042)):
            a.span(s0, s0 + 0.994, y0, y1, 0.0, zp - 0.022, "GraniteDark", bevel=0.003, seg=1)
    # 窗台横料(室外带披水)
    xbar(a, [(-0.060, 0.274), (-0.060, 0.290), (-0.050, 0.297), (-0.050, 0.340 - C), (-0.050 + C, 0.340), (0.050 - C, 0.340), (0.050, 0.340 - C),
             (0.050, 0.314), (0.068, 0.302), (0.068, 0.289), (0.061, 0.289), (0.061, 0.274)], x0, x1, F_D)
    # 上梁：芯 + 室外灯箱面板、上下压边、底下一条灯带；室内一条卷帘盒
    xbar(a, [(-0.046 + C, zb - 0.040), (0.046 - C, zb - 0.040), (0.046, zb - 0.040 + C), (0.046, H), (-0.046, H), (-0.046, zb - 0.040 + C)], x0, x1, F_D)
    xbar(a, [(0.046, zb + 0.020), (0.075, zb + 0.020), (0.075, zb + 0.074), (0.069, zb + 0.090), (0.046, zb + 0.090)], x0, x1, F_D)
    xbar(a, [(0.052, zb + 0.013), (0.068, zb + 0.013), (0.068, zb + 0.020), (0.052, zb + 0.020)], x0, x1, "LightPanel")
    xbar(a, [(0.046, zb + 0.090), (0.054, zb + 0.090), (0.054, H - 0.058), (0.046, H - 0.058)], x0, x1, "PlasticWhite")
    xbar(a, [(0.046, H - 0.058), (0.066 - C, H - 0.058), (0.066, H - 0.058 + C), (0.066, H), (0.046, H)], x0, x1, F_D)
    xbar(a, [(-0.046, zb + 0.020), (-0.065, zb + 0.020), (-0.073, zb + 0.030), (-0.073, zb + 0.100), (-0.065, zb + 0.110), (-0.046, zb + 0.110)], x0, x1, F_D)
    for s in (-1, 1):
        e = s * W / 2
        # 半根竖梃 + 室外半条装饰扣盖 + 灯箱面板的半条压缝条
        a.prism([(e, -0.046), (e - s * (hm - C), -0.046), (e - s * hm, -0.046 + C), (e - s * hm, 0.046 - C), (e - s * (hm - C), 0.046), (e, 0.046)],
                zb - 0.040 - 0.340, F_D, plane="xy", offset=(zb - 0.040 + 0.340) / 2, bevel=0, grain="z", smooth=50.0)
        a.span(min(e, e - s * 0.012), max(e, e - s * 0.012), 0.046, 0.060, 0.340, zb + 0.012, F_D, bevel=0)
        a.span(min(e, e - s * 0.010), max(e, e - s * 0.010), 0.054, 0.060, zb + 0.090, H - 0.058, F_D, bevel=0)
    glaze(a, x0 + hm, x1 - hm, 0.340, zb - 0.040, F_D, G, lip=0.014, yo=0.038, yi=-0.038, gt=0.010)
    for x in (-0.75, 0.75):
        drain(a, x, 0.326, 0.050, F_D)
    for x in (-1.0, 0.0, 1.0):                                                                   # 卷帘盒的端盖缝/固定螺钉
        stud(a, (x, -0.073, zb + 0.065), "-y", r=0.005, h=0.002)
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 厂房高窗
@prop("SM_Window_Factory", "window", keep_origin=True)
def factory(a):
    """厂房高窗 3.0×1.5：钢框小格窗 3列×2行，T型钢窗棂(翼缘在室内、室外抹腻子)，下排左右两格是外开上悬小扇；混凝土窗台。"""
    W, H = 3.0, 1.5
    a.cut, a.ground = 0.5, False
    S = "MetalDark"
    fw, zs, led, tf = 0.050, 0.045, 0.018, 0.040
    FA, FB = -0.014, -0.006                                                                      # 翼缘的室内面、室外面(玻璃靠在室外面上)
    a.prism([(-0.110, 0.0), (-0.110, 0.030), (-0.098, zs), (0.050, zs), (0.110, 0.030), (0.110, 0.010), (0.098, 0.010), (0.098, 0.0)], W, "Concrete",
            plane="yz", bevel=0.003, seg=1, grain="x", smooth=50.0)
    z0 = zs - 0.005
    ring(a, -W / 2, W / 2, z0, H, rect(fw, -0.040, 0.040, 0.004), S)
    ox0, ox1, oz0, oz1 = -W / 2 + fw, W / 2 - fw, z0 + fw, H - fw
    ring(a, ox0, ox1, oz0, oz1, [(-0.002, FA), (led, FA), (led, FB), (-0.002, FB)], S)             # 外框里圈的玻璃托边
    ix0, ix1, iz0, iz1 = ox0 + led, ox1 - led, oz0 + led, oz1 - led
    pw, ph = (ix1 - ix0 - 2 * tf) / 3, (iz1 - iz0 - tf) / 2
    tx = [ix0 + pw + tf / 2, ix1 - pw - tf / 2]
    tz = iz0 + ph + tf / 2
    for x in tx:                                                                                 # 竖窗棂：翼缘通长，腹板伸进外框
        a.span(x - tf / 2, x + tf / 2, FA, FB, iz0, iz1, S, bevel=0)
        a.span(x - 0.004, x + 0.004, FB, 0.030, oz0 - 0.002, oz1 + 0.002, S, bevel=0)
    for xa, xb in ((ix0, tx[0] - tf / 2), (tx[0] + tf / 2, tx[1] - tf / 2), (tx[1] + tf / 2, ix1)):    # 横窗棂的翼缘：夹在竖翼缘之间
        a.span(xa, xb, FA, FB, tz - tf / 2, tz + tf / 2, S, bevel=0)
    for xa, xb in ((ox0 - 0.002, tx[0] - 0.004), (tx[0] + 0.004, tx[1] - 0.004), (tx[1] + 0.004, ox1 + 0.002)):   # 横窗棂的腹板
        a.span(xa, xb, FB, 0.028, tz - 0.004, tz + 0.004, S, bevel=0)
    cols = [(ix0, tx[0] - tf / 2), (tx[0] + tf / 2, tx[1] - tf / 2), (tx[1] + tf / 2, ix1)]
    rows = [(iz0, tz - tf / 2), (tz + tf / 2, iz1)]
    for ci, (xa, xb) in enumerate(cols):
        for ri, (za, zc) in enumerate(rows):
            if ri == 0 and ci != 1:
                # 外开上悬小扇：角钢扇框坐在托边上，自己带玻璃和腻子
                vx0, vx1, vz0, vz1 = xa - 0.012, xb + 0.012, za - 0.012, zc + 0.012
                vw = 0.026
                ring(a, vx0, vx1, vz0, vz1, [(0, -0.004), (vw, -0.004), (vw, 0.004), (0.008, 0.004), (0.008, 0.035), (0, 0.035)], S)
                ring(a, vx0 + 0.008, vx1 - 0.008, vz0 + 0.008, vz1 - 0.008, [(0, 0.009), (0.018, 0.009), (0, 0.023)], S)
                pane(a, vx0 + 0.012, vx1 - 0.012, vz0 + 0.012, vz1 - 0.012, 0.007, G, 0.006)
                xc = (xa + xb) / 2
                for dx in (-0.26, 0.26):                                                         # 室外：上沿的合页
                    a.box((xc + dx, 0.038, vz1 - 0.004), (0.060, 0.006, 0.012), S, bevel=0.002, seg=1)
                    hinge(a, xc + dx, vz1 + 0.004, 0.040, axis="x", length=0.070, r=0.007, mat=S)
                # 室内：下沿的执手(朝上)和撑杆
                a.cyl((xc, -0.003, vz0 + 0.019), (xc, -0.021, vz0 + 0.019), 0.009, HW, seg=8)
                a.box((xc, -0.024, vz0 + 0.054), (0.016, 0.007, 0.092), HW, bevel=0.003, seg=1)
                a.box((xc - 0.21, -0.022, vz0 + 0.017), (0.240, 0.005, 0.018), HW, bevel=0.002, seg=1)
                for dx in (-0.31, -0.25, -0.19, -0.11):
                    stud(a, (xc + dx, -0.0245, vz0 + 0.017), "-y", r=0.0045, h=0.004 if dx > -0.3 else 0.008, mat=S)
                continue
            # 固定格：玻璃靠在翼缘上，室外一圈三角腻子(贴着腹板/外框)
            ex = [0.016 if 0 < ci else led, 0.016 if ci < 2 else led, 0.016 if ri else led, 0.016 if not ri else led]
            ring(a, xa - ex[0], xb + ex[1], za - ex[2], zc + ex[3], [(0, -0.001), (0.017, -0.001), (0, 0.014)], S)
            pane(a, xa - 0.012, xb + 0.012, za - 0.012, zc + 0.012, -0.003, G, 0.006)
    for x in tx:                                                                                 # 室内：窗棂交点和端头的铆钉
        for z in (oz0 + 0.009, tz, oz1 - 0.009):
            stud(a, (x, FA, z), "-y", r=0.006, h=0.004, mat=S)
    for x in (ox0 + 0.009, ox1 - 0.009):
        stud(a, (x, FA, tz), "-y", r=0.006, h=0.004, mat=S)
    for x in (-1.30, -0.65, 0.0, 0.65, 1.30):                                                    # 室外：外框上的螺栓头
        for z in (z0 + fw / 2, H - fw / 2):
            stud(a, (x, 0.040, z), "+y", r=0.008, h=0.005, mat=S)
    for z in (0.42, 1.12):
        for x in (-W / 2 + fw / 2, W / 2 - fw / 2):
            stud(a, (x, 0.040, z), "+y", r=0.008, h=0.005, mat=S)
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 车站幕墙(可拼接，模数3.0)
@prop("SM_Window_Station", "window", keep_origin=True)
def station(a):
    """车站/大厅幕墙模数 3.0×4.0：铝合金立柱横梁(室内深、室外扣盖)，上中下三格镀膜玻璃；两侧各半根立柱，x=±1.5 平切可拼接。"""
    W, H = 3.0, 4.0
    a.cut = 0.5
    hm, th, gy, gt = 0.030, 0.060, 0.013, 0.010
    for s in (-1, 1):
        e = s * W / 2
        # 半根立柱：室内的方管(侧面一道凹槽)、断热条、室外压板+深扣盖
        a.prism([(e, -0.060), (e - s * (hm - C), -0.060), (e - s * hm, -0.060 + C), (e - s * hm, -0.036), (e - s * (hm - 0.004), -0.034), (e - s * (hm - 0.004), -0.028),
                 (e - s * hm, -0.026), (e - s * hm, 0.006), (e, 0.006)], H, F_S, plane="xy", offset=H / 2, bevel=0, grain="z", smooth=50.0)
        a.span(min(e, e - s * 0.020), max(e, e - s * 0.020), 0.006, 0.018, 0.0, H, RUB, bevel=0)
        a.prism([(e, 0.018), (e - s * 0.027, 0.018), (e - s * 0.027, 0.027), (e - s * 0.021, 0.027), (e - s * 0.021, 0.060 - C), (e - s * (0.021 - C), 0.060), (e, 0.060)],
                H, F_S, plane="xy", offset=H / 2, bevel=0, grain="z", smooth=50.0)
    xa, xb = -W / 2 + hm, W / 2 - hm
    zc = [th / 2, 1.10, 2.95, H - th / 2]
    for z in zc:
        h = th / 2
        xbar(a, [(-0.052 + C, z - h), (0.006, z - h), (0.006, z + h), (-0.052 + C, z + h), (-0.052, z + h - C), (-0.052, z + 0.006), (-0.049, z + 0.004), (-0.049, z - 0.004),
                 (-0.052, z - 0.006), (-0.052, z - h + C)], xa, xb, F_S)
        a.span(xa - 0.010, xb + 0.010, 0.006, 0.018, z - 0.022, z + 0.022, RUB, bevel=0)
        xbar(a, [(0.0185, z - h + 0.002), (0.026, z - h + 0.002), (0.026, z - 0.024), (0.040 - C, z - 0.024), (0.040, z - 0.024 + C), (0.040, z + 0.024 - C), (0.040 - C, z + 0.024),
                 (0.026, z + 0.024), (0.026, z + h - 0.002), (0.0185, z + h - 0.002)], xa - 0.009, xb + 0.009, F_S)
        if z < th:
            continue
        for x in (-0.90, 0.0, 0.90):                                                             # 横梁扣盖底面的排水孔塞(往下凸5毫米)
            a.box((x, 0.033, z - 0.0265), (0.030, 0.008, 0.006), RUB, bevel=0)
        for s in (-1, 1):                                                                        # 室内：横梁和立柱的连接角码盖(凸出7毫米)
            a.box((s * (xb - 0.020), -0.0555, z), (0.040, 0.007, th - 0.016), F_S, bevel=0.002, seg=1)
    for za, zb in zip(zc, zc[1:]):
        o0, o1 = za + th / 2, zb - th / 2
        ring(a, xa, xb, o0, o1, [(0, 0.001), (0.006, 0.009), (0, 0.009)], RUB)                 # 室内胶条(楔形，贴着框料里沿)
        ring(a, xa, xb, o0, o1, [(-0.002, 0.024), (0.005, 0.017), (-0.002, 0.017)], RUB)       # 室外胶条(楔形，贴着压板边)
        pane(a, xa - 0.012, xb + 0.012, o0 - 0.012, o1 + 0.012, gy, GT, gt)
    # 底部：室内不锈钢踢脚板、室外披水
    a.span(xa, xb, -0.058, -0.052, 0.0, 0.057, HW, bevel=0.002, seg=1)
    xbar(a, [(0.040, 0.0), (0.058, 0.0), (0.058, 0.010), (0.040, 0.036)], xa - 0.009, xb + 0.009, F_S)
    opening_hit(a, W, H)


# ------------------------------------------------------------------ 走廊通长窗(可拼接，模数3.0)
@prop("SM_Window_Corridor", "window", keep_origin=True)
def corridor(a):
    """走廊/外廊通长窗模数 3.0×2.9：到顶的固定玻璃 + 一根中横梃；上下横料通长，两侧各半根竖梃，x=±1.5 平切可拼接。"""
    W, H = 3.0, 2.9
    a.cut, a.ground = 0.5, False
    fw, yd, hm, tw, zt = 0.050, 0.040, 0.025, 0.045, 1.10
    x0, x1 = -W / 2, W / 2
    xbar(a, [(-yd, 0.0), (yd, 0.0), (yd, fw - C), (yd - C, fw), (-yd + C, fw), (-yd, fw - C)], x0, x1, F_S)
    xbar(a, [(-yd, H), (yd, H), (yd, H - fw + C), (yd - C, H - fw), (-yd + C, H - fw), (-yd, H - fw + C)], x0, x1, F_S)
    for s in (-1, 1):
        e = s * W / 2
        a.prism([(e, -0.038), (e - s * (hm - C), -0.038), (e - s * hm, -0.038 + C), (e - s * hm, 0.038 - C), (e - s * (hm - C), 0.038), (e, 0.038)],
                H - 2 * fw, F_S, plane="xy", offset=H / 2, bevel=0, grain="z", smooth=50.0)
        for y0, y1 in ((0.038, 0.046), (-0.046, -0.038)):                                        # 拼缝处的半条扣盖(贴着竖梃，凸出8毫米)
            a.span(min(e, e - s * 0.011), max(e, e - s * 0.011), y0, y1, fw, H - fw, F_S, bevel=0)
    hbar(a, zt, x0 + hm - 0.002, x1 - hm + 0.002, cham(tw, -0.036, 0.036), F_S)
    glaze(a, x0 + hm, x1 - hm, fw, zt - tw / 2, F_S, lip=0.013)
    glaze(a, x0 + hm, x1 - hm, zt + tw / 2, H - fw, F_S, lip=0.013)
    for x in (-0.80, 0.0, 0.80):
        drain(a, x, 0.040, yd, F_S)
    for s in (-1, 1):                                                                            # 室内：中横梃两端的连接盖板
        a.box((s * (x1 - hm - 0.022), -0.0395, zt), (0.040, 0.007, tw - 0.012), F_S, bevel=0.002, seg=1)
        stud(a, (s * (x1 - hm - 0.022), -0.043, zt), "-y", r=0.004, h=0.003)
    xbar(a, [(yd, 0.0), (yd, 0.030), (0.075, 0.017), (0.085, 0.015), (0.085, 0.005), (0.079, 0.005), (0.079, 0.0)], x0, x1, F_S)          # 室外披水
    xbar(a, [(-yd, 0.0), (-yd, 0.030), (-0.077, 0.030), (-0.083, 0.027), (-0.085, 0.021), (-0.085, 0.009), (-0.083, 0.003), (-0.077, 0.0)], x0, x1, "Quartz")   # 室内窗台板
    opening_hit(a, W, H)
