# 飞机、渔船、快艇、火车车厢：自己设计的造型(不照搬真实型号)，带简易内饰，以后司机和乘客要放进去。
# 坐标(米)：+X 朝前，+Z 朝上，+Y 是面朝前站立时的左手边。四件都自己定原点(keep_origin)：
#   飞机  机身中心的地面投影，轮底 z=0          船    船体长宽中心、水线 z=0
#   车厢  包围盒正中心(建模时轨面 z=0，最后整体下移半个高度)
# 骨骼载具的灯罩另出一件 SM_<名字>_Lamps(槽名 Head/Tail/Red/Green)，比灯座表面凸出 6 毫米；车厢的灯直接镶在车体网格里(…Always)。
# 座位定位点(骨骼 seat_* / 车厢是同名插槽)都在坐垫上表面中心(臀部落点)，人面朝 +X。
# 不叠层：色带、窗带、车门色块都是把蒙皮按格分材质(并排镶嵌)，屏幕是立起来带边框的实体，没有贴在大面上的薄片。
import math
import os

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

import flib
import materials
from flib import frame, rounded_rect
from props import prop

TAU = 2 * math.pi
DEBUG = os.environ.get("CRAFT_DEBUG", "")      # 自查用：glass=预览里玻璃半透明，cut=切开看内饰
if "glass" in DEBUG:
    materials.M["VehicleGlass"]["glass"] = 0.25
GLASS = "VehicleGlass"
LIFT = 0.006                                    # 灯罩直壁的高度


def lerp(p, q, t):
    return p + (q - p) * t


def clamp(v, lo=0.0, hi=1.0):
    return max(lo, min(hi, v))


def mean(pts):
    return sum((Vector(p) for p in pts), Vector()) / len(pts)


# ------------------------------------------------------------------ 蒙皮
class Skin:
    """攒一批多边形(同位置的点共用顶点、每个面各自的材质)，一次并进 Asset。UV 按面的主方向平铺(米)。"""

    def __init__(self, a, smooth=40.0, grain="x"):
        self.a, self.bm, self.names, self.cache = a, bmesh.new(), [], {}
        self.lay = self.bm.faces.layers.int.new("craft")
        self.smooth, self.grain = smooth, grain

    def vert(self, p):
        k = (round(p[0], 5), round(p[1], 5), round(p[2], 5))
        v = self.cache.get(k)
        if v is None:
            v = self.cache[k] = self.bm.verts.new(p)
        return v

    def poly(self, pts, mat, away=None, toward=None, normal=None):
        """一个面。朝向三选一：背离 away 点 / 朝向 toward 点 / 和 normal 同侧。"""
        vs = []
        for p in pts:
            v = self.vert(p)
            if v not in vs:
                vs.append(v)
        if len(vs) < 3:
            return
        c = sum((v.co for v in vs), Vector()) / len(vs)
        n = Vector()
        for i in range(len(vs)):
            p, q = vs[i].co, vs[(i + 1) % len(vs)].co
            n += Vector(((p.y - q.y) * (p.z + q.z), (p.z - q.z) * (p.x + q.x), (p.x - q.x) * (p.y + q.y)))
        if n.length < 1e-9:
            return
        want = Vector(normal) if normal is not None else ((c - Vector(away)) if away is not None else (Vector(toward) - c))
        if n.dot(want) < 0:
            vs.reverse()
        try:
            f = self.bm.faces.new(vs)
        except ValueError:
            return
        if mat not in self.names:
            self.names.append(mat)
        f[self.lay] = self.names.index(mat)

    def grid(self, rows, mat, wrap=False, orient="out"):
        """rows[i][j] 点阵连成四边面。mat=名字或 f(i,j)->名字(None=这格不要)。wrap=每行首尾相接。
        orient："out"/"in"=背离/朝向相邻两行的重心；("toward",点)；("normal",方向)。"""
        rows = [[Vector(p) for p in r] for r in rows]
        n = len(rows[0])
        for i in range(len(rows) - 1):
            cen = mean(rows[i] + rows[i + 1])
            for j in range(n if wrap else n - 1):
                name = mat(i, j) if callable(mat) else mat
                if name is None:
                    continue
                j2 = (j + 1) % n
                q = [rows[i][j], rows[i + 1][j], rows[i + 1][j2], rows[i][j2]]
                if orient == "out":
                    self.poly(q, name, away=cen)
                elif orient == "in":
                    self.poly(q, name, toward=cen)
                elif orient[0] == "toward":
                    self.poly(q, name, toward=orient[1])
                else:
                    self.poly(q, name, normal=orient[1])

    def done(self):
        a, bm = self.a, self.bm
        if not bm.faces:
            bm.free()
            return
        bm.normal_update()
        a.box_uv(bm, self.grain)
        m = a.xf[-1]
        bm.transform(m)
        if m.determinant() < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        sl, bl = bm.faces.layers.float.new("smooth"), bm.faces.layers.int.new("bone")
        idx = [a.mat_index(n) for n in self.names]
        for f in bm.faces:
            f.smooth = True
            f[sl] = self.smooth
            f[bl] = a.cur_bone[-1]
            f.material_index = idx[f[self.lay]]
        bm.faces.layers.int.remove(self.lay)
        tmp = bpy.data.meshes.new("tmp")
        bm.to_mesh(tmp)
        bm.free()
        a.bm.from_mesh(tmp)
        bpy.data.meshes.remove(tmp)


def loft(a, rings, mat, caps=(True, True), smooth=40.0):
    """一串闭合的环连成皮，两头可封口。"""
    s = Skin(a, smooth)
    s.grid(rings, mat, wrap=True)
    name = mat if isinstance(mat, str) else None
    if caps[0]:
        s.poly(rings[0], name or mat(0, 0), away=mean(rings[1]))
    if caps[1]:
        s.poly(rings[-1], name or mat(len(rings) - 2, 0), away=mean(rings[-2]))
    s.done()


def pane(s, q, inside, t=0.004):
    """一块玻璃：朝外、朝里各一个面(相隔 t)。"""
    q = [Vector(p) for p in q]
    c = mean(q)
    n = (q[1] - q[0]).cross(q[-1] - q[0])
    if n.length < 1e-9:
        return
    n.normalize()
    if n.dot(c - Vector(inside)) < 0:
        n = -n
    s.poly(q, GLASS, normal=n)
    s.poly([p - n * t for p in q], GLASS, normal=-n)


def shell(a, out, inn, mat, lining, holes=(), glass=GLASS, trim="Rubber", wrap=False, normal=None, smooth=40.0, bare=()):
    """有厚度的壳：out/inn 是同样大小的点阵(外皮、内衬)。holes 里的格子开洞：四周补窗框面，中间装玻璃(glass=None 就空着)。
    normal 给了就按它定外皮朝向(平的墙板)，否则外皮背离、内衬朝向断面重心(筒形)。"""
    hole = set(holes) | set(bare)          # bare=开洞但不装玻璃(门洞、排水口)
    n = len(out[0])

    def pick(spec):
        return lambda i, j: None if (i, j) in hole else (spec(i, j) if callable(spec) else spec)
    s = Skin(a, smooth)
    s.grid(out, pick(mat), wrap, ("normal", Vector(normal)) if normal is not None else "out")
    s.done()
    s = Skin(a, smooth)
    s.grid(inn, pick(lining), wrap, ("normal", -Vector(normal)) if normal is not None else "in")
    s.done()
    r, g = Skin(a, 25.0), Skin(a, 25.0)
    for (i, j) in hole:
        j2 = (j + 1) % n
        co = [Vector(out[i][j]), Vector(out[i + 1][j]), Vector(out[i + 1][j2]), Vector(out[i][j2])]
        ci = [Vector(inn[i][j]), Vector(inn[i + 1][j]), Vector(inn[i + 1][j2]), Vector(inn[i][j2])]
        cen = mean(co + ci)
        for k, (di, dj) in enumerate(((0, -1), (1, 0), (0, 1), (-1, 0))):
            nj = (j + dj) % n if wrap else j + dj
            if (i + di, nj) in hole:
                continue
            r.poly([co[k], co[(k + 1) % 4], ci[(k + 1) % 4], ci[k]], trim, toward=cen)
        if glass and (i, j) not in bare:
            pane(g, [p.lerp(q, 0.4) for p, q in zip(co, ci)], mean(ci) * 2 - mean(co), t=(mean(co) - mean(ci)).length * 0.2)
    r.done()
    g.done()


# ------------------------------------------------------------------ 公用小件
def wire(a, pts, r, mat, seg=6, fillet=0.0, closed=False):
    a.tube(pts, r, mat, seg=seg, fillet=fillet, closed=closed)


def cap(a, c, n, r, bulge, mat, seg=14, rings=3, skirt=0.0):
    """球冠(灯罩、圆顶)：底圈圆心 c，朝 n 鼓起 bulge。skirt>0 时底圈再往回带一圈直壁。"""
    prof = [(r, -skirt)] if skirt > 0 else []
    prof += [(r * math.cos(math.pi / 2 * k / rings), bulge * math.sin(math.pi / 2 * k / rings)) for k in range(rings)] + [(0.0, bulge)]
    a.lathe(prof, mat, seg=seg, matrix=frame(Vector(c), Vector(n)), smooth=60, rings=False)


def lamp_base(a, lamps, mat="Chrome", rim="PlasticBlack"):
    """本体上的灯座：一圈高出安装面 10 毫米的黑色灯圈，圈里是凹下去 15 毫米的反光底。灯罩在 _Lamps 网格里，嵌在圈口上。"""
    for c, n, r, bulge, _ in lamps:
        m = frame(Vector(c), Vector(n))
        a.lathe([(r + 0.012, -0.03), (r + 0.012, 0.006), (r + 0.006, 0.010), (r + 0.001, 0.010), (r + 0.001, -0.015)], rim, seg=14, matrix=m, rings=False)
        a.lathe([(r + 0.001, -0.015), (0.0, -0.015)], mat, seg=14, matrix=m, rings=False)


def lamp_lens(a, lamps):
    """灯罩：每个灯一个带直壁的球冠，底圈和灯圈口齐平(高出安装面 10 毫米)，直壁往回带 LIFT。"""
    a.no_hit()
    a.ground = False
    for c, n, r, bulge, slot in lamps:
        c, n = Vector(c), Vector(n).normalized()
        cap(a, c + n * 0.010, n, r, bulge, slot, skirt=LIFT)


def wheel(a, c, R, w, axis=(0, 1, 0), tire="Rubber", hub="Alu", seg=24):
    """充气轮：c=轮心，轮轴沿 axis。"""
    ax = Vector(axis).normalized()
    m = frame(Vector(c) - ax * w / 2, ax)
    rr, e = R * 0.56, min(0.05, w * 0.28)
    a.lathe([(rr, 0.012), (R - e, 0), (R - e * 0.3, e * 0.3), (R, e), (R, w - e), (R - e * 0.3, w - e * 0.3), (R - e, w), (rr, w - 0.012)], tire, seg=seg, matrix=m, smooth=50, rings=False)
    a.lathe([(0, w * 0.04), (rr * 0.2, w * 0.04), (rr * 0.3, w * 0.14), (rr * 0.86, w * 0.2), (rr + 0.004, 0.02), (rr + 0.004, w - 0.02), (rr * 0.86, w * 0.8), (rr * 0.3, w * 0.86), (rr * 0.2, w * 0.96), (0, w * 0.96)],
            hub, seg=seg, matrix=m, smooth=50, rings=False)


def blades(a, hub, axis, n, r0, r1, chord, mat, pitch=(60, 22), thick=0.05, sweep=0.0, phase=0.0, tip=None, st=6):
    """螺旋桨叶(绕 axis)：带扭转、根粗尖薄。tip=桨尖那一段的材质。"""
    ax = Vector(axis).normalized()
    u = ax.orthogonal().normalized()
    v = ax.cross(u)
    wide = [0.55, 0.8, 1.0, 1.0, 0.88, 0.68, 0.34]
    for k in range(n):
        ph = phase + TAU * k / n
        d = u * math.cos(ph) + v * math.sin(ph)
        t = ax.cross(d)
        rings = []
        for i in range(st + 1):
            f = i / st
            c = chord * wide[min(len(wide) - 1, round(f * (len(wide) - 1)))]
            beta = math.radians(lerp(pitch[0], pitch[1], f))
            cd, nd = ax * math.sin(beta) + t * math.cos(beta), ax * math.cos(beta) - t * math.sin(beta)
            th = thick * (1 - 0.75 * f)
            cen = Vector(hub) + d * lerp(r0, r1, f) - cd * (sweep * f * f)
            rings.append([cen + cd * (c / 2 * math.cos(q)) + nd * (th / 2 * math.sin(q)) for q in (TAU * j / 8 for j in range(8))])
        loft(a, rings, (lambda i, j: tip if tip and i >= st - 1 else mat), caps=(False, True), smooth=50)


def torus(a, c, axis, R, r, mat, seg=20, tseg=8):
    """圆环(轮胎护舷、救生圈、舵轮圈)。mat 可以是 f(i,j)。"""
    fr = frame(Vector(c), Vector(axis))
    rows = [[fr @ Vector(((R + r * math.cos(TAU * j / tseg)) * math.cos(TAU * i / seg), (R + r * math.cos(TAU * j / tseg)) * math.sin(TAU * i / seg), r * math.sin(TAU * j / tseg)))
             for j in range(tseg)] for i in range(seg)]
    s = Skin(a, 60)
    s.grid(rows + [rows[0]], mat, wrap=True)
    s.done()


def screen(a, tile, c, w, h, face="-x", tilt=0.0, bezel="PlasticBlack", t=0.012):
    """立在表面上的屏幕/仪表板：画面比底面高 t、四周一圈边框(实体，不是贴片)。c=底面上的点。"""
    m = flib.facing(face) @ Matrix.Rotation(math.radians(-tilt), 4, "Y")
    with a.at(c):
        a.xf.append(a.xf[-1] @ m)
        a.picture(tile, (t, 0, 0), w, h, face="+x")
        b = 0.012
        for y0, y1, z0, z1 in ((-w / 2 - b, w / 2 + b, h / 2, h / 2 + b), (-w / 2 - b, w / 2 + b, -h / 2 - b, -h / 2), (-w / 2 - b, -w / 2, -h / 2, h / 2), (w / 2, w / 2 + b, -h / 2, h / 2)):
            a.span(-0.004, t + 0.005, y0, y1, z0, z1, bezel, bevel=0.002, seg=1)
        a.xf.pop()


def seat(a, x, y, z, w=0.46, cloth="CraftPlaneSeat", head="LeatherCream", hard="PlasticDark", hc=0.45, hb=1.16, arms=(True, True), legs=True):
    """客舱座椅，朝 +X。(x,y)=坐垫中心，z=地板。arms=(+Y侧, -Y侧)要不要扶手。返回臀部落点。"""
    with a.at((x, y, z)):
        a.prism([(0.25, hc - 0.12), (0.265, hc - 0.03), (0.23, hc + 0.015), (0.0, hc), (-0.17, hc - 0.01), (-0.2, hc - 0.12)], w - 0.02, cloth, plane="xz", bevel=0.018, seg=2)
        a.prism([(-0.15, hc - 0.05), (-0.185, hc + 0.2), (-0.25, hc + 0.48), (-0.315, hb - 0.03), (-0.35, hb), (-0.385, hb - 0.03), (-0.325, hc + 0.46), (-0.26, hc + 0.12), (-0.245, hc - 0.10)],
                w - 0.035, cloth, plane="xz", bevel=0.018, seg=2)
        a.prism([(-0.262, hc - 0.14), (-0.277, hc + 0.12), (-0.342, hc + 0.46), (-0.40, hb - 0.05), (-0.42, hb - 0.06), (-0.36, hc + 0.46), (-0.295, hc + 0.12), (-0.28, hc - 0.14)],
                w - 0.004, hard, plane="xz", bevel=0.004, seg=1)
        a.box((-0.30, 0, hb - 0.13), (0.04, w * 0.6, 0.2), head, bevel=0.012, seg=1, rot=(0, -13, 0))
        for s, on in zip((1, -1), arms):
            if on:
                a.box((-0.03, s * (w / 2 + 0.025), hc + 0.2), (0.4, 0.04, 0.045), hard, bevel=0.012, seg=1)
                a.box((-0.2, s * (w / 2 + 0.025), hc + 0.06), (0.07, 0.03, 0.25), hard, bevel=0.006, seg=1, rot=(0, -13, 0))
        if legs:
            for dx in (0.13, -0.15):
                for s in (1, -1):
                    a.box((dx, s * w * 0.3, (hc - 0.11) / 2), (0.03, 0.03, hc - 0.11), "Alu", bevel=0.0, grain="z")
    return (x - 0.03, y, z + hc)


def cleat(a, p, yaw=0.0, mat="Chrome"):
    """羊角系缆桩。"""
    with a.at(p, (0, 0, yaw)):
        a.box((0, 0, 0.006), (0.13, 0.035, 0.012), mat, bevel=0.004, seg=1)
        for s in (-1, 1):
            a.cyl((s * 0.03, 0, 0.01), (s * 0.03, 0, 0.04), 0.009, mat, seg=8)
        wire(a, [(-0.10, 0, 0.036), (-0.07, 0, 0.044), (0.07, 0, 0.044), (0.10, 0, 0.036)], 0.009, mat)


def alias(a, table):
    """这一件里把几种相近的材质并成一种，少几个材质槽。"""
    inner = a.mat_index
    a.mat_index = lambda name: inner(table.get(name, name))


def debug_cut(a, pred):
    """自查：CRAFT_DEBUG 里有 cut 时删掉 pred(面中心) 为真的面，露出内饰。"""
    if "cut" in DEBUG:
        bmesh.ops.delete(a.bm, geom=[f for f in a.bm.faces if pred(f.calc_center_median())], context="FACES")


# ================================================================== 快艇
SB_X0, SB_X1, SB_FLOOR = -3.2, 3.6, 0.12


def sb_hp(x, y, z):
    """船头前倾：越高的点越往前。"""
    w = clamp((x - 2.0) / (SB_X1 - 2.0)) ** 1.5
    return Vector((x + 0.2 * max(0.0, z - 0.2) * w, y, z))


def sb_sec(x):
    """左舷(+Y)断面，从舷边到龙骨：[舷边G, 腰线上T1, 腰线下T2, 折角C, 底中B, 龙骨K] 的 (y, z)。"""
    u = clamp((x - 0.5) / (SB_X1 - 0.5))
    bg = 1.22 * (1 - u ** 2.4) ** 0.75 if x > 0.5 else 1.22 - 0.06 * ((0.5 - x) / 3.7) ** 2
    zg = 0.80 + 0.22 * ((x - SB_X0) / (SB_X1 - SB_X0)) ** 1.5
    zk = -0.40 + 0.95 * clamp((x - 1.0) / (SB_X1 - 1.0)) ** 2.4
    v = clamp((x - 0.2) / (SB_X1 - 0.2)) ** 1.6
    yc, zc = bg * (0.90 - 0.22 * v), zk + (zg - zk) * (0.29 + 0.27 * v)
    return [(bg, zg), (lerp(yc, bg, 0.80), lerp(zc, zg, 0.72)), (lerp(yc, bg, 0.55), lerp(zc, zg, 0.45)), (yc, zc), (yc * 0.5, lerp(zk, zc, 0.5)), (0.0, zk)]


def sb_deck_half(x, tub):
    sec = sb_sec(x)
    bg, zg = sec[0]
    if tub:                                              # 座舱：边甲板 -> 舱壁 -> 地板
        return [(bg, zg), (bg - 0.17, zg + 0.015), (min(bg - 0.22, sec[3][0] - 0.08), SB_FLOOR), (0.0, SB_FLOOR)]
    return [(bg, zg), (0.62 * bg, zg + 0.075), (0.3 * bg, zg + 0.12), (0.0, zg + 0.135)]


def sb_dk(x, y, up=0.0, tub=False):
    """甲板面上的点。"""
    h = sb_deck_half(x, tub)
    z = h[0][1]
    for (y0, z0), (y1, z1) in zip(h, h[1:]):
        if y1 <= abs(y) <= y0:
            z = lerp(z1, z0, (abs(y) - y1) / max(y0 - y1, 1e-6))
    return sb_hp(x, y, z + up)


def sb_side(x, f, s=1):
    """舷侧(折角到舷边)上 f 处的点和外法线。"""
    def pt(x, f):
        sec = sb_sec(x)
        (y1, z1), (y0, z0) = sec[0], sec[3]
        return sb_hp(x, s * lerp(y0, y1, f), lerp(z0, z1, f))
    p = pt(x, f)
    n = (pt(x + 0.01, f) - p).cross(pt(x, f + 0.01) - p).normalized()
    return p, (n if n.y * s > 0 else -n)


def sb_lamps():
    out = []
    c = sb_dk(3.24, 0, 0.035)
    out.append((c + Vector((0.0, 0.036, 0)), (0.3, 0.95, 0), 0.016, 0.012, "Red"))       # 船头左红右绿
    out.append((c + Vector((0.0, -0.036, 0)), (0.3, -0.95, 0), 0.016, 0.012, "Green"))
    out.append((sb_dk(-2.9, 0.98, 0.95), (0, 0, 1), 0.026, 0.03, "Tail"))                 # 船尾环照白灯
    for s in (1, -1):                                                                     # 船头两侧靠泊灯
        p, n = sb_side(2.75, 0.62, s)
        out.append((p + n * 0.012, n, 0.045, 0.012, "Head"))
    return out


def boat_seat(a, x, y, z, w=0.5):
    """艇用座椅：立柱 + 软垫。返回臀部落点。"""
    hc = 0.43
    a.cyl((x, y, z - 0.01), (x, y, z + 0.025), 0.14, "Alu", seg=16)
    a.cyl((x - 0.02, y, z + 0.02), (x - 0.02, y, z + hc - 0.11), 0.045, "Alu", seg=12)
    with a.at((x, y, z)):
        a.box((-0.02, 0, hc - 0.105), (0.44, w - 0.05, 0.03), "CraftGelWhite", bevel=0.01, seg=1)
        a.cushion((0.0, 0, hc - 0.04), (0.47, w, 0.10), "CraftVinylWhite", puff=0.02, round_=0.04, res=0.05, dent=0.012)
        a.cushion((-0.255, 0, hc + 0.27), (0.10, w, 0.56), "CraftVinylWhite", puff=0.02, round_=0.04, res=0.05, rot=(0, -12, 0))
        a.cushion((-0.205, 0, hc + 0.43), (0.05, w * 0.6, 0.16), "CraftVinylRed", puff=0.012, round_=0.02, res=0.04, rot=(0, -12, 0))
    return (x - 0.02, y, z + hc)


@prop("SKM_Boat_Speed", "vehicle", keep_origin=True)
def boat_speed(a):
    """快艇：V 型玻璃钢船体，三排六座，挡风玻璃，舷外机。"""
    a.cut = 0.6
    alias(a, dict(Alu="Chrome", Steel="Chrome", MetalDark="PlasticBlack", GlossBlack="CraftOutboard"))
    W, R, N, NS = "CraftGelWhite", "CraftGelRed", "CraftGelNavy", "CraftNonSkid"
    xs = [-3.2, -2.55, -1.9, -1.2, -0.5, 0.2, 0.9, 1.45, 1.75, 2.1, 2.45, 2.8, 3.05, 3.25, 3.4, 3.5, 3.56, 3.6]

    def ring(x):
        sec = sb_sec(x)
        return [sb_hp(x, y, z) for y, z in sec] + [sb_hp(x, -y, z) for y, z in reversed(sec[:-1])]
    rows = [ring(x) for x in xs]
    hm = [W, R, W, N, N]
    s = Skin(a, 32)
    s.grid(rows, lambda i, j: (hm + hm[::-1])[j])
    s.poly(rows[0], W, normal=(-1, 0, 0))                                   # 尾板
    s.done()
    # 甲板 + 座舱(一张皮)：尾甲板 -> 座舱 -> 前甲板
    plan = [(-3.2, 0), (-2.55, 0)] + [(x, 1) for x in xs if -2.55 <= x <= 1.75] + [(x, 0) for x in xs if x >= 1.75]

    def drow(x, tub):
        h = sb_deck_half(x, tub)
        return [sb_hp(x, y, z) for y, z in h] + [sb_hp(x, -y, z) for y, z in reversed(h[:-1])]
    s = Skin(a, 30)
    s.grid([drow(x, t) for x, t in plan], lambda i, j: NS if plan[i][1] and plan[i + 1][1] and j in (2, 3) else W, orient=("toward", Vector((-0.4, 0, 8))))
    s.done()
    gun = [sb_hp(x, sb_sec(x)[0][0] + 0.012, sb_sec(x)[0][1] - 0.015) for x in xs[:-1]]
    wire(a, gun + [sb_hp(SB_X1 + 0.012, 0, sb_sec(SB_X1)[0][1] - 0.015)] + [Vector((p.x, -p.y, p.z)) for p in reversed(gun)], 0.028, "Rubber", closed=True)   # 护舷胶条
    for x0, x1 in ((-2.9, -1.6), (-0.9, 0.6)):                              # 船底防溅条
        for sg in (1, -1):
            wire(a, [sb_hp(x, sg * sb_sec(x)[4][0], sb_sec(x)[4][1] - 0.012) for x in (x0, (x0 + x1) / 2, x1)], 0.016, N, seg=5)
    wire(a, [(3.35, 0, 0.62), (3.42, 0, 0.60), (3.44, 0, 0.66), (3.38, 0, 0.69)], 0.008, "Chrome", closed=True)            # 船头拖环
    # 挡风玻璃：五个落点、四块玻璃，铝框
    B = [sb_dk(1.30, 1.09, tub=True), sb_dk(1.95, 0.92), sb_dk(2.30, 0), sb_dk(1.95, -0.92), sb_dk(1.30, -1.09, tub=True)]
    T = [B[0] + Vector((-0.22, -0.05, 0.30)), B[1] + Vector((-0.36, -0.10, 0.50)), B[2] + Vector((-0.42, 0, 0.52)), B[3] + Vector((-0.36, 0.10, 0.50)), B[4] + Vector((-0.22, 0.05, 0.30))]
    g = Skin(a, 20)
    for k in range(4):
        pane(g, [B[k], B[k + 1], T[k + 1], T[k]], (0.8, 0, 0.8))
    g.done()
    wire(a, T, 0.016, "Alu", fillet=0.05)
    wire(a, [p + Vector((0, 0, 0.012)) for p in B], 0.02, "Rubber", fillet=0.05)
    for k in range(5):
        wire(a, [B[k], T[k]], 0.014, "Alu")
    # 驾驶台(右舷)：仪表罩、仪表板、方向盘、油门
    a.prism([(1.77, 0.66), (1.47, 0.70), (1.44, 0.84), (1.63, 1.01), (1.77, 1.01)], 0.84, W, plane="xz", offset=-0.6, bevel=0.015)
    screen(a, "Signs/panel", (1.535, -0.60, 0.925), 0.46, 0.18, face="-x", tilt=48.2)
    wc, wd = Vector((1.325, -0.60, 0.865)), Vector((-0.9, 0, 0.43)).normalized()
    a.cyl((1.46, -0.60, 0.80), wc, 0.022, "PlasticBlack", seg=10)
    torus(a, wc, wd, 0.17, 0.015, "PlasticBlack", seg=24, tseg=6)
    a.cyl(wc - wd * 0.012, wc + wd * 0.02, 0.04, "Chrome", seg=12)
    for k in range(3):
        sp = Matrix.Rotation(TAU * k / 3 + 0.5, 4, wd) @ wd.orthogonal().normalized()
        wire(a, [wc + wd * 0.006, wc + sp * 0.168], 0.009, "Chrome", seg=5)
    a.span(0.92, 1.12, -1.0, -0.93, 0.60, 0.74, "PlasticBlack", bevel=0.012, seg=1)
    wire(a, [(1.02, -0.925, 0.70), (1.07, -0.88, 0.88)], 0.01, "Chrome")
    a.sphere((1.07, -0.88, 0.89), 0.022, "PlasticBlack", seg=10)
    # 副驾侧：手套箱、扶手；中间小舱门
    a.prism([(1.77, 0.70), (1.60, 0.72), (1.58, 0.92), (1.77, 0.98)], 0.76, W, plane="xz", offset=0.62, bevel=0.015)
    wire(a, [(1.585, 0.42, 0.82), (1.53, 0.42, 0.82), (1.53, 0.80, 0.82), (1.585, 0.80, 0.82)], 0.011, "Chrome", fillet=0.03)
    a.span(1.725, 1.76, -0.15, 0.20, 0.16, 0.86, "CraftGelNavy", bevel=0.01, seg=1)
    a.cyl((1.725, 0.14, 0.52), (1.70, 0.14, 0.52), 0.022, "Chrome", seg=10)
    # 座椅：驾驶排、中排各两把斗椅，尾排长椅
    spots = [boat_seat(a, 0.55, -0.58, SB_FLOOR), boat_seat(a, 0.55, 0.58, SB_FLOOR), boat_seat(a, -0.55, 0.58, SB_FLOOR), boat_seat(a, -0.55, -0.58, SB_FLOOR)]
    a.span(-2.53, -1.74, -0.94, 0.94, SB_FLOOR - 0.02, 0.40, W, bevel=0.02)
    for sg in (1, -1):
        a.cushion((-2.02, sg * 0.47, 0.455), (0.54, 0.92, 0.11), "CraftVinylWhite", puff=0.02, res=0.06, dent=0.012)
        a.cushion((-2.37, sg * 0.47, 0.73), (0.11, 0.92, 0.46), "CraftVinylWhite", puff=0.02, res=0.06, rot=(0, -10, 0))
        a.cushion((-2.315, sg * 0.47, 0.84), (0.05, 0.5, 0.14), "CraftVinylRed", puff=0.012, round_=0.02, res=0.05, rot=(0, -10, 0))
        spots.append((-2.04, sg * 0.47, 0.51))
        a.tube([sb_dk(x, sg * (sb_sec(x)[0][0] - 0.2), -0.24, tub=True) for x in (-2.4, -1.0, 0.4, 1.4)], None, "CraftVinylRed", flat=(0.05, 0.16))       # 舱壁靠垫
        wire(a, [sb_dk(-1.75, sg * 1.13, 0, tub=True), sb_dk(-1.70, sg * 1.13, 0.09, tub=True), sb_dk(-1.25, sg * 1.13, 0.09, tub=True), sb_dk(-1.20, sg * 1.13, 0, tub=True)], 0.011, "Chrome", fillet=0.04)
    a.joint("seat_driver", spots[0])
    for k, p in enumerate(spots[1:]):
        a.joint("seat_passenger_%d" % (k + 1), p)
    a.cushion(tuple(sb_dk(-2.88, 0, 0.03)), (0.46, 1.5, 0.07), "CraftVinylRed", puff=0.015, res=0.07)                        # 尾甲板躺垫
    for x in (-1.3, 0.0):                                                   # 地板检修盖
        a.span(x - 0.3, x + 0.3, -0.2, 0.2, SB_FLOOR - 0.01, SB_FLOOR + 0.012, W, bevel=0.006, seg=1)
        a.cyl((x + 0.22, 0, SB_FLOOR + 0.01), (x + 0.22, 0, SB_FLOOR + 0.02), 0.025, "Chrome", seg=10)
    # 前甲板：舱盖、扶手栏、系缆桩、航行灯座
    with a.at(tuple(sb_dk(2.75, 0, -0.01))):
        a.box((0, 0, 0.02), (0.5, 0.46, 0.04), "GlossBlack", bevel=0.015, seg=1)
        a.box((-0.2, 0, 0.05), (0.04, 0.12, 0.02), "Chrome", bevel=0.005, seg=1)
    rail = [sb_dk(x, sb_sec(x)[0][0] - 0.07, 0.24) for x in (1.95, 2.4, 2.8, 3.1, 3.3)]
    path = [sb_dk(1.8, sb_sec(1.8)[0][0] - 0.07)] + rail + [sb_dk(3.42, 0, 0.24)] + [Vector((p.x, -p.y, p.z)) for p in reversed(rail)] + [sb_dk(1.8, -(sb_sec(1.8)[0][0] - 0.07))]
    wire(a, path, 0.011, "Chrome", fillet=0.08)
    for x in (2.4, 3.1):
        for sg in (1, -1):
            y = sg * (sb_sec(x)[0][0] - 0.07)
            wire(a, [sb_dk(x, y, -0.01), sb_dk(x, y, 0.24)], 0.009, "Chrome", seg=5)
    cleat(a, sb_dk(3.0, 0, 0.0))
    for x in (0.2, -2.85):
        for sg in (1, -1):
            cleat(a, sb_dk(x, sg * (sb_sec(x)[0][0] - 0.085), 0.0, tub=x > -2.55))
    c = sb_dk(3.24, 0, 0.0)
    a.box(c + Vector((0, 0, 0.03)), (0.09, 0.06, 0.07), "Chrome", bevel=0.01, seg=1)
    wire(a, [sb_dk(-2.9, 0.98, 0), sb_dk(-2.9, 0.98, 0.93)], 0.012, "Chrome")
    a.cyl(tuple(sb_dk(1.1, 1.13, 0.0, tub=True)), tuple(sb_dk(1.1, 1.13, 0.012, tub=True)), 0.03, "Chrome", seg=12)         # 加油口
    lamp_base(a, sb_lamps())
    # 尾板：踏板、折叠梯、舷外机
    for sg in (1, -1):
        a.span(-3.52, -3.19, sg * 0.68 - 0.36, sg * 0.68 + 0.36, 0.05, 0.11, W, bevel=0.015, seg=1)
    for y in (0.5, 0.82):
        wire(a, [(-3.50, y, 0.11), (-3.50, y, 0.62), (-3.42, y, 0.66)], 0.011, "Chrome", fillet=0.03)
    for z in (0.26, 0.44):
        wire(a, [(-3.50, 0.5, z), (-3.50, 0.82, z)], 0.009, "Chrome", seg=5)
    outboard(a, -3.2)
    debug_cut(a, lambda c: c.y < -0.05 and c.z > 0.3 and -3.1 < c.x < 3.0)


def outboard(a, xt):
    """舷外机(挂在 x=xt 的尾板上，不可动)：机罩、中段、防涡板、齿轮箱、尾鳍、螺旋桨。"""
    K = "CraftOutboard"
    a.span(xt - 0.10, xt + 0.02, -0.17, 0.17, 0.36, 0.86, "MetalDark", bevel=0.01, seg=1)
    a.cyl((xt - 0.13, -0.21, 0.74), (xt - 0.13, 0.21, 0.74), 0.03, "Steel", seg=10)
    out = rounded_rect(0.66, 0.42, 0.17, steps=3)
    lv = [(0.94, 0.80), (1.00, 0.95), (1.14, 1.0), (1.30, 0.98), (1.42, 0.88), (1.50, 0.6), (1.525, 0.0)]
    rings = [[(xt - 0.40 + px * sc + (zz - 1.2) * 0.12, py * sc, zz) for px, py in out] for zz, sc in lv]
    loft(a, rings, lambda i, j: "Alu" if i == 1 else K, caps=(True, False), smooth=50)
    a.prism([(xt - 0.20, 0.95), (xt - 0.48, 0.95), (xt - 0.50, 0.2), (xt - 0.46, -0.36), (xt - 0.24, -0.36), (xt - 0.20, 0.2)], 0.17, K, plane="xz", bevel=0.03)
    a.box((xt - 0.42, 0, -0.365), (0.46, 0.30, 0.022), K, bevel=0.008, seg=1)
    a.prism([(xt - 0.26, -0.37), (xt - 0.46, -0.37), (xt - 0.48, -0.58), (xt - 0.24, -0.58)], 0.05, K, plane="xz", bevel=0.012)
    a.lathe([(0, 0), (0.036, 0.02), (0.064, 0.11), (0.068, 0.24), (0.056, 0.36), (0.05, 0.38), (0, 0.38)], K, seg=14, matrix=frame(Vector((xt - 0.16, 0, -0.60)), Vector((-1, 0, 0))), rings=False)
    a.prism([(xt - 0.26, -0.64), (xt - 0.50, -0.64), (xt - 0.48, -0.84), (xt - 0.40, -0.84)], 0.022, K, plane="xz", bevel=0.006)
    a.lathe([(0.045, 0), (0.045, 0.07), (0.02, 0.13), (0, 0.14)], "Steel", seg=12, matrix=frame(Vector((xt - 0.54, 0, -0.60)), Vector((-1, 0, 0))), rings=False)
    blades(a, (xt - 0.575, 0, -0.60), (-1, 0, 0), 3, 0.04, 0.17, 0.15, "Steel", pitch=(62, 34), thick=0.014, st=4)
    wire(a, [(xt - 0.34, 0.10, 1.0), (xt - 0.20, 0.16, 0.92), (xt - 0.02, 0.2, 0.88)], 0.014, "Rubber", fillet=0.05)


@prop("SM_Boat_Speed_Lamps", "vehicle_static", keep_origin=True, nanite=False)
def boat_speed_lamps(a):
    """快艇灯罩：船头左红右绿、船尾白灯、船头两侧靠泊灯。"""
    lamp_lens(a, sb_lamps())


# ================================================================== 列车车厢(带车头)
TR_H = 4.30                       # 总高(轮缘底到受电弓顶)。建模时 z=0 是轮缘底(踏面在 0.03)，最后整体上移 TR_BASE
TR_BASE = 0.54                    # 原点在轨道基准面(线路曲线的高度)：轨顶比它高 0.57(fam_infra.py 的四种铁轨都是)，踏面落在轨顶上
TR_FLOOR = 1.25
# 车体半断面(y, z)：底中 -> 裙板 -> 侧墙 -> 窗台 -> 窗顶 -> 车顶中。格子 j：0~2 裙板，3~4 墙，5 腰线，6 窗带，7 窗上，8~13 车顶
TR_OUT = [(0, .50), (1.30, .50), (1.52, .62), (1.62, 1.00), (1.65, 1.40), (1.65, 1.86), (1.65, 2.10), (1.63, 3.05), (1.56, 3.40), (1.47, 3.56), (1.30, 3.70), (1.05, 3.80), (0.75, 3.855), (0.40, 3.885), (0, 3.90)]
TR_INN = [(0, .56), (1.24, .56), (1.46, .66), (1.56, 1.0), (1.58, 1.20), (1.58, 1.86), (1.58, 2.10), (1.56, 3.05), (1.49, 3.36), (1.41, 3.50), (1.25, 3.63), (1.02, 3.73), (0.73, 3.785), (0.39, 3.815), (0, 3.83)]
TR_BOG = [(0, 1.05), (1.30, 1.05), (1.56, 1.06), (1.64, 1.08)]       # 转向架上方：车体底抬高
TR_ZONES = ((-9.15, -5.45), (4.15, 7.85))                            # 两个转向架的范围(中心 -7.3、6.0)
TR_WINS = [(4.15 - 1.8 * k - 1.5, 4.15 - 1.8 * k) for k in range(7)]  # 客室侧窗
TR_DOORS = ((-9.75, -8.85), (4.55, 5.45))                            # 侧门
TR_NOSE = 6.3                                                        # 从这里往前收成流线型车头


def tr_nose(x):
    """车头收缩：返回 (宽度系数, 底, 顶)。"""
    s = math.sin(clamp((10.5 - x) / (10.5 - TR_NOSE)) * math.pi / 2)
    return s ** 0.55, 1.25 - 0.75 * s ** 0.45, 1.25 + 2.65 * s ** 0.9


def tr_ring(x, prof, bog=False):
    half = (TR_BOG + prof[4:]) if bog else prof
    wy, zb, zt = tr_nose(x)
    pts = [Vector((x, y * wy, zb + (z - 0.5) / 3.4 * (zt - zb))) for y, z in half]
    return pts + [Vector((p.x, -p.y, p.z)) for p in reversed(pts[1:-1])]


def tr_wall(a, x, nx, door_hw, door_top, mat, t=0.05):
    """横隔墙(内断面形状)，中间留门洞：前后两个面 + 门洞侧壁。x=朝 nx 那一面的位置，厚 t 往反方向。"""
    half = [(y, z) for y, z in TR_INN[4:]]
    zr = lerp(TR_INN[13][1], TR_INN[12][1], (door_hw - TR_INN[13][0]) / (TR_INN[12][0] - TR_INN[13][0]))
    s = Skin(a, 20)
    for xx, n in ((x, nx), (x - nx * t, -nx)):
        for sg in (1, -1):
            s.poly([(xx, sg * door_hw, TR_FLOOR - 0.05)] + [(xx, sg * y, z) for y, z in half if y > door_hw] + [(xx, sg * door_hw, zr)], mat, normal=(n, 0, 0))
        s.poly([(xx, door_hw, door_top), (xx, door_hw, zr)] + [(xx, y, z) for y, z in half if y < door_hw] + [(xx, -y, z) for y, z in reversed(half) if 0 < y < door_hw] + [(xx, -door_hw, zr), (xx, -door_hw, door_top)],
               mat, normal=(n, 0, 0))
    for sg in (1, -1):
        s.poly([(x, sg * door_hw, TR_FLOOR - 0.05), (x, sg * door_hw, door_top), (x - nx * t, sg * door_hw, door_top), (x - nx * t, sg * door_hw, TR_FLOOR - 0.05)], mat, normal=(0, -sg, 0))
    s.poly([(x, door_hw, door_top), (x, -door_hw, door_top), (x - nx * t, -door_hw, door_top), (x - nx * t, door_hw, door_top)], mat, normal=(0, 0, -1))
    s.done()


def tr_roof_box(a, x0, x1, hw, top, mat):
    """车顶设备箱：底面跟着车顶弧度走，夹在外皮和内衬之间(平底的盒子中间会从客室顶板里露出来)。"""
    zs = 3.85 + (3.79 - 3.85) * (hw - 0.45) / 0.45
    a.prism([(-hw, zs), (-hw, top), (hw, top), (hw, zs), (0.45, 3.85), (0.0, 3.865), (-0.45, 3.85)], x1 - x0, mat, plane="yz", offset=(x0 + x1) / 2, bevel=0.04)


def tr_bogie(a, xc):
    """转向架：两根轮对、构架、轴箱、一系弹簧、空气弹簧、牵引电机、制动盘。轮缘底 z=0。"""
    F, D = "CraftTrainSkirt", "MetalDark"
    for dx in (-1.25, 1.25):
        x = xc + dx
        a.cyl((x, -1.0, 0.46), (x, 1.0, 0.46), 0.085, "Steel", seg=12)
        for sg in (1, -1):
            a.lathe([(0.09, 0.0), (0.40, 0.0), (0.46, 0.006), (0.46, 0.03), (0.435, 0.042), (0.43, 0.13), (0.41, 0.137), (0.36, 0.118), (0.17, 0.118), (0.13, 0.16), (0.09, 0.16)],
                    "Steel", seg=28, matrix=frame(Vector((x, sg * 0.70, 0.46)), Vector((0, sg, 0))), smooth=40, rings=False)
            a.cyl((x, sg * 0.30, 0.46), (x, sg * 0.37, 0.46), 0.30, "CastIron", seg=20, bevel=0.006)                 # 制动盘
            a.box((x, sg * 1.02, 0.47), (0.36, 0.2, 0.30), D, bevel=0.03, seg=1)                                     # 轴箱
            a.cyl((x, sg * 1.11, 0.46), (x, sg * 1.16, 0.46), 0.11, "MetalGrey", seg=14, bevel=0.01)
            a.lathe([(0, 0)] + [(0.085 if k % 2 else 0.068, 0.02 + 0.025 * k) for k in range(9)] + [(0, 0.24)], "MetalYellow", seg=12, center=(x, sg * 1.02, 0.61), smooth=20, rings=False)   # 一系弹簧
        a.cyl((xc + dx * 0.5, -0.34, 0.50), (xc + dx * 0.5, 0.34, 0.50), 0.23, D, seg=16, bevel=0.03)               # 牵引电机
    for sg in (1, -1):
        a.prism([(-1.62, 0.84), (-1.62, 1.00), (-0.7, 1.00), (-0.5, 0.80), (0.5, 0.80), (0.7, 1.00), (1.62, 1.00), (1.62, 0.84), (0.75, 0.84), (0.55, 0.62), (-0.55, 0.62), (-0.75, 0.84)],
                0.17, F, plane="xz", offset=sg * 1.02, bevel=0.012, loc=(xc, 0, 0))                                 # 侧梁(中间下凹)
        a.lathe([(0, 0), (0.21, 0), (0.25, 0.06), (0.21, 0.12), (0.25, 0.18), (0.20, 0.24), (0.0, 0.24)], "Rubber", seg=16, center=(xc, sg * 1.02, 0.80), rings=False)   # 空气弹簧
        a.cyl((xc + 0.55, sg * 1.13, 0.66), (xc + 1.05, sg * 1.13, 0.96), 0.03, "MetalYellow", seg=8)               # 抗蛇行减振器
    for dx in (-0.42, 0.42):
        a.span(xc + dx - 0.09, xc + dx + 0.09, -0.94, 0.94, 0.62, 0.80, F, bevel=0.015, seg=1)
    a.span(xc - 0.16, xc + 0.16, -1.1, 1.1, 1.0, 1.08, D, bevel=0.01, seg=1)                                        # 摇枕


@prop("SM_Train_Coach", "vehicle_static", keep_origin=True, nanite=False)
def train_coach(a):
    """城际列车头车(静态网格：车尾那一节用它倒过来；座位是插槽)。"""
    _train_coach(a, a.socket)


@prop("SKM_Train_Coach", "vehicle", keep_origin=True, nanite=False)
def train_coach_rig(a):
    """城际列车头车(骨骼网格，火车蓝图BP_Train_Coach的车身，2026-12-21；座位是骨骼)。和SM_Train_Coach同一个模型。"""
    _train_coach(a, a.joint)


def _train_coach(a, mark):
    """城际列车头车：前端流线型司机室，后端平的贯通道端面。2+2 座椅 14 排。mark=座位定位点的建法(插槽或骨骼)。"""
    a.cut = 0.6
    alias(a, dict(CastIron="MetalDark", Ceramic="CraftTrainWhite", Galvanized="Chrome", Alu="Chrome", GlossBlack="CraftTrainDark", MetalGrey="CraftTrainRoof", PlasticDark="PlasticBlack",
                  LedGreen="CraftTrainYellow", MetalYellow="CraftTrainYellow"))
    W, TEAL, YEL, DARK, ROOF, SK = "CraftTrainWhite", "CraftTrainTeal", "CraftTrainYellow", "CraftTrainDark", "CraftTrainRoof", "CraftTrainSkirt"
    PAN, DADO = "CraftTrainPanel", "CraftTrainDado"
    xs = {-10.3, -9.55, -9.05, 4.75, 5.25, 6.3, 6.75, 7.2, 7.65, 8.0, 8.5, 9.0, 9.5, 9.75, 9.95, 10.2, 10.38, 10.47, 10.5}
    for x0, x1 in TR_WINS:
        xs |= {round(x0, 3), round((x0 + x1) / 2, 3), round(x1, 3)}
    for x0, x1 in TR_DOORS:
        xs |= {x0, x1}
    edge = {}
    for lo, hi in TR_ZONES:
        edge[lo], edge[hi] = (False, True), (True, False)
    st = []                                              # (x, 是不是转向架段)
    for x in sorted(xs | set(edge)):
        if x in edge:
            st += [(x, edge[x][0]), (x, edge[x][1])]
        else:
            st.append((x, any(lo < x < hi for lo, hi in TR_ZONES)))
    n, N = len(st), 2 * len(TR_OUT) - 2
    out = [tr_ring(x, TR_OUT, b) for x, b in st]
    inn = [tr_ring(x, TR_INN, b) for x, b in st]
    xm = [(st[i][0] + st[i + 1][0]) / 2 for i in range(n - 1)]

    def side(j):
        return j if j < N // 2 else N - 1 - j

    def inside(x, spans):
        return any(lo < x < hi for lo, hi in spans)
    doorwin = [(lo + 0.2, hi - 0.2) for lo, hi in TR_DOORS]
    holes = set()
    for i in range(n - 1):
        for j in range(N):
            jj = side(j)
            if jj == 6 and (inside(xm[i], TR_WINS) or inside(xm[i], doorwin) or 6.75 < xm[i] < 7.65):
                holes.add((i, j))
            if 8 <= jj <= 13 and 8.0 < xm[i] < 9.5:      # 前风挡
                holes.add((i, j))

    def paint(i, j):
        x, jj = xm[i], side(j)
        if x > 10.2:
            return "HeadAlways" if jj in (5, 6) and x < 10.38 else (DARK if jj >= 5 else TEAL)
        if x > 9.5:
            return "GlossBlack" if jj in (5, 6) and x > 9.95 else (DARK if jj >= 5 else (TEAL if jj >= 3 else SK))
        if jj <= 2:
            return SK
        if inside(x, TR_DOORS) and jj <= 7:
            return TEAL
        if x > 7.85:
            return TEAL if jj <= 5 else (DARK if jj <= 7 or x > 8.0 else ROOF)
        return (W, W, YEL, DARK, W)[jj - 3] if jj <= 7 else ROOF

    def lining(i, j):
        jj = side(j)
        return None if jj < 4 else (DADO if jj <= 5 else PAN)
    with a.at((0, 0, TR_BASE)):
        k = [x for x, _ in st].index(9.5)
        shell(a, out[:k + 1], inn[:k + 1], paint, lining, holes, wrap=True)
        s = Skin(a)
        s.grid(out[k:], lambda i, j: paint(i + k, j), wrap=True)
        s.poly(inn[k], DARK, normal=(-1, 0, 0))                              # 风挡前的封板(挡住空心的车鼻)
        s.done()
        # 后端墙(贯通道门洞) + 折棚 + 渡板 + 车钩 + 尾灯
        tr_wall(a, -10.3, -1, 0.55, 3.25, W, t=0.06)
        s = Skin(a, 20)
        for xx in (-10.3,):
            ring0, ring1 = out[0], inn[0]
            s.grid([ring0, [Vector((-10.3, p.y, p.z)) for p in ring1]], lambda i, j: None if side(j) < 4 else W, wrap=True, orient=("normal", (-1, 0, 0)))
        s.done()
        for hw, z0, z1, wd in ((0.80, 1.16, 3.42, 0.20), (0.72, 1.24, 3.34, 0.13), (0.64, 1.32, 3.26, 0.20)):
            a.tube([(-10.3 - wd / 2 + 0.01, -hw, z0), (-10.3 - wd / 2 + 0.01, hw, z0), (-10.3 - wd / 2 + 0.01, hw, z1), (-10.3 - wd / 2 + 0.01, -hw, z1)], None, "Rubber", closed=True, fillet=0.14, flat=(wd, 0.05))
        a.span(-10.49, -10.28, -0.55, 0.55, 1.19, 1.245, "Galvanized", bevel=0.006, seg=1)
        a.span(-10.3, -9.7, -0.14, 0.14, 0.72, 0.92, "MetalDark", bevel=0.02, seg=1)
        a.cyl((-10.3, 0, 0.82), (-10.49, 0, 0.82), 0.13, "MetalDark", seg=14, bevel=0.02)
        for sg in (1, -1):
            a.cyl((-10.28, sg * 1.25, 1.72), (-10.312, sg * 1.25, 1.72), 0.095, "PlasticBlack", seg=16, bevel=0.004)
            a.cyl((-10.30, sg * 1.25, 1.72), (-10.322, sg * 1.25, 1.72), 0.068, "RedAlways", seg=16, bevel=0.003)
        # 车头下面的排障器
        a.prism([(9.15, 0.60), (9.8, 0.72), (9.88, 0.36), (9.3, 0.24)], 1.8, SK, plane="xz", bevel=0.03)
        a.prism([(9.0, 0.62), (9.7, 0.76), (9.7, 0.90), (9.0, 0.80)], 1.3, "MetalDark", plane="xz", bevel=0.01)
        # 地板：两侧 + 过道三条并排
        fx = [-10.28, -8, -5, -2, 1, 4, TR_NOSE, 7.2, 8.0, 8.5, 9.0, 9.4]
        for sg in (1, -1):
            a.prism([(x, sg * 1.60 * tr_nose(x)[0]) for x in fx] + [(9.4, sg * 0.42), (-10.28, sg * 0.42)], 0.06, "CraftTrainFloor", plane="xy", offset=TR_FLOOR - 0.03, bevel=0.0)
        a.span(-10.28, 9.4, -0.42, 0.42, TR_FLOOR - 0.06, TR_FLOOR, "CraftTrainAisle", bevel=0.0)
        # 客室座椅 14 排 2+2
        spots = []
        for r in range(14):
            x = 3.75 - 0.9 * r
            for y, arms in ((1.14, (True, True)), (0.60, (False, True)), (-0.60, (True, False)), (-1.14, (True, True))):
                spots.append(seat(a, x, y, TR_FLOOR, w=0.48, cloth="CraftTrainSeat", head="LeatherGrey", hb=1.18, arms=arms))
        # 门厅隔断(玻璃) + 立柱
        g = Skin(a, 20)
        for x in (4.38, -8.48):
            for sg in (1, -1):
                a.span(x - 0.02, x + 0.02, sg * 1.02 - 0.55, sg * 1.02 + 0.55, TR_FLOOR, TR_FLOOR + 0.85, PAN, bevel=0.008, seg=1)
                a.cyl((x, sg * 0.47, TR_FLOOR), (x, sg * 0.47, 3.74), 0.02, "Chrome", seg=8)
                a.span(x - 0.015, x + 0.015, sg * 0.985 - 0.515, sg * 0.985 + 0.515, 3.02, 3.08, "Alu", bevel=0.004, seg=1)
                pane(g, [(x, sg * 0.49, TR_FLOOR + 0.85), (x, sg * 1.56, TR_FLOOR + 0.85), (x, sg * 1.55, 3.02), (x, sg * 0.49, 3.02)], (x + 1, sg, 2), t=0.008)
        g.done()
        # 行李架：纵向细管 + 前缘粗管 + 托架
        for sg in (1, -1):
            for y in (1.20, 1.31, 1.42, 1.52):
                wire(a, [(-8.3, sg * y, 3.12), (4.2, sg * y, 3.12)], 0.011, "Alu", seg=5)
            wire(a, [(-8.3, sg * 1.13, 3.135), (4.2, sg * 1.13, 3.135)], 0.018, "Alu")
            for x0, x1 in TR_WINS + [(2.65 + 1.8, 2.65 + 3.3)]:
                a.prism([(sg * 1.57, 3.04), (sg * 1.57, 3.30), (sg * 1.12, 3.15), (sg * 1.12, 3.10)], 0.03, "Alu", plane="yz", offset=x0 - 0.15, bevel=0.004, seg=1)
            a.span(-10.2, 6.2, sg * 0.86 - 0.07, sg * 0.86 + 0.07, 3.70, 3.77, "LightPanel", bevel=0.004, seg=1)       # 顶灯带
        # 司机室：隔墙、操纵台、三块屏、手柄、两把椅子
        tr_wall(a, TR_NOSE, -1, 0.40, 3.2, PAN)
        a.span(TR_NOSE + 0.012, TR_NOSE + 0.038, -0.40, 0.40, TR_FLOOR, 3.2, DADO, bevel=0.0)                        # 司机室门(关)
        for xx, n in ((TR_NOSE - 0.04, -1), (TR_NOSE + 0.09, 1)):
            wire(a, [(xx, 0.30, 2.25), (xx + n * 0.045, 0.30, 2.25), (xx + n * 0.045, 0.30, 2.45), (xx, 0.30, 2.45)], 0.01, "Chrome", fillet=0.015)
        a.prism([(7.95, -1.30), (8.85, -1.08), (8.85, 1.08), (7.95, 1.30)], 0.80, "PlasticDark", plane="xy", offset=TR_FLOOR + 0.40, bevel=0.03)
        for y, tile in ((-0.55, "Screens/desk0"), (0.0, "Screens/hmi"), (0.55, "Signs/panel")):
            with a.at((8.40, y, TR_FLOOR + 0.93), rot=(0, 28, 0)):
                a.box((0, 0, 0), (0.07, 0.46, 0.30), "PlasticBlack", bevel=0.012, seg=1)
                screen(a, tile, (-0.035, 0, 0), 0.38, 0.22, face="-x")
        for y, col in ((-0.95, "MetalRed"), (0.95, "PlasticBlack")):
            a.box((8.12, y, TR_FLOOR + 0.83), (0.2, 0.14, 0.06), "MetalGrey", bevel=0.01, seg=1)
            wire(a, [(8.12, y, TR_FLOOR + 0.85), (8.07, y, TR_FLOOR + 1.0)], 0.012, "Chrome")
            a.sphere((8.07, y, TR_FLOOR + 1.01), 0.028, col, seg=10)
        driver = seat(a, 7.45, 0, TR_FLOOR, w=0.5, cloth="CraftTrainSeat", head="LeatherGrey", hb=1.22)
        mate = seat(a, 6.95, -0.98, TR_FLOOR, w=0.46, cloth="CraftTrainSeat", head="LeatherGrey", hb=1.1, arms=(False, False))
        mark("seat_driver", driver)
        mark("seat_passenger_1", mate)
        for i, p in enumerate(spots):
            mark("seat_passenger_%d" % (i + 2), p)
        wire(a, [(9.35, 0.25, 2.24), (8.75, 0.1, 2.76)], 0.012, "PlasticBlack")                                        # 雨刷
        # 侧门中缝、门钮
        for x0, x1 in TR_DOORS:
            for sg in (1, -1):
                a.span((x0 + x1) / 2 - 0.01, (x0 + x1) / 2 + 0.01, sg * 1.652 - 0.008, sg * 1.652 + 0.008, 1.45, 2.06, "Rubber", bevel=0.003, seg=1)
                a.cyl((x1 + 0.12, sg * 1.645, 2.0), (x1 + 0.12, sg * 1.662, 2.0), 0.035, "LedGreen", seg=10)
        # 转向架、车下设备
        tr_bogie(a, -7.3)
        tr_bogie(a, 6.0)
        for x0, x1, mat in ((-5.1, -3.6, SK), (-3.4, -1.2, "MetalDark"), (-1.0, 0.2, SK), (0.4, 2.2, "MetalDark"), (2.4, 3.9, SK)):
            a.span(x0, x1, -1.28, 1.28, 0.22, 0.56, mat, bevel=0.03, seg=1)
            for sg in (1, -1):
                wire(a, [(x0 + 0.3, sg * 1.28, 0.42), (x0 + 0.3, sg * 1.31, 0.42), (x0 + 0.6, sg * 1.31, 0.42), (x0 + 0.6, sg * 1.28, 0.42)], 0.008, "Steel", seg=5)
        # 车顶：两台空调、受电弓(落弓)、高压线
        for xc in (2.2, -6.6):
            tr_roof_box(a, xc - 1.4, xc + 1.4, 0.9, 4.10, ROOF)
            for dx in (-0.7, 0.7):
                a.cyl((xc + dx, 0, 4.08), (xc + dx, 0, 4.115), 0.42, "MetalGrey", seg=20, bevel=0.006)
                a.cyl((xc + dx, 0, 4.10), (xc + dx, 0, 4.125), 0.37, "GrilleDark", seg=20, bevel=0.003)
            for sg in (1, -1):
                for q in range(6):
                    a.span(xc - 1.15 + q * 0.42, xc - 0.95 + q * 0.42, sg * 0.90 - 0.012, sg * 0.90 + 0.012, 3.90, 4.04, "MetalDark", bevel=0.004, seg=1)
        for dx in (-3.5, -1.7):
            for sg in (1, -1):
                a.lathe([(0, 0), (0.05, 0)] + [(0.06 if q % 2 else 0.04, 0.02 + 0.02 * q) for q in range(6)] + [(0, 0.14)], "Ceramic", seg=10, center=(dx, sg * 0.45, 3.84), smooth=20, rings=False)
        for sg in (1, -1):
            a.span(-3.65, -1.55, sg * 0.45 - 0.03, sg * 0.45 + 0.03, 3.975, 4.025, "MetalDark", bevel=0.008, seg=1)
            wire(a, [(-3.5, sg * 0.18, 4.14), (-1.95, sg * 0.3, 4.225)], 0.018, "MetalRed")
            wire(a, [(-1.95, sg * 0.62, 4.255), (-1.95, sg * 0.8, 4.20)], 0.012, "MetalDark", seg=5)
        a.span(-3.6, -3.4, -0.5, 0.5, 4.0, 4.04, "MetalDark", bevel=0.008, seg=1)
        a.span(-1.9, -1.7, -0.5, 0.5, 4.0, 4.04, "MetalDark", bevel=0.008, seg=1)
        wire(a, [(-1.8, 0, 4.05), (-3.5, 0, 4.14)], 0.035, "MetalRed")
        a.cyl((-3.5, -0.22, 4.14), (-3.5, 0.22, 4.14), 0.03, "MetalRed", seg=8)
        for dx in (-2.08, -1.82):
            a.span(dx - 0.025, dx + 0.025, -0.62, 0.62, 4.27, 4.30, "CastIron", bevel=0.006, seg=1)
            wire(a, [(dx, -0.3, 4.225), (dx, -0.3, 4.275)], 0.01, "MetalDark", seg=5)
            wire(a, [(dx, 0.3, 4.225), (dx, 0.3, 4.275)], 0.01, "MetalDark", seg=5)
        wire(a, [(-2.08, -0.3, 4.225), (-1.82, -0.3, 4.225), (-1.82, 0.3, 4.225), (-2.08, 0.3, 4.225)], 0.012, "MetalRed", closed=True)
        wire(a, [(-3.6, 0.45, 4.02), (-4.4, 0.3, 3.99), (-5.1, 0.3, 4.0)], 0.022, "Rubber", fillet=0.1)
        a.prism([(5.2, 3.88), (5.7, 3.88), (5.5, 4.06), (5.35, 4.06)], 0.03, DARK, plane="xz", bevel=0.008)             # 天线
        a.hit(-10.5, 7.6, -1.65, 1.65, 0.05, 4.0)
        a.hit(7.6, 9.2, -1.4, 1.4, 0.3, 3.5)
        a.hit(9.2, 10.4, -0.95, 0.95, 0.4, 2.3)
    debug_cut(a, lambda c: (c.z > 3.2 + TR_BASE and abs(c.y) < 1.7) or (c.y < -1.45 and c.z > 1.3 + TR_BASE))


TRM_ZONES = ((-9.15, -5.45), (5.45, 9.15))                           # 中间车：两个转向架(中心 ±7.3)
TRM_WINS = [(-7.95 + 1.8 * k, -6.45 + 1.8 * k) for k in range(9)]    # 9 个侧窗
TRM_DOORS = ((-9.75, -8.85), (8.85, 9.75))                           # 两端各一对侧门


def tr_end(a, sx, ring_out, ring_inn, side, mat):
    """平的贯通道端面(sx=+1 前端 / -1 后端)：端墙(门洞真开) + 外皮和内衬之间的封边 + 三道折棚 + 渡板 + 车钩。端墙面在 x=sx*10.3，折棚外沿 sx*10.49。"""
    tr_wall(a, sx * 10.3, sx, 0.55, 3.25, mat, t=0.06)
    s = Skin(a, 20)
    s.grid([ring_out, [Vector((sx * 10.3, p.y, p.z)) for p in ring_inn]], lambda i, j: None if side(j) < 4 else mat, wrap=True, orient=("normal", (sx, 0, 0)))
    s.done()
    for hw, z0, z1, wd in ((0.80, 1.16, 3.42, 0.20), (0.72, 1.24, 3.34, 0.13), (0.64, 1.32, 3.26, 0.20)):
        x = sx * (10.3 + wd / 2 - 0.01)
        a.tube([(x, -hw, z0), (x, hw, z0), (x, hw, z1), (x, -hw, z1)], None, "Rubber", closed=True, fillet=0.14, flat=(wd, 0.05))
    a.box((sx * 10.385, 0, 1.2175), (0.21, 1.10, 0.055), "Galvanized", bevel=0.006, seg=1)
    a.box((sx * 10.0, 0, 0.82), (0.6, 0.28, 0.20), "MetalDark", bevel=0.02, seg=1)
    a.cyl((sx * 10.3, 0, 0.82), (sx * 10.49, 0, 0.82), 0.13, "MetalDark", seg=14, bevel=0.02)


@prop("SM_Train_Coach_Middle", "vehicle_static", keep_origin=True, nanite=False)
def train_coach_middle(a):
    """城际列车中间车：两端都是平的贯通道端面，没有司机室和车灯。2+2 座椅 18 排。和头车同断面、同配色，端面对端面拼。"""
    a.cut = 0.6
    alias(a, dict(CastIron="MetalDark", Ceramic="CraftTrainWhite", Galvanized="Chrome", Alu="Chrome", GlossBlack="CraftTrainDark", MetalGrey="CraftTrainRoof", PlasticDark="PlasticBlack",
                  LedGreen="CraftTrainYellow", MetalYellow="CraftTrainYellow"))
    W, TEAL, YEL, DARK, ROOF, SK = "CraftTrainWhite", "CraftTrainTeal", "CraftTrainYellow", "CraftTrainDark", "CraftTrainRoof", "CraftTrainSkirt"
    PAN, DADO = "CraftTrainPanel", "CraftTrainDado"
    xs = {-10.3, 10.3}
    for x0, x1 in TRM_WINS:
        xs |= {round(x0, 3), round((x0 + x1) / 2, 3), round(x1, 3)}
    for x0, x1 in TRM_DOORS:
        xs |= {x0, x0 + 0.2, x1 - 0.2, x1}
    edge = {}
    for lo, hi in TRM_ZONES:
        edge[lo], edge[hi] = (False, True), (True, False)
    st = []                                              # (x, 是不是转向架段)
    for x in sorted(xs | set(edge)):
        if x in edge:
            st += [(x, edge[x][0]), (x, edge[x][1])]
        else:
            st.append((x, any(lo < x < hi for lo, hi in TRM_ZONES)))
    n, N = len(st), 2 * len(TR_OUT) - 2
    out = [tr_ring(x, TR_OUT, b) for x, b in st]         # x<=6.3 时 tr_ring 不收车头；两端 |x|>6.3 的站位另算(见下)
    inn = [tr_ring(x, TR_INN, b) for x, b in st]
    for i, (x, b) in enumerate(st):                      # 前半段不要车头收缩：用镜像位置的断面
        if x > 0:
            out[i] = [Vector((x, p.y, p.z)) for p in tr_ring(-x, TR_OUT, b)]
            inn[i] = [Vector((x, p.y, p.z)) for p in tr_ring(-x, TR_INN, b)]
    xm = [(st[i][0] + st[i + 1][0]) / 2 for i in range(n - 1)]

    def side(j):
        return j if j < N // 2 else N - 1 - j

    def inside(x, spans):
        return any(lo < x < hi for lo, hi in spans)
    doorwin = [(lo + 0.2, hi - 0.2) for lo, hi in TRM_DOORS]
    holes = {(i, j) for i in range(n - 1) for j in range(N) if side(j) == 6 and (inside(xm[i], TRM_WINS) or inside(xm[i], doorwin))}

    def paint(i, j):
        x, jj = xm[i], side(j)
        if jj <= 2:
            return SK
        if inside(x, TRM_DOORS) and jj <= 7:
            return TEAL
        return (W, W, YEL, DARK, W)[jj - 3] if jj <= 7 else ROOF

    def lining(i, j):
        jj = side(j)
        return None if jj < 4 else (DADO if jj <= 5 else PAN)
    with a.at((0, 0, TR_BASE)):
        shell(a, out, inn, paint, lining, holes, wrap=True)
        tr_end(a, -1, out[0], inn[0], side, W)
        tr_end(a, 1, out[-1], inn[-1], side, W)
        # 地板：两侧 + 过道三条并排
        for sg in (1, -1):
            a.box((0, sg * 1.01, TR_FLOOR - 0.03), (20.56, 1.18, 0.06), "CraftTrainFloor", bevel=0.0)
        a.span(-10.28, 10.28, -0.42, 0.42, TR_FLOOR - 0.06, TR_FLOOR, "CraftTrainAisle", bevel=0.0)
        # 客室座椅 18 排 2+2
        spots = []
        for r in range(18):
            x = 7.65 - 0.9 * r
            for y, arms in ((1.14, (True, True)), (0.60, (False, True)), (-0.60, (True, False)), (-1.14, (True, True))):
                spots.append(seat(a, x, y, TR_FLOOR, w=0.48, cloth="CraftTrainSeat", head="LeatherGrey", hb=1.18, arms=arms))
        for i, p in enumerate(spots):
            a.socket("seat_passenger_%d" % (i + 1), p)
        # 门厅隔断(玻璃) + 立柱
        g = Skin(a, 20)
        for x in (8.42, -8.48):
            for sg in (1, -1):
                a.span(x - 0.02, x + 0.02, sg * 1.02 - 0.55, sg * 1.02 + 0.55, TR_FLOOR, TR_FLOOR + 0.85, PAN, bevel=0.008, seg=1)
                a.cyl((x, sg * 0.47, TR_FLOOR), (x, sg * 0.47, 3.74), 0.02, "Chrome", seg=8)
                a.span(x - 0.015, x + 0.015, sg * 0.985 - 0.515, sg * 0.985 + 0.515, 3.02, 3.08, "Alu", bevel=0.004, seg=1)
                pane(g, [(x, sg * 0.49, TR_FLOOR + 0.85), (x, sg * 1.56, TR_FLOOR + 0.85), (x, sg * 1.55, 3.02), (x, sg * 0.49, 3.02)], (0, sg, 2), t=0.008)
        g.done()
        # 行李架：纵向细管 + 前缘粗管 + 托架；顶灯带
        for sg in (1, -1):
            for y in (1.20, 1.31, 1.42, 1.52):
                wire(a, [(-8.3, sg * y, 3.12), (8.3, sg * y, 3.12)], 0.011, "Alu", seg=5)
            wire(a, [(-8.3, sg * 1.13, 3.135), (8.3, sg * 1.13, 3.135)], 0.018, "Alu")
            for x0 in [w[0] for w in TRM_WINS] + [8.25]:
                a.prism([(sg * 1.57, 3.04), (sg * 1.57, 3.30), (sg * 1.12, 3.15), (sg * 1.12, 3.10)], 0.03, "Alu", plane="yz", offset=x0 - 0.15, bevel=0.004, seg=1)
            a.span(-10.2, 10.2, sg * 0.86 - 0.07, sg * 0.86 + 0.07, 3.70, 3.77, "LightPanel", bevel=0.004, seg=1)
        # 侧门中缝、门钮
        for x0, x1 in TRM_DOORS:
            for sg in (1, -1):
                a.span((x0 + x1) / 2 - 0.01, (x0 + x1) / 2 + 0.01, sg * 1.652 - 0.008, sg * 1.652 + 0.008, 1.45, 2.06, "Rubber", bevel=0.003, seg=1)
                bx = x1 + 0.12 if x0 < 0 else x0 - 0.12
                a.cyl((bx, sg * 1.645, 2.0), (bx, sg * 1.662, 2.0), 0.035, "LedGreen", seg=10)
        # 转向架、车下设备
        tr_bogie(a, -7.3)
        tr_bogie(a, 7.3)
        for x0, x1, mat in ((-5.2, -3.7, SK), (-3.5, -1.3, "MetalDark"), (-1.1, 0.1, SK), (0.3, 2.1, "MetalDark"), (2.3, 3.8, SK), (4.0, 5.2, "MetalDark")):
            a.span(x0, x1, -1.28, 1.28, 0.22, 0.56, mat, bevel=0.03, seg=1)
            for sg in (1, -1):
                wire(a, [(x0 + 0.3, sg * 1.28, 0.42), (x0 + 0.3, sg * 1.31, 0.42), (x0 + 0.6, sg * 1.31, 0.42), (x0 + 0.6, sg * 1.28, 0.42)], 0.008, "Steel", seg=5)
        # 车顶：两台空调、中间一个设备箱、贯通全车的高压线(无受电弓)
        for xc in (5.2, -5.2):
            tr_roof_box(a, xc - 1.4, xc + 1.4, 0.9, 4.10, ROOF)
            for dx in (-0.7, 0.7):
                a.cyl((xc + dx, 0, 4.08), (xc + dx, 0, 4.115), 0.42, "MetalGrey", seg=20, bevel=0.006)
                a.cyl((xc + dx, 0, 4.10), (xc + dx, 0, 4.125), 0.37, "GrilleDark", seg=20, bevel=0.003)
            for sg in (1, -1):
                for q in range(6):
                    a.span(xc - 1.15 + q * 0.42, xc - 0.95 + q * 0.42, sg * 0.90 - 0.012, sg * 0.90 + 0.012, 3.90, 4.04, "MetalDark", bevel=0.004, seg=1)
        tr_roof_box(a, -1.1, 1.1, 0.7, 4.02, ROOF)
        for q in range(4):
            a.span(-0.8 + q * 0.45, -0.55 + q * 0.45, -0.3, 0.3, 4.02, 4.035, "MetalDark", bevel=0.004, seg=1)
        for x in (-9.6, -7.6, -3.0, 3.0, 7.6, 9.6):
            a.lathe([(0, 0), (0.05, 0)] + [(0.06 if q % 2 else 0.04, 0.02 + 0.02 * q) for q in range(6)] + [(0, 0.14)], "Ceramic", seg=10, center=(x, 1.12, 3.76), smooth=20, rings=False)
        wire(a, [(-10.25, 1.12, 3.93), (10.25, 1.12, 3.93)], 0.022, "Rubber")
        a.hit(-10.49, 10.49, -1.65, 1.65, 0.05, 3.9)
        a.hit(-6.6, 6.6, -0.9, 0.9, 3.9, 4.12)
    debug_cut(a, lambda c: (c.z > 3.2 + TR_BASE and abs(c.y) < 1.7) or (c.y < -1.45 and c.z > 1.3 + TR_BASE))


# ================================================================== 渔船
TW_X0, TW_X1, TW_B = -11.0, 10.45, 3.05
TW_FLOOR = 1.45                   # 驾驶室地板
H, HB, HW, TRIM = "CraftTrawlerHull", "CraftTrawlerBottom", "CraftTrawlerWhite", "CraftTrawlerTrim"


def tw_hp(x, y, z):
    """船头前倾外飘：越高的点越往前。"""
    return Vector((x + 0.17 * max(0.0, z) * clamp((x - 6.5) / 4.0) ** 2, y, z))


def tw_dims(x):
    """(甲板处半宽, 龙骨 z, 甲板 z, 舷墙顶 z)。"""
    if x <= -5:
        b = TW_B - 0.40 * ((-5 - x) / 6) ** 2
    elif x <= 2:
        b = TW_B
    else:
        b = TW_B * max(0.0, 1 - ((x - 2) / (TW_X1 - 2)) ** 2.0) ** 0.8
    zr = 1.95 + 1.25 * (max(0.0, x + 2) / 12.45) ** 2.2 + 0.25 * (max(0.0, -2 - x) / 9) ** 2
    zd = zr - 0.95
    if x < -6:
        zk = -1.5 + 1.15 * ((-6 - x) / 5) ** 1.2
    elif x < 6:
        zk = -1.5
    else:
        zk = -1.5 + (zd + 1.5) * ((x - 6) / (TW_X1 - 6)) ** 2.4
    return b, zk, zd, zr


def tw_y(x, z):
    """高度 z 处的半宽：甲板以下是圆舭/船头 V 形，以上是略外飘的舷墙。"""
    b, zk, zd, zr = tw_dims(x)
    if z >= zd:
        return b + (0.03 + 0.22 * clamp((x - 5) / 5.5) ** 2) * (z - zd) * min(1.0, b / 0.5)
    q = clamp((z - zk) / max(zd - zk, 1e-6))
    k = clamp((x - 3) / 7)
    return b * (1 - (1 - q) ** lerp(2.4, 1.25, k)) ** lerp(0.5, 1.15, k)


def tw_levels(x):
    b, zk, zd, zr = tw_dims(x)
    return [max(min(z, zd), zk) for z in (zd, 0.16 + (zd - 0.16) * 0.5, 0.16, 0.0, zk * 0.16, zk * 0.42, zk * 0.72, zk)]


def tw_dk(x, y, up=0.0):
    """甲板面上的点(带梁拱)。"""
    b, zk, zd, zr = tw_dims(x)
    bi = max(tw_y(x, zd) - 0.06, 0.05)
    return tw_hp(x, y, zd + 0.08 * (1 - min(1.0, (y / bi) ** 2)) + up)


def tw_lamps():
    return [((-3.21, 0, 8.6), (1, 0, 0), 0.06, 0.05, "Head"),                       # 桅灯
            ((-10.18, 0, 4.82), (-1, 0, 0), 0.055, 0.04, "Tail"),                   # 尾灯(门架横梁上)
            ((3.95, 2.02, 4.02), (0.45, 0.89, 0), 0.05, 0.04, "Red"),               # 左红右绿舷灯(驾驶室顶两侧)
            ((3.95, -2.02, 4.02), (0.45, -0.89, 0), 0.05, 0.04, "Green")]


def crate(a, p, yaw=0.0, mat="PlasticBlue", fill=None):
    """渔箱 0.8×0.5×0.3：敞口、带口沿。fill=里面装的东西的材质(碎冰)。"""
    with a.at(p, (0, 0, yaw)):
        a.box((0, 0, 0.015), (0.76, 0.46, 0.03), mat, bevel=0.004, seg=1)
        for sg in (1, -1):
            a.box((0, sg * 0.235, 0.15), (0.78, 0.03, 0.30), mat, bevel=0.006, seg=1)
            a.box((sg * 0.385, 0, 0.15), (0.03, 0.44, 0.30), mat, bevel=0.006, seg=1)
            a.box((0, sg * 0.25, 0.285), (0.82, 0.03, 0.03), mat, bevel=0.006, seg=1)
        if fill:
            a.box((0, 0, 0.22), (0.74, 0.44, 0.06), fill, bevel=0.02, seg=2)


def bitts(a, p, yaw=0.0):
    """双柱系缆桩。"""
    with a.at(p, (0, 0, yaw)):
        a.box((0, 0, 0.02), (0.7, 0.26, 0.05), "MetalDark", bevel=0.01, seg=1)
        for sg in (1, -1):
            a.cyl((sg * 0.2, 0, 0.03), (sg * 0.2, 0, 0.40), 0.07, "MetalDark", seg=12)
            a.cyl((sg * 0.2, 0, 0.38), (sg * 0.2, 0, 0.43), 0.095, "MetalDark", seg=12, bevel=0.01)
        a.cyl((-0.2, 0, 0.26), (0.2, 0, 0.26), 0.035, "MetalDark", seg=8)


def pedestal_chair(a, x, y, z):
    """高脚驾驶椅。返回臀部落点。"""
    a.cyl((x, y, z), (x, y, z + 0.03), 0.2, "MetalDark", seg=16)
    a.cyl((x, y, z + 0.03), (x, y, z + 0.30), 0.05, "Chrome", seg=12)
    torus(a, (x + 0.05, y, z + 0.18), (0, 0, 1), 0.2, 0.012, "Chrome", seg=16, tseg=5)
    return seat(a, x, y, z + 0.27, w=0.5, cloth="LeatherBrown", head="LeatherBlack", hard="MetalDark", hb=1.05, legs=False)


@prop("SKM_Boat_Trawler", "vehicle", keep_origin=True)
def boat_trawler(a):
    """渔船：钢质船体带舷墙，前甲板锚机，中部驾驶室，机舱棚上烟囱和桅杆吊杆，后甲板网具。"""
    a.cut = 0.9
    alias(a, dict(Glass="Brass", LeatherBlack="LeatherBrown", PlasticDark="PlasticBlack", MetalBlack="MetalDark", CastIron="MetalDark", GlossWhite="PlasticWhite", Chrome="Steel", Walnut="OakDark",
                  Plank="CraftTrawlerDeck", PlasticRed="MetalRed", PlasticYellow="MetalYellow", Ceramic="PlasticWhite"))
    xs = sorted({-11.0, -10.4, -9.4, -8.4, -7.4, -6.4, -5.4, -4.4, -3.4, -2.4, -1.4, -0.4, 0.6, 1.6, 2.6, 3.6, 4.6, 5.6, 6.5, 7.3, 8.0, 8.6, 9.1, 9.5, 9.8, 10.05, 10.25, 10.38, 10.45, -9.0, -6.0, -3.0, 0.0, 3.0})
    scup = [(-9.0, -8.4), (-6.0, -5.4), (-3.0, -2.4), (0.0, 0.6), (3.0, 3.6)]
    # 船壳(甲板线以下)：一圈从左舷甲板边到龙骨再到右舷
    def ring(x):
        lv = tw_levels(x)
        return [tw_hp(x, tw_y(x, z), z) for z in lv] + [tw_hp(x, -tw_y(x, z), z) for z in reversed(lv[:-1])]
    rows = [ring(x) for x in xs]
    band = [H, H, HW, HB, HB, HB, HB]
    s = Skin(a, 45)
    s.grid(rows, lambda i, j: (band + band[::-1])[j])
    for k in range(7):                                                      # 尾封板
        s.poly([rows[0][k], rows[0][k + 1], rows[0][13 - k], rows[0][14 - k]], band[k], normal=(-1, 0, 0))
    s.done()
    # 舷墙(有厚度，开排水口)、尾舷墙
    for sg in (1, -1):
        def col(x, inset):
            b, zk, zd, zr = tw_dims(x)
            return [tw_hp(x, sg * (tw_y(x, z) - inset * min(1.0, b / 0.3)), z) for z in (zd, zd + 0.17, zr - 0.13, zr)]
        holes = {(i, 0) for i in range(len(xs) - 1) if any(lo <= xs[i] and xs[i + 1] <= hi for lo, hi in scup)}
        shell(a, [col(x, 0.0) for x in xs], [col(x, 0.07) for x in xs], lambda i, j: HW if j == 2 else H, HW, bare=holes, trim=H, normal=(0.15, sg, 0))
    b0, _, zd0, zr0 = tw_dims(TW_X0)
    tz = (zd0, zd0 + 0.17, zr0 - 0.13, zr0)
    shell(a, [[(TW_X0, f * tw_y(TW_X0, z), z) for z in tz] for f in (-1, -0.5, 0, 0.5, 1)], [[(TW_X0 + 0.07, f * tw_y(TW_X0, z), z) for z in tz] for f in (-1, -0.5, 0, 0.5, 1)],
          lambda i, j: HW if j == 2 else H, HW, normal=(-1, 0, 0))
    # 甲板
    s = Skin(a, 40)
    s.grid([[tw_dk(x, f * max(tw_y(x, tw_dims(x)[2]) - 0.06, 0.0)) for f in (-1, -0.8, -0.5, 0, 0.5, 0.8, 1)] for x in xs], "CraftTrawlerDeck", orient=("normal", (0, 0, 1)))
    s.done()
    # 舷墙压条(木)、甲板边护舷材
    cap_p = [tw_hp(x, tw_y(x, tw_dims(x)[3]) - 0.035 * min(1.0, tw_dims(x)[0] / 0.3), tw_dims(x)[3] + 0.02) for x in xs]
    a.tube(cap_p + [Vector((p.x, -p.y, p.z)) for p in reversed(cap_p[:-1])], None, "OakDark", closed=True, flat=(0.19, 0.06))
    rub = [tw_hp(x, tw_y(x, tw_dims(x)[2]) + 0.02, tw_dims(x)[2]) for x in xs]
    wire(a, rub + [Vector((p.x, -p.y, p.z)) for p in reversed(rub[:-1])], 0.05, "MetalBlack", closed=True)
    for i, x in enumerate(xs[1:-6]):                                        # 舷墙内侧肋板
        if i % 2 == 0:
            b, zk, zd, zr = tw_dims(x)
            for sg in (1, -1):
                y = tw_y(x, zd) - 0.07
                a.prism([(sg * (y + 0.01), zd), (sg * (y + 0.02), zr - 0.02), (sg * (y - 0.06), zr - 0.02), (sg * (y - 0.20), zd)], 0.025, HW, plane="yz", offset=x, bevel=0.004, seg=1)
    # 水下：呆木、龙骨、舵、螺旋桨
    a.prism([(-5.5, -1.47), (-9.1, -1.5), (-9.2, -1.3), (-9.2, -0.80), (-5.5, -1.40)], 0.16, HB, plane="xz", bevel=0.03)
    a.span(-10.5, 6.6, -0.06, 0.06, -1.57, -1.47, HB, bevel=0.02, seg=1)
    a.prism([(-9.85, -0.66), (-10.45, -0.56), (-10.45, -1.44), (-9.85, -1.48)], 0.08, HB, plane="xz", bevel=0.02)
    a.cyl((-10.0, 0, -1.5), (-10.0, 0, -0.5), 0.045, "Steel", seg=8)
    a.cyl((-9.15, 0, -1.14), (-9.62, 0, -1.14), 0.07, "Steel", seg=10)
    a.lathe([(0.09, 0), (0.09, 0.14), (0.04, 0.24), (0, 0.25)], "Brass", seg=12, matrix=frame(Vector((-9.52, 0, -1.14)), Vector((-1, 0, 0))), rings=False)
    blades(a, (-9.6, 0, -1.14), (-1, 0, 0), 4, 0.07, 0.36, 0.34, "Brass", pitch=(64, 32), thick=0.035, st=4)
    # 护舷轮胎(吊在舷边)、锚
    for x in (-7.0, -2.5, 2.0, 5.4):
        for sg in (1, -1):
            b, zk, zd, zr = tw_dims(x)
            y = sg * (tw_y(x, 0.95) + 0.125)
            torus(a, (x, y, 0.95), (0, 1, 0), 0.30, 0.11, "Rubber", seg=16, tseg=6)
            for dx in (-0.16, 0.16):
                wire(a, [(x + dx, y, 1.22), (x + dx * 0.6, sg * (tw_y(x, zr) + 0.03), zr + 0.03), (x + dx * 0.5, sg * (tw_y(x, zr) - 0.1), zr + 0.06)], 0.014, "CraftRope", seg=5)
    for sg in (1, -1):
        b, zk, zd, zr = tw_dims(8.9)
        top = tw_hp(8.9, sg * (tw_y(8.9, zd + 0.45) + 0.05), zd + 0.45)
        a.cyl(top - Vector((0, sg * 0.12, 0.05)), top + Vector((0, sg * 0.03, 0.01)), 0.11, "MetalDark", seg=12, bevel=0.015)            # 锚链筒
        with a.at(top + Vector((0, sg * 0.07, -0.95))):
            a.box((0, 0, 0.42), (0.08, 0.07, 0.80), "CastIron", bevel=0.015, seg=1)
            a.box((0, 0, 0.03), (0.34, 0.11, 0.12), "CastIron", bevel=0.03, seg=1)
            for d in (1, -1):
                a.prism([(d * 0.10, 0.02), (d * 0.36, 0.10), (d * 0.22, 0.46), (d * 0.12, 0.2)], 0.05, "CastIron", plane="xz", bevel=0.01, seg=1)
            torus(a, (0, 0, 0.86), (0, 1, 0), 0.055, 0.016, "CastIron", seg=10, tseg=5)
    # ---- 前甲板：锚机、锚链、系缆桩、栏杆、甲板箱(可坐)
    with a.at(tw_dk(7.4, 0, -0.02)):
        a.box((0, 0, 0.05), (1.1, 1.7, 0.10), "MetalDark", bevel=0.015, seg=1)
        a.cyl((0, -1.0, 0.48), (0, 1.0, 0.48), 0.05, "Steel", seg=10)
        for sg in (1, -1):
            a.prism([(-0.3, 0.1), (0.3, 0.1), (0.1, 0.62), (-0.1, 0.62)], 0.07, "MetalGreen", plane="xz", offset=sg * 0.62, bevel=0.012, seg=1)
            a.cyl((0, sg * 0.24, 0.48), (0, sg * 0.50, 0.48), 0.24, "MetalDark", seg=16, bevel=0.03)                                     # 链轮
            a.lathe([(0, 0), (0.2, 0), (0.2, 0.03), (0.11, 0.08), (0.11, 0.22), (0.2, 0.27), (0.2, 0.30), (0, 0.30)], "Steel", seg=14, matrix=frame(Vector((0, sg * 0.70, 0.48)), Vector((0, sg, 0))), rings=False)
            torus(a, (-0.34, sg * 0.36, 0.55), (1, 0, 0), 0.13, 0.014, "MetalRed", seg=14, tseg=5)                                       # 刹车手轮
            wire(a, [(-0.34, sg * 0.36, 0.55), (-0.1, sg * 0.36, 0.5)], 0.016, "Steel", seg=5)
        a.box((0, 0, 0.36), (0.5, 0.42, 0.5), "MetalGreen", bevel=0.04, seg=1)
        a.cyl((-0.25, 0, 0.42), (-0.62, 0, 0.42), 0.14, "MetalDark", seg=12, bevel=0.02)
    for sg in (1, -1):
        b, zk, zd, zr = tw_dims(8.9)
        wire(a, [tw_dk(7.52, sg * 0.37, 0.66), tw_dk(8.2, sg * 0.6, 0.10), tw_hp(8.9, sg * (tw_y(8.9, zd + 0.45) - 0.05), zd + 0.42)], 0.03, "CastIron", fillet=0.2)
        bitts(a, tw_dk(6.0, sg * (tw_y(6.0, tw_dims(6.0)[2]) - 0.5), -0.01))
        bitts(a, tw_dk(-9.9, sg * 2.1, -0.01))
    bitts(a, tw_dk(9.35, 0, -0.01), 90)
    br = [x for x in xs if x >= 5.6]
    rp = [tw_hp(x, tw_y(x, tw_dims(x)[3]) - 0.05 * min(1.0, tw_dims(x)[0] / 0.3), tw_dims(x)[3] + 0.42) for x in br]
    wire(a, [rp[0] - Vector((0, 0, 0.38))] + rp + [Vector((p.x, -p.y, p.z)) for p in reversed(rp[:-1])] + [Vector((rp[0].x, -rp[0].y, rp[0].z - 0.38))], 0.022, "Galvanized", fillet=0.12)
    for p in rp[1:-1:2]:
        for sg in (1, -1):
            wire(a, [(p.x, sg * p.y, p.z - 0.38), (p.x, sg * p.y, p.z)], 0.016, "Galvanized", seg=5)
    lz = tw_dk(4.65, 0).z
    a.span(4.35, 4.95, -1.0, 1.0, lz - 0.1, lz + 0.42, HW, bevel=0.015)
    a.span(4.32, 4.98, -1.03, 1.03, lz + 0.42, lz + 0.46, "OakDark", bevel=0.01, seg=1)
    for y in (-0.6, 0.6):
        a.box((4.99, y, lz + 0.33), (0.02, 0.12, 0.05), "Brass", bevel=0.005, seg=1)
    # ---- 驾驶室：四面带窗的墙(前墙前倾)、圆角柱、地板、屋顶
    zs = (1.0, 2.50, 3.40, 3.75)

    def xf(z):
        return 4.0 + 0.3 * (z - 1.0) / 2.75
    ys = (-1.63, -1.55, -0.84, -0.76, -0.04, 0.04, 0.76, 0.84, 1.55, 1.63)
    shell(a, [[(xf(z), y, z) for y in ys] for z in zs], [[(xf(z) - 0.06, y, z) for y in ys] for z in zs], HW, "Birch", holes={(1, 1), (1, 3), (1, 5), (1, 7)}, normal=(1, 0, 0))
    for sg in (1, -1):
        def sx(z):
            return (-0.68, -0.45, 0.75, 0.90, 2.10, 2.25, xf(z) - 0.30, xf(z) - 0.10)
        shell(a, [[(x, sg * 1.75, z) for x in sx(z)] for z in zs], [[(x, sg * 1.69, z) for x in sx(z)] for z in zs], HW, "Birch", holes={(1, 3), (1, 5)} | ({(1, 1)} if sg > 0 else set()),
              bare={(0, 1), (1, 1)} if sg < 0 else (), normal=(0, sg, 0))                                                # 右舷第一格是门洞
        a.cyl((-0.74, sg * 1.69, 1.0), (-0.74, sg * 1.69, 3.75), 0.09, HW, seg=12)
        a.cyl((xf(1.0) - 0.05, sg * 1.69, 1.0), (xf(3.75) - 0.05, sg * 1.69, 3.75), 0.09, HW, seg=12)
        torus(a, (1.5, sg * 1.81, 1.95), (0, 1, 0), 0.33, 0.055, lambda i, j: "PlasticWhite" if i % 5 == 0 else "PlasticOrange", seg=20, tseg=6)     # 救生圈
        a.box((1.5, sg * 1.765, 2.25), (0.08, 0.03, 0.12), "Galvanized", bevel=0.005, seg=1)
    ya = (-1.63, -1.40, -0.55, -0.45, 0.45, 0.55, 1.40, 1.63)
    shell(a, [[(-0.80, y, z) for y in ya] for z in zs], [[(-0.74, y, z) for y in ya] for z in zs], HW, "Birch", holes={(1, 1), (1, 3), (1, 5)}, normal=(-1, 0, 0))
    xd, zdr = (-0.44, -0.31, 0.61, 0.74), (TW_FLOOR + 0.02, 2.55, 3.25, 3.39)                                         # 右舷门扇(关)
    shell(a, [[(x, -1.735, z) for x in xd] for z in zdr], [[(x, -1.695, z) for x in xd] for z in zdr], TRIM, TRIM, holes={(1, 1)}, normal=(0, -1, 0))
    wire(a, [(0.62, -1.735, 2.3), (0.62, -1.79, 2.3), (0.62, -1.79, 2.5), (0.62, -1.735, 2.5)], 0.012, "Chrome", fillet=0.02)
    a.span(-0.47, 0.77, -2.05, -1.75, 0.95, TW_FLOOR - 0.03, "Galvanized", bevel=0.01, seg=1)                          # 门外踏步
    a.span(-0.76, 4.02, -1.70, 1.70, TW_FLOOR - 0.08, TW_FLOOR, "Plank", bevel=0.0)
    a.prism([(-1.05, -1.95), (4.55, -1.95), (4.78, -1.3), (4.78, 1.3), (4.55, 1.95), (-1.05, 1.95)], 0.11, HW, plane="xy", offset=3.805, bevel=0.03)
    # 驾驶室里面：驾驶台、舵轮、屏、车钟、罗经、两把高脚椅、后排长椅
    F = TW_FLOOR
    a.prism([(3.05, F), (3.05, F + 0.83), (3.30, F + 0.97), (3.98, F + 0.97), (3.96, F)], 3.0, "Oak", plane="xz", bevel=0.015)
    screen(a, "Screens/hmi", (3.175, 0.85, F + 0.90), 0.40, 0.20, face="-x", tilt=60.7)
    screen(a, "Signs/panel", (3.175, -0.85, F + 0.90), 0.44, 0.20, face="-x", tilt=60.7)
    with a.at((3.62, 0.9, F + 1.09), rot=(0, 20, 0)):
        a.box((0, 0, 0), (0.08, 0.42, 0.30), "PlasticDark", bevel=0.012, seg=1)
        screen(a, "Screens/desk0", (-0.04, 0, 0), 0.34, 0.22, face="-x")
    a.cyl((3.6, 0, F + 0.97), (3.6, 0, F + 1.07), 0.09, "Brass", seg=14)
    cap(a, (3.6, 0, F + 1.07), (0, 0, 1), 0.085, 0.07, "Glass", seg=14)
    wc = Vector((2.92, 0, F + 0.55))
    a.cyl((3.06, 0, F + 0.55), wc, 0.03, "Brass", seg=10)
    torus(a, wc, (1, 0, 0), 0.30, 0.022, "Walnut", seg=24, tseg=6)
    a.cyl(wc + Vector((0.02, 0, 0)), wc - Vector((0.03, 0, 0)), 0.06, "Brass", seg=12)
    for k in range(8):
        d = Vector((0, math.cos(TAU * k / 8), math.sin(TAU * k / 8)))
        wire(a, [wc + d * 0.05, wc + d * 0.40], 0.013, "Walnut", seg=5)
    a.box((3.2, -0.42, F + 0.96), (0.2, 0.16, 0.10), "MetalDark", bevel=0.01, seg=1)
    for y, col in ((-0.46, "PlasticRed"), (-0.38, "PlasticBlack")):
        wire(a, [(3.2, y, F + 1.0), (3.15, y, F + 1.17)], 0.01, "Chrome", seg=5)
        a.sphere((3.15, y, F + 1.18), 0.022, col, seg=8)
    spots = [pedestal_chair(a, 2.35, 0, F), pedestal_chair(a, 2.35, -1.05, F)]
    a.span(-0.70, -0.14, 0.12, 1.55, F - 0.02, F + 0.38, "Oak", bevel=0.012)
    a.cushion((-0.40, 0.84, F + 0.43), (0.52, 1.38, 0.10), "LeatherBrown", puff=0.02, res=0.07)
    a.cushion((-0.66, 0.84, F + 0.72), (0.09, 1.38, 0.42), "LeatherBrown", puff=0.02, res=0.07)
    spots.append((-0.40, 0.84, F + 0.48))
    a.cyl((1.25, -1.6, F + 0.3), (1.25, -1.6, F + 0.72), 0.06, "MetalRed", seg=10, bevel=0.012)                       # 灭火器
    spots += [(4.62, 0.5, lz + 0.46), (4.62, -0.5, lz + 0.46)]
    a.joint("seat_driver", spots[0])
    for k, p in enumerate(spots[1:]):
        a.joint("seat_passenger_%d" % (k + 1), p)
    # 驾驶室顶：栏杆、雷达桅、探照灯、汽笛、天线、救生筏、舷灯座
    rl = [(-0.95, -1.85, 4.36), (4.45, -1.85, 4.36), (4.68, -1.2, 4.36), (4.68, 1.2, 4.36), (4.45, 1.85, 4.36), (-0.95, 1.85, 4.36)]
    wire(a, rl, 0.02, "Galvanized", fillet=0.1, closed=True)
    for x, y in [(-0.95, 1.85), (0.85, 1.85), (2.65, 1.85), (4.45, 1.85), (4.68, 0)] + [(-0.95, 0.6)]:
        for sg in ((1, -1) if y else (1,)):
            wire(a, [(x, sg * y, 3.86), (x, sg * y, 4.36)], 0.016, "Galvanized", seg=5)
    wire(a, [(-0.95, -0.6, 3.86), (-0.95, -0.6, 4.36)], 0.016, "Galvanized", seg=5)
    a.cyl((1.6, 0, 3.86), (1.6, 0, 5.0), 0.07, HW, seg=10)
    a.box((1.6, 0, 5.02), (0.5, 0.5, 0.05), HW, bevel=0.01, seg=1)
    a.cyl((1.6, 0, 5.04), (1.6, 0, 5.2), 0.12, "GlossWhite", seg=12)
    a.box((1.6, 0, 5.25), (0.14, 1.4, 0.09), "GlossWhite", bevel=0.03, seg=2, rot=(0, 0, 25))
    for sg in (1, -1):
        wire(a, [(0.2, sg * 1.6, 3.86), (0.2, sg * 1.6, 6.6)], 0.009, "PlasticWhite", seg=5)
        a.span(3.62, 4.12, sg * 1.955 - 0.02, sg * 1.955 + 0.02, 3.86, 4.16, "MetalBlack", bevel=0.006, seg=1)        # 舷灯遮板
        a.box((3.93, sg * 1.995, 4.02), (0.10, 0.05, 0.14), "MetalBlack", bevel=0.008, seg=1)                          # 舷灯座
    with a.at((4.1, 0.95, 3.86)):
        a.cyl((0, 0, 0), (0, 0, 0.28), 0.03, "Galvanized", seg=8)
        a.cyl((-0.12, 0, 0.36), (0.12, 0, 0.36), 0.12, "Chrome", seg=14, bevel=0.02)
        a.cyl((0.115, 0, 0.36), (0.135, 0, 0.36), 0.10, "LightCool", seg=14, bevel=0.004)
    for y in (-0.75, -0.95):
        a.lathe([(0.02, 0), (0.025, 0.25), (0.07, 0.40)], "MetalRed", seg=10, matrix=frame(Vector((3.9, y, 4.02)), Vector((1, 0, 0))), rings=False)
        a.cyl((3.95, y, 3.86), (3.95, y, 4.02), 0.015, "Galvanized", seg=6)
    a.cyl((-0.65, 1.0, 4.22), (0.45, 1.0, 4.22), 0.30, "GlossWhite", seg=16, bevel=0.05)
    for x in (-0.4, 0.2):
        a.cyl((x - 0.03, 1.0, 4.22), (x + 0.03, 1.0, 4.22), 0.308, "MetalBlack", seg=16, bevel=0.004)
        a.span(x - 0.05, x + 0.05, 0.72, 1.28, 3.86, 4.0, "Galvanized", bevel=0.01, seg=1)
    # ---- 机舱棚、烟囱、通风筒
    a.span(-3.7, -0.98, -1.2, 1.2, 0.95, 2.75, HW, bevel=0.04)
    a.span(-2.6, -1.8, 1.2, 1.225, 1.15, 2.6, TRIM, bevel=0.008, seg=1)                                               # 机舱门
    wire(a, [(-1.95, 1.225, 1.85), (-1.95, 1.27, 1.85), (-1.95, 1.27, 2.0), (-1.95, 1.225, 2.0)], 0.01, "Chrome", fillet=0.015)
    for q in range(5):
        a.span(-2.9 + q * 0.0, -1.5, -1.228, -1.2, 1.7 + q * 0.14, 1.76 + q * 0.14, "MetalDark", bevel=0.004, seg=1)   # 百叶
    el = [(0.62 * math.cos(TAU * k / 16), 0.45 * math.sin(TAU * k / 16)) for k in range(16)]
    lv = [(2.70, 1.0), (4.30, 0.95), (4.85, 0.93), (5.25, 0.92), (5.32, 0.86)]
    loft(a, [[(-1.95 - 0.10 * (z - 2.7) + ex * sc, ey * sc, z) for ex, ey in el] for z, sc in lv], lambda i, j: (HW, TRIM, "MetalBlack", "MetalBlack")[i], caps=(False, True), smooth=50)
    for y in (-0.15, 0.15):
        a.cyl((-2.25, y, 5.25), (-2.32, y, 5.62), 0.09, "MetalBlack", seg=10)
    for x, y in ((-3.3, 0.85), (-3.3, -0.85)):                                                                         # 烟斗形通风筒
        wire(a, [(x, y, 2.75), (x, y, 3.3), (x + 0.3, y, 3.45)], 0.13, HW, seg=10, fillet=0.15)
        a.lathe([(0.13, 0), (0.22, 0.12), (0.2, 0.125), (0.11, 0.02)], HW, seg=12, matrix=frame(Vector((x + 0.3, y, 3.45)), Vector((0.9, 0, 0.44))), rings=False)
    for x, y in ((-1.4, 0.8), (-1.4, -0.8)):                                                                           # 蘑菇通风帽
        a.cyl((x, y, 2.75), (x, y, 3.0), 0.07, HW, seg=10)
        cap(a, (x, y, 3.0), (0, 0, 1), 0.16, 0.08, HW, seg=12)
    wire(a, [(-3.65, -1.15, 2.75), (-3.65, -1.15, 3.2), (-3.65, 1.15, 3.2), (-3.65, 1.15, 2.75)], 0.018, "Galvanized", fillet=0.08)
    # ---- 桅杆、吊杆、索具
    M = Vector((-3.35, 0, 2.75))
    a.cyl(M, M + Vector((0, 0, 6.45)), 0.11, TRIM, r2=0.06, seg=12)
    a.cyl(M + Vector((0, 0, 6.45)), M + Vector((0, 0, 6.6)), 0.03, "Chrome", seg=8)
    a.cyl((-3.35, -1.2, 7.6), (-3.35, 1.2, 7.6), 0.035, TRIM, seg=8)
    a.box((-3.27, 0, 8.6), (0.12, 0.16, 0.2), "MetalBlack", bevel=0.01, seg=1)                                         # 桅灯座
    boom_end = Vector((-8.9, 0, 6.2))
    a.cyl((-3.5, 0, 3.6), boom_end, 0.075, TRIM, r2=0.05, seg=10)
    a.box((-3.47, 0, 3.6), (0.2, 0.16, 0.2), "MetalDark", bevel=0.02, seg=1)
    wire(a, [M + Vector((0, 0, 6.2)), boom_end], 0.012, "Steel", seg=4)                                                # 千斤索
    wire(a, [boom_end, boom_end + Vector((0, 0, -1.3))], 0.01, "Steel", seg=4)
    a.box(boom_end + Vector((0, 0, -1.4)), (0.12, 0.07, 0.2), "MetalYellow", bevel=0.02, seg=1)
    wire(a, [boom_end + Vector((0, 0, -1.5)), boom_end + Vector((0, 0, -1.62)), boom_end + Vector((0.07, 0, -1.7)), boom_end + Vector((0.12, 0, -1.6))], 0.014, "Steel", seg=5, fillet=0.03)
    wire(a, [M + Vector((0, 0, 6.3)), (4.4, 0, 3.88)], 0.01, "Steel", seg=4)                                           # 前支索
    for sg in (1, -1):
        for x in (-4.6, -2.2):
            wire(a, [M + Vector((0, 0, 6.0)), (x, sg * (tw_y(x, tw_dims(x)[3]) - 0.04), tw_dims(x)[3] + 0.05)], 0.01, "Steel", seg=4)
        wire(a, [(-3.35, sg * 1.2, 7.6), M + Vector((0, 0, 6.3))], 0.008, "Steel", seg=4)
    # ---- 后甲板：绞网机、舱口、渔箱、网堆和浮球、浮标、门架、网板
    dz = tw_dk(-5.2, 0).z
    for sg in (1, -1):
        a.prism([(-5.75, dz - 0.03), (-4.65, dz - 0.03), (-5.08, dz + 0.95), (-5.32, dz + 0.95)], 0.08, TRIM, plane="xz", offset=sg * 1.3, bevel=0.012, seg=1)
        a.cyl((-5.2, sg * 1.12, dz + 0.85), (-5.2, sg * 1.18, dz + 0.85), 0.62, "MetalDark", seg=20, bevel=0.01)
    a.cyl((-5.2, -1.4, dz + 0.85), (-5.2, 1.4, dz + 0.85), 0.06, "Steel", seg=10)
    a.lathe([(0.3, 0)] + [(0.48 + 0.03 * math.sin(k * 2.1), 0.06 + 0.2 * k) for k in range(11)] + [(0.3, 2.24)], "CraftNet", seg=16, matrix=frame(Vector((-5.2, -1.12, dz + 0.85)), Vector((0, 1, 0))), smooth=60, rings=False)
    hz = tw_dk(-7.0, 0.8).z
    a.span(-7.7, -6.3, -0.8, 0.8, hz - 0.1, hz + 0.40, H, bevel=0.02)
    a.span(-7.76, -6.24, -0.86, 0.86, hz + 0.40, hz + 0.47, "OakDark", bevel=0.012)
    for x in (-7.4, -6.6):
        a.span(x - 0.04, x + 0.04, -0.9, 0.9, hz + 0.47, hz + 0.50, "Galvanized", bevel=0.006, seg=1)
    for k, col in enumerate(("PlasticBlue", "PlasticBlue", "PlasticOrange", "PlasticBlue")):
        crate(a, tw_dk(-7.0, 2.05, k * 0.27), 0, col, fill="Ceramic" if k == 3 else None)
    for k, col in enumerate(("PlasticOrange", "PlasticBlue")):
        crate(a, tw_dk(-6.1, 2.05, k * 0.27), 3, col, fill="Ceramic" if k == 1 else None)
    crate(a, tw_dk(-8.4, 1.6), 24, "PlasticBlue")
    pc, R0 = tw_dk(-8.7, -1.25), 1.15                                                                                   # 网堆
    def heap_pt(k, j):
        q, rr = TAU * j / 22, R0 * (k / 8) ** 0.8
        rr *= 1 + 0.22 * noise.noise(Vector((2.2 * math.cos(q), 2.2 * math.sin(q), 3.0)))                              # 轮廓不规则
        v = Vector((rr * 1.15 * math.cos(q), rr * math.sin(q), 0.0))
        lump = 0.5 + 0.5 * noise.noise(v * 2.6 + Vector((5, 1, 0))) + 0.25 * noise.noise(v * 6.0)
        return pc + v + Vector((0, 0, -0.05 + 0.5 * (1 - (k / 8) ** 2.2) * (0.45 + 0.9 * max(0.0, lump))))
    heap = [[heap_pt(k, j) for j in range(22)] for k in range(9)]
    s = Skin(a, 50)
    s.grid(heap, "CraftNet", wrap=True, orient=("normal", (0, 0, 1)))
    s.done()
    for k in range(14):                                                                                                 # 浮子串
        t = k / 13
        p = pc + Vector((1.25 * math.cos(1.0 + 3.6 * t) * (0.62 + 0.4 * t), 1.05 * math.sin(1.0 + 3.6 * t) * (0.62 + 0.4 * t), 0.30 * (1 - (0.62 + 0.38 * t) ** 2) + 0.09))
        a.sphere(p, 0.075, "PlasticOrange", seg=8, scale=(1.3, 1, 1))
    for k, col in enumerate(("PlasticOrange", "PlasticRed", "PlasticYellow")):
        p = tw_dk(-6.3 - 0.62 * k, -2.42, 0.26)
        a.sphere(p, 0.26, col, seg=14)
        a.cyl(p + Vector((0, 0, 0.24)), p + Vector((0, 0, 0.34)), 0.05, col, seg=8)
        torus(a, p + Vector((0, 0, 0.40)), (1, 0, 0), 0.045, 0.012, "CraftRope", seg=10, tseg=5)
    gz = tw_dk(-10.2, 2.3).z
    wire(a, [(-10.35, 2.4, gz - 0.05), (-10.05, 2.2, 5.0), (-10.05, -2.2, 5.0), (-10.35, -2.4, gz - 0.05)], 0.09, TRIM, seg=10, fillet=0.35)
    for sg in (1, -1):
        wire(a, [(-10.2, sg * 2.3, 3.4), (-8.9, sg * 2.5, gz)], 0.05, TRIM, seg=8)
        a.box((-10.05, sg * 1.1, 4.78), (0.12, 0.08, 0.24), "MetalYellow", bevel=0.02, seg=1)                          # 吊滑车
        a.cyl((-10.05, sg * 1.1 - 0.05, 4.70), (-10.05, sg * 1.1 + 0.05, 4.70), 0.08, "Steel", seg=10)
        a.box((-9.35, sg * 2.52, gz + 0.52), (1.3, 0.07, 0.95), "Rust", bevel=0.015, seg=1, rot=(sg * -9, 0, 0))       # 网板
        for dx in (-0.35, 0.35):
            a.box((-9.35 + dx, sg * 2.47, gz + 0.52), (0.06, 0.05, 0.9), "MetalDark", bevel=0.008, seg=1, rot=(sg * -9, 0, 0))
    a.box((-10.12, 0, 4.82), (0.12, 0.2, 0.2), "MetalBlack", bevel=0.01, seg=1)                                         # 尾灯座
    a.box((-9.95, 0.6, 4.86), (0.12, 0.3, 0.2), "MetalBlack", bevel=0.02, seg=1)                                        # 甲板工作灯
    a.box((-9.885, 0.6, 4.86), (0.014, 0.24, 0.14), "LightCool", bevel=0.003, seg=1)
    lamp_base(a, tw_lamps())
    debug_cut(a, lambda c: (c.z > 3.3 and -1.2 < c.x < 5 and abs(c.y) < 2.1) or (c.y < -1.6 and 1.5 < c.z < 3.9 and -1 < c.x < 4.4))


@prop("SM_Boat_Trawler_Lamps", "vehicle_static", keep_origin=True, nanite=False)
def boat_trawler_lamps(a):
    """渔船灯罩：桅灯、尾灯、左红右绿舷灯。"""
    lamp_lens(a, tw_lamps())


# ================================================================== 双发螺旋桨支线客机
PL_SCALE = 0.7                     # 整机比例：下面的尺寸都是按 24 米机身设计的原始数，建模时几何、骨骼、灯罩统一乘这个数(机库层高 6 米放不下原尺寸)
PL_FLOOR = 1.60
PL_DASH_DZ = -0.12                 # 驾驶舱仪表盘/遮光罩/驾驶盘整体下移原寸 12cm(缩放后约 8.4cm)，减少对第一视角的遮挡
PL_E = [-78, -66, -54, -42, -32, -24, -8, 10, 28, 40, 52, 64, 75, 85]           # 左半边断面点的仰角(度)；格子 8 = 舷窗带(10~28)
PL_ANG = [math.radians(v) for v in [-90] + PL_E + [180 - e for e in reversed(PL_E)]]
PL_ROWS = [6.75 - 0.84 * k for k in range(12)]                                   # 12 排座椅
PL_WINS = [(x - 0.03, x + 0.33) for x in PL_ROWS]                                # 每排一个舷窗
PL_NAC, PL_HUB = 3.9, Vector((4.10, 0, 3.05))                                     # 短舱的 y、桨毂位置
PL_MAIN, PL_NOSE = Vector((-0.6, 3.9, 0.45)), Vector((9.2, 0, 0.30))              # 主轮、前轮轮心


def pl_fus(x):
    """机身断面：(半宽, 底, 顶)。x>7.5 机头收拢下垂，x<-4 尾锥上翘。"""
    if x >= 7.5:
        s = math.sin(clamp((12.0 - x) / 4.5) * math.pi / 2)
        return 1.40 * s ** 0.62, 1.75 - 1.0 * s ** 0.60, 1.75 + 1.8 * s ** 0.72
    if x <= -4.0:
        t = clamp((-4.0 - x) / 7.8)
        return 1.40 * (1 - 0.86 * t ** 1.5), 0.75 + 2.25 * t ** 1.6, 3.55 - 0.10 * t * t
    return 1.40, 0.75, 3.55


def pl_ring(x, inset=0.0):
    ry, zb, zt = pl_fus(x)
    zc, rz = (zb + zt) / 2, max((zt - zb) / 2 - inset, 0.0)
    ry = max(ry - inset, 0.0)
    return [Vector((x, ry * math.cos(q), zc + rz * math.sin(q))) for q in PL_ANG]


def pl_pt(x, e, s=1, off=0.0):
    """机身表面仰角 e(度) 处的点，s=左(+1)右(-1)，off=往外偏多少。"""
    ry, zb, zt = pl_fus(x)
    q = math.radians(e)
    return Vector((x, s * (ry + off) * math.cos(q), (zb + zt) / 2 + ((zt - zb) / 2 + off) * math.sin(q)))


def pl_hw(x, z, inset=0.085):
    """机舱里高度 z 处的半宽。"""
    ry, zb, zt = pl_fus(x)
    q = (z - (zb + zt) / 2) / ((zt - zb) / 2 - inset)
    return (ry - inset) * math.sqrt(max(0.0, 1 - q * q))


AF = [1.0, 0.85, 0.65, 0.45, 0.28, 0.15, 0.06, 0.015, 0.0]                        # 翼型弦向站位(后缘 -> 前缘)


def airfoil(le, chord, th, span_axis, camber=0.15):
    """翼型一圈：le=前缘点，弦沿 -X，厚度沿 span_axis 的垂直方向(机翼=Z，垂尾=Y)。上表面后缘->前缘，再下表面前缘->后缘。"""
    up = Vector((0, 0, 1)) if span_axis == "y" else Vector((0, 1, 0))

    def yt(f):
        return 5 * th * chord * (0.2969 * math.sqrt(f) - 0.126 * f - 0.3516 * f * f + 0.2843 * f ** 3 - 0.1015 * f ** 4)
    return [Vector(le) + Vector((-f * chord, 0, 0)) + up * yt(f) * (1 + camber) for f in AF] + [Vector(le) + Vector((-f * chord, 0, 0)) - up * yt(f) * (1 - camber) for f in reversed(AF[:-1])]


def pl_wing(y):
    """机翼在展向 y 处：(前缘点, 弦长, 相对厚度)。"""
    t = clamp(abs(y) / 13.0)
    chord, xle, th = lerp(2.9, 1.45, t), 1.70 - 0.65 * t, lerp(0.16, 0.12, t)
    if abs(y) > 12.9:                                                              # 翼尖收圆
        xle, chord = xle - 0.22 * chord, chord * 0.55
    return Vector((xle, y, 3.72 + max(0.0, abs(y) - 1.4) * math.tan(math.radians(2.0)))), chord, th


def pl_lamps():
    out = []
    for s, slot in ((1, "Red"), (-1, "Green")):                                    # 翼尖左红右绿
        le, chord, th = pl_wing(s * 13.0)
        out.append((le + Vector((-0.30, s * 0.02, 0.0)), (0.35, s * 0.94, 0), 0.04, 0.035, slot))
    out.append(((-11.83, 0, 3.225), (-1, 0, 0), 0.05, 0.03, "Tail"))               # 尾锥白灯
    out.append(((PL_NOSE.x + 0.1, 0, 0.74), (1, 0, 0), 0.055, 0.02, "Head"))       # 前起落架着陆灯
    return out


def pl_gear(a, c, R, w, gap, top, bone):
    """一条起落架：支柱(绑 root) + 双轮(绑 bone)。c=两轮中间的轮心，top=支柱顶。"""
    a.cyl((c.x, c.y, top), (c.x, c.y, c.z + (top - c.z) * 0.42), R * 0.19, "MetalWhite", seg=12)
    a.cyl((c.x, c.y, c.z + (top - c.z) * 0.44), (c.x, c.y, c.z - 0.02), R * 0.12, "Chrome", seg=10)
    a.cyl((c.x, c.y - gap - w * 0.3, c.z), (c.x, c.y + gap + w * 0.3, c.z), R * 0.11, "Steel", seg=10)
    wire(a, [(c.x - R * 0.2, c.y, c.z + (top - c.z) * 0.40), (c.x - R * 0.62, c.y, c.z + (top - c.z) * 0.22), (c.x - R * 0.14, c.y, c.z + 0.04)], R * 0.05, "Steel", seg=5)    # 防扭臂
    with a.bone(bone):
        for sg in (1, -1):
            wheel(a, (c.x, c.y + sg * gap, c.z), R, w)


@prop("SKM_Plane_Prop", "vehicle", keep_origin=True)
def plane_prop(a):
    """双发螺旋桨支线客机：上单翼、T 形尾翼、起落架放下。客舱 12 排 2+2，驾驶舱两座。"""
    a.xf.append(a.xf[-1] @ Matrix.Diagonal((PL_SCALE, PL_SCALE, PL_SCALE, 1)))
    a.cut = 0.9
    alias(a, dict(Black="PlasticBlack", PlasticDark="PlasticBlack", LeatherBlack="LeatherCream", MetalDark="CraftPropBlade", Steel="Chrome", MetalWhite="CraftPlaneGrey", PlasticRed="GlossRed", Alu="Chrome"))
    W, NAVY, AMB, GREY, RAD = "CraftPlaneWhite", "CraftPlaneNavy", "CraftPlaneAmber", "CraftPlaneGrey", "CraftPlaneRadome"
    WALL, DADO, F = "CraftCabinWall", "CraftCabinDado", PL_FLOOR
    xs = {12.0, 11.93, 11.75, 11.5, 11.15, 10.7, 10.25, 9.75, 9.3, 8.7, 8.35, 8.13, 7.77, 7.55, -3.2, -4.0, -4.4, -5.0, -6.0, -7.0, -8.0, -9.0, -10.0, -11.0, -11.8}
    for x0, x1 in PL_WINS:
        xs |= {round(x0, 3), round(x1, 3)}
    xs = sorted(xs)
    n, N = len(xs), len(PL_ANG)
    xm = [(xs[i] + xs[i + 1]) / 2 for i in range(n - 1)]

    def side(j):
        return j if j <= 14 else N - 1 - j

    def inside(x, spans):
        return any(lo < x < hi for lo, hi in spans)
    holes = set()
    for i in range(n - 1):
        for j in range(N):
            jj = side(j)
            if jj == 8 and (inside(xm[i], PL_WINS) or 7.77 < xm[i] < 8.13):
                holes.add((i, j))
            if (10.25 < xm[i] < 11.15 and 9 <= jj <= 13) or (9.3 < xm[i] < 10.25 and 8 <= jj <= 10):      # 风挡、侧窗
                holes.add((i, j))

    def paint(i, j):
        x, jj = xm[i], side(j)
        if x > 11.5:
            return RAD
        if 9.3 < x < 11.5 and jj >= 8:
            return RAD                                                             # 驾驶舱窗周围的黑框
        return NAVY if jj <= 4 else (AMB if jj == 5 else W)

    def lining(i, j):
        jj = side(j)
        return None if jj < 5 else (DADO if jj <= 7 else WALL)
    out = [pl_ring(x) for x in xs]
    k0, k1 = xs.index(-3.2), xs.index(11.15)
    s = Skin(a)
    s.grid(out[:k0 + 1], paint, wrap=True)
    s.poly(out[0], "MetalDark", normal=(-1, 0, 0))
    s.grid(out[k1:], lambda i, j: paint(i + k1, j), wrap=True)
    s.done()
    inn = [pl_ring(x, 0.10) for x in xs[k0:k1 + 1]]
    shell(a, out[k0:k1 + 1], inn, lambda i, j: paint(i + k0, j), lining, {(i - k0, j) for i, j in holes}, wrap=True)
    s = Skin(a)
    s.poly(inn[-1], RAD, normal=(-1, 0, 0))                                         # 仪表板前面的封板
    s.done()
    for sg in (1, -1):                                                             # 风挡立柱、雨刷、空速管
        wire(a, [pl_pt(10.25, e, sg, 0.0) for e in (10, 28, 40, 52, 64, 75, 85)], 0.028, RAD, seg=5)
        wire(a, [pl_pt(11.1, 34, sg, 0.012), pl_pt(10.72, 58, sg, 0.02)], 0.01, "PlasticBlack", seg=4)
        p = pl_pt(10.9, -12, sg, 0.0)
        wire(a, [p, p + Vector((0.02, sg * 0.09, 0)), p + Vector((0.26, sg * 0.09, 0))], 0.012, "Chrome", seg=5, fillet=0.02)

    def outline(x0, x1, e0, e1, sg):                                               # 舱门缝(沿机身表面走一圈的细条)
        es = [e0 + (e1 - e0) * k / 6 for k in range(7)]
        wire(a, [pl_pt(x0, e, sg, 0.003) for e in es] + [pl_pt(x1, e, sg, 0.003) for e in reversed(es)], 0.011, "PlasticDark", seg=4, closed=True)
    outline(7.55, 8.35, -24, 52, 1)
    outline(-4.4, -3.3, -30, 28, 1)
    outline(7.62, 8.28, -24, 34, -1)
    for x, e, sg in ((8.22, -2, 1), (-3.45, -4, 1), (8.16, -2, -1)):
        a.box(pl_pt(x, e, sg, 0.004), (0.14, 0.03, 0.05), "Chrome", bevel=0.008, seg=1)
    # ---- 机翼(一整片，从左翼尖到右翼尖)、翼身整流罩、襟翼缝、放电刷
    wy = [-13.0, -12.75, -12.0, -9.5, -7.0, -5.0, -3.9, -2.8, -1.4, 0.0, 1.4, 2.8, 3.9, 5.0, 7.0, 9.5, 12.0, 12.75, 13.0]
    wr = [airfoil(*pl_wing(y), "y") for y in wy]

    def wmat(i, j):
        ym = abs(wy[i] + wy[i + 1]) / 2
        return "Rubber" if j in (6, 7, 8, 9) and ym > 1.5 and not 3.3 < ym < 4.5 else W          # 前缘除冰带
    loft(a, wr, wmat, smooth=50)

    def wpt(y, f, lift=0.004):
        le, chord, th = pl_wing(y)
        return le + Vector((-f * chord, 0, lift + 5 * th * chord * 1.15 * (0.2969 * math.sqrt(f) - 0.126 * f - 0.3516 * f * f + 0.2843 * f ** 3 - 0.1015 * f ** 4)))
    for sg in (1, -1):
        wire(a, [wpt(sg * y, 0.72) for y in (1.5, 3.3)], 0.008, "PlasticDark", seg=4)
        wire(a, [wpt(sg * y, 0.72) for y in (4.5, 7.0, 12.6)], 0.008, "PlasticDark", seg=4)
        wire(a, [wpt(sg * 7.0, 0.72), wpt(sg * 7.0, 0.99)], 0.008, "PlasticDark", seg=4)
        for y in (2.6, 6.0, 9.2):                                                  # 襟翼滑轨整流罩
            le, chord, th = pl_wing(sg * y)
            a.sphere(le + Vector((-0.80 * chord, 0, -0.10)), 1.0, W, seg=10, scale=(0.62, 0.075, 0.11))
        for y in (10.6, 11.6, 12.5):
            p = wpt(sg * y, 0.995, 0.0)
            wire(a, [p, p + Vector((-0.2, 0, -0.01))], 0.005, "PlasticBlack", seg=4)
    fr = []
    for k in range(11):
        xi = -1 + 2 * k / 10
        x, w, h = 0.25 + 2.75 * xi, 1.2 * max(0.0, 1 - xi * xi) ** 0.3, 0.60 * max(0.0, 1 - xi * xi) ** 0.7
        fr.append([Vector((x, w * u, 2.15 + math.sqrt(1.96 - (w * u) ** 2) - 0.04 + h * (1 - u * u) ** 0.6)) for u in (-1, -0.85, -0.6, -0.3, 0, 0.3, 0.6, 0.85, 1)])
    s = Skin(a, 60)
    s.grid(fr, W, orient=("normal", (0, 0, 1)))
    s.done()
    # ---- 短舱、螺旋桨、主起落架
    a.joint("Phys_Wheel_Nose", PL_NOSE)
    for sg, tag in ((1, "L"), (-1, "R")):
        y = sg * PL_NAC
        a.joint("Phys_Wheel_" + tag, (PL_MAIN.x, y, PL_MAIN.z))
        a.joint("Propeller_" + tag, (PL_HUB.x, y, PL_HUB.z))
        st = [(3.92, 0.30, 0.30, 0.30, 3.05), (3.75, 0.40, 0.42, 0.42, 3.05), (3.3, 0.50, 0.54, 0.56, 3.05), (2.0, 0.52, 0.68, 0.62, 3.06), (0.6, 0.52, 0.70, 0.66, 3.08),
              (-0.8, 0.48, 0.66, 0.62, 3.12), (-1.8, 0.36, 0.42, 0.42, 3.22), (-2.6, 0.2, 0.2, 0.22, 3.32), (-3.1, 0.05, 0.05, 0.05, 3.38)]
        rings = [[Vector((x, y + ry * math.cos(TAU * k / 16), zc + (ru if math.sin(TAU * k / 16) > 0 else rd) * math.sin(TAU * k / 16))) for k in range(16)] for x, ry, ru, rd, zc in st]
        loft(a, rings, lambda i, j: "MetalDark" if i == 0 and False else (GREY if 9 <= j <= 14 else W), smooth=50)
        a.span(3.3, 3.85, y - 0.2, y + 0.2, 2.34, 2.62, GREY, bevel=0.06)          # 进气口
        a.span(3.84, 3.862, y - 0.15, y + 0.15, 2.40, 2.56, "Black", bevel=0.01, seg=1)
        a.cyl((1.0, y + sg * 0.40, 2.92), (0.4, y + sg * 0.62, 2.88), 0.11, "MetalDark", seg=10, bevel=0.01)          # 排气管
        for d in (1, -1):                                                          # 起落架舱门
            a.box((PL_MAIN.x, y + d * 0.52, 2.2), (1.3, 0.025, 0.56), GREY, bevel=0.008, seg=1, rot=(d * 8, 0, 0))
        pl_gear(a, Vector((PL_MAIN.x, y, PL_MAIN.z)), 0.45, 0.24, 0.25, 2.6, "Phys_Wheel_" + tag)
        wire(a, [(PL_MAIN.x + 0.05, y, 1.5), (PL_MAIN.x + 1.1, y, 2.56)], 0.04, "MetalWhite")                         # 斜撑杆
        with a.bone("Propeller_" + tag):
            hub = Vector((PL_HUB.x, y, PL_HUB.z))
            a.lathe([(0, 0), (0.30, 0), (0.30, 0.04), (0.285, 0.14), (0.22, 0.34), (0.10, 0.52), (0, 0.58)], "Chrome", seg=16, matrix=frame(hub - Vector((0.16, 0, 0)), Vector((1, 0, 0))), rings=False)
            blades(a, hub, (1, 0, 0), 6, 0.2, 1.95, 0.36, "CraftPropBlade", pitch=(70, 26), thick=0.07, sweep=0.14, tip="MetalYellow", phase=0.3 * sg)
    # ---- 前起落架
    pl_gear(a, PL_NOSE, 0.30, 0.13, 0.115, 1.0, "Phys_Wheel_Nose")
    wire(a, [(PL_NOSE.x + 0.03, 0, 0.78), (PL_NOSE.x + 0.6, 0, 0.98)], 0.03, "MetalWhite")
    a.box((PL_NOSE.x + 0.06, 0, 0.74), (0.08, 0.16, 0.16), "MetalWhite", bevel=0.02, seg=1)                             # 着陆灯座
    for d in (1, -1):
        a.box((PL_NOSE.x + 0.1, d * 0.24, 0.72), (0.8, 0.02, 0.34), GREY, bevel=0.006, seg=1, rot=(d * 10, 0, 0))
    # ---- 尾翼：垂尾(带一道色带)、背鳍、T 形平尾、整流锥
    fz = [3.25, 4.4, 5.9, 6.3, 7.0, 7.32]

    def fin(z):
        t = (z - 3.3) / 4.0
        xle, xte = lerp(-7.4, -9.9, t), lerp(-11.3, -12.1, t)
        return airfoil((xle, 0, z), xle - xte, 0.11, "z", camber=0.0)
    loft(a, [fin(z) for z in fz], lambda i, j: AMB if i == 2 else NAVY, smooth=50)
    a.prism([(-5.0, 3.50), (-7.6, 3.40), (-8.36, 4.74), (-8.2, 4.74)], 0.09, NAVY, plane="xz", bevel=0.02)
    for sg in (1, -1):
        wire(a, [Vector((lerp(-7.4, -9.9, (z - 3.3) / 4) - 0.68 * (lerp(-7.4, -9.9, (z - 3.3) / 4) - lerp(-11.3, -12.1, (z - 3.3) / 4)), sg * (0.085 + 0.012 * (7.3 - z) / 4), z)) for z in (3.7, 7.2)],
             0.008, "Alu", seg=4)
    sy = [-3.9, -3.78, -2.0, 0.0, 2.0, 3.78, 3.9]

    def stab(y):
        t = abs(y) / 3.9
        xle, chord = -10.0 - 0.75 * t, lerp(2.0, 1.1, t)
        if t > 0.99:
            xle, chord = xle - 0.2 * chord, chord * 0.6
        return airfoil((xle, y, 7.25), chord, 0.10, "y", camber=0.0)
    loft(a, [stab(y) for y in sy], W, smooth=50)
    a.sphere((-10.75, 0, 7.27), 1.0, NAVY, seg=14, scale=(1.35, 0.2, 0.2))
    for sg in (1, -1):
        wire(a, [(-10.0 - 0.75 * t - 0.68 * lerp(2.0, 1.1, t), sg * 3.9 * t, 7.25 + 0.062 * lerp(2.0, 1.1, t) + 0.002) for t in (0.08, 0.96)], 0.008, "PlasticDark", seg=4)
    # ---- 机身上的小件：防撞灯、天线
    for x, z, n in ((-3.6, 3.55, 1), (2.0, 0.75, -1)):
        a.cyl((x, 0, z - n * 0.02), (x, 0, z + n * 0.03), 0.08, "MetalDark", seg=12)
        cap(a, (x, 0, z + n * 0.03), (0, 0, n), 0.065, 0.07, "GlossRed", seg=12)
    for x in (6.2, 4.6):
        a.prism([(x, 3.52), (x - 0.34, 3.52), (x - 0.30, 3.82), (x - 0.18, 3.82)], 0.025, W, plane="xz", bevel=0.008, seg=1)
    a.prism([(5.0, 0.78), (4.7, 0.78), (4.72, 0.52), (4.84, 0.52)], 0.025, W, plane="xz", bevel=0.008, seg=1)
    # ---- 客舱：地板(两侧 + 过道三条并排)、座椅、行李架、顶灯、隔板、厨房柜
    fx = [-3.2, -1.0, 1.0, 3.0, 5.0, 7.5, 8.2, 8.9, 9.6, 10.2, 10.7, 11.0]
    for sg in (1, -1):
        a.prism([(x, sg * pl_hw(x, F)) for x in fx] + [(11.0, sg * 0.21), (-3.2, sg * 0.21)], 0.05, "CraftCabinFloor", plane="xy", offset=F - 0.025, bevel=0.0)
        a.prism([(sg * 0.36, 3.42), (sg * 0.36, 3.10), (sg * 0.44, 3.00), (sg * 0.92, 2.97), (sg * 1.06, 3.02), (sg * 0.80, 3.26), (sg * 0.60, 3.36)], 10.1, WALL, plane="yz", offset=2.15, bevel=0.01, seg=1)
        for x in PL_ROWS:
            a.box((x + 0.1, sg * 0.35, 3.13), (0.12, 0.03, 0.03), "Chrome", bevel=0.006, seg=1)
    a.span(-3.2, 11.0, -0.21, 0.21, F - 0.05, F, "CraftCabinAisle", bevel=0.0)
    a.span(-2.9, 7.2, -0.09, 0.09, 3.40, 3.47, "LightPanel", bevel=0.004, seg=1)
    spots = []
    for x in PL_ROWS:
        for y, arms in ((0.92, (True, True)), (0.46, (False, True)), (-0.46, (True, False)), (-0.92, (True, True))):
            spots.append(seat(a, x, y, F, w=0.44, arms=arms))

    def bulk(x, door, mat):
        ring = pl_ring(x, 0.085)[6:24]
        poly = [(p.y, p.z) for p in ring]
        if door:
            poly += [(-door[0], F - 0.02), (-door[0], door[1]), (door[0], door[1]), (door[0], F - 0.02)]
        a.prism(poly, 0.05, mat, plane="yz", offset=x, bevel=0.0)
    bulk(8.72, (0.30, 3.22), WALL)
    bulk(-3.0, None, WALL)
    a.span(-2.99, -2.962, -0.30, 0.30, F, 3.2, DADO, bevel=0.006, seg=1)                                               # 洗手间门
    wire(a, [(-2.962, 0.2, 2.55), (-2.92, 0.2, 2.55), (-2.92, 0.2, 2.7), (-2.962, 0.2, 2.7)], 0.009, "Chrome", fillet=0.012)
    a.span(7.45, 8.55, -1.14, -0.50, F, F + 1.08, DADO, bevel=0.012)                                                    # 厨房柜
    a.span(7.43, 8.57, -1.15, -0.48, F + 1.08, F + 1.11, "Steel", bevel=0.006, seg=1)
    for x in (7.72, 8.28):
        a.span(x - 0.24, x + 0.24, -0.50, -0.485, F + 0.1, F + 0.95, "Alu", bevel=0.005, seg=1)
        a.box((x, -0.48, F + 0.85), (0.2, 0.02, 0.025), "Chrome", bevel=0.005, seg=1)
    # ---- 驾驶舱：遮光罩、仪表板、中央操纵台、驾驶盘、两个座位(仪表盘一组整体下移，见 PL_DASH_DZ)
    a.prism([(10.12, -0.80), (10.45, -0.72), (10.72, -0.52), (10.72, 0.52), (10.45, 0.72), (10.12, 0.80)], 0.06, "PlasticBlack", plane="xy", offset=2.41 + PL_DASH_DZ, bevel=0.015, seg=1)
    a.span(10.14, 10.22, -0.78, 0.78, 1.95 + PL_DASH_DZ, 2.39 + PL_DASH_DZ, "PlasticDark", bevel=0.01, seg=1)
    for y, tile, w in ((-0.56, "Screens/hmi", 0.30), (-0.2, "Screens/desk0", 0.30), (0.2, "Screens/desk1", 0.30), (0.56, "Screens/hmi", 0.30)):
        screen(a, tile, (10.14, y, 2.2 + PL_DASH_DZ), w, 0.22, face="-x")
    a.span(9.35, 10.14, -0.15, 0.15, F, F + 0.52, "PlasticDark", bevel=0.015, seg=1)
    screen(a, "Signs/panel", (10.0, 0, F + 0.52), 0.2, 0.22, face="+z")
    for k, col in enumerate(("PlasticBlack", "PlasticBlack", "PlasticRed", "PlasticRed")):
        yy = -0.09 + 0.06 * k
        wire(a, [(9.62, yy, F + 0.5), (9.56, yy, F + 0.66)], 0.008, "Chrome", seg=4)
        a.sphere((9.56, yy, F + 0.67), 0.02, col, seg=8)
    cock = []
    for y in (0.50, -0.50):
        cock.append(seat(a, 9.55, y, F, w=0.46, hb=1.2, head="LeatherBlack"))
        wire(a, [(10.14, y, 2.0 + PL_DASH_DZ), (9.94, y, 2.12 + PL_DASH_DZ)], 0.02, "PlasticBlack", seg=6)
        wire(a, [(9.93, y - 0.16, 2.24 + PL_DASH_DZ), (9.93, y - 0.16, 2.12 + PL_DASH_DZ), (9.93, y + 0.16, 2.12 + PL_DASH_DZ), (9.93, y + 0.16, 2.24 + PL_DASH_DZ)], 0.014, "PlasticBlack", fillet=0.04)
    a.joint("seat_driver", cock[0])
    a.joint("seat_passenger_1", cock[1])
    for k, p in enumerate(spots):
        a.joint("seat_passenger_%d" % (k + 2), p)
    lamp_base(a, pl_lamps())
    a.xf.pop()
    debug_cut(a, lambda c: c.y < -0.15 * PL_SCALE and c.z > 1.7 * PL_SCALE and -3.4 * PL_SCALE < c.x < 11.2 * PL_SCALE and abs(c.y) < 1.5 * PL_SCALE)


@prop("SM_Plane_Prop_Lamps", "vehicle_static", keep_origin=True, nanite=False)
def plane_prop_lamps(a):
    """客机灯罩：翼尖左红右绿、尾锥白灯、前起落架着陆灯。"""
    with a.at(scale=PL_SCALE):
        lamp_lens(a, pl_lamps())
