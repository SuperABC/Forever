# 武器(/Game/Asset/Weapon)：手枪、突击步枪、霰弹枪、狙击步枪、相机、手雷、烟雾弹、火箭筒、火箭弹。真实尺寸，单位米。
# 坐标：枪口朝+X，枪身竖直面是XZ平面，+Y是持枪人的左手边(导入UE后Y取反)。
# 原点：长枪在枪托最后端的中心；手枪在套筒后端面的枪管轴线上；相机在机身背面中心；手雷/烟雾弹/火箭弹在几何中心。
# 每把枪三个插槽(muzzle 枪口端面中心 / sight 眼睛的位置 / grip 握把中心)，都朝+X。
# sight = 瞄准时游戏相机放的位置(相机朝+X，近裁剪面10厘米，所以要看见的瞄具都离它11厘米以上)：
#   机械瞄具(手枪、霰弹枪)在照门后25厘米；光学瞄具(红点镜、狙击镜、火箭筒瞄具)在光轴上、最前面那片镜片后13厘米，
#   分划在镜片后1厘米、红点在镜片后3.5毫米。相机前10厘米会把实体切开，切口处在实体里面埋了朝后的挡片，不然会看穿。
import math

import bmesh
import bpy
from mathutils import Matrix, Vector

import flib
from flib import frame
from props import prop

TAU = 2 * math.pi
RX = Matrix.Rotation(math.pi / 2, 4, "Y")      # 把车削的轴(Z)转到+X


# ------------------------------------------------------------------ 公用件
def held(a):
    """拿在手里的东西：烘遮蔽时底下没有地面。"""
    a.ground = False


def bx(a, x0, x1, y0, y1, z0, z1, mat, bevel=0.0006, seg=1, **kw):
    """小零件用的方盒：倒角小、只切一段(省面)。"""
    a.span(min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), min(z0, z1), max(z0, z1), mat, bevel=bevel, seg=seg, **kw)


def xl(a, prof, mat, y=0.0, z=0.0, seg=24, smooth=40.0):
    """绕平行于X的轴车削。prof=[(x, 半径)]：外轮廓从后往前写，空心的接着把内壁从前往后写。"""
    a.lathe([(r, x) for x, r in prof], mat, seg=seg, matrix=Matrix.Translation((0, y, z)) @ RX, smooth=smooth, rings=False)


def xtube(a, x0, x1, r, ri, mat, y=0.0, z=0.0, seg=24, bevel=0.0005):
    """两头通的管子。"""
    b = min(bevel, (r - ri) * 0.4)
    xl(a, [(x0, ri), (x0, r - b), (x0 + b, r), (x1 - b, r), (x1, r - b), (x1, ri), (x0, ri)], mat, y, z, seg)


def xcyl(a, x0, x1, r, mat, y=0.0, z=0.0, r2=None, seg=20, bevel=0.0006):
    a.cyl((x0, y, z), (x1, y, z), r, mat, r2=r2, seg=seg, bevel=bevel)


def ycyl(a, x, y0, y1, z, r, mat, seg=12, bevel=0.0004, r2=None):
    """横着的销子/按钮/旋钮。"""
    a.cyl((x, y0, z), (x, y1, z), r, mat, r2=r2, seg=seg, bevel=bevel)


def zcyl(a, x, y, z0, z1, r, mat, seg=12, bevel=0.0004, r2=None):
    a.cyl((x, y, z0), (x, y, z1), r, mat, r2=r2, seg=seg, bevel=bevel)


def disc(a, center, r, mat, normal=(-1, 0, 0), seg=16):
    """单面圆片(红点、挡片)，只朝normal一面。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    f = bm.faces.new([bm.verts.new((r * math.cos(TAU * k / seg), r * math.sin(TAU * k / seg), 0)) for k in range(seg)])
    for l in f.loops:
        l[uv].uv = (l.vert.co.x, l.vert.co.y)
    a.merge(bm, mat, 180.0, frame(center, normal))


def carve(a, mat, base, cut, smooth=35.0):
    """布尔减：base(t)往临时Asset里建实体，cut(t)建要挖掉的部分(可以好几块)。用来开抛壳窗、散热孔、照门缺口、觇孔。"""
    obs = []
    for fn in (base, cut):
        t = flib.Asset(a.name + "_carve")
        t.cut = 99.0                                  # 临时件不用为遮蔽加切线
        fn(t)
        bmesh.ops.remove_doubles(t.bm, verts=t.bm.verts, dist=1e-6)      # 车削件的接缝先焊上，布尔要封闭的实体
        me = bpy.data.meshes.new("carve")
        t.bm.to_mesh(me)
        t.bm.free()
        ob = bpy.data.objects.new("carve", me)
        bpy.context.scene.collection.objects.link(ob)
        obs.append(ob)
    mod = obs[0].modifiers.new("cut", "BOOLEAN")
    mod.operation, mod.solver, mod.object, mod.use_self = "DIFFERENCE", "EXACT", obs[1], True
    ev = obs[0].evaluated_get(bpy.context.evaluated_depsgraph_get())
    bm = bmesh.new()
    bm.from_mesh(ev.to_mesh())
    ev.to_mesh_clear()
    for ob in obs:
        me = ob.data
        bpy.data.objects.remove(ob, do_unlink=True)
        bpy.data.meshes.remove(me)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=2e-6)
    assert len(bm.faces) > 0, a.name + ": carve left nothing"
    a.merge(bm, mat, smooth)


def loft(a, rings, mat, smooth=40.0, caps=True):
    """一串等点数的环连成皮，两头封口。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    vs = [[bm.verts.new(p) for p in r] for r in rings]
    n = len(rings[0])
    ou, ov = a.rnd.uniform(0, 7), a.rnd.uniform(0, 7)
    L = [0.0]
    for A, B in zip(rings, rings[1:]):
        L.append(L[-1] + sum((Vector(q) - Vector(p)).length for p, q in zip(A, B)) / n)
    W = [0.0]
    for i in range(n):
        W.append(W[-1] + max((Vector(r[(i + 1) % n]) - Vector(r[i])).length for r in rings))
    for k in range(len(rings) - 1):
        for i in range(n):
            j = (i + 1) % n
            f = bm.faces.new([vs[k][i], vs[k][j], vs[k + 1][j], vs[k + 1][i]])
            for l, c in zip(f.loops, [(L[k], W[i]), (L[k], W[i + 1]), (L[k + 1], W[i + 1]), (L[k + 1], W[i])]):
                l[uv].uv = (c[0] + ou, c[1] + ov)
    if caps:
        for ring in (vs[0], vs[-1]):
            f = bm.faces.new(ring)
            for l in f.loops:
                l[uv].uv = (l.vert.co.y + ou, l.vert.co.z + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, smooth)


def checker(a, origin, u, v, normal, cells, h, mat):
    """一片小四棱锥(握把防滑纹)：格点=origin+u*i+v*j，尖朝normal高h，底边埋进表面一点。"""
    o, u, v, n = Vector(origin), Vector(u), Vector(v), Vector(normal).normalized()
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for i, j in cells:
        c = o + u * i + v * j - n * 0.00012
        base = [bm.verts.new(c + (u * su + v * sv) * 0.5) for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        tip = bm.verts.new(c + n * (h + 0.00012))
        for k in range(4):
            f = bm.faces.new([base[k], base[(k + 1) % 4], tip])
            for l in f.loops:
                d = l.vert.co - o
                l[uv].uv = (d.dot(u.normalized()), d.dot(v.normalized()))
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if bm.faces and sum((f.normal.dot(n) for f in bm.faces)) < 0:
        bmesh.ops.reverse_faces(bm, faces=bm.faces)
    a.merge(bm, mat, 20.0)


def inside(poly, x, z):
    """点在凸多边形里(顺逆时针都行)。"""
    s = 0
    for (x0, z0), (x1, z1) in zip(poly, poly[1:] + poly[:1]):
        c = (x1 - x0) * (z - z0) - (z1 - z0) * (x - x0)
        if abs(c) > 1e-12:
            if s and (c > 0) != (s > 0):
                return False
            s = c
    return True


def rail(a, x0, x1, z, mat, pitch=0.010, lug=0.0052):
    """皮卡汀尼导轨：沿X，装在z这个面上(朝上；别的朝向外面套a.at转)。总高9.4毫米、宽21.2毫米，齿距10毫米。整根一个实体，齿槽是挖出来的。"""
    w = 0.0106
    n = int((x1 - x0 - lug + 1e-6) / pitch) + 1
    start = x0 + ((x1 - x0) - ((n - 1) * pitch + lug)) / 2

    def cut(t):
        for i in range(n - 1):
            s = start + i * pitch + lug
            t.span(s, s + pitch - lug, -0.02, 0.02, z + 0.0064, z + 0.02, mat, bevel=0)
    carve(a, mat, lambda t: t.prism([(-0.0078, z - 0.0002), (0.0078, z - 0.0002), (0.0078, z + 0.0030), (w, z + 0.0058), (w, z + 0.0086), (w - 0.0008, z + 0.0094),
                                     (-w + 0.0008, z + 0.0094), (-w, z + 0.0086), (-w, z + 0.0058), (-0.0078, z + 0.0030)], x1 - x0, mat, plane="yz", offset=(x0 + x1) / 2, bevel=0.0003, seg=1), cut)
    return z + 0.0094


def knurl(a, x0, x1, r, mat, y=0.0, z=0.0, n=24, depth=0.0008, axis="x", ri=None):
    """滚花环：一圈n个小凸条的短圆柱(调节旋钮、对焦环)。axis=圆柱朝哪个轴；ri=内孔半径(套在镜筒外面的环，中间是通的)。"""
    seg = n * 2
    ring = lambda rr, h, alt: [bm.verts.new(((rr - (depth if alt and k % 2 else 0)) * math.cos(TAU * k / seg), (rr - (depth if alt and k % 2 else 0)) * math.sin(TAU * k / seg), h)) for k in range(seg)]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    lo, hi = ring(r, x0, True), ring(r, x1, True)
    for k in range(seg):
        bm.faces.new([lo[k], lo[(k + 1) % seg], hi[(k + 1) % seg], hi[k]])
    if ri:
        li, hj = ring(ri, x0, False), ring(ri, x1, False)
        for k in range(seg):
            k2 = (k + 1) % seg
            bm.faces.new([lo[k], lo[k2], li[k2], li[k]])
            bm.faces.new([hi[k], hi[k2], hj[k2], hj[k]])
            bm.faces.new([li[k], li[k2], hj[k2], hj[k]])
    else:
        bm.faces.new(lo)
        bm.faces.new(hi)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    for f in bm.faces:
        for l in f.loops:
            c = l.vert.co
            l[uv].uv = (math.atan2(c.y, c.x) * r, c.z) if abs(f.normal.z) < 0.5 else (c.x, c.y)
    a.merge(bm, mat, 25.0, Matrix.Translation((0, y, z)) @ RX if axis == "x" else Matrix.Identity(4))


def knob(a, base, direction, r, h, mat, n=20, cap=None):
    """调节旋钮：从base沿direction长出，下面一圈底座、中间滚花、顶上一个盖。"""
    with a.at():
        a.xf.append(a.xf[-1] @ frame(base, direction))
        c = max(0.0024, h * 0.16)                       # 盖比滚花高出至少2毫米多，两个顶面不算叠层
        zcyl(a, 0, 0, 0.0, h * 0.22, r * 0.92, mat, seg=n)
        knurl(a, h * 0.20, h - c, r, mat, n=n, axis="z")
        zcyl(a, 0, 0, h - c - 0.0003, h, r * 0.84, cap or mat, seg=n, bevel=min(0.0012, h * 0.08))
        a.xf.pop()


# ------------------------------------------------------------------ 手枪
@prop("SM_Weapon_Pistol", "weapon", keep_origin=True)
def pistol(a):
    """半自动手枪(击针式，自己设计)：钢套筒、聚合物握把。机械瞄具：后缺口两个白点 + 前准星一个白点。"""
    held(a)
    SL, SW, ST, SB = 0.186, 0.0128, 0.0135, -0.0130     # 套筒：长、半宽、顶、底。枪管轴线z=0，套筒后端面x=0
    FW = 0.0131                                          # 握把座半宽
    ZT = 0.0195                                          # 照门顶=准星顶=瞄准线高度
    RS, FS, EYE = 0.010, 0.170, 0.25                     # 照门后端面x、准星后端面x、眼睛在照门后面多远
    slide, poly, steel = "WeaponBlued", "WeaponPolymer", "WeaponBolt"

    # 套筒：倒了上棱的长条，挖出抛壳窗(右上)、枪口孔、复进簧导杆孔、前后防滑纹、顶上的防反光槽、抽壳钩槽、后盖板缝
    def slide_cut(t):
        t.span(0.098, 0.130, -0.03, -0.0015, 0.0035, 0.03, slide, bevel=0)
        t.cyl((0.150, 0, 0), (0.20, 0, 0), 0.0074, slide, seg=24, bevel=0)
        t.cyl((0.176, 0, -0.0085), (0.20, 0, -0.0085), 0.0034, slide, seg=14, bevel=0)
        for x0, n in ((0.022, 9), (0.144, 6)):
            for i in range(n):
                for s in (-1, 1):
                    t.box((x0 + i * 0.0034, s * (SW + 0.0006), 0.0), (0.0016, 0.0026, 0.0200), slide, bevel=0, rot=(0, -12, 0))
        for k in range(3):
            for s in (-1, 1):
                t.span(0.032, 0.094, s * (0.0022 + k * 0.0024) - 0.0004, s * (0.0022 + k * 0.0024) + 0.0004, ST - 0.0005, ST + 0.002, slide, bevel=0)
        t.span(0.074, 0.097, -SW - 0.002, -SW + 0.0006, 0.0045, 0.0075, slide, bevel=0)
        for z in (-0.0108, 0.0100):
            t.span(-0.002, 0.0006, -0.0090, 0.0090, z, z + 0.0008, slide, bevel=0)
        for y in (-0.0090, 0.0082):
            t.span(-0.002, 0.0006, y, y + 0.0008, -0.0108, 0.0108, slide, bevel=0)
        t.cyl((-0.002, 0, 0), (0.0012, 0, 0), 0.0022, slide, seg=12, bevel=0)                    # 击针尾孔
    carve(a, slide, lambda t: t.prism([(-SW, SB), (SW, SB), (SW, ST - 0.003), (SW - 0.003, ST), (-SW + 0.003, ST), (-SW, ST - 0.003)], SL, slide, plane="yz", offset=SL / 2, bevel=0.0008, seg=2), slide_cut)
    bx(a, 0.0975, 0.1295, -0.0116, -0.0010, 0.0030, 0.0127, steel, bevel=0.0008)                    # 弹膛(从抛壳窗里露出来)
    xl(a, [(0.152, 0.0046), (0.152, 0.0068), (0.1885, 0.0068), (0.1895, 0.0060), (0.1895, 0.0046), (0.152, 0.0046)], steel, seg=24)   # 枪管口部
    xcyl(a, 0.178, 0.1868, 0.0030, steel, z=-0.0085, seg=14, bevel=0.0008)                           # 复进簧导杆

    # 机械瞄具。眼睛在 x=RS-EYE、z=ZT：照门顶和准星顶都在ZT这条水平线上；
    # 三个白点按到眼睛的距离放低(照门的低DOT，准星的低DOT*df/dr)，从sight看过去正好排成一条横线。白点嵌在孔里，不是贴片。
    DOT = 0.0021
    dr, df = EYE, FS - RS + EYE
    zf = ZT - DOT * df / dr

    def rear_cut(t):
        t.span(RS - 0.005, RS + 0.02, -0.0017, 0.0017, ZT - 0.0034, ZT + 0.01, slide, bevel=0)
        for s in (-1, 1):
            t.cyl((RS - 0.001, s * 0.0052, ZT - DOT), (RS + 0.0010, s * 0.0052, ZT - DOT), 0.00112, slide, seg=14, bevel=0)
    carve(a, slide, lambda t: t.prism([(RS, ST - 0.0005), (RS, ZT), (RS + 0.010, ZT), (RS + 0.017, ST + 0.0015), (RS + 0.017, ST - 0.0005)], 0.021, slide, plane="xz", bevel=0.0004, seg=1), rear_cut)
    for s in (-1, 1):
        a.cyl((RS + 0.0012, s * 0.0052, ZT - DOT), (RS + 0.00015, s * 0.0052, ZT - DOT), 0.0011, "WeaponSightDot", seg=14, bevel=0.00005)
    carve(a, slide, lambda t: t.prism([(FS, ST - 0.0005), (FS, ZT), (FS + 0.0045, ZT), (FS + 0.012, ST + 0.001), (FS + 0.012, ST - 0.0005)], 0.0040, slide, plane="xz", bevel=0.0003, seg=1),
          lambda t: t.cyl((FS - 0.001, 0, zf), (FS + 0.0010, 0, zf), 0.00132, slide, seg=14, bevel=0))
    a.cyl((FS + 0.0012, 0, zf), (FS + 0.00015, 0, zf), 0.0013, "WeaponSightDot", seg=14, bevel=0.00005)

    # 握把座：侧面轮廓拉伸(防尘盖、扳机上方、握把、海狸尾)，棱边倒圆；前后沿的防滑横槽和销孔是挖出来的
    front = lambda z: 0.066 + (z + 0.034) * (0.029 / 0.088)                                           # 握把前沿的x
    back = lambda z: (-0.006 + (z + 0.117) * (0.005 / 0.042)) if z < -0.075 else (-0.001 + (z + 0.075) * (0.007 / 0.033))
    pins = ((0.085, -0.0225, 0.0019), (0.030, -0.030, 0.0019), (0.118, -0.0190, 0.0016))

    def frame_cut(t):
        for i in range(13):
            z = -0.052 - i * 0.0046
            t.box((front(z), 0, z), (0.0026, 0.04, 0.0020), poly, bevel=0, rot=(0, 18.2, 0))
            t.box((back(z), 0, z), (0.0026, 0.04, 0.0020), poly, bevel=0, rot=(0, 6.8 if z < -0.075 else 12.0, 0))
        for x, z, r in pins:
            t.cyl((x, -0.02, z), (x, 0.02, z), r + 0.00004, poly, seg=10, bevel=0)
    carve(a, poly, lambda t: t.prism([(-0.010, -0.0125), (0.178, -0.0125), (0.181, -0.017), (0.179, -0.0275), (0.074, -0.0275), (0.066, -0.034), (0.037, -0.122), (-0.006, -0.117),
                                      (-0.001, -0.075), (0.006, -0.042), (0.007, -0.030), (-0.004, -0.020)], FW * 2, poly, plane="xz", bevel=0.0035, seg=3), frame_cut, smooth=40.0)
    for x, z, r in pins:                                                                              # 销子(略低于表面)
        ycyl(a, x, -FW + 0.0003, FW - 0.0003, z, r, steel, seg=10, bevel=0.0002)
    for x0, x1 in ((0.138, 0.1465), (0.152, 0.1605), (0.166, 0.1745)):                               # 防尘盖下面的配件导轨
        bx(a, x0, x1, -0.0105, 0.0105, -0.0315, -0.0270, poly, bevel=0.0006)
    a.tube([(0.1265, 0, -0.026), (0.1265, 0, -0.0605), (0.072, 0, -0.0605), (0.056, 0, -0.050)], None, poly, flat=(0.0125, 0.0042), fillet=0.010)   # 扳机护圈
    a.prism([(0.0965, -0.0265), (0.1025, -0.0265), (0.1005, -0.038), (0.0955, -0.0500), (0.0925, -0.0492), (0.0965, -0.038)], 0.0062, slide, plane="xz", bevel=0.0010, seg=2)   # 扳机
    a.box((0.0165, 0, -0.1222), (0.054, 0.0274, 0.0065), "PlasticBlack", bevel=0.0016, seg=2, rot=(0, 6.6, 0))     # 弹匣底板
    # 握把纹理：两侧各一片菱形小锥
    panel = [(0.010, -0.045), (0.055, -0.045), (0.0345, -0.110), (0.001, -0.106)]
    p = 0.0014
    cells = [(i, j) for i in range(-14, 90) for j in range(-90, 45) if inside(panel, 0.010 + p * (i + j), -0.045 + p * (i - j))]
    for s in (-1, 1):
        checker(a, (0.010, s * FW, -0.045), (p, 0, p), (p, 0, -p), (0, s, 0), cells, 0.0007, "WeaponGrip")
    # 操作件(都凸出2毫米以上)
    a.prism([(0.040, -0.0165), (0.078, -0.0165), (0.078, -0.0195), (0.050, -0.0215), (0.040, -0.0200)], 0.0030, slide, plane="xz", offset=FW + 0.0008, bevel=0.0004, seg=1)   # 空仓挂机(左)
    bx(a, 0.040, 0.050, FW, FW + 0.0038, -0.0190, -0.0165, slide, bevel=0.0005)
    for s in (-1, 1):
        bx(a, 0.102, 0.112, s * (FW - 0.0008), s * (FW + 0.0021), -0.0215, -0.0185, slide, bevel=0.0005)   # 分解卡榫
    ycyl(a, 0.0585, FW - 0.001, FW + 0.0024, -0.0385, 0.0042, slide, seg=14, bevel=0.0006)           # 弹匣卡榫(左)

    a.socket("muzzle", (0.1895, 0, 0))
    a.socket("sight", (RS - EYE, 0, ZT))
    a.socket("grip", (0.027, 0, -0.078))
    a.hit(-0.010, 0.189, -0.014, 0.014, -0.125, 0.019)


# ------------------------------------------------------------------ 突击步枪
@prop("SM_Weapon_Rifle", "weapon", keep_origin=True, nanite=False)
def rifle(a):
    """突击步枪(自己设计)：伸缩枪托、八角护木(顶上通长导轨、两侧和下面长槽、斜上两排散热孔)、弹匣、枪口制退器、拉机柄。
    红点镜装在机匣导轨上；前后备用机械瞄具折叠着趴在导轨上。"""
    held(a)
    BZ = 0.0325                         # 枪管轴线比原点(枪托底板中心)高多少。下面都以枪管轴线为z=0、枪托末端为x=0
    gm, bl, poly, tan, steel = "WeaponGunmetal", "WeaponBlued", "WeaponPolymer", "WeaponPolymerTan", "WeaponBolt"
    RAIL = 0.0293                       # 导轨底面；导轨顶面 = RAIL+0.0094
    TOP = RAIL + 0.0094
    ZO = TOP + 0.036                    # 红点镜光轴=瞄准线
    ZA = RAIL - 0.0225                  # 护木轴线(八角对边45毫米)
    EYE = 0.13                          # 相机在前镜片后面多远(近裁剪面在它前面10厘米)
    with a.at((0, 0, BZ)):
        # ---- 枪托：橡胶底板、带减重孔的托体、缓冲管、锁紧螺母
        bx(a, 0.0, 0.014, -0.017, 0.017, -0.085, 0.020, "Rubber", bevel=0.004, seg=2)

        def stock_cut(t):
            t.prism([(0.036, -0.070), (0.070, -0.070), (0.128, -0.030), (0.036, -0.030)], 0.08, tan, plane="xz", bevel=0)
            t.span(0.020, 0.027, -0.05, 0.05, -0.062, -0.034, tan, bevel=0)
            t.cyl((0.166, -0.05, -0.006), (0.166, 0.05, -0.006), 0.0050, tan, seg=14, bevel=0)
        carve(a, tan, lambda t: t.prism([(0.012, 0.022), (0.186, 0.022), (0.192, -0.016), (0.160, -0.026), (0.075, -0.085), (0.012, -0.085)], 0.036, tan, plane="xz", bevel=0.004, seg=2), stock_cut, smooth=40.0)
        ycyl(a, 0.166, -0.0165, 0.0165, -0.006, 0.0042, steel, seg=14, bevel=0.0006)                       # 快拆背带座(嵌在孔里)
        xcyl(a, 0.12, 0.272, 0.0146, gm, seg=24, bevel=0.001)                                              # 缓冲管
        knurl(a, 0.2530, 0.2630, 0.0175, gm, n=10, depth=0.0018)                                            # 锁紧螺母
        a.prism([(0.150, -0.024), (0.186, -0.019), (0.186, -0.030), (0.158, -0.036)], 0.012, poly, plane="xz", bevel=0.0015, seg=1)   # 伸缩锁扳把

        # ---- 下机匣：销子嵌在孔里
        pins = ((0.276, -0.021, 0.0030), (0.462, -0.023, 0.0030), (0.352, -0.031, 0.0019), (0.373, -0.025, 0.0019))

        def lower_cut(t):
            for x, z, r in pins:
                t.cyl((x, -0.03, z), (x, 0.03, z), r + 0.00005, gm, seg=12, bevel=0)
        carve(a, gm, lambda t: t.prism([(0.262, -0.0100), (0.262, -0.030), (0.276, -0.046), (0.396, -0.046), (0.398, -0.080), (0.462, -0.092), (0.468, -0.040), (0.472, -0.0100)],
                                       0.0300, gm, plane="xz", bevel=0.002, seg=2), lower_cut, smooth=40.0)
        for x, z, r in pins:
            ycyl(a, x, -0.0147, 0.0147, z, r, steel, seg=12, bevel=0.0003)
        # 握把、扳机护圈、扳机
        a.prism([(0.283, -0.040), (0.330, -0.040), (0.322, -0.062), (0.300, -0.140), (0.262, -0.132), (0.280, -0.070)], 0.026, tan, plane="xz", bevel=0.004, seg=3)
        panel = [(0.287, -0.066), (0.315, -0.066), (0.297, -0.128), (0.2705, -0.122)]
        p = 0.0015
        cells = [(i, j) for i in range(-25, 75) for j in range(-75, 40) if inside(panel, 0.287 + p * (i + j), -0.066 + p * (i - j))]
        for s in (-1, 1):
            checker(a, (0.287, s * 0.013, -0.066), (p, 0, p), (p, 0, -p), (0, s, 0), cells, 0.0007, tan)
        a.tube([(0.334, 0, -0.043), (0.338, 0, -0.072), (0.392, 0, -0.072), (0.397, 0, -0.049)], None, gm, flat=(0.012, 0.003), fillet=0.006)
        a.prism([(0.360, -0.044), (0.366, -0.044), (0.364, -0.056), (0.359, -0.066), (0.3565, -0.065), (0.360, -0.055)], 0.006, bl, plane="xz", bevel=0.001, seg=2)
        # 操作件：快慢机(左)、空仓挂机(左)、弹匣卡榫(右)
        ycyl(a, 0.318, 0.0140, 0.0178, -0.022, 0.0052, bl, seg=14, bevel=0.0006)
        bx(a, 0.316, 0.342, 0.0145, 0.0183, -0.0245, -0.0195, bl, bevel=0.0008)
        bx(a, 0.408, 0.420, 0.0145, 0.0186, -0.026, -0.004, bl, bevel=0.001)
        bx(a, 0.405, 0.423, 0.0180, 0.0205, -0.012, -0.004, bl, bevel=0.0008)
        ycyl(a, 0.412, -0.0145, -0.0180, -0.030, 0.0046, bl, seg=14, bevel=0.0006)
        # ---- 弹匣：弯的，两侧各三道压筋槽
        def mag_cut(t):
            for s in (-1, 1):
                for dx in (-0.017, 0.0, 0.017):
                    t.box((0.441 + dx, s * 0.0122, -0.150), (0.0075, 0.0030, 0.100), poly, bevel=0, rot=(0, -10, 0))
        carve(a, poly, lambda t: t.prism([(0.404, -0.050), (0.406, -0.120), (0.414, -0.180), (0.428, -0.238), (0.486, -0.224), (0.470, -0.170), (0.461, -0.115), (0.458, -0.050)],
                                         0.0225, poly, plane="xz", bevel=0.002, seg=2), mag_cut, smooth=40.0)
        a.box((0.458, 0, -0.2335), (0.068, 0.0262, 0.0065), poly, bevel=0.0018, seg=2, rot=(0, -13.6, 0))

        # ---- 上机匣：右侧抛壳窗(里面是枪机)，防尘盖翻开挂在下面
        def upper_cut(t):
            t.span(0.375, 0.435, -0.03, -0.0040, -0.0040, 0.0125, gm, bevel=0)
        carve(a, gm, lambda t: t.prism([(-0.0158, -0.0103), (0.0158, -0.0103), (0.0158, 0.020), (0.0105, RAIL + 0.0002), (-0.0105, RAIL + 0.0002), (-0.0158, 0.020)],
                                       0.210, gm, plane="yz", offset=0.367, bevel=0.0015, seg=2), upper_cut, smooth=40.0)
        bx(a, 0.3755, 0.4345, -0.0132, -0.0035, -0.0035, 0.0118, steel, bevel=0.001)                      # 枪机框
        for i in range(5):
            bx(a, 0.382 + i * 0.006, 0.385 + i * 0.006, -0.0156, -0.0128, -0.002, 0.004, steel, bevel=0.0004)   # 枪机上的锯齿
        bx(a, 0.375, 0.435, -0.0200, -0.0155, -0.0190, -0.0050, gm, bevel=0.0008)                          # 防尘盖
        xcyl(a, 0.372, 0.438, 0.0017, steel, y=-0.0180, z=-0.0048, seg=10, bevel=0.0004)
        a.prism([(0.352, -0.002), (0.372, -0.002), (0.372, 0.0125), (0.362, 0.0125)], 0.0075, gm, plane="xz", offset=-0.0180, bevel=0.0008, seg=1)   # 抛壳挡块
        a.cyl((0.338, -0.0140, 0.006), (0.322, -0.0255, 0.006), 0.0056, gm, seg=14, bevel=0.0008)        # 复进助推器
        a.cyl((0.322, -0.0255, 0.006), (0.317, -0.0291, 0.006), 0.0070, bl, seg=14, bevel=0.001)
        # 拉机柄：机匣后上方的T形柄
        bx(a, 0.2465, 0.2655, -0.023, 0.023, 0.0182, 0.0250, gm, bevel=0.0018, seg=2)
        bx(a, 0.258, 0.300, -0.0060, 0.0060, 0.0190, 0.0245, gm, bevel=0.001)
        bx(a, 0.2440, 0.262, 0.0165, 0.0285, 0.0165, 0.0270, bl, bevel=0.0015)
        rail(a, 0.266, 0.4705, RAIL, gm)

        # ---- 护木：八角管，开槽开孔后能看见里面的枪管、导气管和导气箍
        RO, RI = 0.0225 / math.cos(math.pi / 8), 0.0205 / math.cos(math.pi / 8)

        def hg(t):
            with t.at((0, 0, ZA), rot=(22.5, 0, 0)):
                xtube(t, 0.472, 0.800, RO, RI, gm, seg=8, bevel=0.0008)

        def hg_cut(t):
            for ang in (0, 45, 90, 270, 315):
                with t.at((0, 0, ZA), rot=(ang, 0, 0)):
                    for i in range(7):
                        t.box((0.512 + i * 0.040, 0, -0.0215), (0.030, 0.0070, 0.008), gm, bevel=0)
            for ang in (135, 225):
                with t.at((0, 0, ZA), rot=(ang, 0, 0)):
                    for i in range(18):
                        t.cyl((0.492 + i * 0.0165, 0, -0.017), (0.492 + i * 0.0165, 0, -0.027), 0.0042, gm, seg=10, bevel=0)
        carve(a, gm, hg, hg_cut, smooth=30.0)
        rail(a, 0.4745, 0.799, RAIL, gm)
        xl(a, [(0.46, 0), (0.46, 0.0118), (0.495, 0.0118), (0.500, 0.0092), (0.730, 0.0092), (0.736, 0.0086), (0.842, 0.0086), (0.842, 0)], bl, seg=28)   # 枪管
        bx(a, 0.700, 0.728, -0.0110, 0.0110, -0.0110, 0.0185, bl, bevel=0.0025, seg=2)                    # 导气箍
        xcyl(a, 0.47, 0.705, 0.0026, steel, z=0.0148, seg=10, bevel=0.0005)                               # 导气管
        xcyl(a, 0.468, 0.482, 0.0190, bl, z=0.0, seg=20, bevel=0.001)                                     # 枪管螺母
        a.prism([(0.560, ZA - 0.0215), (0.615, ZA - 0.0215), (0.611, ZA - 0.0300), (0.590, ZA - 0.0345), (0.566, ZA - 0.0300)], 0.016, poly, plane="xz", bevel=0.003, seg=2)   # 护木下面的手挡
        for i in range(5):
            bx(a, 0.5705 + i * 0.008, 0.5735 + i * 0.008, -0.0070, 0.0070, ZA - 0.0372, ZA - 0.0325, poly, bevel=0.0008)
        a.tube([(0.760, 0.0235, ZA - 0.004), (0.760, 0.0330, ZA - 0.004), (0.776, 0.0330, ZA - 0.004), (0.776, 0.0235, ZA - 0.004)], 0.0016, steel, seg=8, fillet=0.004)   # 前背带环(左)
        bx(a, 0.756, 0.780, 0.0222, 0.0255, ZA - 0.0080, ZA + 0.0000, bl, bevel=0.001)
        # ---- 枪口制退器：两侧各三个泄气口，顶上两个小孔
        def brake(t):
            xl(t, [(0.838, 0.0), (0.838, 0.0105), (0.842, 0.0114), (0.896, 0.0114), (0.900, 0.0102), (0.900, 0.0042), (0.848, 0.0042), (0.848, 0.0)], bl, seg=20)

        def brake_cut(t):
            for x in (0.857, 0.870, 0.883):
                t.span(x, x + 0.0085, -0.02, 0.02, -0.0046, 0.0046, bl, bevel=0)
            for x in (0.861, 0.887):
                t.cyl((x, 0, 0.002), (x, 0, 0.02), 0.0022, bl, seg=10, bevel=0)
        carve(a, bl, brake, brake_cut, smooth=40.0)

        # ---- 备用机械瞄具(折叠)：底座夹在导轨上，瞄具体放倒
        for x0, mirror in ((0.272, 1), (0.748, -1)):
            bx(a, x0, x0 + 0.040, -0.0135, 0.0135, TOP - 0.0047, TOP + 0.0058, bl, bevel=0.0012, seg=2)
            ycyl(a, x0 + 0.020, 0.0125, 0.0172, TOP - 0.0005, 0.0040, bl, seg=12, bevel=0.0006)            # 夹紧螺丝
            hx = x0 + (0.005 if mirror > 0 else 0.035)                                                     # 铰轴
            ycyl(a, hx, -0.0105, 0.0105, TOP + 0.0080, 0.0026, steel, seg=12, bevel=0.0005)
        # 后觇孔：放倒朝前，觇孔朝上
        carve(a, bl, lambda t: t.span(0.279, 0.330, -0.0080, 0.0080, TOP + 0.0055, TOP + 0.0118, bl, bevel=0.0012, seg=1),
              lambda t: (t.cyl((0.319, 0, TOP), (0.319, 0, TOP + 0.02), 0.0030, bl, seg=14, bevel=0), t.span(0.288, 0.306, -0.0040, 0.0040, TOP + 0.0095, TOP + 0.02, bl, bevel=0)))
        ycyl(a, 0.297, -0.0080, -0.0125, TOP + 0.0086, 0.0034, bl, seg=12, bevel=0.0005)                   # 风偏旋钮
        # 前准星：放倒朝后，两片护翼夹着准星柱
        for s in (-1, 1):
            bx(a, 0.706, 0.786, s * 0.0048, s * 0.0085, TOP + 0.0055, TOP + 0.0118, bl, bevel=0.001)
        bx(a, 0.752, 0.786, -0.0050, 0.0050, TOP + 0.0055, TOP + 0.0105, bl, bevel=0.0008)
        xcyl(a, 0.716, 0.754, 0.0012, steel, z=TOP + 0.0086, seg=8, bevel=0.0003)

        # ---- 红点镜：底座夹导轨，方形机身里穿一根镜筒，前后两片镜片，红点悬在前镜片后面3毫米(不贴在镜片上)
        dot = "WeaponScope"
        bx(a, 0.378, 0.430, -0.0135, 0.0135, TOP - 0.0047, TOP + 0.0085, dot, bevel=0.0015, seg=2)        # 底座
        knob(a, (0.392, 0.0130, TOP + 0.0015), (0, 1, 0), 0.0070, 0.0090, dot, n=14)                      # 夹紧旋钮
        knob(a, (0.416, 0.0130, TOP + 0.0015), (0, 1, 0), 0.0070, 0.0090, dot, n=14)
        bx(a, 0.386, 0.422, -0.0090, 0.0090, TOP + 0.0070, ZO - 0.0150, dot, bevel=0.001)                 # 立柱
        carve(a, dot, lambda t: t.span(0.390, 0.428, -0.0185, 0.0185, ZO - 0.0185, ZO + 0.0185, dot, bevel=0.0030, seg=2),
              lambda t: t.cyl((0.38, 0, ZO), (0.44, 0, ZO), 0.0150, dot, seg=28, bevel=0))
        xl(a, [(0.372, 0.0128), (0.372, 0.0160), (0.374, 0.0172), (0.434, 0.0172), (0.436, 0.0160), (0.436, 0.0128), (0.372, 0.0128)], dot, z=ZO, seg=28)   # 镜筒(两头通)
        xcyl(a, 0.3775, 0.3790, 0.0129, "WeaponLens", z=ZO, seg=28, bevel=0)                              # 后镜片
        xcyl(a, 0.4290, 0.4308, 0.0129, "WeaponLensCoated", z=ZO, seg=28, bevel=0)                        # 前镜片
        disc(a, (0.4255, 0, ZO), 0.00065, "WeaponRedDot", seg=12)                                         # 红点(只朝后一面)，离相机12.65厘米
        # 近裁剪面(x=0.399)把机身、立柱、底座切开的地方：实体里面各埋一片朝后的挡片，从相机看是镜子的后端面而不是看穿
        XC = 0.429 - EYE + 0.1015
        carve(a, dot, lambda t: t.span(XC, XC + 0.0006, -0.0172, 0.0172, ZO - 0.0172, ZO + 0.0172, dot, bevel=0),
              lambda t: t.cyl((XC - 0.01, 0, ZO), (XC + 0.01, 0, ZO), 0.0140, dot, seg=28, bevel=0))
        bx(a, XC, XC + 0.0006, -0.0080, 0.0080, TOP + 0.0078, ZO - 0.0158, dot, bevel=0)
        bx(a, XC, XC + 0.0006, -0.0125, 0.0125, TOP - 0.0040, TOP + 0.0076, dot, bevel=0)
        knob(a, (0.409, 0, ZO + 0.0180), (0, 0, 1), 0.0062, 0.0070, dot, n=12, cap=steel)                 # 高低
        knob(a, (0.409, -0.0180, ZO), (0, -1, 0), 0.0062, 0.0070, dot, n=12, cap=steel)                   # 风偏
        knob(a, (0.4115, 0.0180, ZO), (0, 1, 0), 0.0105, 0.0120, dot, n=18)                                # 亮度旋钮(左，兼电池仓)
        bx(a, 0.4100, 0.4130, 0.0295, 0.0320, ZO + 0.0040, ZO + 0.0100, "WeaponSightDot", bevel=0.0004)   # 旋钮上的档位凸点

        a.socket("muzzle", (0.900, 0, 0))
        a.socket("sight", (0.429 - EYE, 0, ZO))
        a.socket("grip", (0.292, 0, -0.095))
        a.hit(0.0, 0.900, -0.020, 0.020, -0.140, 0.090)


# ------------------------------------------------------------------ 霰弹枪
@prop("SM_Weapon_Shotgun", "weapon", keep_origin=True)
def shotgun(a):
    """泵动霰弹枪：胡桃木枪托和泵动护木、管式弹仓、枪管上的通风加强肋 + 黄铜前珠准星，机匣后端的U形缺口照门。"""
    held(a)
    BZ = 0.045                          # 枪管轴线比原点(枪托底板中心)高多少。下面以枪管轴线为z=0、枪托末端为x=0
    wood, gm, bl, steel = "Walnut", "WeaponGunmetal", "WeaponBlued", "WeaponBolt"
    RIB = 0.0225                        # 加强肋顶面
    ZS = RIB + 0.0018                   # 瞄准线：前珠球心 = 照门U形缺口的圆心
    RS, EYE = 0.352, 0.25
    MZ = -0.0275                        # 弹仓管轴线
    with a.at((0, 0, BZ)):
        # ---- 枪托：橡胶托底板 + 木托(握颈两侧刻防滑纹)
        bx(a, 0.0, 0.016, -0.0195, 0.0195, -0.105, 0.014, "Rubber", bevel=0.005, seg=2)
        a.prism([(0.014, 0.012), (0.200, 0.004), (0.300, -0.004), (0.348, -0.002), (0.348, -0.036), (0.315, -0.038), (0.292, -0.047), (0.276, -0.064), (0.258, -0.070), (0.200, -0.074), (0.014, -0.105)],
                0.040, wood, plane="xz", bevel=0.007, seg=3, grain="x")
        panel = [(0.270, -0.016), (0.335, -0.013), (0.335, -0.027), (0.280, -0.050)]
        p = 0.0015
        cells = [(i, j) for i in range(-30, 80) for j in range(-60, 40) if inside(panel, 0.270 + p * (i + j), -0.016 + p * (i - j))]
        for s in (-1, 1):
            checker(a, (0.270, s * 0.020, -0.016), (p, 0, p), (p, 0, -p), (0, s, 0), cells, 0.0006, wood)
        # 相机(sight)前10厘米的近裁剪面把枪托切开：在切口处的木头里埋一片朝后的挡片，不然会从切口看穿枪托
        a.prism([(y, z - 0.0349) for y, z in flib.rounded_rect(0.0384, 0.0760, 0.0065)], 0.0006, wood, plane="yz", offset=RS - EYE + 0.1018, bevel=0)
        zcyl(a, 0.090, 0, -0.0985, -0.090, 0.0035, steel, seg=10, bevel=0.0005)                            # 后背带栓
        a.tube([(0.090, -0.006, -0.0975), (0.090, -0.006, -0.108), (0.090, 0.006, -0.108), (0.090, 0.006, -0.0975)], 0.0013, steel, seg=8, fillet=0.004)

        # ---- 机匣：右侧抛壳窗(里面是枪机)、底部装弹口(里面是托弹板)，销子嵌在孔里
        pins = ((0.385, -0.022, 0.0026), (0.438, -0.026, 0.0026))

        def recv_cut(t):
            t.span(0.445, 0.515, -0.03, -0.0100, -0.0040, 0.0135, gm, bevel=0)
            t.span(0.455, 0.535, -0.0115, 0.0115, -0.05, -0.0340, gm, bevel=0)
            for x, z, r in pins:
                t.cyl((x, -0.03, z), (x, 0.03, z), r + 0.00005, gm, seg=12, bevel=0)
        carve(a, gm, lambda t: t.prism([(-0.0165, -0.040), (0.0165, -0.040), (0.0180, -0.030), (0.0180, 0.012), (0.0120, 0.022), (-0.0120, 0.022), (-0.0180, 0.012), (-0.0180, -0.030)],
                                       0.220, gm, plane="yz", offset=0.455, bevel=0.0018, seg=2), recv_cut, smooth=40.0)
        bx(a, 0.446, 0.514, -0.0155, -0.0095, -0.0035, 0.0130, steel, bevel=0.001)                        # 枪机
        bx(a, 0.458, 0.532, -0.0110, 0.0110, -0.0365, -0.0335, steel, bevel=0.0008)                       # 托弹板
        for x, z, r in pins:
            ycyl(a, x, -0.0177, 0.0177, z, r, steel, seg=12, bevel=0.0003)
        bx(a, 0.366, 0.446, -0.0085, 0.0085, -0.0465, -0.0385, gm, bevel=0.0015)                          # 扳机组座
        a.tube([(0.372, 0, -0.044), (0.376, 0, -0.070), (0.428, 0, -0.070), (0.440, 0, -0.044)], None, gm, flat=(0.014, 0.0035), fillet=0.008)
        a.prism([(0.398, -0.044), (0.404, -0.044), (0.402, -0.054), (0.397, -0.064), (0.3945, -0.063), (0.398, -0.053)], 0.006, bl, plane="xz", bevel=0.001, seg=2)
        ycyl(a, 0.436, -0.0110, 0.0110, -0.0425, 0.0034, steel, seg=12, bevel=0.0006)                     # 横推保险
        bx(a, 0.447, 0.455, 0.0050, 0.0085, -0.0520, -0.0440, bl, bevel=0.001)                            # 滑套释放钮

        # ---- 机械瞄具：机匣后端U形缺口照门 + 肋条前端的前珠。缺口的圆心和珠心同高(ZS)，从sight沿+X看珠子在缺口正中。
        def rear_cut(t):
            t.span(RS - 0.01, RS + 0.03, -0.0022, 0.0022, ZS, ZS + 0.02, bl, bevel=0)
            t.cyl((RS - 0.01, 0, ZS), (RS + 0.03, 0, ZS), 0.0022, bl, seg=16, bevel=0)
        carve(a, bl, lambda t: t.prism([(RS, 0.0215), (RS, ZS + 0.0034), (RS + 0.010, ZS + 0.0034), (RS + 0.020, 0.0235), (RS + 0.020, 0.0215)], 0.014, bl, plane="xz", bevel=0.0004, seg=1), rear_cut)
        a.sphere((0.960, 0, ZS), 0.0022, "Brass", seg=16)

        # ---- 枪管、通风肋(立柱之间是空的)
        xl(a, [(0.560, 0), (0.560, 0.0122), (0.620, 0.0118), (0.965, 0.0105), (0.975, 0.0105), (0.975, 0.0093), (0.935, 0.0093), (0.935, 0)], bl, seg=32)
        bx(a, 0.566, 0.968, -0.0040, 0.0040, RIB - 0.0022, RIB, bl, bevel=0.0006)
        for i in range(10):
            x = 0.572 + i * 0.0435
            bx(a, x - 0.0045, x + 0.0045, -0.0026, 0.0026, 0.0095, RIB - 0.0015, bl, bevel=0.0006)
        # ---- 弹仓管、管帽、枪管箍
        xcyl(a, 0.560, 0.906, 0.0125, bl, z=MZ, seg=28, bevel=0.001)
        knurl(a, 0.905, 0.930, 0.0140, bl, z=MZ, n=18, depth=0.0010)
        xcyl(a, 0.929, 0.936, 0.0085, bl, z=MZ, seg=16, bevel=0.0015)
        zcyl(a, 0.918, 0, MZ - 0.0205, MZ - 0.0130, 0.0032, steel, seg=10, bevel=0.0005)                   # 前背带栓
        bx(a, 0.878, 0.893, -0.0150, 0.0150, MZ - 0.0150, 0.0142, gm, bevel=0.005, seg=3)                 # 枪管箍
        # ---- 泵动护木：木头，一圈圈防滑槽；两根联动杆连到机匣
        prof = [(0.640, 0.0128), (0.640, 0.0215), (0.646, 0.0245)]
        for k in range(14):
            x = 0.654 + k * 0.0122
            prof += [(x, 0.0245), (x + 0.0018, 0.0222), (x + 0.0052, 0.0222), (x + 0.0070, 0.0245)]
        prof += [(0.824, 0.0245), (0.830, 0.0215), (0.830, 0.0128)]
        xl(a, prof, wood, z=MZ, seg=36)
        for s in (-1, 1):
            bx(a, 0.558, 0.646, s * 0.0132, s * 0.0158, MZ - 0.0040, MZ + 0.0040, steel, bevel=0.0008)

        a.socket("muzzle", (0.975, 0, 0))
        a.socket("sight", (RS - EYE, 0, ZS))
        a.socket("grip", (0.300, 0, -0.028))
        a.hit(0.0, 0.975, -0.020, 0.020, -0.105, 0.027)


# ------------------------------------------------------------------ 狙击步枪
@prop("SM_Weapon_Sniper", "weapon", keep_origin=True, nanite=False)
def sniper(a):
    """栓动狙击步枪：橄榄绿镂空枪托(托腮板可调)、带凹槽的重型枪管、枪口制退器、收起的两脚架、右侧拉机柄。
    瞄准镜：镜筒是通的，目镜里一个平面上有十字分划(外粗内细带密位点)，高低/风偏/倍率三个旋钮，两个镜环。"""
    held(a)
    BZ = 0.040                          # 枪管轴线比原点(枪托底板中心)高多少。下面以枪管轴线为z=0、枪托末端为x=0
    stock, gm, bl, steel, sc = "WeaponPolymerOlive", "WeaponGunmetal", "WeaponBlued", "WeaponBolt", "WeaponScope"
    ZO = 0.060                          # 瞄准镜光轴=瞄准线(抬到从镜筒里看不见枪口制退器)
    RT = 0.0172 + 0.0094                # 机匣导轨顶面
    XE = 0.330                          # 目镜后端
    XL, EYE = 0.6285, 0.13              # 物镜片后表面、相机在它后面多远(在镜筒里面；近裁剪面10厘米，所以镜筒内壁看不见)
    with a.at((0, 0, BZ)):
        # ---- 枪托：一整块侧面轮廓，挖出枪管槽(枪管悬空)、托底镂空、护木两侧的长孔
        bx(a, 0.0, 0.018, -0.021, 0.021, -0.105, 0.020, "Rubber", bevel=0.005, seg=2)

        def stock_cut(t):
            t.cyl((0.585, 0, 0), (0.87, 0, 0), 0.0165, stock, seg=20, bevel=0)
            t.prism([(0.045, -0.085), (0.090, -0.085), (0.150, -0.050), (0.045, -0.050)], 0.1, stock, plane="xz", bevel=0)
            for x in (0.630, 0.695, 0.760):
                t.span(x, x + 0.042, -0.05, 0.05, -0.0340, -0.0255, stock, bevel=0)
        carve(a, stock, lambda t: t.prism([(0.016, 0.020), (0.090, 0.020), (0.095, 0.008), (0.285, 0.008), (0.300, 0.004), (0.345, 0.000), (0.360, -0.006), (0.600, -0.006), (0.605, -0.010),
                                           (0.830, -0.010), (0.840, -0.020), (0.836, -0.040), (0.520, -0.046), (0.365, -0.046), (0.350, -0.052), (0.345, -0.130), (0.300, -0.128),
                                           (0.288, -0.070), (0.270, -0.056), (0.200, -0.070), (0.110, -0.105), (0.016, -0.105)], 0.046, stock, plane="xz", bevel=0.007, seg=3), stock_cut, smooth=40.0)
        panel = [(0.300, -0.066), (0.336, -0.066), (0.334, -0.120), (0.309, -0.119)]
        p = 0.0016
        cells = [(i, j) for i in range(-30, 60) for j in range(-60, 30) if inside(panel, 0.300 + p * (i + j), -0.066 + p * (i - j))]
        for s in (-1, 1):
            checker(a, (0.300, s * 0.023, -0.066), (p, 0, p), (p, 0, -p), (0, s, 0), cells, 0.0007, stock)
        # 托腮板：两根钢柱撑起来，右侧一个锁紧旋钮
        a.prism([(-0.021, 0.018), (0.021, 0.018), (0.022, 0.024), (0.016, 0.030), (0.006, 0.032), (-0.006, 0.032), (-0.016, 0.030), (-0.022, 0.024)], 0.170, "WeaponPolymer", plane="yz", offset=0.190, bevel=0.003, seg=2)
        for x in (0.135, 0.245):
            zcyl(a, x, 0, 0.004, 0.020, 0.0045, steel, seg=14, bevel=0.0005)
        knob(a, (0.190, -0.0225, -0.004), (0, -1, 0), 0.0085, 0.0090, bl, n=14)

        # ---- 机匣(圆的)、枪机、拉机柄、导轨
        carve(a, gm, lambda t: t.cyl((0.385, 0, 0.002), (0.602, 0, 0.002), 0.0175, gm, seg=28, bevel=0.001),
              lambda t: t.span(0.495, 0.565, -0.03, -0.0060, 0.000, 0.0160, gm, bevel=0))
        xcyl(a, 0.390, 0.598, 0.0100, steel, z=0.002, seg=20, bevel=0.0005)                               # 枪机(抛壳窗里露出来)
        xl(a, [(0.360, 0), (0.360, 0.0095), (0.365, 0.0125), (0.387, 0.0138), (0.387, 0)], bl, z=0.002, seg=20)   # 枪机尾罩
        a.cyl((0.392, -0.0120, 0.002), (0.388, -0.0400, -0.0220), 0.0046, steel, r2=0.0040, seg=12, bevel=0.0005)   # 拉机柄
        a.sphere((0.3865, -0.0470, -0.0280), 0.0115, "WeaponPolymer", seg=18)
        bx(a, 0.366, 0.384, -0.0195, -0.0125, 0.0040, 0.0095, bl, bevel=0.001)                            # 保险
        rail(a, 0.392, 0.598, 0.0172, gm)
        # 扳机护圈、扳机、弹匣
        a.tube([(0.368, 0, -0.044), (0.372, 0, -0.072), (0.428, 0, -0.072), (0.438, 0, -0.044)], None, gm, flat=(0.016, 0.004), fillet=0.008)
        a.prism([(0.399, -0.044), (0.405, -0.044), (0.403, -0.056), (0.398, -0.066), (0.3955, -0.065), (0.399, -0.055)], 0.006, steel, plane="xz", bevel=0.001, seg=2)
        bx(a, 0.446, 0.500, -0.0115, 0.0115, -0.086, -0.040, bl, bevel=0.002, seg=2)
        bx(a, 0.442, 0.504, -0.0130, 0.0130, -0.0910, -0.0845, bl, bevel=0.0015)
        bx(a, 0.503, 0.511, -0.0060, 0.0060, -0.062, -0.047, bl, bevel=0.001)                             # 弹匣卡榫

        # ---- 重型枪管(六道减重凹槽)、枪口制退器
        def flutes(t):
            for k in range(6):
                q = TAU * (k + 0.5) / 6
                t.cyl((0.700, 0.0145 * math.cos(q), 0.0145 * math.sin(q)), (1.085, 0.0145 * math.cos(q), 0.0145 * math.sin(q)), 0.0035, bl, seg=10, bevel=0)
        carve(a, bl, lambda t: xl(t, [(0.598, 0), (0.598, 0.0150), (0.640, 0.0150), (0.660, 0.0135), (1.125, 0.0108), (1.125, 0)], bl, seg=30), flutes, smooth=40.0)
        xcyl(a, 1.104, 1.121, 0.0128, bl, seg=20, bevel=0.001)

        def brake_cut(t):
            t.cyl((1.126, 0, 0), (1.21, 0, 0), 0.0050, bl, seg=16, bevel=0)
            for x in (1.139, 1.158, 1.177):
                t.span(x, x + 0.0125, -0.03, 0.03, -0.0085, 0.0085, bl, bevel=0)
        carve(a, bl, lambda t: t.span(1.118, 1.200, -0.0155, 0.0155, -0.0120, 0.0120, bl, bevel=0.0035, seg=2), brake_cut, smooth=40.0)

        # ---- 两脚架(收起，腿朝前贴在枪管下面)
        bx(a, 0.768, 0.802, -0.0170, 0.0170, -0.0540, -0.0380, gm, bevel=0.002, seg=2)
        ycyl(a, 0.790, -0.0290, 0.0290, -0.0490, 0.0040, steel, seg=12, bevel=0.0006)
        for s in (-1, 1):
            a.cyl((0.790, s * 0.0225, -0.0490), (0.962, s * 0.0255, -0.0465), 0.0068, bl, seg=14, bevel=0.001)
            a.cyl((0.950, s * 0.0253, -0.0467), (0.966, s * 0.0256, -0.0464), 0.0088, gm, seg=14, bevel=0.0012)
            a.cyl((0.962, s * 0.0255, -0.0465), (1.034, s * 0.0268, -0.0455), 0.0052, steel, seg=12, bevel=0.0006)
            a.cyl((1.032, s * 0.0268, -0.0455), (1.052, s * 0.0271, -0.0452), 0.0078, "Rubber", seg=14, bevel=0.002)
        zcyl(a, 0.700, 0, -0.0480, -0.0400, 0.0034, steel, seg=10, bevel=0.0005)                           # 背带栓
        zcyl(a, 0.070, 0, -0.1120, -0.1040, 0.0034, steel, seg=10, bevel=0.0005)

        # ---- 瞄准镜。镜身一个空心车削件(从目镜到物镜是通的)，目镜口一圈橡胶
        xl(a, [(0.3415, 0.0182), (0.3415, 0.0215), (0.398, 0.0215), (0.405, 0.0200), (0.405, 0.0190), (0.424, 0.0190), (0.427, 0.0170), (0.475, 0.0170), (0.480, 0.0206), (0.510, 0.0206), (0.515, 0.0170), (0.560, 0.0170), (0.600, 0.0300),
               (0.638, 0.0300), (0.640, 0.0290), (0.640, 0.0272), (0.600, 0.0272), (0.560, 0.0152), (0.427, 0.0152), (0.400, 0.0182), (0.3415, 0.0182)], sc, z=ZO, seg=48)
        xl(a, [(XE, 0.0178), (XE, 0.0218), (XE + 0.002, 0.0230), (0.342, 0.0230), (0.343, 0.0222), (0.343, 0.0178), (XE, 0.0178)], "Rubber", z=ZO, seg=40)
        xcyl(a, 0.3480, 0.3496, 0.0183, "WeaponLens", z=ZO, seg=40, bevel=0)                              # 目镜片
        xcyl(a, 0.6285, 0.6305, 0.0273, "WeaponLensCoated", z=ZO, seg=40, bevel=0)                        # 物镜片
        knurl(a, 0.4055, 0.4235, 0.0212, sc, z=ZO, n=30, depth=0.0009, ri=0.0185)                         # 变倍环
        bx(a, 0.409, 0.420, -0.0030, 0.0030, ZO + 0.0200, ZO + 0.0262, sc, bevel=0.001)
        # 分划：物镜片后面1厘米 x=XR 的平面上(离相机12厘米)。左右下三根粗线从筒壁伸到离中心8毫米，中间细十字(0.07毫米)带密位短线
        XR, ret = XL - 0.010, "WeaponReticle"
        for s in (-1, 1):
            bx(a, XR - 0.00006, XR + 0.00006, s * 0.0080, s * 0.0274, ZO - 0.00030, ZO + 0.00030, ret, bevel=0)
        bx(a, XR - 0.00006, XR + 0.00006, -0.00030, 0.00030, ZO - 0.0274, ZO - 0.0080, ret, bevel=0)
        bx(a, XR - 0.00006, XR + 0.00006, -0.0080, 0.0080, ZO - 0.000035, ZO + 0.000035, ret, bevel=0)
        bx(a, XR - 0.00006, XR + 0.00006, -0.000035, 0.000035, ZO - 0.0080, ZO + 0.0274, ret, bevel=0)
        for k in (1, 2, 3, 4, 5, 6):
            for s in (-1, 1):
                bx(a, XR - 0.00006, XR + 0.00006, s * k * 0.0011 - 0.000035, s * k * 0.0011 + 0.000035, ZO - 0.00028, ZO + 0.00028, ret, bevel=0)
                bx(a, XR - 0.00006, XR + 0.00006, -0.00028, 0.00028, ZO + s * k * 0.0011 - 0.000035, ZO + s * k * 0.0011 + 0.000035, ret, bevel=0)
        # 三个旋钮装在镜筒中段鼓起的旋钮座上：上=高低，右=风偏，左=倍率
        knob(a, (0.495, 0, ZO + 0.0195), (0, 0, 1), 0.0125, 0.0200, sc, n=24, cap=steel)
        knob(a, (0.495, -0.0195, ZO), (0, -1, 0), 0.0125, 0.0180, sc, n=24, cap=steel)
        knob(a, (0.495, 0.0195, ZO), (0, 1, 0), 0.0145, 0.0160, sc, n=28)
        # 两个镜环：环体 + 底座夹导轨 + 两侧耳朵上各两颗螺丝
        for x0 in (0.438, 0.530):
            xl(a, [(x0, 0.0172), (x0, 0.0206), (x0 + 0.0012, 0.0218), (x0 + 0.0148, 0.0218), (x0 + 0.016, 0.0206), (x0 + 0.016, 0.0172)], gm, z=ZO, seg=32)
            bx(a, x0, x0 + 0.016, -0.0135, 0.0135, RT - 0.0047, ZO - 0.0150, gm, bevel=0.0012)
            ycyl(a, x0 + 0.008, 0.0125, 0.0175, RT - 0.0005, 0.0042, bl, seg=12, bevel=0.0006)
            for s in (-1, 1):
                bx(a, x0 + 0.0015, x0 + 0.0145, s * 0.0205, s * 0.0275, ZO - 0.0032, ZO + 0.0032, gm, bevel=0.001)
                for dx in (0.0045, 0.0115):
                    zcyl(a, x0 + dx, s * 0.0245, ZO + 0.0028, ZO + 0.0056, 0.0019, steel, seg=8, bevel=0.0004)

        a.socket("muzzle", (1.200, 0, 0))
        a.socket("sight", (XL - EYE, 0, ZO))
        a.socket("grip", (0.322, 0, -0.092))
        a.hit(0.0, 1.200, -0.025, 0.025, -0.130, 0.085)


# ------------------------------------------------------------------ 火箭筒、火箭弹
@prop("SM_Weapon_Rpg", "sample_static", keep_origin=True, nanite=False)   # Sample mod 的武器：导入到它自己的插件(/Sample/Model)
def rpg(a):
    """单兵火箭筒(自己设计)：两头通的发射筒、喇叭形尾喷口、带环槽的隔热木护套、击发握把和后握把。
    光学瞄具装在左侧支架上(橡胶眼罩，镜筒里有带距离刻度的分划)；机械瞄具(后表尺、前准星)折叠着趴在筒顶。原点在尾喷口端面中心。"""
    held(a)
    tube, wood, bl, steel, sc = "WeaponBlued", "Walnut", "WeaponGunmetal", "WeaponBolt", "WeaponOlive"
    YS, ZS = 0.058, 0.078               # 光学瞄具光轴(在筒的左上方)=瞄准线
    XE = 0.330                          # 眼罩后端
    XL, EYE = 0.478, 0.13               # 物镜片后表面、相机在它后面多远
    # ---- 发射筒：尾喷口(喇叭) -> 喉部 -> 膨胀室 -> 前筒 -> 筒口加强圈
    xl(a, [(0.000, 0.0400), (0.000, 0.0435), (0.004, 0.0450), (0.010, 0.0450), (0.120, 0.0265), (0.150, 0.0265), (0.185, 0.0330), (0.330, 0.0330), (0.365, 0.0260), (0.936, 0.0260),
           (0.938, 0.0288), (0.948, 0.0288), (0.950, 0.0275), (0.950, 0.0215), (0.365, 0.0215), (0.330, 0.0290), (0.185, 0.0290), (0.150, 0.0225), (0.120, 0.0225), (0.004, 0.0400), (0.000, 0.0400)], tube, seg=48)
    for x0, x1, r in ((0.128, 0.142, 0.0295), (0.700, 0.712, 0.0288)):                                    # 加强箍(没有内壁，套在筒外)
        xl(a, [(x0, r - 0.0028), (x0, r - 0.0008), (x0 + 0.0008, r), (x1 - 0.0008, r), (x1, r - 0.0008), (x1, r - 0.0028)], bl, seg=40)
    # ---- 隔热木护套：一圈圈环槽，两头各一道钢箍
    prof = [(0.395, 0.0262), (0.395, 0.0305), (0.399, 0.0325)]
    for k in range(9):
        x = 0.472 + k * 0.0165
        prof += [(x, 0.0325), (x + 0.0015, 0.0308), (x + 0.0045, 0.0308), (x + 0.0060, 0.0325)]
    prof += [(0.636, 0.0325), (0.640, 0.0305), (0.640, 0.0262)]
    xl(a, prof, wood, seg=40)
    for x0 in (0.452, 0.622):
        xl(a, [(x0, 0.0327), (x0, 0.0342), (x0 + 0.001, 0.0352), (x0 + 0.011, 0.0352), (x0 + 0.012, 0.0342), (x0 + 0.012, 0.0327)], bl, seg=40)
        bx(a, x0 + 0.001, x0 + 0.011, -0.0050, 0.0050, -0.0420, -0.0330, bl, bevel=0.0012)                # 箍的锁紧耳
        ycyl(a, x0 + 0.006, -0.0075, 0.0075, -0.0385, 0.0022, steel, seg=8, bevel=0.0004)
    # ---- 击发机构和握把
    bx(a, 0.340, 0.452, -0.0125, 0.0125, -0.0540, -0.0200, bl, bevel=0.003, seg=2)
    a.prism([(0.366, -0.048), (0.408, -0.048), (0.400, -0.152), (0.358, -0.147)], 0.030, wood, plane="xz", bevel=0.006, seg=3, grain="z")
    panel = [(0.3715, -0.062), (0.4015, -0.062), (0.3945, -0.140), (0.3655, -0.137)]
    p = 0.0017
    cells = [(i, j) for i in range(-30, 70) for j in range(-70, 30) if inside(panel, 0.3715 + p * (i + j), -0.062 + p * (i - j))]
    for s in (-1, 1):
        checker(a, (0.3715, s * 0.015, -0.062), (p, 0, p), (p, 0, -p), (0, s, 0), cells, 0.0007, wood)
    a.tube([(0.402, 0, -0.088), (0.444, 0, -0.088), (0.444, 0, -0.050)], None, bl, flat=(0.014, 0.0035), fillet=0.009)
    a.prism([(0.418, -0.052), (0.424, -0.052), (0.422, -0.064), (0.417, -0.075), (0.4145, -0.074), (0.418, -0.063)], 0.006, steel, plane="xz", bevel=0.001, seg=2)
    bx(a, 0.330, 0.343, -0.0050, 0.0050, -0.0440, -0.0260, steel, bevel=0.0015)                           # 击锤
    ycyl(a, 0.352, -0.0125, -0.0165, -0.0340, 0.0045, steel, seg=12, bevel=0.0008)                        # 保险钮(右)
    # 后握把：木柄 + 抱箍
    xl(a, [(0.246, 0.0332), (0.246, 0.0350), (0.248, 0.0362), (0.280, 0.0362), (0.282, 0.0350), (0.282, 0.0332)], bl, seg=40)
    a.cyl((0.266, 0, -0.030), (0.262, 0, -0.050), 0.0150, bl, seg=18, bevel=0.0015)
    a.cyl((0.2625, 0, -0.048), (0.2545, 0, -0.142), 0.0165, wood, r2=0.0150, seg=20, bevel=0.004)
    # 背带环(左侧)
    for x in (0.060, 0.800):
        r = 0.0355 if x < 0.1 else 0.0260
        bx(a, x - 0.008, x + 0.008, r - 0.0030, r + 0.0030, -0.0050, 0.0050, bl, bevel=0.0012)
        a.tube([(x - 0.006, r + 0.002, 0), (x - 0.006, r + 0.013, 0), (x + 0.006, r + 0.013, 0), (x + 0.006, r + 0.002, 0)], 0.0015, steel, seg=8, fillet=0.004)

    # ---- 机械瞄具(折叠)：后表尺在护套后面，放倒朝前；前准星在筒前段，放倒朝后
    bx(a, 0.368, 0.394, -0.0095, 0.0095, 0.0235, 0.0345, bl, bevel=0.0015)
    ycyl(a, 0.388, -0.0120, 0.0120, 0.0310, 0.0024, steel, seg=10, bevel=0.0005)
    carve(a, bl, lambda t: t.span(0.390, 0.446, -0.0050, 0.0050, 0.0318, 0.0362, bl, bevel=0.0008, seg=1),
          lambda t: (t.span(0.404, 0.432, -0.0018, 0.0018, 0.03, 0.05, bl, bevel=0), t.span(0.440, 0.45, -0.0012, 0.0012, 0.0345, 0.05, bl, bevel=0)))
    bx(a, 0.412, 0.420, -0.0070, 0.0070, 0.0340, 0.0385, steel, bevel=0.0008)                             # 表尺游标
    bx(a, 0.716, 0.742, -0.0095, 0.0095, 0.0235, 0.0345, bl, bevel=0.0015)
    ycyl(a, 0.722, -0.0120, 0.0120, 0.0310, 0.0024, steel, seg=10, bevel=0.0005)
    bx(a, 0.664, 0.720, -0.0030, 0.0030, 0.0252, 0.0298, bl, bevel=0.0008)
    for s in (-1, 1):
        bx(a, 0.660, 0.672, s * 0.0030, s * 0.0070, 0.0250, 0.0330, bl, bevel=0.0008)
    xcyl(a, 0.652, 0.666, 0.0011, steel, z=0.0290, seg=8, bevel=0.0003)

    # ---- 光学瞄具：左侧燕尾座 + 立臂 + 抱箍，镜筒是通的
    bx(a, 0.404, 0.466, 0.0290, 0.0400, -0.0130, 0.0130, bl, bevel=0.002, seg=2)
    bx(a, 0.418, 0.452, 0.0370, 0.0470, 0.0050, ZS - 0.0200, bl, bevel=0.002)
    bx(a, 0.414, 0.456, 0.0400, YS + 0.0130, ZS - 0.0260, ZS - 0.0172, bl, bevel=0.002)
    knob(a, (0.435, 0.0395, -0.0020), (0, 1, 0), 0.0080, 0.0100, bl, n=14)                                # 座的锁紧旋钮
    xl(a, [(0.3545, 0.0162), (0.3545, 0.0195), (0.372, 0.0195), (0.376, 0.0185), (0.455, 0.0185), (0.462, 0.0215), (0.486, 0.0215), (0.488, 0.0205), (0.488, 0.0188),
           (0.470, 0.0188), (0.455, 0.0162), (0.3545, 0.0162)], sc, y=YS, z=ZS, seg=40)
    xl(a, [(XE, 0.0186), (XE, 0.0228), (XE + 0.004, 0.0238), (XE + 0.020, 0.0212), (XE + 0.026, 0.0200), (XE + 0.026, 0.0158), (XE + 0.006, 0.0186), (XE, 0.0186)], "Rubber", y=YS, z=ZS, seg=40)
    xcyl(a, 0.3600, 0.3616, 0.0163, "WeaponLens", y=YS, z=ZS, seg=40, bevel=0)
    xcyl(a, 0.4780, 0.4798, 0.0189, "WeaponLensCoated", y=YS, z=ZS, seg=40, bevel=0)
    knob(a, (0.416, YS, ZS + 0.0180), (0, 0, 1), 0.0085, 0.0100, sc, n=16, cap=steel)                     # 距离(高低)手轮
    knob(a, (0.416, YS + 0.0180, ZS), (0, 1, 0), 0.0085, 0.0100, sc, n=16, cap=steel)                     # 方向手轮
    bx(a, 0.426, 0.446, YS - 0.0070, YS + 0.0070, ZS + 0.0170, ZS + 0.0250, sc, bevel=0.002)              # 照明电池盒
    xl(a, [(XL - EYE + 0.1015, 0.0164), (XL - EYE + 0.1015, 0.0183), (XL - EYE + 0.1021, 0.0183), (XL - EYE + 0.1021, 0.0164), (XL - EYE + 0.1015, 0.0164)], sc, y=YS, z=ZS, seg=40)   # 近裁剪面切开筒壁处埋的挡圈(在筒壁里面)
    # 分划(物镜片后面1厘米 x=XR 的平面，离相机12厘米)：竖线、带刻度的横线，下面四道越来越短的距离横线，每道旁边几个小方点当数字；左右两根粗线伸到筒壁
    XR, ret, w = XL - 0.010, "WeaponReticle", 0.00006
    rb = lambda y0, y1, z0, z1: bx(a, XR - 0.00006, XR + 0.00006, YS + y0, YS + y1, ZS + z0, ZS + z1, ret, bevel=0)
    rb(-w, w, -0.0135, 0.0045)
    rb(-0.0075, 0.0075, -w, w)
    for k in range(1, 6):
        for s in (-1, 1):
            rb(s * k * 0.0014 - w, s * k * 0.0014 + w, -0.0005, 0.0005)
    for n, (dz, half) in enumerate(((-0.0030, 0.0046), (-0.0060, 0.0036), (-0.0090, 0.0026), (-0.0120, 0.0016)), 1):
        rb(-half, half, dz - w * 1.2, dz + w * 1.2)
        for d in range(n):
            rb(half + 0.0006 + d * 0.0007, half + 0.0010 + d * 0.0007, dz - 0.0002, dz + 0.0002)
    for s in (-1, 1):
        rb(s * 0.0090, s * 0.0186, -0.00030, 0.00030)

    a.socket("muzzle", (0.950, 0, 0))
    a.socket("sight", (XL - EYE, YS, ZS))
    a.socket("grip", (0.383, 0, -0.100))
    a.hit(0.0, 0.950, -0.036, 0.040, -0.100, 0.045)


@prop("SM_Weapon_RpgRocket", "sample_static", keep_origin=True)
def rpg_rocket(a):
    """火箭弹：引信、锥形战斗部(带一圈铜色带)、发动机段(前端一圈喷口座)、尾杆上折叠着的四片尾翼、尾部助推药筒。弹头朝+X，原点在几何中心。"""
    held(a)
    ol, dk, steel = "WeaponOlive", "SteelDark", "Steel"
    xl(a, [(0.296, 0), (0.296, 0.0112), (0.330, 0.0096), (0.343, 0.0062), (0.349, 0.0028), (0.350, 0)], steel, seg=36)            # 引信
    xl(a, [(0.300, 0.0066), (0.300, 0.0122), (0.306, 0.0122), (0.306, 0.0066)], "Brass", seg=28)
    # 战斗部：后锥、圆柱段、前锥；色带和弹体是并排的几圈，不叠在一起
    xl(a, [(-0.004, 0), (-0.004, 0.0215), (0.050, 0.0425), (0.064, 0.0425)], ol, seg=48)
    xl(a, [(0.064, 0.0425), (0.074, 0.0425)], "Copper", seg=48)
    xl(a, [(0.074, 0.0425), (0.112, 0.0425), (0.298, 0.0114), (0.298, 0)], ol, seg=48)
    # 发动机段
    xl(a, [(-0.152, 0), (-0.152, 0.0195), (-0.034, 0.0195), (-0.030, 0.0245), (-0.010, 0.0245), (-0.006, 0.0205), (0.004, 0.0205), (0.004, 0)], dk, seg=40)
    for k in range(6):                                                                                    # 六个斜喷口
        q = TAU * k / 6
        a.cyl((-0.026, 0.0205 * math.cos(q), 0.0205 * math.sin(q)), (-0.040, 0.0265 * math.cos(q), 0.0265 * math.sin(q)), 0.0042, steel, seg=10, bevel=0.0008)
    # 尾杆、折叠尾翼(四片贴着尾杆朝前收拢)、助推药筒、尾部涡轮
    xl(a, [(-0.262, 0), (-0.262, 0.0120), (-0.150, 0.0120), (-0.150, 0)], steel, seg=24)
    for k in range(4):
        with a.at(rot=(45 + 90 * k, 0, 0)):
            bx(a, -0.256, -0.158, -0.0085, 0.0085, 0.0125, 0.0158, dk, bevel=0.0008)
            bx(a, -0.262, -0.250, -0.0050, 0.0050, 0.0105, 0.0185, steel, bevel=0.0010)                   # 翼根铰座
    xl(a, [(-0.340, 0), (-0.340, 0.0150), (-0.336, 0.0188), (-0.300, 0.0188)], ol, seg=32)
    xl(a, [(-0.300, 0.0188), (-0.292, 0.0188)], "Copper", seg=32)
    xl(a, [(-0.292, 0.0188), (-0.266, 0.0188), (-0.262, 0.0160), (-0.262, 0)], ol, seg=32)
    xl(a, [(-0.350, 0), (-0.350, 0.0070), (-0.346, 0.0100), (-0.339, 0.0100), (-0.339, 0)], steel, seg=16)
    for k in range(6):
        with a.at(rot=(60 * k, 0, 0)):
            a.box((-0.3445, 0, 0.0125), (0.008, 0.0016, 0.0060), steel, bevel=0.0004, seg=1, rot=(0, 0, 25))   # 涡轮叶片
    a.hit(-0.350, 0.350, -0.0425, 0.0425, -0.0425, 0.0425)


# ------------------------------------------------------------------ 手雷、烟雾弹
def pineapple(a, ra, rb, cols, rows, mat, core=0.90, gap=0.16, lat=62.0, sub=2):
    """格纹弹体：椭球芯 + 一块块凸起的格子(格子之间的槽深 ra*(1-core))。"""
    P = lambda u, v, s: Vector((ra * s * math.cos(v) * math.cos(u), ra * s * math.cos(v) * math.sin(u), rb * s * math.sin(v)))
    a.sphere((0, 0, 0), 1.0, mat, seg=28, scale=(ra * core, ra * core, rb * core))
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    v0, dv, du = math.radians(-lat), math.radians(2 * lat) / rows, TAU / cols
    for i in range(cols):
        for j in range(rows):
            ua, va = (i + (0.5 if j % 2 else 0.0)) * du, v0 + j * dv
            top = [[bm.verts.new(P(ua + du * (gap / 2 + (1 - gap) * p / sub), va + dv * (gap / 2 + (1 - gap) * q / sub), 1.0)) for p in range(sub + 1)] for q in range(sub + 1)]
            base = [[bm.verts.new(P(ua + du * (0.03 + 0.94 * p / sub), va + dv * (0.03 + 0.94 * q / sub), core * 0.985)) for p in range(sub + 1)] for q in range(sub + 1)]
            for q in range(sub):
                for p in range(sub):
                    bm.faces.new([top[q][p], top[q][p + 1], top[q + 1][p + 1], top[q + 1][p]])
            edge = [(0, p) for p in range(sub)] + [(q, sub) for q in range(sub)] + [(sub, sub - p) for p in range(sub)] + [(sub - q, 0) for q in range(sub)]
            for k in range(len(edge)):
                (q0, p0), (q1, p1) = edge[k], edge[(k + 1) % len(edge)]
                bm.faces.new([base[q0][p0], base[q1][p1], top[q1][p1], top[q0][p0]])
    bm.normal_update()
    for f in bm.faces:
        if f.normal.dot(f.calc_center_median()) < 0:
            f.normal_flip()
        for l in f.loops:
            c = l.vert.co
            l[uv].uv = (math.atan2(c.y, c.x) * ra, c.z)
    a.merge(bm, mat, 28.0)


def fuze(a, z0, lever, ring_y=1):
    """手雷/烟雾弹顶上的引信：螺纹座、引信体、击发机构、保险销和拉环；保险握片沿lever这条折线从顶上弯下来(离弹体2毫米以上)。"""
    zcyl(a, 0, 0, z0 - 0.002, z0 + 0.008, 0.0115, "Galvanized", seg=20, bevel=0.0012)
    knurl(a, z0 + 0.007, z0 + 0.012, 0.0125, "Galvanized", n=12, depth=0.0010, axis="z")
    zcyl(a, 0, 0, z0 + 0.011, z0 + 0.026, 0.0085, "Alu", seg=18, bevel=0.0012)
    bx(a, -0.0080, 0.0095, -0.0065, 0.0065, z0 + 0.024, z0 + 0.0315, "Alu", bevel=0.0015)
    a.tube([(x, 0, z0 + z) for x, z in lever], None, "WeaponOlive", flat=(0.0150, 0.0018), fillet=0.007)
    ycyl(a, 0.0030, -0.0095, 0.0125, z0 + 0.0275, 0.0011, "Steel", seg=8, bevel=0.0003)                   # 保险销
    c = Vector((0.0030, ring_y * 0.0235, z0 + 0.0220))
    a.tube([c + Vector((0, 0.0120 * math.cos(TAU * k / 20), 0.0120 * math.sin(TAU * k / 20))) for k in range(20)], 0.0011, "Steel", seg=8, closed=True)   # 拉环


@prop("SM_Weapon_Grenade", "weapon", keep_origin=True)
def grenade(a):
    """破片手雷：带格纹的椭圆弹体、引信、保险握片、拉环。竖着放，原点在弹体轴线上、整体高度的中点。"""
    held(a)
    ra, rb, ol = 0.0290, 0.0400, "WeaponOlive"
    with a.at((0, 0, -0.0165)):
        pineapple(a, ra, rb, 10, 7, ol)
        c, s = lambda d: math.cos(math.radians(d)), lambda d: math.sin(math.radians(d))
        a.lathe([(0, -rb * 0.985), (ra * c(76) * 0.99, -rb * s(76) * 0.99), (ra * c(64), -rb * s(64)), (ra * 0.86 * c(58), -rb * 0.86 * s(58))], ol, seg=28)   # 底
        a.lathe([(ra * 0.86 * c(58), rb * 0.86 * s(58)), (ra * c(63), rb * s(63)), (0.0122, rb * s(68)), (0.0118, rb + 0.0030), (0, rb + 0.0030)], ol, seg=28)   # 肩和颈
        zcyl(a, 0, 0, -rb - 0.0020, -rb + 0.0030, 0.0080, "Galvanized", seg=14, bevel=0.0010)             # 底塞
        fuze(a, rb + 0.0030, [(-0.0050, 0.0325), (0.0120, 0.0325), (0.0210, 0.0120), (0.0285, -0.0200), (0.0322, -0.0450)])
    a.hit(-0.030, 0.036, -0.030, 0.037, -0.059, 0.059)


def band(a, r, z0, z1, mat, seg=56, ink=None, inked=()):
    """罐身上的一圈(没有上下盖，和上下相邻的圈拼起来)。inked里的格子换成ink材质：色带、印字都是这样镶进去的，不是贴片。"""
    for m, ks in ((mat, [k for k in range(seg) if k not in inked]), (ink, [k for k in range(seg) if k in inked])):
        if not ks:
            continue
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        for k in ks:
            q = [(TAU * k / seg, z0), (TAU * (k + 1) / seg, z0), (TAU * (k + 1) / seg, z1), (TAU * k / seg, z1)]
            f = bm.faces.new([bm.verts.new((r * math.cos(t), r * math.sin(t), z)) for t, z in q])
            for l, (t, z) in zip(f.loops, q):
                l[uv].uv = (t * r, z)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
        a.merge(bm, m, 60.0)


@prop("SM_Weapon_SmokeGrenade", "weapon", keep_origin=True)
def smoke_grenade(a):
    """烟雾弹：圆柱罐体(黄色带、两行"印字"都是镶在罐身里的格子)、上下卷边、顶盖四个出烟孔和底盖五个出烟孔、引信握片拉环。竖着放，原点在罐体轴线上、整体高度的中点。"""
    held(a)
    R, H, body, ink = 0.0310, 0.1150, "WeaponSmokeBody", "Black"
    with a.at((0, 0, -0.0740)):
        def holes(z0, n, rr, hr, centre):
            def cut(t):
                for k in range(n):
                    q = TAU * (k + 0.5) / n
                    t.cyl((rr * math.cos(q), rr * math.sin(q), z0 - 0.01), (rr * math.cos(q), rr * math.sin(q), z0 + 0.02), hr, body, seg=12, bevel=0)
                if centre:
                    t.cyl((0, 0, z0 - 0.01), (0, 0, z0 + 0.02), 0.0050, body, seg=12, bevel=0)
            return cut
        carve(a, "Galvanized", lambda t: t.cyl((0, 0, 0), (0, 0, 0.0040), R, body, seg=56, bevel=0.0012), holes(0, 4, 0.0170, 0.0040, True), smooth=40.0)        # 底盖
        carve(a, "Galvanized", lambda t: t.cyl((0, 0, H - 0.0040), (0, 0, H), R, body, seg=56, bevel=0.0012), holes(H - 0.004, 4, 0.0200, 0.0045, False), smooth=40.0)   # 顶盖
        zcyl(a, 0, 0, 0.0022, H - 0.0022, R - 0.0020, ink, seg=28, bevel=0.0005)                          # 里面的药柱(从出烟孔里看见的黑)
        for z0 in (0.0040, H - 0.0075):                                                                   # 卷边
            a.lathe([(R, z0), (R + 0.0013, z0 + 0.0008), (R + 0.0013, z0 + 0.0027), (R, z0 + 0.0035)], "Galvanized", seg=56)
        word = lambda spans: {k for k0, k1 in spans for k in range(k0, k1)}
        band(a, R, 0.0075, 0.0300, body)
        band(a, R, 0.0300, 0.0390, "MetalYellow")
        band(a, R, 0.0390, 0.0600, body)
        band(a, R, 0.0600, 0.0660, body, ink=ink, inked=word(((30, 33), (34, 36), (37, 41), (42, 43), (44, 48), (49, 51))))
        band(a, R, 0.0660, 0.0715, body)
        band(a, R, 0.0715, 0.0755, body, ink=ink, inked=word(((31, 35), (36, 37), (38, 40), (41, 45), (46, 50))))
        band(a, R, 0.0755, 0.0810, body)
        band(a, R, 0.0810, 0.0850, body, ink=ink, inked=word(((33, 36), (37, 42), (43, 45), (46, 48))))
        band(a, R, 0.0850, H - 0.0075, body)
        fuze(a, H, [(-0.0050, 0.0325), (0.0180, 0.0325), (0.0350, 0.0120), (0.0362, -0.0150), (0.0362, -0.0600)], ring_y=-1)
    a.hit(-0.032, 0.038, -0.037, 0.032, -0.074, 0.074)


# ------------------------------------------------------------------ 相机
def screen(a, x, y, z, w, h, uv):
    """朝-X的一块屏幕画面(图集Screens里的一个矩形 uv=(u0,v0,u1,v1)，V向下)。"""
    u0, v0, u1, v1 = uv
    bm = bmesh.new()
    lay = bm.loops.layers.uv.new("UVMap")
    f = bm.faces.new([bm.verts.new(p) for p in ((x, y + w / 2, z - h / 2), (x, y - w / 2, z - h / 2), (x, y - w / 2, z + h / 2), (x, y + w / 2, z + h / 2))])
    for l, c in zip(f.loops, ((u0, v1), (u1, v1), (u1, v0), (u0, v0))):
        l[lay].uv = c
    a.merge(bm, "Screen", 180.0)


@prop("SM_Weapon_Camera", "weapon", keep_origin=True, nanite=False)
def camera(a):
    """单反相机：机身、橡胶握把(右手边)、镜头(变焦环/对焦环/前镜片)、取景器和眼罩、热靴、快门和拨盘、背面屏幕、背带环。
    镜头朝+X，原点在机身背面中心。只有 muzzle 插槽(镜头前端)；相机靠自己的界面取景，没有 sight。"""
    held(a)
    body, rub, steel = "WeaponPolymer", "WeaponGrip", "Steel"
    LY, LZ = 0.006, -0.004              # 镜头光轴
    a.box((0.029, 0, -0.0045), (0.058, 0.136, 0.089), body, bevel=0.006, seg=3)                           # 机身
    a.prism([(-0.027, 0.034), (0.027, 0.034), (0.019, 0.062), (-0.019, 0.062)], 0.058, body, plane="yz", offset=0.033, bevel=0.004, seg=2)   # 五棱镜罩
    bx(a, 0.016, 0.040, -0.0105, 0.0105, 0.0605, 0.0640, steel, bevel=0.0006)                             # 热靴
    for s in (-1, 1):
        bx(a, 0.016, 0.040, s * 0.0070, s * 0.0105, 0.0630, 0.0668, steel, bevel=0.0005)
    # 取景器：橡胶眼罩中间开窗，里面一块厚镜片
    carve(a, "Rubber", lambda t: t.span(-0.012, 0.003, -0.0170, 0.0170, 0.0330, 0.0590, "Rubber", bevel=0.004, seg=2),
          lambda t: t.span(-0.02, 0.01, -0.0090, 0.0090, 0.0400, 0.0520, "Rubber", bevel=0))
    bx(a, -0.0060, 0.0060, -0.0092, 0.0092, 0.0398, 0.0522, "WeaponLensDark", bevel=0)
    # 背面屏幕：四根边框凸出3毫米，画面嵌在框里(离机身背面2.2毫米，后面没有同向的面)
    for y0, y1, z0, z1 in ((-0.026, 0.050, 0.011, 0.015), (-0.026, 0.050, -0.039, -0.035), (0.046, 0.050, -0.035, 0.011), (-0.026, -0.022, -0.035, 0.011)):
        bx(a, -0.0032, 0.002, y0, y1, z0, z1, "PlasticBlack", bevel=0.0006)
    screen(a, -0.0022, 0.012, -0.012, 0.069, 0.047, (0.698, 0.489, 0.835, 0.582))
    # 背面按键：拨轮 + 中间确认键，四个小圆键，拇指垫
    a.cyl((0.001, -0.046, -0.022), (-0.0030, -0.046, -0.022), 0.0115, body, seg=24, bevel=0.0008)
    a.cyl((0.0, -0.046, -0.022), (-0.0054, -0.046, -0.022), 0.0042, "PlasticGrey", seg=14, bevel=0.0008)
    for y, z in ((-0.036, 0.004), (-0.054, 0.004), (-0.036, 0.021), (0.058, 0.026), (0.058, 0.000), (0.058, -0.026)):
        a.cyl((0.001, y, z), (-0.0026, y, z), 0.0034, "PlasticGrey", seg=12, bevel=0.0008)
    bx(a, -0.0045, 0.002, -0.0665, -0.0500, 0.0080, 0.0320, rub, bevel=0.0025, seg=2)
    # 握把和快门
    a.prism([(0.050, -0.068), (0.050, -0.034), (0.080, -0.038), (0.090, -0.049), (0.088, -0.063), (0.076, -0.0695)], 0.084, rub, plane="xy", offset=-0.007, bevel=0.006, seg=3)
    zcyl(a, 0.078, -0.054, 0.0330, 0.0378, 0.0078, body, seg=20, bevel=0.0010)
    zcyl(a, 0.078, -0.054, 0.0370, 0.0402, 0.0050, steel, seg=16, bevel=0.0010)
    knob(a, (0.030, 0.046, 0.0395), (0, 0, 1), 0.0118, 0.0115, body, n=24)                                # 模式拨盘
    knob(a, (0.026, -0.040, 0.0395), (0, 0, 1), 0.0090, 0.0085, body, n=20)                               # 指令拨盘
    bx(a, 0.0445, 0.0520, -0.0150, 0.0150, 0.0400, 0.0460, body, bevel=0.002)                             # 机顶闪光灯盖前沿
    for s in (-1, 1):                                                                                     # 背带环
        bx(a, 0.024, 0.034, s * 0.0670, s * 0.0725, 0.0240, 0.0340, steel, bevel=0.0012)
        a.tube([(0.029, s * 0.0725, 0.0310), (0.029, s * 0.0840, 0.0215), (0.029, s * 0.0840, 0.0405)], 0.0011, steel, seg=8, closed=True, fillet=0.002)
    xcyl(a, 0.0575, 0.0625, 0.0055, body, y=0.050, z=-0.014, seg=14, bevel=0.0010)                        # 镜头释放钮
    xcyl(a, 0.0575, 0.0605, 0.0032, "PlasticGrey", y=-0.026, z=0.028, seg=12, bevel=0.0006)               # 对焦辅助灯
    # 镜头：卡口环、镜筒(前端凹进去)、变焦环、金线、对焦环、前镜片
    xcyl(a, 0.0570, 0.0645, 0.0345, "Chrome", y=LY, z=LZ, seg=48, bevel=0.0010)
    xl(a, [(0.060, 0), (0.060, 0.0325), (0.148, 0.0325), (0.150, 0.0345), (0.159, 0.0345), (0.160, 0.0335), (0.160, 0.0312), (0.1515, 0.0300), (0.1500, 0.0300), (0.1500, 0)], body, y=LY, z=LZ, seg=48)
    knurl(a, 0.076, 0.106, 0.0368, "Rubber", y=LY, z=LZ, n=44, depth=0.0013, ri=0.0318)
    xl(a, [(0.1115, 0.0327), (0.1115, 0.0340), (0.1120, 0.0346), (0.1140, 0.0346), (0.1145, 0.0340), (0.1145, 0.0327)], "Gold", y=LY, z=LZ, seg=48)
    knurl(a, 0.121, 0.141, 0.0358, "Rubber", y=LY, z=LZ, n=60, depth=0.0008, ri=0.0318)
    bx(a, 0.0660, 0.0735, LY + 0.0300, LY + 0.0355, LZ - 0.0060, LZ + 0.0060, "PlasticGrey", bevel=0.0010)   # 对焦模式开关
    xl(a, [(0.1500, 0.0300), (0.1515, 0.0296), (0.1545, 0.0240), (0.1562, 0.0140), (0.1568, 0)], "WeaponLensDark", y=LY, z=LZ, seg=40)

    a.socket("muzzle", (0.160, LY, LZ))
    a.hit(0.0, 0.160, -0.068, 0.068, -0.049, 0.062)
