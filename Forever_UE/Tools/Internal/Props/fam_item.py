# 物品掉在地上/摆在货架上时显示的模型(Source/Basic/player/asset_*.cpp 的 assetPath)：汉堡、生牛肉、麦捆、书、两种服装、木板箱、四种子弹盒。
# 真实尺寸，原点在包围盒底面中心，每件一个贴身的碰撞盒(带翻开硬盖的另加一块斜的)。武器类物品直接用 fam_weapon.py 的模型。
# 不叠层：色带是把墙板分段换颜色(并排镶嵌)；带印刷的标签做成至少凸出 2 毫米的实体块，印刷面就是块的顶面(plaque)；
# 肉上的脂肪纹是半埋的圆条。检查：TH=0.0015 ONLY=<名字> ../bpy_env/Scripts/python.exe coplanar.py -- fam_item
import math

import bmesh
from mathutils import Matrix, Quaternion, Vector, noise

import flib
from flib import rounded_rect
from props import prop

TAU = 2 * math.pi
UP = Vector((0, 0, 1))


# ------------------------------------------------------------------ 公用件
def lerp(p, q, t):
    return p + (q - p) * t


def smooth01(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def crop(tile, s0, t0, s1, t1):
    """图集里一格的一部分(0~1，t从上往下)，登记成新的格子名，给 picture/plaque 用。"""
    name = "%s@%g,%g,%g,%g" % (tile, s0, t0, s1, t1)
    if name not in flib.PRINTS:
        atlas, u0, v0, u1, v1 = flib.PRINTS[tile]
        flib.PRINTS[name] = [atlas, u0 + (u1 - u0) * s0, v0 + (v1 - v0) * t0, u0 + (u1 - u0) * s1, v0 + (v1 - v0) * t1]
    return name


def tile_uv(tile):
    """(s,t)∈0~1(t=0是图的上沿) -> 图集UV。"""
    _, u0, v0, u1, v1 = flib.PRINTS[tile]
    return lambda s, t: (u0 + (u1 - u0) * s, v0 + (v1 - v0) * t)


def loft(a, rings, mat, closed=False, caps=True, smooth=40.0):
    """一串等点数的环连成皮(同 fam_yard 的 loft)。closed=首尾相接；caps=两头封口。"""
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
                l[uv].uv = (l.vert.co.x + l.vert.co.z + ou, l.vert.co.y + ov)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    if not closed and not caps:                                 # 敞口的皮：看第一圈面是否背离第一环的中心
        bm.faces.ensure_lookup_table()
        f = bm.faces[0]
        c = sum((v.co for v in vs[0]), Vector()) / n
        if f.normal.dot(f.calc_center_median() - c) < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
    a.merge(bm, mat, smooth)


def sheet(a, grid, mat, thick=0.0008, wrap=False, flip=False, smooth=60.0, uvs=None):
    """点阵 grid[j][i] 做成有厚度的薄片(正面+沿法线退 thick 的背面+四周封边)。正面法线 = i方向 × j方向(flip 取反)。
    wrap=i方向首尾相接；thick=0 只出正面；uvs(i,j)->图集UV(否则按xy平铺)。"""
    nj, ni = len(grid), len(grid[0])
    P = [[Vector(p) for p in row] for row in grid]

    def nrm(i, j):
        ia, ib = ((i - 1) % ni, (i + 1) % ni) if wrap else (max(i - 1, 0), min(i + 1, ni - 1))
        n = (P[j][ib] - P[j][ia]).cross(P[min(j + 1, nj - 1)][i] - P[max(j - 1, 0)][i])
        n = n.normalized() if n.length > 1e-12 else Vector((0, 0, 1))
        return -n if flip else n
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    o = (a.rnd.uniform(0, 7), a.rnd.uniform(0, 7))
    top = [[bm.verts.new(P[j][i]) for i in range(ni)] for j in range(nj)]
    bot = [[bm.verts.new(P[j][i] - nrm(i, j) * thick) for i in range(ni)] for j in range(nj)] if thick else None

    def face(vs, keys):
        f = bm.faces.new(vs)
        for l, (i, j) in zip(f.loops, keys):
            l[uv].uv = uvs(i, j) if uvs else (l.vert.co.x + o[0], l.vert.co.y + o[1])
    cols = ni if wrap else ni - 1
    for j in range(nj - 1):
        for i in range(cols):
            i2 = (i + 1) % ni
            q = [(i, j), (i2, j), (i2, j + 1), (i, j + 1)]
            if flip:
                q = q[::-1]
            face([top[y][x] for x, y in q], q)
            if bot:
                face([bot[y][x] for x, y in q[::-1]], q[::-1])
    if bot:
        for j in (0, nj - 1):
            for i in range(cols):
                i2 = (i + 1) % ni
                face([top[j][i], top[j][i2], bot[j][i2], bot[j][i]], [(i, j), (i2, j), (i2, j), (i, j)])
        if not wrap:
            for i in (0, ni - 1):
                for j in range(nj - 1):
                    face([top[j][i], top[j + 1][i], bot[j + 1][i], bot[j][i]], [(i, j), (i, j + 1), (i, j + 1), (i, j)])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.normal_update()
    a.merge(bm, mat, smooth)


def revolve(a, prof, mat, seg=28, center=(0, 0, 0), amp=0.0, freq=3.0, seed=None, smooth=60.0):
    """车削(profile同 flib.lathe)，半径随方向角起伏一点；同一个 seed 的几次调用起伏一致，接得上。"""
    seed = seed or Vector((a.rnd.uniform(0, 50), a.rnd.uniform(0, 50), 0))
    k = [1 + amp * noise.noise(Vector((math.cos(TAU * i / seg), math.sin(TAU * i / seg), 0)) * freq + seed) for i in range(seg)]
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    rows = []
    for r, z in prof:
        rows.append([bm.verts.new((0, 0, z))] if r < 1e-6 else [bm.verts.new((r * k[i] * math.cos(TAU * i / seg), r * k[i] * math.sin(TAU * i / seg), z)) for i in range(seg)])
    o = (a.rnd.uniform(0, 7), a.rnd.uniform(0, 7))
    for A, B in zip(rows, rows[1:]):
        if len(A) == 1 and len(B) == 1:
            continue
        for i in range(seg):
            j = (i + 1) % seg
            vs = [A[0], B[j], B[i]] if len(A) == 1 else [A[i], A[j], B[0]] if len(B) == 1 else [A[i], A[j], B[j], B[i]]
            f = bm.faces.new(vs)
            for l in f.loops:
                l[uv].uv = (l.vert.co.x + o[0], l.vert.co.y + l.vert.co.z + o[1])
    bm.normal_update()
    a.merge(bm, mat, smooth, Matrix.Translation(center))


def seeds(a, items, mat, size=(0.0044, 0.0024, 0.0013)):
    """芝麻：items=[(位置, 法向, 朝向角)]，每粒一个压扁的八面体，一次成网。"""
    L, W, H = size
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for p, n, ang in items:
        p, n = Vector(p), Vector(n).normalized()
        t = Quaternion(n, ang) @ n.orthogonal().normalized()
        s = n.cross(t)
        v = [bm.verts.new(q) for q in (p + t * L / 2, p + s * W / 2, p - t * L * 0.35, p - s * W / 2, p + n * H, p - n * H * 0.4)]
        for i in range(4):
            j = (i + 1) % 4
            for f in (bm.faces.new([v[i], v[j], v[4]]), bm.faces.new([v[j], v[i], v[5]])):
                for l in f.loops:
                    l[uv].uv = (l.vert.co.x * 3, l.vert.co.y * 3)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, 180.0)


def plaque(a, tile, center, width, height, thick, face="+z", mat="PlasticWhite", spin=0.0):
    """带印刷的实体块：五面盒(没有顶)+顶上一张图，图下面没有同向的面(不叠层)。center=印刷面中心；
    朝上时图的上沿指向-X(同 flib.picture)，spin=绕面法线再转多少度。"""
    m = Matrix.Translation(center) @ Matrix.Rotation(math.radians(spin), 4, flib.dirvec(face)) @ flib.facing(face)
    a.xf.append(a.xf[-1] @ m)
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    bmesh.ops.scale(bm, vec=(thick, width, height), verts=bm.verts)
    bmesh.ops.translate(bm, vec=(-thick / 2, 0, 0), verts=bm.verts)
    bm.normal_update()
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if f.normal.x > 0.9], context="FACES")
    a.box_uv(bm, "y")
    a.merge(bm, mat, 30.0)
    a.picture(tile, (0, 0, 0), width, height)
    a.xf.pop()


def rivet(a, p, normal, r=0.004, mat="Steel"):
    """铆钉头：六边的矮圆顶。"""
    a.lathe([(r, 0), (r * 0.75, r * 0.45), (0, r * 0.6)], mat, seg=6, matrix=flib.frame(Vector(p), Vector(normal)), smooth=60, rings=False)


def folded(a, mat, w, d, t, res=0.045):
    """叠好的一件上衣(两层软垫+前面折边的卷)，领口朝-X，折边朝+X，底在z=0。"""
    a.cushion((0, 0, t * 0.27), (d, w, t * 0.54), mat, puff=0.002, round_=0.008, wrinkle=0.002, res=res)
    a.cushion((-0.003, 0, t * 0.74), (d - 0.006, w - 0.004, t * 0.54), mat, puff=0.003, round_=0.008, wrinkle=0.0025, res=res)
    a.cyl((d / 2 - 0.013, -w / 2 + 0.004, t / 2), (d / 2 - 0.013, w / 2 - 0.004, t / 2), t * 0.49, mat, seg=12, bevel=0.005)


def collar_ring(a, cx, z, mat, rs, sx=0.75, n=16):
    """领圈：一圈拱起来的罗纹/领座。rs=[(半径, 相对z)]从外到里。"""
    loft(a, [[Vector((cx + r * sx * math.cos(TAU * q / n), r * math.sin(TAU * q / n), z + dz)) for q in range(n)] for r, dz in rs], mat, False, False, smooth=70)


# ------------------------------------------------------------------ 汉堡
@prop("SM_Item_Burger", "item")
def burger(a):
    """汉堡：油纸上，底面包、生菜、肉饼、芝士(四角垂下)、番茄片、芝麻面包顶。"""
    sd = Vector((a.rnd.uniform(0, 50), a.rnd.uniform(0, 50), 0))
    S, n = 0.100, 16

    def ph(x, y):                                               # 油纸：汉堡底下是平的，外面有褶，四角翘起
        k = smooth01((math.hypot(x, y) - 0.050) / 0.035)
        return 0.0009 + k * (0.0018 + 0.0016 * noise.noise(Vector((x * 34, y * 34, 0)) + sd)) + 0.016 * (abs(x) / S * abs(y) / S) ** 2
    with a.at(rot=(0, 0, 12)):
        sheet(a, [[(lerp(-S, S, i / n), lerp(-S, S, j / n), ph(lerp(-S, S, i / n), lerp(-S, S, j / n))) for i in range(n + 1)] for j in range(n + 1)], "ItemPaper", 0.0009)
    z = 0.0011
    revolve(a, [(0, 0), (0.044, 0), (0.050, 0.003), (0.053, 0.009), (0.052, 0.015), (0.049, 0.018)], "Bread", 32, (0, 0, z), 0.02, 2.0, sd)       # 底面包
    revolve(a, [(0.049, 0.018), (0.030, 0.0185), (0, 0.0185)], "ItemBunCrumb", 32, (0, 0, z), 0.02, 2.0, sd)
    zl, N, grid = z + 0.0218, 48, []                            # 生菜：一圈波浪边
    for j, r in enumerate((0.030, 0.045, 0.057, 0.066)):
        f, row = j / 3, []
        for i in range(N):
            t = TAU * i / N
            rr = r * (1 + 0.07 * f * noise.noise(Vector((math.cos(t) * 2.5, math.sin(t) * 2.5, 3)) + sd))
            zz = zl + f ** 1.6 * (0.0034 * math.sin(9 * t + 1.3 * j) + 0.0018 * math.sin(17 * t)) - 0.0035 * f * f
            row.append((rr * math.cos(t), rr * math.sin(t), zz))
        grid.append(row)
    sheet(a, grid, "Lettuce", 0.0012, wrap=True, flip=True)
    zp = z + 0.0238                                             # 肉饼
    revolve(a, [(0, 0), (0.046, 0), (0.0525, 0.003), (0.054, 0.0065), (0.0525, 0.010), (0.046, 0.013), (0, 0.0134)], "ItemPatty", 28, (0, 0, zp), 0.045, 4.0, smooth=70)
    zc = zp + 0.0159                                            # 芝士片：方的，超出肉饼的四角顺着边垂下去
    c, m, rb, rho, fmax = 0.049, 12, 0.052, 0.006, 1.2
    grid = []
    for j in range(m + 1):
        row = []
        for i in range(m + 1):
            x, y = lerp(-c, c, i / m), lerp(-c, c, j / m)
            r, dz = math.hypot(x, y), 0.0
            if r > rb:
                s = r - rb
                f = min(s / rho, fmax)
                r2 = rb + rho * math.sin(f) + (s - rho * f) * math.cos(fmax)
                dz = rho * (1 - math.cos(f)) + (s - rho * f) * math.sin(fmax)
                x, y = x * r2 / r, y * r2 / r
            row.append((x, y, zc - dz))
        grid.append(row)
    with a.at(rot=(0, 0, 28)):
        sheet(a, grid, "Cheese", 0.0022)
    zt = zc + 0.0006                                            # 番茄片：三片互相搭着，各自斜一点
    for k in range(3):
        t = TAU * k / 3 + 0.5
        with a.at((0.022 * math.cos(t), 0.022 * math.sin(t), zt + 0.0022), (0, 0, math.degrees(t))):
            with a.at(rot=(0, 3, 0)):
                revolve(a, [(0, 0), (0.031, 0), (0.034, 0.0015), (0.034, 0.0045), (0.031, 0.006), (0, 0.006)], "Tomato", 20, amp=0.02)
    zb, Rd, Hd = zt + 0.0108, 0.056, 0.030                      # 面包顶

    def dome(t):
        return Rd * math.cos(t) ** 0.8, 0.005 + Hd * math.sin(t) ** 0.9
    revolve(a, [(0, 0), (0.030, 0), (Rd - 0.006, 0)], "ItemBunCrumb", 32, (0, 0, zb), 0.008, 2.0, sd)
    revolve(a, [(Rd - 0.006, 0)] + [dome(math.pi / 2 * k / 9) for k in range(9)] + [(0, 0.005 + Hd)], "Bread", 32, (0, 0, zb), 0.008, 2.0, sd, smooth=80)
    items = []
    for i in range(54):                                         # 芝麻
        rf = 0.10 + 0.82 * math.sqrt((i + 0.5) / 54)
        t = math.acos(min(1.0, rf ** 1.25))
        ang = i * 2.39996 + a.rnd.uniform(-0.25, 0.25)
        r, h = dome(t)
        (r1, h1), (r2, h2) = dome(max(t - 1e-3, 0.0)), dome(min(t + 1e-3, math.pi / 2))
        nr, nz = h2 - h1, r1 - r2
        items.append(((r * math.cos(ang), r * math.sin(ang), zb + h), (nr * math.cos(ang), nr * math.sin(ang), nz), a.rnd.uniform(0, TAU)))
    seeds(a, items, "ItemSesame")
    a.hit(-0.058, 0.058, -0.058, 0.058, 0, zb + 0.005 + Hd)


# ------------------------------------------------------------------ 生牛肉
@prop("SM_Item_Beef", "item")
def beef(a):
    """一盒生牛肉：发泡托盘、两块带脂肪边和脂肪纹的牛排、中间一道黑纸腰封上贴价签和条码。"""
    W, L = 0.150, 0.225                                         # X, Y
    rings = []
    for inset, z in ((0.018, 0.0), (0.014, 0.002), (0.004, 0.021), (0.0, 0.023), (0.0, 0.0255), (0.0015, 0.0265), (0.006, 0.0265), (0.008, 0.0245), (0.017, 0.006), (0.020, 0.0045)):
        rings.append([(x, y, z) for x, y in rounded_rect(W - 2 * inset, L - 2 * inset, max(0.024 - inset, 0.005), 4)])
    loft(a, rings, "ItemFoamTray", smooth=50)
    zf, n = 0.0048, 28
    for cx, cy, rx, ry, top, arc, lean in ((0.002, -0.049, 0.046, 0.040, 0.0215, (3, 15), -0.4), (-0.003, 0.050, 0.047, 0.038, 0.0195, (15, 27), 0.5)):
        sd = Vector((a.rnd.uniform(0, 50), a.rnd.uniform(0, 50), 0))
        ks = [1 + 0.09 * noise.noise(Vector((math.cos(TAU * k / n), math.sin(TAU * k / n), 0)) * 1.7 + sd) for k in range(n)]
        out = [(rx * ks[k] * math.cos(TAU * k / n), ry * ks[k] * math.sin(TAU * k / n)) for k in range(n)]
        prof = ((0.90, zf), (0.975, zf + 0.002), (1.0, zf + 0.005), (1.0, top - 0.004), (0.975, top - 0.0012), (0.93, top), (0.5, top + 0.0008))
        loft(a, [[(cx + x * s, cy + y * s, z) for x, y in out] for s, z in prof], "ItemBeef", smooth=75)
        half = (top - zf) / 2                                   # 脂肪边：沿半圈轮廓的一条粗圆条，比肉面高出一点
        fs = 1 - (half - 0.0022) / min(rx, ry)
        a.tube([(cx + out[k % n][0] * fs, cy + out[k % n][1] * fs, zf + half + 0.0005) for k in range(arc[0], arc[1] + 1)], half + 0.0005, "ItemBeefFat", seg=12, smooth=80)
        for i in range(6):                                      # 脂肪纹：半埋在肉面里的细圆条
            off = (i - 2.5) * 0.0125 + a.rnd.uniform(-0.003, 0.003)
            ang = lean + a.rnd.uniform(-0.3, 0.3)
            d, p, ph0, pts = Vector((math.cos(ang), math.sin(ang), 0)), Vector((-math.sin(ang), math.cos(ang), 0)), a.rnd.uniform(0, 6), []
            for j in range(9):
                u = (j / 8 - 0.5) * 2 * max(rx, ry)
                q = d * u + p * (off + 0.003 * math.sin(u * 90 + ph0))
                kk = ks[int(round(math.atan2(q.y / ry, q.x / rx) / TAU * n)) % n]
                if (q.x / (rx * kk)) ** 2 + (q.y / (ry * kk)) ** 2 < 0.50:
                    pts.append((cx + q.x, cy + q.y, top + 0.0002))
                elif len(pts) >= 2:
                    break
                else:
                    pts = []
            if len(pts) >= 2:
                a.tube(pts, 0.0014, "ItemBeefFat", seg=8, smooth=80)
    y0, y1, zt = -0.030, 0.030, 0.0268                          # 腰封：盖过托盘中间，两边挂下去
    a.span(-W / 2 - 0.0016, W / 2 + 0.0016, y0, y1, zt, zt + 0.002, "ItemCardBlack", bevel=0.0003, seg=1)
    for s in (-1, 1):
        a.span(*sorted((s * (W / 2 + 0.0004), s * (W / 2 + 0.0016))), y0, y1, 0.004, zt, "ItemCardBlack", bevel=0.0003, seg=1)
    zb = zt + 0.002
    plaque(a, crop("Goods/price0", 0.0, 0.0, 0.25, 1.0), (-0.034, 0, zb + 0.002), 0.036, 0.036, 0.002)
    plaque(a, crop("Goods/label", 0.05, 0.45, 0.95, 0.93), (0.010, 0, zb + 0.002), 0.048, 0.017, 0.002)
    a.cyl((0.047, 0, zb), (0.047, 0, zb + 0.0022), 0.011, "Gold", seg=16, bevel=0.0006)
    a.hit(-W / 2, W / 2, -L / 2, L / 2, 0, zb)


# ------------------------------------------------------------------ 麦捆
@prop("SM_Item_Wheat", "item")
def wheat(a):
    """一捆麦子：平放，根端朝-X、麦穗朝+X，中间三道草绳扎紧，两头散开。"""
    rnd = a.rnd
    N, SR, LIFT = 52, 0.0024, 0.0065
    XB, XT, XN = -0.33, -0.06, 0.13                             # 根端、扎口、穗颈
    RB, RT, RH = 0.048, 0.028, 0.080

    def station(R, q, rho, phi, lift=0.0):
        return R * rho * math.cos(phi), R * q * (rho * math.sin(phi) + 1) + SR + lift
    lines, ears = {"ItemStraw": [], "ItemStrawPale": []}, []
    for i in range(N):
        rho = rnd.uniform(0.86, 1.0) if i % 5 else rnd.uniform(0.25, 0.7)
        phi = TAU * ((i * 0.381966) % 1.0)
        yb, zb = station(RB, 0.78, rho, phi)
        yt, zt = station(RT, 0.92, rho, phi, LIFT)
        yn, zn = station(RH * rnd.uniform(0.75, 1.15), 0.62, rho, phi + rnd.uniform(-0.15, 0.15))
        P = [Vector((XB + rnd.uniform(-0.02, 0.012), yb, zb)), Vector((XT, yt, zt)), Vector((XN + rnd.uniform(-0.035, 0.05), yn, max(zn, 0.0095)))]
        lines[rnd.choice(sorted(lines))].append(P)
        d = ((P[2] - P[1]).normalized() + Vector((0.6, 0, 0))).normalized()
        tip = P[2] + d * rnd.uniform(0.085, 0.110)
        tip.z = max(tip.z - rnd.uniform(0.0, 0.012), 0.0095)
        ears.append((P[2], tip, rnd.uniform(0.0078, 0.0094)))
    for mat in sorted(lines):                                   # 麦秆：三棱的细条，一种颜色一次成网
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        for P in lines[mat]:
            tw = rnd.uniform(0, TAU)
            rows = [[bm.verts.new(p + Vector((0, SR * math.cos(tw + TAU * k / 3), SR * math.sin(tw + TAU * k / 3)))) for k in range(3)] for p in P]
            for A, B in zip(rows, rows[1:]):
                for k in range(3):
                    bm.faces.new([A[k], A[(k + 1) % 3], B[(k + 1) % 3], B[k]])
            bm.faces.new(rows[0])
            bm.faces.new(rows[-1])
        for f in bm.faces:
            for l in f.loops:
                l[uv].uv = (l.vert.co.x, l.vert.co.y + l.vert.co.z)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        a.merge(bm, mat, 180.0)
    bm, awn = bmesh.new(), bmesh.new()                          # 麦穗：四棱的纺锤，一节宽一节窄；每穗几根芒
    uv, uva = bm.loops.layers.uv.new("UVMap"), awn.loops.layers.uv.new("UVMap")
    WF = (0.45, 0.85, 1.0, 1.0, 0.9, 0.72, 0.45)
    for p0, p1, w in ears:
        ax = p1 - p0
        length = ax.length
        ax.normalize()
        u = ax.cross(UP)
        u = Quaternion(ax, rnd.uniform(-0.6, 0.6)) @ (u.normalized() if u.length > 1e-4 else Vector((0, 1, 0)))
        v = ax.cross(u)
        rows = []
        for k, f in enumerate(WF):
            c = p0 + ax * (length * k / len(WF))
            s = 0.22 if k % 2 else -0.22
            wu, wv = w * f * (1 + s), w * f * 0.66 * (1 - s)
            rows.append([bm.verts.new(c + u * wu), bm.verts.new(c + v * wv), bm.verts.new(c - u * wu), bm.verts.new(c - v * wv)])
        tipv, base = bm.verts.new(p1), bm.verts.new(p0 - ax * 0.004)
        for A, B in zip(rows, rows[1:]):
            for k in range(4):
                bm.faces.new([A[k], A[(k + 1) % 4], B[(k + 1) % 4], B[k]])
        for k in range(4):
            bm.faces.new([rows[-1][k], rows[-1][(k + 1) % 4], tipv])
            bm.faces.new([rows[0][(k + 1) % 4], rows[0][k], base])
        for k in range(1, 7):
            side = u if k % 2 else -u
            o = rows[k][0 if k % 2 else 2].co.copy()
            t = o + (ax + side * rnd.uniform(0.18, 0.42) + v * rnd.uniform(-0.2, 0.2)).normalized() * rnd.uniform(0.045, 0.07)
            t.z = max(t.z, 0.001)
            for sgn in (1, -1):
                off = v * 0.0003 * sgn
                f = awn.faces.new([awn.verts.new(x + off) for x in (o + ax * 0.0011, o - ax * 0.0011, t)])
                f.normal_update()
                if f.normal.dot(off) < 0:
                    f.normal_flip()
    for b, layer in ((bm, uv), (awn, uva)):
        for f in b.faces:
            for l in f.loops:
                l[layer].uv = (l.vert.co.x, l.vert.co.y + l.vert.co.z)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, "ItemWheatEar", 180.0)
    awn.normal_update()
    a.merge(awn, "ItemStrawPale", 180.0)
    rings = []                                                  # 捆芯：挡住秆缝
    for x, R, q, full, lift in ((XB + 0.035, RB * 0.80, 0.78, RB, 0.0), (XT, RT * 0.84, 0.92, RT, LIFT), (0.05, RH * 0.38, 0.75, lerp(RT, RH, 0.58), 0.0)):
        rings.append([(x, R * math.cos(TAU * k / 10), R * q * math.sin(TAU * k / 10) + full * q + SR + lift) for k in range(10)])
    loft(a, rings, "ItemStrawDark", smooth=80)
    Rw, zc = RT + 0.0038, RT * 0.92 + SR + LIFT                 # 草绳三道 + 绳结和两个绳头
    for i, dx in enumerate((-0.007, 0.0, 0.007)):
        a.tube([(XT + dx + 0.003 * math.sin(TAU * k / 14 + i), Rw * math.cos(TAU * k / 14), Rw * 0.92 * math.sin(TAU * k / 14) + zc) for k in range(14)], 0.0027, "ItemTwine", seg=6, closed=True, smooth=80)
    ztop = zc + Rw * 0.92
    a.sphere((XT, 0.004, ztop + 0.002), 0.0055, "ItemTwine", seg=8, scale=(1.2, 1, 0.7))
    for s in (-1, 1):
        a.tube([(XT, 0.004, ztop + 0.002), (XT + s * 0.022, 0.016, ztop + 0.006), (XT + s * 0.044, 0.026 + 0.004 * s, ztop - 0.010)], 0.0022, "ItemTwine", seg=5, fillet=0.01)
    for x, y, zl, dy, length in ((-0.20, 0.02, 0.066, 0.35, 0.17), (-0.12, -0.02, 0.061, -0.4, 0.15), (0.00, 0.025, 0.076, 0.5, 0.14), (0.04, -0.03, 0.085, -0.3, 0.16)):     # 几片干叶
        a.leaf((x, y, zl), (1, dy, 0.35), length, 0.012, "LeafDry", droop=0.6, seg=3)
    a.hit(-0.35, 0.26, -0.075, 0.075, 0, 0.095)


# ------------------------------------------------------------------ 书
@prop("SM_Item_Book", "item")
def book(a):
    """精装书平放，封面朝上(从+X看是正的)，书脊在-Y：封面略大于书页，书口有纸张条纹，圆脊，黄铜包角，书签带。"""
    H, Wd, T, bt = 0.212, 0.180, 0.042, 0.004                  # X, Y, Z, 封面板厚
    ys, yf, hinge = -Wd / 2 + 0.010, Wd / 2, 0.017
    a.span(-H / 2, H / 2, ys, yf, 0, bt, "LacNavy", bevel=0.0012, seg=1)                                    # 封底
    a.span(-H / 2, H / 2, ys, ys + hinge, T - bt, T, "ItemBookSpine", bevel=0.001, seg=1)                   # 封面靠书脊的一条皮
    pw = yf - (ys + hinge)
    plaque(a, "Books/cover2", (0, ys + hinge + pw / 2, T), pw, H, bt, "+z", "LacNavy")                      # 封面板：顶面就是封面画
    ns, sp = 12, tile_uv("Books/spine6")                        # 圆脊：外面是图集里的一条书脊
    grid = [[(lerp(-H / 2, H / 2, i / 2), ys - 0.010 * math.sin(math.pi * j / ns), T / 2 - T / 2 * math.cos(math.pi * j / ns)) for i in range(3)] for j in range(ns + 1)]
    sheet(a, grid, "PrintBooks", 0.0025, uvs=lambda i, j: sp(j / ns, i / 2), smooth=50)
    x0, x1, z0, z1, m = -H / 2 + 0.004, H / 2 - 0.004, bt, T - bt, 8                                         # 书页：书口往里凹一点
    fore = [(yf - 0.005 - 0.003 * (1 - (2 * k / m - 1) ** 2), lerp(z0, z1, k / m)) for k in range(m + 1)]
    back = [(ys + 0.003 - 0.007 * math.sin(math.pi * k / m), lerp(z1, z0, k / m)) for k in range(m + 1)]
    ymin, ymax, pg = ys - 0.004, yf - 0.005, tile_uv("Books/pages")
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    for x, want in ((x0, -1), (x1, 1)):
        f = bm.faces.new([bm.verts.new((x, y, z)) for y, z in fore + back])
        f.normal_update()
        if f.normal.x * want < 0:
            f.normal_flip()
        for l in f.loops:
            l[uv].uv = pg((l.vert.co.y - ymin) / (ymax - ymin), 1 - (l.vert.co.z - z0) / (z1 - z0))
    for k in range(m):
        (ya, za), (yb, zb) = fore[k], fore[k + 1]
        f = bm.faces.new([bm.verts.new((x0, ya, za)), bm.verts.new((x1, ya, za)), bm.verts.new((x1, yb, zb)), bm.verts.new((x0, yb, zb))])
        f.normal_update()
        if f.normal.y < 0:
            f.normal_flip()
        for l in f.loops:
            l[uv].uv = pg((l.vert.co.x - x0) / (x1 - x0), 1 - (l.vert.co.z - z0) / (z1 - z0))
    bm.normal_update()
    a.merge(bm, "PrintBooks", 30.0)
    for s in (-1, 1):
        a.cyl((s * (H / 2 - 0.002), ys - 0.0015, bt + 0.001), (s * (H / 2 - 0.002), ys - 0.0015, T - bt - 0.001), 0.0022, "LinenRed", seg=8, bevel=0.0005)   # 堵头布
        cx, cy = s * (H / 2 + 0.002), yf + 0.002                # 黄铜包角：比封面板边和板面都高出 2 毫米
        a.prism([(cx, cy), (cx - s * 0.026, cy), (cx, cy - 0.026)], 0.008, "Brass", plane="xy", offset=T - 0.002, bevel=0.0008, seg=1)
    a.tube([(x1 - 0.012, 0.010, T * 0.55), (H / 2 + 0.003, 0.011, T * 0.52), (H / 2 + 0.010, 0.014, 0.012), (H / 2 + 0.017, 0.018, 0.0014), (H / 2 + 0.030, 0.024, 0.0014)],
           None, "ItemSilkRed", flat=(0.007, 0.0008), fillet=0.006)                                         # 书签带
    a.hit(-H / 2, H / 2, -Wd / 2, Wd / 2, 0, T)


# ------------------------------------------------------------------ 平价服装
@prop("SM_Item_ClothesCheap", "item")
def clothes_cheap(a):
    """平价服装：一摞三件叠好的(底下灰色针织卫衣、中间红T恤、上面蓝T恤带罗纹圆领)，领口挂一张吊牌价签。"""
    with a.at((0, 0, 0)):
        folded(a, "KnitGrey", 0.27, 0.32, 0.044)
    with a.at((0.004, -0.005, 0.044), (0, 0, 4)):
        folded(a, "CottonRed", 0.255, 0.305, 0.032)
    w, d, t = 0.25, 0.30, 0.032
    with a.at((-0.003, 0.004, 0.076), (0, 0, -5)):
        folded(a, "CottonBlue", w, d, t, res=0.035)
        cx = -d / 2 + 0.050
        collar_ring(a, cx, t, "CottonBlue", ((0.052, -0.004), (0.046, 0.010), (0.041, 0.012), (0.036, 0.009), (0.032, -0.004)))
        a.box((cx - 0.026, 0, t + 0.0005), (0.010, 0.022, 0.005), "LinenWhite", bevel=0.001, seg=1)        # 后领的洗标
        with a.at((0.035, 0.060, t + 0.0058), (7, -3, 24)):     # 吊牌：牛皮纸头(带铜扣眼)+价签，斜搭在衣服上
            plaque(a, crop("Goods/price1", 0.0, 0.0, 0.25, 1.0), (0.007, 0, 0), 0.036, 0.036, 0.0012, "+z", "ItemCardKraft")
            a.box((-0.018, 0, -0.0006), (0.014, 0.036, 0.0012), "ItemCardKraft", bevel=0)
            a.cyl((-0.019, 0, -0.0012), (-0.019, 0, 0.002), 0.0032, "Brass", seg=8, bevel=0.0004)
        a.tube([(0.016, 0.052, t + 0.006), (-0.02, 0.050, t + 0.010), (-0.058, 0.040, t + 0.011)], 0.0007, "LinenWhite", seg=4, fillet=0.02)
    a.hit(-0.165, 0.165, -0.14, 0.14, 0, 0.108)


# ------------------------------------------------------------------ 高档服装
@prop("SM_Item_ClothesLuxury", "item")
def clothes_luxury(a):
    """高档服装：打开的扁礼盒(藏青+金边)，衬纸里叠着一件白衬衫，系着藏青金条纹领带；盒盖(金丝带蝴蝶结)斜靠在盒子后面。"""
    L, W, H, tk = 0.340, 0.250, 0.055, 0.004                    # Y, X, Z
    box, gold = "ItemGiftBox", "Gold"
    a.span(-W / 2, W / 2, -L / 2, L / 2, 0, tk, box, bevel=0.001, seg=1)
    for s in (-1, 1):
        a.span(*sorted((s * W / 2, s * (W / 2 - tk))), -L / 2, L / 2, tk, H - 0.004, box, bevel=0.0008, seg=1)
        a.span(-W / 2 + tk, W / 2 - tk, *sorted((s * L / 2, s * (L / 2 - tk))), tk, H - 0.004, box, bevel=0.0008, seg=1)
        a.span(*sorted((s * (W / 2 + 0.0005), s * (W / 2 - tk - 0.0005))), -L / 2 - 0.0005, L / 2 + 0.0005, H - 0.004, H, gold, bevel=0.0008, seg=1)   # 盒口金边
        a.span(-W / 2 + tk + 0.0005, W / 2 - tk - 0.0005, *sorted((s * (L / 2 + 0.0005), s * (L / 2 - tk - 0.0005))), H - 0.004, H, gold, bevel=0.0008, seg=1)
    zf = tk + 0.002                                             # 衬纸：铺在盒底，两头翻出盒沿
    half = [(0.0, zf), (0.06, zf + 0.0008), (0.12, zf), (L / 2 - 0.014, zf + 0.001), (L / 2 - 0.0085, zf + 0.008), (L / 2 - 0.0072, zf + 0.025), (L / 2 - 0.007, H - 0.004),
            (L / 2 - 0.006, H + 0.0025), (L / 2 - 0.001, H + 0.0045), (L / 2 + 0.004, H + 0.003), (L / 2 + 0.0065, H - 0.008), (L / 2 + 0.0075, H - 0.022), (L / 2 + 0.010, H - 0.034)]
    prof = [(-y, z) for y, z in reversed(half[1:])] + half
    sd, nx, grid = Vector((a.rnd.uniform(0, 50), a.rnd.uniform(0, 50), 0)), 8, []
    for j, (y, z) in enumerate(prof):
        free = 1.0 if abs(y) > L / 2 - 0.004 else 0.4
        row = []
        for i in range(nx + 1):
            x = lerp(-0.100, 0.100, i / nx) * (1 + 0.05 * noise.noise(Vector((j * 0.7, 0, 5)) + sd))
            k = noise.noise(Vector((x * 30, j * 0.9, 0)) + sd)
            row.append((x, y + 0.0007 * free * k, z + 0.0008 * free * noise.noise(Vector((x * 30, j * 0.9, 7)) + sd)))
        grid.append(row)
    sheet(a, grid, "ItemTissue", 0.0008)
    w, d, t = 0.290, 0.215, 0.034                               # 衬衫
    with a.at((0, 0, tk + 0.0045)):
        folded(a, "CottonWhite", w, d, t, res=0.035)
        zt, cx = t * 1.01, -d / 2 + 0.048
        collar_ring(a, cx, zt, "CottonWhite", ((0.050, -0.003), (0.046, 0.010), (0.042, 0.015), (0.037, 0.013), (0.034, -0.003)), sx=0.72, n=20)   # 领座
        for s in (-1, 1):                                       # 两片领尖
            a.prism([(cx + 0.034, s * 0.003), (cx + 0.068, s * 0.034), (cx + 0.028, s * 0.058), (cx - 0.002, s * 0.050), (cx + 0.004, s * 0.036)], 0.004, "CottonWhite", plane="xy", offset=zt + 0.004, bevel=0.0012, seg=1)
        a.prism([(cx + 0.034, -0.013), (cx + 0.034, 0.013), (cx + 0.058, 0.009), (cx + 0.058, -0.009)], 0.010, "ItemSilkNavy", plane="xy", offset=zt + 0.006, bevel=0.003)   # 领带结
        xa, xe, sl = cx + 0.056, d / 2 - 0.030, 0.012           # 领带：一段藏青一段金，斜着的分界(并排镶嵌出条纹)

        def wid(x):
            return lerp(0.020, 0.062, (x - xa) / (xe - xa))
        cuts, x = [(xa, xa)], xa
        for k in range(8):
            x += (xe - xa - 4 * 0.005) / 5 if k % 2 == 0 else 0.005
            cuts.append((x - sl / 2, x + sl / 2))
        cuts.append((xe, xe))
        for k, ((l0, r0), (l1, r1)) in enumerate(zip(cuts, cuts[1:])):
            a.prism([(l0, wid(l0) / 2), (l1, wid(l1) / 2), (r1, -wid(r1) / 2), (r0, -wid(r0) / 2)], 0.0055, gold if k % 2 else "ItemSilkNavy", plane="xy", offset=zt + 0.00075, bevel=0.0005, seg=1)
        a.prism([(xe, 0.031), (xe + 0.024, 0), (xe, -0.031)], 0.0055, "ItemSilkNavy", plane="xy", offset=zt + 0.00075, bevel=0.0005, seg=1)
        a.box((0.050, 0.092, zt + 0.0005), (0.055, 0.075, 0.006), "CottonWhite", bevel=0.002)               # 翻上来的袖口 + 金袖扣
        a.cyl((0.050, 0.078, zt + 0.0035), (0.050, 0.078, zt + 0.0065), 0.006, gold, seg=12, bevel=0.001)
    Wl, Ll, D, beta = W + 0.010, L + 0.010, 0.028, 80.0         # 盒盖：下沿着地，正面(丝带那面)靠在盒子后沿上
    X0 = -W / 2 - 0.002 - H / math.tan(math.radians(beta))
    with a.at((X0, 0, 0), (0, -beta, 0)):                       # 局部：x沿盖面往上，z=0是盖子正面(朝-z)，盖里朝+z
        xa, xb, ya, yb = Wl * 0.62 - 0.011, Wl * 0.62 + 0.011, -0.070, -0.048
        for i, (p, q) in enumerate(((0, xa), (xa, xb), (xb, Wl))):
            for j, (r, s) in enumerate(((-Ll / 2, ya), (ya, yb), (yb, Ll / 2))):
                ribbon = i == 1 or j == 1
                a.span(p, q, r, s, -0.0006 if ribbon else 0.0, 0.002, gold if ribbon else box, bevel=0.0004 if ribbon else 0, seg=1)
        a.span(tk, Wl - tk, -Ll / 2 + tk, Ll / 2 - tk, 0.002, 0.004, "ItemGiftLining", bevel=0)             # 内衬
        for p, q in ((0, tk), (Wl - tk, Wl)):
            a.span(p, q, -Ll / 2, Ll / 2, 0.002, D, box, bevel=0.0008, seg=1)
        for r, s in ((-Ll / 2, -Ll / 2 + tk), (Ll / 2 - tk, Ll / 2)):
            a.span(tk, Wl - tk, r, s, 0.002, D, box, bevel=0.0008, seg=1)
        a.cyl((Wl / 2, 0, 0.004), (Wl / 2, 0, 0.007), 0.032, gold, seg=24, bevel=0.001)                     # 内衬上的金色徽章
        a.cyl((Wl / 2, 0, 0.007), (Wl / 2, 0, 0.009), 0.020, box, seg=20, bevel=0.0008)
        xc, yc = Wl * 0.62, (ya + yb) / 2                       # 蝴蝶结：两个环、结、两条飘带
        for s in (-1, 1):
            a.tube([(xc, yc + s * 0.002, -0.004), (xc, yc + s * 0.030, -0.017), (xc, yc + s * 0.050, -0.012), (xc, yc + s * 0.047, -0.0045), (xc, yc + s * 0.024, -0.003)],
                   None, gold, flat=(0.016, 0.0008), closed=True, fillet=0.008)
            a.tube([(xc - 0.004, yc + s * 0.003, -0.006), (xc - 0.030, yc + s * 0.014, -0.0045), (xc - 0.058, yc + s * 0.024, -0.0035)], None, gold, flat=(0.014, 0.0008), fillet=0.01)
        a.box((xc, yc, -0.007), (0.014, 0.013, 0.011), gold, bevel=0.004)
        a.hit(0, Wl, -Ll / 2, Ll / 2, 0, D)
    a.hit(-W / 2, W / 2, -L / 2, L / 2, 0, H + 0.004)


# ------------------------------------------------------------------ 容器
@prop("SM_Item_Container", "item")
def container(a):
    """带铁角和提手的木板箱：三道横板的箱身、垫木、木板盖，四棱包角铁带铆钉，前面两个搭扣，后面合页，两头吊环提手。"""
    LY, WX, HZ, pt = 0.455, 0.35, 0.30, 0.016                   # 箱身长(Y)、进深(X)、总高、板厚
    wood, dark, iron, steel = "Plank", "PlankDark", "CastIron", "Steel"
    z0, zb1 = 0.034, 0.250                                      # 箱身板的下沿、上沿
    zl0, zl1 = zb1 + 0.003, HZ - 0.017                          # 盖框下沿、盖板下沿
    for s in (-1, 1):                                           # 垫木
        a.span(-WX / 2 + 0.01, WX / 2 - 0.01, s * 0.15 - 0.03, s * 0.15 + 0.03, 0, 0.022, dark, bevel=0.003, seg=1, grain="x")
    a.span(-WX / 2 + 0.002, WX / 2 - 0.002, -LY / 2 + 0.002, LY / 2 - 0.002, 0.022, z0, dark, bevel=0.001, seg=1)                      # 底板
    a.span(-WX / 2 + pt, WX / 2 - pt, -LY / 2 + pt, LY / 2 - pt, z0, zb1 - 0.004, "Black", bevel=0)                                   # 里面的黑芯(挡板缝)
    a.span(-WX / 2 + 0.004, WX / 2 - 0.004, -LY / 2 + 0.004, LY / 2 - 0.004, zb1 - 0.004, zl0 + 0.004, "Black", bevel=0)             # 箱身和盖之间的缝
    hz = (zb1 - z0) / 3
    for r in range(3):                                          # 箱身：前后板通长，两头的板夹在中间
        za, zb = z0 + r * hz + 0.0015, z0 + (r + 1) * hz - 0.0015
        for s in (-1, 1):
            a.span(*sorted((s * WX / 2, s * (WX / 2 - pt))), -LY / 2, LY / 2, za, zb, wood, bevel=0.002, seg=1, grain="y")
            a.span(-WX / 2 + pt, WX / 2 - pt, *sorted((s * LY / 2, s * (LY / 2 - pt))), za, zb, wood, bevel=0.002, seg=1, grain="x")
    for s in (-1, 1):                                           # 盖框
        a.span(*sorted((s * WX / 2, s * (WX / 2 - pt))), -LY / 2, LY / 2, zl0, zl1, wood, bevel=0.002, seg=1, grain="y")
        a.span(-WX / 2 + pt, WX / 2 - pt, *sorted((s * LY / 2, s * (LY / 2 - pt))), zl0, zl1, wood, bevel=0.002, seg=1, grain="x")
    a.span(-WX / 2 + pt, WX / 2 - pt, -LY / 2 + pt, LY / 2 - pt, zl0 + 0.004, zl1 - 0.0005, "Black", bevel=0)
    wb = (WX + 0.006) / 4
    for k in range(4):                                          # 盖板四条
        a.span(-WX / 2 - 0.003 + k * wb + 0.001, -WX / 2 - 0.003 + (k + 1) * wb - 0.001, -LY / 2 - 0.003, LY / 2 + 0.003, zl1, HZ, wood, bevel=0.002, seg=1, grain="y")
    for sy in (-1, 1):
        for x in (-0.105, 0.105):                               # 两头的竖撑木
            a.span(x - 0.025, x + 0.025, *sorted((sy * LY / 2, sy * (LY / 2 + 0.012))), z0, zb1, wood, bevel=0.002, seg=1, grain="z")
        for sx in (-1, 1):
            ex, ey = sx * WX / 2, sy * LY / 2                   # 四条竖棱的包角铁(各两条边，凸出2.5毫米) + 铆钉
            a.span(*sorted((ex, ex + sx * 0.0025)), *sorted((ey + sy * 0.0025, ey - sy * 0.036)), z0, zb1, iron, bevel=0)
            a.span(*sorted((ex, ex - sx * 0.036)), *sorted((ey, ey + sy * 0.0025)), z0, zb1, iron, bevel=0)
            for z in (z0 + 0.025, (z0 + zb1) / 2, zb1 - 0.025):
                rivet(a, (ex + sx * 0.0025, ey - sy * 0.019, z), (sx, 0, 0))
                rivet(a, (ex - sx * 0.019, ey + sy * 0.0025, z), (0, sy, 0))
            cx, cy = sx * (WX / 2 + 0.003), sy * (LY / 2 + 0.003)   # 盖子四角的铁角：盖面一块、两个侧面各一块
            a.span(*sorted((cx + sx * 0.0025, cx - sx * 0.048)), *sorted((cy + sy * 0.0025, cy - sy * 0.048)), HZ, HZ + 0.0025, iron, bevel=0)
            a.span(*sorted((cx, cx + sx * 0.0025)), *sorted((cy + sy * 0.0025, cy - sy * 0.048)), zl0, HZ, iron, bevel=0)
            a.span(*sorted((cx, cx - sx * 0.048)), *sorted((cy, cy + sy * 0.0025)), zl0, HZ, iron, bevel=0)
            rivet(a, (cx - sx * 0.014, cy - sy * 0.034, HZ + 0.0025), (0, 0, 1))
            rivet(a, (cx - sx * 0.034, cy - sy * 0.014, HZ + 0.0025), (0, 0, 1))
        zc, yw = 0.172, sy * LY / 2                             # 两头的提手：底板 + 两个耳 + 垂着的U形环
        a.span(-0.062, 0.062, *sorted((yw, yw + sy * 0.003)), zc - 0.012, zc + 0.022, iron, bevel=0.001, seg=1)
        for x in (-0.045, 0.045):
            a.box((x, yw + sy * 0.008, zc + 0.006), (0.014, 0.012, 0.016), iron, bevel=0.002, seg=1)
        yp = yw + sy * 0.009
        a.tube([(-0.045, yp, zc + 0.006), (-0.045, yp + sy * 0.011, zc - 0.034), (0.045, yp + sy * 0.011, zc - 0.034), (0.045, yp, zc + 0.006)], 0.0045, steel, seg=8, fillet=0.012)
    xf, xr = WX / 2, -WX / 2
    for y in (-0.13, 0.13):
        a.span(xf, xf + 0.003, y - 0.018, y + 0.018, zl0 + 0.004, zl1 - 0.002, iron, bevel=0.001, seg=1)    # 搭扣：盖上的座
        a.cyl((xf + 0.005, y - 0.015, zl0 + 0.004), (xf + 0.005, y + 0.015, zl0 + 0.004), 0.004, steel, seg=8, bevel=0.0008)
        a.span(xf + 0.003, xf + 0.0055, y - 0.011, y + 0.011, zb1 - 0.045, zl0 + 0.004, steel, bevel=0.0008, seg=1)   # 扣片
        a.span(xf, xf + 0.003, y - 0.017, y + 0.017, zb1 - 0.052, zb1 - 0.012, iron, bevel=0.001, seg=1)    # 箱身上的座
        a.tube([(xf + 0.004, y, zb1 - 0.037), (xf + 0.016, y, zb1 - 0.037), (xf + 0.016, y, zb1 - 0.025), (xf + 0.004, y, zb1 - 0.025)], 0.0022, steel, seg=6, fillet=0.004)   # 扣鼻
        a.cyl((xf + 0.011, y - 0.014, zb1 - 0.031), (xf + 0.011, y + 0.014, zb1 - 0.031), 0.0026, "Brass", seg=8, bevel=0.0006)   # 插销
        a.span(xr - 0.003, xr, y - 0.02, y + 0.02, zb1 - 0.042, zb1 - 0.002, iron, bevel=0.001, seg=1)      # 后面的合页
        a.span(xr - 0.003, xr, y - 0.02, y + 0.02, zl0 + 0.002, zl1 - 0.002, iron, bevel=0.001, seg=1)
        a.cyl((xr - 0.005, y - 0.022, (zb1 + zl0) / 2), (xr - 0.005, y + 0.022, (zb1 + zl0) / 2), 0.005, iron, seg=10, bevel=0.001)
    plaque(a, "Goods/boxmark", (xf + 0.0025, 0, 0.142), 0.150, 0.0995, 0.0025, "+x", steel)                 # 前面钉的标记牌
    a.hit(-WX / 2, WX / 2, -LY / 2, LY / 2, 0, HZ)


# ------------------------------------------------------------------ 子弹盒
def carton(a, L, W, Hb, Hf, base, band, opened, t=0.002):
    """翻盖纸盒：进深W(前+X)、长L(Y)，后墙高Hb、前墙只有Hf(露出里面的弹)，侧墙是梯形。
    色带：墙板按高度分三段、中间一段换颜色；盖面按进深分三条、中间一条换颜色。盖子绕后墙上沿翻开 opened 度。"""
    zb0, zb1, sk = Hf * 0.30, Hf * 0.66, W * 0.38
    for z0, z1, m in ((t, zb0, base), (zb0, zb1, band)):
        a.span(W / 2 - t, W / 2, -L / 2, L / 2, z0, z1, m, bevel=0)
        a.span(-W / 2, -W / 2 + t, -L / 2, L / 2, z0, z1, m, bevel=0)
        for s in (-1, 1):
            a.span(-W / 2 + t, W / 2 - t, *sorted((s * L / 2, s * (L / 2 - t))), z0, z1, m, bevel=0)
    a.span(W / 2 - t, W / 2, -L / 2, L / 2, zb1, Hf, base, bevel=0)
    a.span(-W / 2, -W / 2 + t, -L / 2, L / 2, zb1, Hb, base, bevel=0)
    for s in (-1, 1):
        a.prism([(-W / 2 + t, zb1), (W / 2 - t, zb1), (W / 2 - t, Hf), (-W / 2 + sk, Hb), (-W / 2 + t, Hb)], t, base, plane="xz", offset=s * (L / 2 - t / 2), bevel=0)
    a.span(-W / 2, W / 2, -L / 2, L / 2, 0, t, base, bevel=0)                 # 盒底整块，墙板立在上面
    dz, xa, xb = Hb - Hf + 0.004, W * 0.36, W * 0.66
    with a.at((-W / 2, 0, Hb + 0.0003), (0, -opened, 0)):       # 盖子局部：x从合页往前，z朝盖面外
        for x0, x1, m in ((0, xa, base), (xa, xb, band), (xb, W + t, base)):
            a.span(x0, x1, -L / 2 - t, L / 2 + t, 0, t, m, bevel=0)
        a.span(W, W + t, -L / 2, L / 2, -dz, 0, base, bevel=0)
        for s in (-1, 1):
            a.prism([(0, 0), (W + t, 0), (W + t, -dz), (sk, -0.004), (0, -0.004)], t, base, plane="xz", offset=s * (L / 2 + t / 2), bevel=0)
    a.hit(-W / 2, W / 2, -L / 2, L / 2, 0, Hb)


@prop("SM_Item_AmmoPistol", "item")
def ammo_pistol(a):
    """手枪弹盒：牛皮纸小扁盒、蓝色带，盖子翻开，红塑料托里 5×10 个弹底(黄铜+镍底火)。"""
    L, W, Hb, Hf, t = 0.130, 0.070, 0.036, 0.022, 0.002
    carton(a, L, W, Hb, Hf, "ItemCardKraft", "ItemCardBlue", 112)
    zt = 0.0275
    a.span(-W / 2 + t + 0.0003, W / 2 - t - 0.0003, -L / 2 + t + 0.0003, L / 2 - t - 0.0003, t, zt, "PlasticRed", bevel=0)
    r, rp, h = 0.0049, 0.0029, 0.0030
    for i in range(5):
        for j in range(10):
            c = ((i - 2) * 0.0126, (j - 4.5) * 0.0122, zt)
            a.lathe([(r, 0), (r, h), (rp, h), (rp, h - 0.0004)], "Brass", seg=8, center=c, rings=False)
            a.lathe([(rp, h - 0.0004), (0, h - 0.0004)], "Steel", seg=8, center=c, rings=False)


@prop("SM_Item_AmmoRifle", "item")
def ammo_rifle(a):
    """步枪弹盒：橄榄绿的高一点的盒子、米色带，盖子翻开，黑托里 3×10 发尖头弹(黄铜瓶颈+铜弹头)。"""
    L, W, Hb, Hf, t = 0.135, 0.050, 0.066, 0.036, 0.002
    carton(a, L, W, Hb, Hf, "ItemCardOlive", "ItemCardCream", 118)
    zt = 0.039
    a.span(-W / 2 + t + 0.0003, W / 2 - t - 0.0003, -L / 2 + t + 0.0003, L / 2 - t - 0.0003, t, zt, "PlasticDark", bevel=0)
    for i in range(3):
        for j in range(10):
            c = ((i - 1) * 0.0142, (j - 4.5) * 0.0125, zt)
            a.lathe([(0.0047, 0), (0.0047, 0.004), (0.0032, 0.007), (0.0032, 0.0115)], "Brass", seg=8, center=c, rings=False)
            a.lathe([(0.00285, 0.0105), (0.0028, 0.016), (0.0021, 0.0215), (0.0010, 0.0255), (0, 0.0265)], "Copper", seg=8, center=c, rings=False)


@prop("SM_Item_AmmoShotgun", "item")
def ammo_shotgun(a):
    """霰弹盒：黄色方盒、黑色带，盖子翻开，5×5 发红塑料壳霰弹，铜底朝上和收口朝上交错放。"""
    L, W, Hb, Hf, t = 0.126, 0.126, 0.072, 0.045, 0.002
    carton(a, L, W, Hb, Hf, "ItemCardYellow", "ItemCardBlack", 116)
    zt = t + 0.066
    for i in range(5):
        for j in range(5):
            c = ((i - 2) * 0.024, (j - 2) * 0.024, 0)
            if (i + j) % 2 == 0:
                a.lathe([(0.0101, 0.030), (0.0101, zt - 0.016)], "PlasticRed", seg=10, center=c, rings=False)
                a.lathe([(0.0104, zt - 0.016), (0.0104, zt - 0.0018), (0.0113, zt - 0.0016), (0.0113, zt), (0.0036, zt), (0.0036, zt - 0.0005)], "Brass", seg=10, center=c, rings=False)
                a.lathe([(0.0036, zt - 0.0005), (0, zt - 0.0005)], "Steel", seg=10, center=c, rings=False)
            else:
                a.lathe([(0.0101, 0.030), (0.0101, zt - 0.003), (0.0088, zt), (0.003, zt - 0.0015), (0, zt - 0.0015)], "PlasticRed", seg=10, center=c, rings=False)


@prop("SM_Item_AmmoSniper", "item")
def ammo_sniper(a):
    """狙击弹盒：细长的橄榄绿硬盒(橙色标识条、黑黄警示牌、两个卡扣)，盖子掀开，8 发长弹横卡在泡棉槽里，盖里是波浪泡棉。"""
    L, W, Hb, Hl = 0.250, 0.110, 0.032, 0.020                   # Y, X, 盒身高, 盖高
    case, foam = "ItemCaseOlive", "ItemFoamDark"
    a.span(-W / 2, W / 2, -L / 2, L / 2, 0, Hb, case, bevel=0.004)
    zf = Hb + 0.002
    a.span(-W / 2 + 0.006, W / 2 - 0.006, -L / 2 + 0.006, L / 2 - 0.006, Hb - 0.001, zf, foam, bevel=0.0008, seg=1)
    for i in range(9):                                          # 泡棉隔条
        y = (i - 4) * 0.027
        a.span(-0.041, 0.034, y - 0.0042, y + 0.0042, zf, zf + 0.006, foam, bevel=0.0015, seg=1)
    for i in range(8):                                          # 长弹：弹头朝+X
        m = flib.frame((-0.046, (i - 3.5) * 0.027, zf + 0.0012), (1, 0, 0))
        a.lathe([(0, 0), (0.0074, 0), (0.0074, 0.002), (0.0064, 0.0028), (0.0064, 0.0038), (0.0073, 0.0046), (0.0070, 0.052), (0.0048, 0.058), (0.0048, 0.066)], "Brass", seg=10, matrix=m, rings=False)
        a.lathe([(0.0043, 0.065), (0.0042, 0.074), (0.0032, 0.083), (0.0015, 0.0895), (0, 0.0905)], "Copper", seg=10, matrix=m, rings=False)
    xf = W / 2
    a.span(xf, xf + 0.0025, -L / 2 + 0.012, -L / 2 + 0.036, 0.006, Hb - 0.006, "PlasticOrange", bevel=0.0008, seg=1)       # 橙色标识条
    plaque(a, crop("Signs/hazard", 0.0, 0.3, 1.0, 0.6), (xf + 0.0025, 0.0, Hb / 2), 0.060, 0.018, 0.0025, "+x", "PlasticBlack")
    for y in (-0.068, 0.068):
        a.box((xf + 0.003, y, Hb - 0.008), (0.006, 0.022, 0.016), "PlasticBlack", bevel=0.002, seg=1)      # 卡扣
        a.cyl((-xf - 0.002, y - 0.015, Hb + 0.001), (-xf - 0.002, y + 0.015, Hb + 0.001), 0.004, "PlasticBlack", seg=8, bevel=0.0008)   # 合页
    with a.at((-xf - 0.002, 0, Hb + 0.001), (0, -105, 0)):      # 盖子局部：x从合页往前，z朝盖顶外，盖里在z=0
        a.span(0, W, -L / 2, L / 2, 0, Hl, case, bevel=0.004)
        for y in (-0.06, 0.0, 0.06):
            a.span(0.012, W - 0.012, y - 0.006, y + 0.006, Hl, Hl + 0.0025, case, bevel=0.001, seg=1)      # 盖顶加强筋
        a.span(0.012, W - 0.012, -L / 2 + 0.012, -L / 2 + 0.036, Hl, Hl + 0.0025, "PlasticOrange", bevel=0.0008, seg=1)
        a.span(0.006, W - 0.006, -L / 2 + 0.006, L / 2 - 0.006, -0.002, 0.0, foam, bevel=0)
        nx, ny = 8, 20                                          # 波浪泡棉：一格高一格低
        grid = [[(lerp(0.006, W - 0.006, i / nx), lerp(-L / 2 + 0.006, L / 2 - 0.006, j / ny), -0.002 - 0.006 * ((i + j) % 2)) for i in range(nx + 1)] for j in range(ny + 1)]
        sheet(a, grid, foam, 0.0, flip=True, smooth=20.0)
        a.hit(0, W, -L / 2, L / 2, 0, Hl)
    a.hit(-W / 2, W / 2, -L / 2, L / 2, 0, zf + 0.006)
