# 家具建模公共库(在bpy虚拟环境里跑，见README.md)。一件家具=一个Asset，往里加部件，最后统一：
#   合并 -> 加权法线 -> Cycles烘遮蔽到顶点色R -> 棱边磨损到顶点色G -> 写glb(每种材质一个primitive)。
# 坐标(米)：+X=正面，+Z=上，+Y=站在正面前方看家具时的右手边；原点=底面中心。
# 导出glTF是标准的Blender轴变换，导入UE后 UE(x,y,z)=(x,-y,z)*100，贴图上的字不会镜像。
# UV以米为单位(材质里再除以贴图的铺设尺寸)，木纹/拉丝沿部件的grain方向；图集部件的UV直接是图集坐标。V都向下(同贴图)。
import json
import math
import os
import random
import struct

import bpy  # 必须先于bmesh/mathutils导入
import bmesh
import numpy as np
from mathutils import Matrix, Quaternion, Vector, noise

import materials

TEX_DIR = os.environ.get("FURN_TEX", os.path.join(os.path.dirname(os.path.abspath(__file__)), "Texture"))
TEX_INFO = json.load(open(os.path.join(TEX_DIR, "textures.json")))
PRINTS = json.load(open(os.path.join(TEX_DIR, "prints.json")))
AXES = {"x": Vector((1, 0, 0)), "y": Vector((0, 1, 0)), "z": Vector((0, 0, 1))}
REGISTRY = {}          # 名字 -> (函数, 参数, 期望尺寸)


def asset(name, dims=None, **kw):
    """登记一件家具：函数签名 fn(a, **kw)。dims=(进深,宽,高)：给了就把成品缩放到正好这个尺寸(差太多会报警)。"""
    def wrap(fn):
        assert name not in REGISTRY, "duplicate asset " + name
        REGISTRY[name] = (fn, kw, dims)
        return fn
    return wrap


# -------------------------------------------------------------------- 几何工具
def euler(rot):
    """(rx,ry,rz)度，先X后Y后Z。"""
    return Matrix.Rotation(math.radians(rot[2]), 4, "Z") @ Matrix.Rotation(math.radians(rot[1]), 4, "Y") @ Matrix.Rotation(math.radians(rot[0]), 4, "X")


def frame(origin, axis):
    """Z轴对准axis的坐标系。"""
    return Matrix.Translation(origin) @ Vector(axis).to_track_quat("Z", "Y").to_matrix().to_4x4()


def dirvec(s):
    return AXES[s[1]] * (1 if s[0] == "+" else -1)


def facing(face):
    """把朝+X的矩形(图像上方=+Z)转到face方向；朝上时图像上方指向-X(站在正面低头看是正的)。"""
    return {"+x": Matrix.Identity(4), "-x": Matrix.Rotation(math.pi, 4, "Z"), "+y": Matrix.Rotation(math.pi / 2, 4, "Z"), "-y": Matrix.Rotation(-math.pi / 2, 4, "Z"),
            "+z": Matrix.Rotation(-math.pi / 2, 4, "Y"), "-z": Matrix.Rotation(math.pi / 2, 4, "Y")}[face]


def fillet_path(P, radius, closed=False, steps=5):
    """折线拐角倒圆。"""
    out = []
    n = len(P)
    for i in range(n):
        if not closed and i in (0, n - 1):
            out.append(P[i])
            continue
        a, b, c = P[(i - 1) % n], P[i], P[(i + 1) % n]
        u, w = a - b, c - b
        lu, lw = u.length, w.length
        if lu < 1e-6 or lw < 1e-6:
            continue
        u, w = u / lu, w / lw
        ang = u.angle(w)
        if ang > math.pi - 0.02:
            out.append(b)
            continue
        t = min(radius / math.tan(ang / 2), lu * 0.49, lw * 0.49)
        p0, p1 = b + u * t, b + w * t
        for k in range(steps + 1):
            s = k / steps
            out.append(p0 * (1 - s) ** 2 + b * 2 * s * (1 - s) + p1 * s ** 2)
    return out


def rounded_rect(w, h, r, steps=5):
    """圆角矩形轮廓(逆时针)，中心在原点。"""
    pts = []
    for cx, cy, a0 in ((w / 2 - r, h / 2 - r, 0), (-w / 2 + r, h / 2 - r, 90), (-w / 2 + r, -h / 2 + r, 180), (w / 2 - r, -h / 2 + r, 270)):
        for k in range(steps + 1):
            t = math.radians(a0 + 90 * k / steps)
            pts.append((cx + r * math.cos(t), cy + r * math.sin(t)))
    return pts


class Asset:
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UVMap")
        self.sharp = self.bm.faces.layers.float.new("smooth")   # 这个面按多大夹角以内平滑(度)
        self.mats = []
        self.hits = []             # 碰撞体：("box", center, size, (rx,ry,rz)度) / ("capsule", p0, p1, r)
        self.rnd = random.Random(name)
        self.ground = True         # 烘遮蔽时底下有没有地面(壁挂件设False)
        self.wall = False          # 背面有没有墙
        self.cut = 0.16            # 大面按这个间距切开，给顶点遮蔽留采样点
        self.solid_default = True
        self.keep_origin = False   # True=不按包围盒把XY居中(Tools/Internal/Props 的红绿灯以灯杆底部为原点)
        self.xf = [Matrix.Identity(4)]
        # 骨骼(Tools/Internal/Props 的门、载具用)：每个面刚性绑在一根骨骼上，骨骼只有位置、不带旋转。第0根固定是root。
        self.bone_layer = self.bm.faces.layers.int.new("bone")
        self.joints = [("root", None, (0.0, 0.0, 0.0))]   # (名字, 父骨骼名, 位置)
        self.cur_bone = [0]
        self.sockets = []          # 插槽：(名字, 位置, (rx,ry,rz)度)，静态网格用

    # ---------------------------------------------------------------- 变换栈
    def at(self, loc=(0, 0, 0), rot=(0, 0, 0), scale=1.0):
        """with a.at(位置, 旋转度, 缩放): 里面加的部件和碰撞体整体变换，可以嵌套。"""
        owner = self
        s = Matrix.Diagonal((*scale, 1)) if isinstance(scale, (tuple, list)) else Matrix.Diagonal((scale, scale, scale, 1))
        m = Matrix.Translation(loc) @ euler(rot) @ s

        class Ctx:
            def __enter__(self):
                owner.xf.append(owner.xf[-1] @ m)

            def __exit__(self, *_):
                owner.xf.pop()
        return Ctx()

    # ---------------------------------------------------------------- 骨骼/插槽
    def joint(self, name, pos=(0, 0, 0), parent="root"):
        """登记一根骨骼(位置按当前变换栈换算)。没有部件绑它也可以：座位、枪口这类只当定位点用。"""
        assert all(j[0] != name for j in self.joints), "duplicate joint " + name
        assert any(j[0] == parent for j in self.joints), "unknown parent joint " + parent
        self.joints.append((name, parent, tuple(self.xf[-1] @ Vector(pos))))
        return name

    def bone(self, name):
        """with a.bone(名字): 里面加的部件都绑在这根骨骼上(先用joint登记)。"""
        owner = self
        index = [j[0] for j in self.joints].index(name)

        class Ctx:
            def __enter__(self):
                owner.cur_bone.append(index)

            def __exit__(self, *_):
                owner.cur_bone.pop()
        return Ctx()

    def socket(self, name, pos=(0, 0, 0), rot=(0, 0, 0)):
        """静态网格插槽(枪口、瞄准点、握把)。rot度，+X是插槽的朝前方向。"""
        m = self.xf[-1] @ Matrix.Translation(pos) @ euler(rot)
        self.sockets.append((name, tuple(m.to_translation()), tuple(math.degrees(v) for v in m.to_euler("XYZ"))))

    def mat_index(self, name):
        assert name in materials.M, "unknown material " + name
        if name not in self.mats:
            self.mats.append(name)
        return self.mats.index(name)

    def merge(self, bm, mat, smooth=180.0, matrix=None):
        """把一个部件并进来。bm要带名为UVMap的UV层。smooth=相邻面夹角多大以内平滑。"""
        idx = self.mat_index(mat)
        m = self.xf[-1] if matrix is None else self.xf[-1] @ matrix
        bm.transform(m)
        if m.determinant() < 0:
            bmesh.ops.reverse_faces(bm, faces=bm.faces)
        lay = bm.faces.layers.float.get("smooth") or bm.faces.layers.float.new("smooth")
        bone = bm.faces.layers.int.get("bone") or bm.faces.layers.int.new("bone")
        for f in bm.faces:
            f.smooth = True
            f[lay] = smooth
            f[bone] = self.cur_bone[-1]
            f.material_index = idx
        tmp = bpy.data.meshes.new("tmp")
        bm.to_mesh(tmp)
        bm.free()
        self.bm.from_mesh(tmp)
        bpy.data.meshes.remove(tmp)

    # ---------------------------------------------------------------- UV/切分
    def box_uv(self, bm, grain="x", scale=1.0):
        """按面的主方向平铺，U沿grain轴，单位米，随机偏移。"""
        uv = bm.loops.layers.uv.get("UVMap") or bm.loops.layers.uv.new("UVMap")
        ou, ov = self.rnd.uniform(0, 7), self.rnd.uniform(0, 7)
        g = "xyz".index(grain)
        for f in bm.faces:
            n = f.normal
            k = max(range(3), key=lambda i: abs(n[i]) + (1e-4 if i != g else 0))
            rest = [i for i in range(3) if i != k]
            ua = g if g in rest else rest[0]
            va = [i for i in rest if i != ua][0]
            for l in f.loops:
                c = l.vert.co
                l[uv].uv = ((c[ua] + ou) * scale, (c[va] + ov) * scale)

    def slices(self, bm, step=None):
        """沿三轴每隔step切一刀(只加边不改形)，让大面上有足够的顶点存遮蔽。"""
        step = step or self.cut
        for k in range(3):
            lo = min((v.co[k] for v in bm.verts), default=0)
            hi = max((v.co[k] for v in bm.verts), default=0)
            n = int((hi - lo) / step)
            for i in range(1, n + 1):
                no, co = [0, 0, 0], [0, 0, 0]
                no[k] = 1
                co[k] = lo + (hi - lo) * i / (n + 1)
                bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no, dist=1e-5)

    # ---------------------------------------------------------------- 硬质部件
    def box(self, center, size, mat, bevel=0.003, seg=2, rot=(0, 0, 0), grain=None, smooth=180.0, uvscale=1.0):
        """倒角方盒。center=中心，size=(x,y,z)。grain(纹理方向)默认沿最长边。"""
        assert min(size) > 0, (self.name, size)
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=size, verts=bm.verts)
        b = min(bevel, min(size) * 0.45)
        if b > 1e-5:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=b, segments=seg, profile=0.5, affect="EDGES", clamp_overlap=True)
        self.slices(bm)
        bm.normal_update()
        self.box_uv(bm, grain or "xyz"[max(range(3), key=lambda i: size[i])], uvscale)
        self.merge(bm, mat, smooth, Matrix.Translation(center) @ euler(rot))

    def span(self, x0, x1, y0, y1, z0, z1, mat, **kw):
        """按范围写的box。"""
        self.box(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2), (x1 - x0, y1 - y0, z1 - z0), mat, **kw)

    def cyl(self, p0, p1, r, mat, r2=None, seg=24, bevel=0.002, smooth=40.0):
        """圆柱/圆台，p0(半径r)到p1(半径r2)。"""
        p0, p1 = Vector(p0), Vector(p1)
        h = (p1 - p0).length
        r2 = r if r2 is None else r2
        b = min(bevel, r * 0.4, max(r2, 1e-4) * 0.4, h * 0.4)
        self.lathe([(0, 0), (r - b, 0), (r, b), (r2, h - b), (max(r2 - b, 0), h), (0, h)], mat, seg=seg, matrix=frame(p0, p1 - p0), smooth=smooth)

    def rod(self, p0, p1, r, mat, seg=10):
        self.cyl(p0, p1, r, mat, seg=seg, bevel=min(0.0015, r * 0.3))

    def lathe(self, profile, mat, seg=32, center=(0, 0, 0), matrix=None, smooth=40.0, rings=True):
        """车削：profile=[(半径,高)]，外轮廓从下到上，绕Z转。开口容器接着把内壁从上往下写。"""
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        pts = [profile[0]]
        for a, b in zip(profile, profile[1:]):          # 长段切开
            n = max(1, int(math.hypot(b[0] - a[0], b[1] - a[1]) / self.cut)) if rings else 1
            pts += [(a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n) for k in range(1, n + 1)]
        ring = []
        for r, z in pts:
            if r < 1e-6:
                ring.append([bm.verts.new((0, 0, z))])
            else:
                ring.append([bm.verts.new((r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg), z)) for k in range(seg)])
        dist = [0.0]
        for a, b in zip(pts, pts[1:]):
            dist.append(dist[-1] + math.hypot(b[0] - a[0], b[1] - a[1]))
        o = (self.rnd.uniform(0, 7), self.rnd.uniform(0, 7))
        turn = 2 * math.pi * max(p[0] for p in pts)
        for i in range(len(pts) - 1):
            A, B = ring[i], ring[i + 1]
            if len(A) == 1 and len(B) == 1:
                continue
            flat = abs(pts[i][1] - pts[i + 1][1]) < 1e-6       # 平的端面：按平面铺
            for k in range(seg):
                k2 = (k + 1) % seg
                if len(A) == 1:
                    vs, uvs = [A[0], B[k2], B[k]], [(dist[i], (k + .5) / seg), (dist[i + 1], (k + 1) / seg), (dist[i + 1], k / seg)]
                elif len(B) == 1:
                    vs, uvs = [A[k], A[k2], B[0]], [(dist[i], k / seg), (dist[i], (k + 1) / seg), (dist[i + 1], (k + .5) / seg)]
                else:
                    vs, uvs = [A[k], A[k2], B[k2], B[k]], [(dist[i], k / seg), (dist[i], (k + 1) / seg), (dist[i + 1], (k + 1) / seg), (dist[i + 1], k / seg)]
                f = bm.faces.new(vs)
                for l, (d, t) in zip(f.loops, uvs):
                    l[uv].uv = (l.vert.co.x + o[0], l.vert.co.y + o[1]) if flat else (d + o[0], t * turn + o[1])
        bm.normal_update()
        self.merge(bm, mat, smooth, Matrix.Translation(center) if matrix is None else matrix)

    def tube(self, pts, r, mat, seg=12, closed=False, fillet=0.0, caps=True, smooth=60.0, flat=None):
        """沿折线扫掠圆管(fillet=拐角倒圆半径)。flat=(宽,厚)时扫矩形条(r填None)。"""
        P = [Vector(p) for p in pts]
        if fillet > 0:
            P = fillet_path(P, fillet, closed)
        dense = []
        n = len(P)
        for i in range(n if closed else n - 1):         # 长直段切开
            a, b = P[i], P[(i + 1) % n]
            k = max(1, int((b - a).length / self.cut))
            dense += [a.lerp(b, j / k) for j in range(k)]
        if not closed:
            dense.append(P[-1])
        P, n = dense, len(dense)
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        if flat:
            w, t = flat[0] / 2, flat[1] / 2
            prof = [(-w, -t), (w, -t), (w, t), (-w, t)]
            seg = 4
        else:
            prof = [(r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg)) for k in range(seg)]
        tang = []
        for i in range(n):
            a = P[(i - 1) % n] if (closed or i > 0) else P[i]
            b = P[(i + 1) % n] if (closed or i < n - 1) else P[i]
            tang.append((b - a).normalized())
        up = Vector((0, 0, 1)) if abs(tang[0].z) < 0.9 else Vector((1, 0, 0))
        side = tang[0].cross(up).normalized()
        rings, L, length = [], [0.0], 0.0
        for i in range(n):
            if i:
                side = (tang[i - 1].rotation_difference(tang[i]) @ side).normalized()
                length += (P[i] - P[i - 1]).length
                L.append(length)
            nrm = side.cross(tang[i]).normalized()
            miter = 1.0
            if 0 < i < n - 1 or closed:
                miter = 1 / max(0.5, (P[i] - P[(i - 1) % n]).normalized().dot(tang[i]))
            bend = (tang[i] - (P[i] - P[(i - 1) % n]).normalized()) if miter > 1.0001 else None
            bend = bend.normalized() if bend and bend.length > 1e-6 else None
            row = []
            for x, y in prof:
                off = side * x + nrm * y
                if bend:                                # 斜接只在拐弯平面内拉长，垂直方向不变
                    b = (bend - tang[i] * bend.dot(tang[i])).normalized()
                    off += b * off.dot(b) * (miter - 1)
                row.append(bm.verts.new(P[i] + off))
            rings.append(row)
        o = (self.rnd.uniform(0, 7), self.rnd.uniform(0, 7))
        turn = 2 * math.pi * (r or flat[0] / 2)
        if closed:
            length += (P[0] - P[-1]).length
        for i in range(n if closed else n - 1):
            A, B = rings[i], rings[(i + 1) % n]
            l0, l1 = L[i], (L[i + 1] if i + 1 < n else length)
            for k in range(seg):
                k2 = (k + 1) % seg
                f = bm.faces.new([A[k], B[k], B[k2], A[k2]])
                for l, c in zip(f.loops, [(l0, k), (l1, k), (l1, k + 1), (l0, k + 1)]):
                    l[uv].uv = (c[0] + o[0], c[1] / seg * turn + o[1])
        if caps and not closed:
            for q in (rings[0], list(reversed(rings[-1]))):
                f = bm.faces.new(q)
                for l, (x, y) in zip(f.loops, prof):
                    l[uv].uv = (x + o[0], y + o[1])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        self.merge(bm, mat, 35.0 if flat else smooth)

    def prism(self, poly, depth, mat, plane="yz", offset=0.0, bevel=0.003, seg=2, grain=None, smooth=35.0, rot=(0, 0, 0), loc=(0, 0, 0)):
        """多边形拉伸，以offset为中面。plane="yz"：poly=[(y,z)]沿X拉伸depth；"xz"沿Y；"xy"沿Z。"""
        k = {"yz": 0, "xz": 1, "xy": 2}[plane]
        o0 = offset - depth / 2

        def v3(p, d):
            c = list(p)
            c.insert(k, d)
            return c
        bm = bmesh.new()
        low = [bm.verts.new(v3(p, o0)) for p in poly]
        high = [bm.verts.new(v3(p, o0 + depth)) for p in poly]
        caps = [bm.faces.new(low), bm.faces.new(high)]
        n = len(poly)
        for i in range(n):
            bm.faces.new([low[i], low[(i + 1) % n], high[(i + 1) % n], high[i]])
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        if bevel > 1e-5:
            rim = list({e for f in caps for e in f.edges})
            bmesh.ops.bevel(bm, geom=rim, offset=min(bevel, depth * 0.4), segments=seg, profile=0.5, affect="EDGES", clamp_overlap=True)
        bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
        self.slices(bm)
        bm.normal_update()
        self.box_uv(bm, grain or "xyz"[(k + 1) % 3])
        self.merge(bm, mat, smooth, Matrix.Translation(loc) @ euler(rot))

    def sphere(self, center, r, mat, seg=20, scale=(1, 1, 1), smooth=180.0):
        n = max(6, seg // 2)
        self.lathe([(r * math.sin(math.pi * i / n), -r * math.cos(math.pi * i / n)) for i in range(n + 1)], mat, seg=seg,
                   matrix=Matrix.Translation(center) @ Matrix.Diagonal((*scale, 1)), smooth=smooth, rings=False)

    # ---------------------------------------------------------------- 印刷品
    def picture(self, tile, center, width, height, face="+x", mat=None, thick=0.0, back="PlasticWhite", tilt=0.0):
        """把图集里的一块贴到朝face的矩形上(width=正对着看的宽)。thick>0时背后垫一块同样大的薄板。
        tilt=绕画面横轴后仰的度数(正=画面朝上仰)。"""
        atlas, u0, v0, u1, v1 = PRINTS[tile]
        mat = mat or ("Screen" if atlas == "Screens" else "Print" + atlas)
        with self.at(center):
            m = facing(face) @ Matrix.Rotation(math.radians(-tilt), 4, "Y")
            self.xf.append(self.xf[-1] @ m)
            bm = bmesh.new()
            uv = bm.loops.layers.uv.new("UVMap")
            nx, ny = max(1, int(width / self.cut)), max(1, int(height / self.cut))
            grid = [[bm.verts.new((0, width * (i / nx - 0.5), height * (j / ny - 0.5))) for i in range(nx + 1)] for j in range(ny + 1)]
            for j in range(ny):
                for i in range(nx):
                    f = bm.faces.new([grid[j][i], grid[j][i + 1], grid[j + 1][i + 1], grid[j + 1][i]])
                    for l, (p, q) in zip(f.loops, [(i, j), (i + 1, j), (i + 1, j + 1), (i, j + 1)]):
                        l[uv].uv = (u0 + (u1 - u0) * p / nx, v1 + (v0 - v1) * q / ny)
            bm.normal_update()
            self.merge(bm, mat)
            if thick > 0:
                self.box((-thick / 2 - 0.0008, 0, 0), (thick, width, height), back, bevel=min(0.002, thick * 0.3))
            self.xf.pop()

    def package(self, tile, center, size, rot=0.0, bevel=0.002):
        """印着包装图的盒子：前后面整幅图，侧面取图案边缘的底色条，顶底取图案中段的底色。"""
        atlas, u0, v0, u1, v1 = PRINTS[tile]
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        bmesh.ops.scale(bm, vec=size, verts=bm.verts)
        if bevel > 0:
            bmesh.ops.bevel(bm, geom=bm.edges[:], offset=min(bevel, min(size) * 0.3), segments=1, profile=0.5, affect="EDGES")
        uv = bm.loops.layers.uv.new("UVMap")
        bm.normal_update()
        sx, sy, sz = size
        for f in bm.faces:
            n = f.normal
            for l in f.loops:
                c = l.vert.co
                h = v1 + (v0 - v1) * (c.z / sz + 0.5)
                if abs(n.x) > 0.6:
                    l[uv].uv = (u0 + (u1 - u0) * ((c.y / sy if n.x > 0 else -c.y / sy) + 0.5), h)
                elif abs(n.z) > 0.6:
                    l[uv].uv = (u0 + (u1 - u0) * (0.03 + 0.05 * (c.y / sy + 0.5)), v0 + (v1 - v0) * (0.36 + 0.02 * c.x / sx))
                else:
                    l[uv].uv = (u0 + (u1 - u0) * (0.02 + 0.06 * (c.x / sx + 0.5)), h)
        self.merge(bm, "Print" + atlas, 30.0, Matrix.Translation(center) @ Matrix.Rotation(math.radians(rot), 4, "Z"))

    def can(self, tile, base, r, h, seg=14):
        """罐/瓶身：包装图绕圈。base=底面中心。只有侧面，顶底自己另加。"""
        atlas, u0, v0, u1, v1 = PRINTS[tile]
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        A = [bm.verts.new((r * math.cos(2 * math.pi * k / seg), r * math.sin(2 * math.pi * k / seg), 0)) for k in range(seg)]
        B = [bm.verts.new((v.co.x, v.co.y, h)) for v in A]
        for k in range(seg):
            k2 = (k + 1) % seg
            f = bm.faces.new([A[k], A[k2], B[k2], B[k]])
            for l, (p, q) in zip(f.loops, [(k, 0), (k + 1, 0), (k + 1, 1), (k, 1)]):
                t = (p * 2 / seg + 0.5) % 2.0
                t = t if t <= 1 else 2 - t              # 来回各一遍，接缝连续；图案正中朝+X
                l[uv].uv = (u0 + (u1 - u0) * t, v1 + (v0 - v1) * q)
        bm.normal_update()
        self.merge(bm, "Print" + atlas, 60.0, Matrix.Translation(base))

    # ---------------------------------------------------------------- 软质部件
    def cushion(self, center, size, mat, puff=0.03, round_=0.045, wrinkle=0.004, piping=None, rot=(0, 0, 0), dent=0.0, res=0.025):
        """软垫：圆角方盒+上下鼓起+细褶。size=总尺寸(含鼓起)。piping=材质名时沿上下边加滚边。dent=坐出来的凹陷。"""
        sx, sy, sz = size
        n = [min(40, max(6, int(s / res))) for s in size]
        bm = bmesh.new()
        bmesh.ops.create_cube(bm, size=1.0)
        for k in range(3):
            for i in range(1, n[k]):
                no, co = [0, 0, 0], [0, 0, 0]
                no[k] = 1
                t = i / n[k]
                co[k] = -0.5 * math.cos(math.pi * t) * 0.35 + (t - 0.5) * 0.65   # 边上切密一点
                bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=co, plane_no=no, dist=1e-6)
        for v in bm.verts:
            v.co = Vector((v.co.x * sx, v.co.y * sy, v.co.z * sz))
        bm.normal_update()
        self.box_uv(bm, "y" if sy > sx else "x")
        r = min(round_, min(size) * 0.48)
        rz = min(r, (sz / 2 - puff) * 0.98) if sz / 2 - puff > 0.004 else sz * 0.2
        core = Vector((sx / 2 - r, sy / 2 - r, max(sz / 2 - puff - rz, 0.0)))
        seed = Vector((self.rnd.uniform(0, 99), self.rnd.uniform(0, 99), 0))
        top = core.z + rz
        for v in bm.verts:
            p = Vector((v.co.x, v.co.y, v.co.z * top / (sz / 2)))
            q = Vector(max(-core[i], min(core[i], p[i])) for i in range(3))
            e = Vector(((p.x - q.x) / r, (p.y - q.y) / r, (p.z - q.z) / rz))
            if e.length > 1e-9:                       # 方盒表面投到圆角上
                e = e / e.length * max(abs(e.x), abs(e.y), abs(e.z))
                p = q + Vector((e.x * r, e.y * r, e.z * rz))
            u, w = max(0, 1 - (2 * p.x / sx) ** 2), max(0, 1 - (2 * p.y / sy) ** 2)
            p.z += puff * (u * w) ** 0.45 * max(-1, min(1, p.z / max(top, 1e-4) * 1.2))
            if dent and p.z > 0:
                p.z -= dent * math.exp(-((p.x / (sx * 0.28)) ** 2 + (p.y / (sy * 0.28)) ** 2))
            side = max(0, 1 - abs(p.z) / (sz * 0.5))
            if wrinkle:
                k = noise.noise(p * 9 + seed) * 0.6 + noise.noise(p * 23 + seed) * 0.4
                p += p.normalized() * wrinkle * k * (0.4 + 0.9 * side)
            v.co = p
        bm.normal_update()
        self.merge(bm, mat, 180.0, Matrix.Translation(center) @ euler(rot))
        if piping:
            c = r * 0.9
            ring = [(sx / 2 - c, -sy / 2), (sx / 2, -sy / 2 + c), (sx / 2, sy / 2 - c), (sx / 2 - c, sy / 2), (-sx / 2 + c, sy / 2), (-sx / 2, sy / 2 - c), (-sx / 2, -sy / 2 + c), (-sx / 2 + c, -sy / 2)]
            with self.at(center, rot):
                for s in (-1, 1):
                    self.tube([(x * 0.99, y * 0.99, s * (core.z + rz * 0.35)) for x, y in ring], 0.004, piping, seg=6, closed=True, fillet=c * 0.6)

    def pillow(self, center, size, mat, rot=(0, 0, 0), wrinkle=0.010, sag=0.0, res=26):
        """枕头/靠包：四角收尖、边上有褶。size=(长x,宽y,厚z)。立着的靠包用rot转：
        靠背在-X，上沿要往-X倒，rot的y取正(0=平躺，90=竖直)；取负就背朝外往前倒了。"""
        sx, sy, sz = size
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        o = (self.rnd.uniform(0, 7), self.rnd.uniform(0, 7))
        seed = Vector((self.rnd.uniform(0, 99), self.rnd.uniform(0, 99), 0))
        sheets = []
        for s in (1, -1):
            g = []
            for j in range(res + 1):
                row = []
                for i in range(res + 1):
                    u, w = math.sin((i / res - 0.5) * math.pi), math.sin((j / res - 0.5) * math.pi)
                    h = max(0, (1 - abs(u) ** 2.6) * (1 - abs(w) ** 2.6)) ** 0.42
                    x = u * sx / 2 * (1 - 0.06 * (1 - w * w) * abs(u) ** 3)
                    y = w * sy / 2 * (1 - 0.06 * (1 - u * u) * abs(w) ** 3)
                    near = (1 - h) * h * 4
                    fold = noise.noise(Vector((u * 9, w * 9, 0)) + seed) * near + 0.5 * noise.noise(Vector((u * 4, w * 4, s)) + seed)
                    z = s * (h * sz / 2) + wrinkle * fold * h - sag * (1 - w * w)
                    row.append(sheets[0][j][i] if s < 0 and (i in (0, res) or j in (0, res)) else bm.verts.new((x, y, z)))
                g.append(row)
            sheets.append(g)
        for s, g in zip((1, -1), sheets):
            for j in range(res):
                for i in range(res):
                    q = [g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]]
                    f = bm.faces.new(q if s > 0 else q[::-1])
                    for l in f.loops:
                        l[uv].uv = (l.vert.co.x + o[0], l.vert.co.y + o[1])
        bm.normal_update()
        self.merge(bm, mat, 180.0, Matrix.Translation(center) @ euler(rot))

    def cloth(self, size, pos, colliders, mat, res=0.035, frames=45, thick=0.010, stiff=1.0, rot=(0, 0, 0), pin=None, shrink=0.0, crumple=0.01, seed=0, subdiv=1, floor=True):
        """布料模拟：一块size=(x,y)的布从pos落到colliders(范围盒列表x0,x1,y0,y1,z0,z1)上，跑frames帧后取形状并加厚度。
        pin(x,y)->bool：固定的点(布自己的坐标，中心为原点)。rot可以把布竖起来(窗帘、挂着的衣服、毛巾)。"""
        scene = bpy.context.scene
        nx, ny = max(4, int(size[0] / res)), max(4, int(size[1] / res))
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        o = (self.rnd.uniform(0, 7), self.rnd.uniform(0, 7))
        sd = Vector((seed * 3.1 + 5, seed * 1.7, 0))
        g = [[bm.verts.new((size[0] * (i / nx - .5), size[1] * (j / ny - .5), crumple * noise.noise(Vector((i * res * 5, j * res * 5, 0)) + sd))) for i in range(nx + 1)] for j in range(ny + 1)]
        for j in range(ny):
            for i in range(nx):
                f = bm.faces.new([g[j][i], g[j][i + 1], g[j + 1][i + 1], g[j + 1][i]])
                for l in f.loops:
                    l[uv].uv = (l.vert.co.x + o[0], l.vert.co.y + o[1])
        bm.verts.index_update()
        pinned = [v.index for v in bm.verts if pin and pin(v.co.x, v.co.y)]
        mesh = bpy.data.meshes.new("cloth")
        bm.to_mesh(mesh)
        bm.free()
        ob = bpy.data.objects.new("cloth", mesh)
        ob.matrix_world = Matrix.Translation(pos) @ euler(rot)
        scene.collection.objects.link(ob)
        if pinned:
            ob.vertex_groups.new(name="pin").add(pinned, 1.0, "REPLACE")
        walls = []
        boxes = list(colliders) + ([(-4, 4, -4, 4, -0.5, 0.0)] if floor else [])
        for x0, x1, y0, y1, z0, z1 in boxes:
            cb = bmesh.new()
            bmesh.ops.create_cube(cb, size=1.0)
            bmesh.ops.scale(cb, vec=(x1 - x0, y1 - y0, z1 - z0), verts=cb.verts)
            if z1 > 0.01:
                bmesh.ops.bevel(cb, geom=cb.edges[:], offset=min(0.03, (z1 - z0) * 0.3, (x1 - x0) * 0.3, (y1 - y0) * 0.3), segments=3, profile=0.5, affect="EDGES")
            cm = bpy.data.meshes.new("wall")
            cb.to_mesh(cm)
            cb.free()
            c = bpy.data.objects.new("wall", cm)
            c.location = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
            scene.collection.objects.link(c)
            c.modifiers.new("col", "COLLISION")
            c.collision.thickness_outer = 0.008
            c.collision.cloth_friction = 12
            walls.append(c)
        mod = ob.modifiers.new("cloth", "CLOTH")
        st = mod.settings
        st.quality = 8
        st.mass = 0.3
        st.tension_stiffness = st.compression_stiffness = 18
        st.shear_stiffness = 6
        st.bending_stiffness = stiff
        st.air_damping = 1.0
        st.tension_damping = st.compression_damping = 8
        st.bending_damping = 0.5
        st.shrink_min = -shrink
        if pinned:
            st.vertex_group_mass = "pin"
        mod.collision_settings.collision_quality = 4
        mod.collision_settings.distance_min = 0.006
        mod.point_cache.frame_start = 1
        mod.point_cache.frame_end = frames
        scene.frame_start, scene.frame_end = 1, frames
        for fr in range(1, frames + 1):
            scene.frame_set(fr)
        if subdiv:
            s = ob.modifiers.new("sub", "SUBSURF")
            s.levels = s.render_levels = subdiv
        if thick:
            t = ob.modifiers.new("thick", "SOLIDIFY")
            t.thickness = thick
            t.offset = 1.0
        ev = ob.evaluated_get(bpy.context.evaluated_depsgraph_get())
        em = ev.to_mesh()
        out = bmesh.new()
        out.from_mesh(em)
        out.transform(ob.matrix_world)
        ev.to_mesh_clear()
        for x in [ob] + walls:
            bpy.data.objects.remove(x, do_unlink=True)
        scene.frame_set(1)
        self.merge(out, mat, 180.0)

    # ---------------------------------------------------------------- 植物
    def leaf(self, base, direction, length, width, mat, droop=0.5, fold=0.25, seg=8, twist=0.0, tip=1.6):
        """一片叶：从base沿direction长出，向下弯(droop)，中脉折起(fold)。正反两面都有。"""
        d = Vector(direction).normalized()
        side = d.cross(Vector((0, 0, 1)))
        side = side.normalized() if side.length > 1e-3 else Vector((1, 0, 0))
        side = Quaternion(d, twist) @ side
        bm = bmesh.new()
        uv = bm.loops.layers.uv.new("UVMap")
        p = Vector(base)
        rows = []
        for i in range(seg + 1):
            t = i / seg
            w = width * 0.5 * (math.sin(math.pi * min(1, t ** 0.75 * 0.97 + 0.03)) ** (1 / tip)) if i < seg else 0.0008
            rows.append((p.copy(), side.cross(d).normalized(), w))
            d = (d + Vector((0, 0, -droop / seg * (0.4 + 1.2 * t)))).normalized()
            p = p + d * (length / seg)
        ku = max(1, round(length / 0.25))
        for flip in (0, 1):
            g = [[bm.verts.new(c + side * w * k + u * (abs(k) * w * fold) - u * flip * 0.0012) for k in (-1, -0.5, 0, 0.5, 1)] for c, u, w in rows]
            for i in range(seg):
                for k in range(4):
                    q = [(i, k), (i, k + 1), (i + 1, k + 1), (i + 1, k)]
                    if flip:
                        q = q[::-1]
                    f = bm.faces.new([g[a][b] for a, b in q])
                    for l, (a, b) in zip(f.loops, q):
                        l[uv].uv = (a / seg * 0.25 * ku, 0.25 * b / 4.0)
        bm.normal_update()
        self.merge(bm, mat, 180.0)

    # ---------------------------------------------------------------- 常用小件
    def legs(self, dx, dy, h, mat, r=0.018, taper=0.65, splay=0.0, square=False, z0=0.0):
        """四条腿，顶端中心在(+-dx,+-dy)、高z0+h。splay=脚往外撇多少。"""
        for sx in (-1, 1):
            for sy in (-1, 1):
                if square:
                    self.box((sx * dx, sy * dy, z0 + h / 2), (r * 2, r * 2, h), mat, bevel=0.003, grain="z")
                else:
                    self.cyl((sx * (dx + splay), sy * (dy + splay), z0), (sx * dx, sy * dy, z0 + h), r * taper, mat, r2=r, seg=16)

    def handle(self, center, length, mat="Steel", axis="z", out=0.028, r=0.0045, normal="+x"):
        """条形拉手，立在normal方向的面上。center在面上。"""
        c, n, ax = Vector(center), dirvec(normal), AXES[axis]
        a, b = c - ax * length / 2, c + ax * length / 2
        self.tube([a, a + n * out, b + n * out, b], r, mat, seg=10, fillet=min(out * 0.5, 0.012))

    def knob(self, center, mat="Brass", r=0.013, normal="+x"):
        self.lathe([(0, 0), (r * 0.45, 0), (r * 0.4, r * 0.8), (r * 0.95, r * 1.2), (r, r * 1.6), (r * 0.7, r * 2.0), (0, r * 2.1)], mat, seg=18, matrix=frame(center, dirvec(normal)), smooth=60)

    def door(self, x, y0, y1, z0, z1, mat, thick=0.018, style="flat", handle=None, gap=0.0015, side=1, frame_w=0.055, hmat="Steel"):
        """一扇朝+X的柜门/抽屉面，背面在x，四周各留gap缝。style：flat平板 / shaker框芯 / slat竖条。
        handle："bar"/"knob"/"lip"(上沿扣手)，side=拉手靠+Y(1)还是-Y(-1)。"""
        y0, y1, z0, z1 = y0 + gap, y1 - gap, z0 + gap, z1 - gap
        w, h = y1 - y0, z1 - z0
        if style == "shaker" and min(w, h) > frame_w * 2.6:
            f = frame_w
            self.span(x, x + thick * 0.6, y0 + f * 0.8, y1 - f * 0.8, z0 + f * 0.8, z1 - f * 0.8, mat, bevel=0.0005, grain="z")
            for p, q, s, t, g in ((y0, y0 + f, z0, z1, "z"), (y1 - f, y1, z0, z1, "z"), (y0 + f, y1 - f, z0, z0 + f, "y"), (y0 + f, y1 - f, z1 - f, z1, "y")):
                self.span(x, x + thick, p, q, s, t, mat, bevel=0.0018, grain=g)
        elif style == "slat":
            n = max(3, int(w / 0.03))
            self.span(x, x + thick * 0.5, y0, y1, z0, z1, mat, bevel=0.001, grain="z")
            for i in range(n):
                c = y0 + w * (i + 0.5) / n
                self.span(x + thick * 0.4, x + thick, c - w / n * 0.33, c + w / n * 0.33, z0, z1, mat, bevel=0.002, grain="z")
        else:
            self.span(x, x + thick, y0, y1, z0, z1, mat, bevel=0.0016, grain="z" if h >= w else "y")
        tall = h >= w * 0.75
        hy = (y1 - 0.035 if side > 0 else y0 + 0.035) if tall else (y0 + y1) / 2
        hc = (x + thick, hy, (z0 + z1) / 2)
        if handle == "bar":
            self.handle(hc, min(0.22, (h if tall else w) * 0.45), hmat, "z" if tall else "y")
        elif handle == "knob":
            self.knob(hc, hmat)
        elif handle == "lip":
            self.span(x + thick - 0.002, x + thick + 0.016, y0 + w * 0.1, y1 - w * 0.1, z1 - 0.016, z1 - 0.004, hmat, bevel=0.002)

    # ---------------------------------------------------------------- 碰撞(在变换栈里也有效，旋转会并进去)
    def hit(self, x0, x1, y0, y1, z0, z1, rot=(0, 0, 0)):
        """一块碰撞盒(范围)，rot绕盒心转(度)。"""
        c = self.xf[-1] @ Vector(((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2))
        s = self.xf[-1].to_scale()
        q = self.xf[-1].to_3x3().normalized() @ euler(rot).to_3x3()
        e = q.to_euler("XYZ")
        self.hits.append(("box", tuple(c), ((x1 - x0) * s.x, (y1 - y0) * s.y, (z1 - z0) * s.z), tuple(math.degrees(v) for v in e)))

    def hit_capsule(self, p0, p1, r):
        s = self.xf[-1].to_scale()
        self.hits.append(("capsule", tuple(self.xf[-1] @ Vector(p0)), tuple(self.xf[-1] @ Vector(p1)), r * min(s)))

    def no_hit(self):
        """不挡人(薄片、高处的东西)。"""
        self.solid_default = False


# -------------------------------------------------------------------- 场景/材质
def setup_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    prefs = bpy.context.preferences.addons["cycles"].preferences
    prefs.compute_device_type = "OPTIX"
    prefs.get_devices()
    for d in prefs.devices:
        d.use = d.type == "OPTIX"
    scene.cycles.device = "GPU"
    scene.world = bpy.data.worlds.new("w")
    return scene


def clear_blocks():
    """一件做完清掉网格数据(材质和贴图留着复用)。"""
    for ob in list(bpy.data.objects):
        bpy.data.objects.remove(ob, do_unlink=True)
    for coll in (bpy.data.meshes, bpy.data.lights, bpy.data.cameras):
        for x in list(coll):
            coll.remove(x)


_images = {}


def image(name, srgb):
    if name not in _images:
        img = bpy.data.images.load(os.path.join(TEX_DIR, name + ".png"))
        img.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
        _images[name] = img
    return _images[name]


def lin(c):
    return tuple((v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4) for v in c)


def bl_material(name):
    if name in bpy.data.materials:
        return bpy.data.materials[name]
    s = materials.M[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    ns, links = m.node_tree.nodes, m.node_tree.links
    bsdf = ns["Principled BSDF"]
    tex, atlas = s["tex"], s.get("atlas", False)

    def vmath(op, src, b, c=None):
        n = ns.new("ShaderNodeVectorMath")
        n.operation = op
        links.new(src, n.inputs[0])
        n.inputs[1].default_value = b
        if c:
            n.inputs[2].default_value = c
        return n.outputs[0]

    def teximg(img, uv):
        n = ns.new("ShaderNodeTexImage")
        n.image = img
        links.new(uv, n.inputs[0])
        return n.outputs[0]
    uv = ns.new("ShaderNodeUVMap")
    uv.uv_map = "UVMap"
    k = 1.0 if atlas else 1.0 / TEX_INFO[tex]["size"]
    coord = vmath("MULTIPLY_ADD", uv.outputs[0], (k, -k, 1), (0, 1, 0))      # 贴图V向下(同UE)
    mean = 1.0 if atlas else TEX_INFO[tex]["mean"]
    base = vmath("MULTIPLY", teximg(image("T_%s_D" % tex, True), coord), tuple(v / mean for v in lin(s["tint"])))
    links.new(base, bsdf.inputs["Base Color"])
    if atlas:
        bsdf.inputs["Roughness"].default_value = s.get("rough", 0.5)
    else:
        sep = ns.new("ShaderNodeSeparateColor")
        links.new(teximg(image("T_%s_ORM" % tex, False), coord), sep.inputs[0])
        r = ns.new("ShaderNodeMath")
        r.operation = "MULTIPLY_ADD"
        r.inputs[1].default_value = s.get("rough", 1.0)
        r.inputs[2].default_value = s.get("rough_add", 0.0)
        links.new(sep.outputs[1], r.inputs[0])
        links.new(r.outputs[0], bsdf.inputs["Roughness"])
        links.new(sep.outputs[2], bsdf.inputs["Metallic"])
        nn = ns.new("ShaderNodeNormalMap")
        nn.inputs[0].default_value = s.get("normal", 1.0)
        links.new(vmath("MULTIPLY_ADD", teximg(image("T_%s_N" % tex, False), coord), (1, -1, 1), (0, 1, 0)), nn.inputs[1])
        links.new(nn.outputs[0], bsdf.inputs["Normal"])
    if s.get("emissive"):
        links.new(base, bsdf.inputs["Emission Color"])
        bsdf.inputs["Emission Strength"].default_value = s["emissive"]
    if s.get("glass") is not None:
        bsdf.inputs["Alpha"].default_value = s["glass"]
    return m


# -------------------------------------------------------------------- 收尾：法线、遮蔽、导出
def finish(a, dims=None, ao_samples=48):
    """合并好的bmesh -> 带法线/UV/顶点色的bpy对象。返回(对象, 包围盒下, 包围盒上, 碰撞体列表)。"""
    assert len(a.xf) == 1
    bm = a.bm
    bmesh.ops.triangulate(bm, faces=bm.faces)
    co = np.array([v.co for v in bm.verts])
    lo, hi = co.min(0), co.max(0)
    size = hi - lo
    scale = Vector((1, 1, 1))
    if dims:
        want = (size[0], size[1], hi[2])                  # None=这个方向按自然尺寸
        scale = Vector([(dims[i] or want[i]) / want[i] for i in range(3)])
        if any(abs(s - 1) > 0.08 for s in scale):
            print("  WARN %s natural size (%.3f, %.3f, %.3f) wanted %s" % (a.name, size[0], size[1], hi[2], dims))
    shift = (0, 0, 0) if a.keep_origin else (-(lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, 0)
    m = Matrix.Diagonal((*scale, 1)) @ Matrix.Translation(shift)
    bm.transform(m)
    lay = a.sharp                                       # 硬边：两侧面的允许平滑角取小的
    for e in bm.edges:
        if len(e.link_faces) == 2:
            lim = min(e.link_faces[0][lay], e.link_faces[1][lay])
            e.smooth = lim >= 179 or e.calc_face_angle(0) <= math.radians(lim)
    mesh = bpy.data.meshes.new(a.name)
    bm.to_mesh(mesh)
    bm.free()
    for n in a.mats:
        mesh.materials.append(bl_material(n))
    ob = bpy.data.objects.new(a.name, mesh)
    bpy.context.scene.collection.objects.link(ob)
    w = ob.modifiers.new("wn", "WEIGHTED_NORMAL")
    w.keep_sharp = True
    w.weight = 50
    bpy.context.view_layer.objects.active = ob
    ob.select_set(True)
    bpy.ops.object.modifier_apply(modifier="wn")
    bake_vertex_colors(ob, a, ao_samples)
    v = vertices(ob)
    lo, hi = v.min(0), v.max(0)
    hits = []
    for h in a.hits:
        if h[0] == "box":
            hits.append(dict(kind="box", center=[float(x) for x in m @ Vector(h[1])], size=[float(h[2][i] * scale[i]) for i in range(3)], rot=[float(x) for x in h[3]]))
        else:
            hits.append(dict(kind="capsule", p0=[float(x) for x in m @ Vector(h[1])], p1=[float(x) for x in m @ Vector(h[2])], r=float(h[3] * min(scale))))
    if not hits and a.solid_default and hi[2] - lo[2] > 0.08:
        hits.append(dict(kind="box", center=[float(x) for x in (lo + hi) / 2], size=[float(x) for x in hi - lo], rot=[0, 0, 0]))
    a.joints_out = [(n, parent, [float(x) for x in m @ Vector(pos)]) for n, parent, pos in a.joints]
    a.sockets_out = [dict(name=n, pos=[float(x) for x in m @ Vector(pos)], rot=[float(x) for x in rot]) for n, pos, rot in a.sockets]
    for h in hits:                                      # 没旋转的盒子不许伸出外形
        if h["kind"] == "box" and max(abs(r) for r in h["rot"]) < 0.01:
            for i in range(3):
                if h["center"][i] - h["size"][i] / 2 < lo[i] - 0.03 or h["center"][i] + h["size"][i] / 2 > hi[i] + 0.03:
                    print("  WARN %s collision sticks out on axis %s: %s" % (a.name, "xyz"[i], h))
    return ob, lo, hi, hits


def vertices(ob):
    v = np.empty(len(ob.data.vertices) * 3, np.float32)
    ob.data.vertices.foreach_get("co", v)
    return v.reshape(-1, 3)


def bake_vertex_colors(ob, a, samples):
    """R=遮蔽(Cycles)，G=凸棱(磨损用)，B=从底到顶0~1。"""
    scene = bpy.context.scene
    mesh = ob.data
    col = mesh.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    mesh.color_attributes.active_color = col
    v = vertices(ob)
    lo, hi = v.min(0), v.max(0)
    extra = []

    def plane(verts):
        pm = bpy.data.meshes.new("p")
        pm.from_pydata(verts, [], [(0, 1, 2, 3)])
        po = bpy.data.objects.new("p", pm)
        scene.collection.objects.link(po)
        extra.append(po)
    if a.ground:
        z = lo[2] - 0.002
        plane([(-9, -9, z), (9, -9, z), (9, 9, z), (-9, 9, z)])
    if a.wall:
        x = lo[0] - 0.02
        plane([(x, -9, -9), (x, 9, -9), (x, 9, 9), (x, -9, 9)])
    scene.world.light_settings.distance = 0.6
    scene.cycles.samples = samples
    # 嵌板、书脊这类面的角点埋在边框或旁边的东西里，直接在角点采样是全黑，插值后整块面都发黑。
    # 所以采样用一份"散面"：每个三角形各自往自己中心收35%，略微离开表面；遮挡仍由原模型提供。
    nl, npoly = len(mesh.loops), len(mesh.polygons)
    li = np.empty(nl, np.int32)
    mesh.loops.foreach_get("vertex_index", li)
    nrm = np.empty(nl * 3, np.float32)
    mesh.corner_normals.foreach_get("vector", nrm)
    nrm = nrm.reshape(-1, 3)
    tri = v[li].reshape(npoly, 3, 3)                        # finish()已经三角化
    cross = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    area = np.linalg.norm(cross, axis=1)
    fn = cross / np.maximum(area, 1e-12)[:, None]
    loose = tri + (tri.mean(1, keepdims=True) - tri) * 0.35 + fn[:, None, :] * 0.0004
    pm = bpy.data.meshes.new("ao")
    pm.vertices.add(nl)
    pm.vertices.foreach_set("co", loose.reshape(-1).astype(np.float32))
    pm.loops.add(nl)
    pm.loops.foreach_set("vertex_index", np.arange(nl, dtype=np.int32))
    pm.polygons.add(npoly)
    pm.polygons.foreach_set("loop_start", np.arange(npoly, dtype=np.int32) * 3)
    pm.update(calc_edges=True)
    pm.materials.append(mesh.materials[0])
    pcol = pm.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
    pm.color_attributes.active_color = pcol
    po = bpy.data.objects.new("ao", pm)
    scene.collection.objects.link(po)
    extra.append(po)
    po.visible_diffuse = po.visible_shadow = po.visible_glossy = po.visible_transmission = False
    bpy.ops.object.select_all(action="DESELECT")
    po.select_set(True)
    bpy.context.view_layer.objects.active = po
    bpy.ops.object.bake(type="AO", target="VERTEX_COLORS")
    c = np.empty(nl * 4, np.float32)
    pcol.data.foreach_get("color", c)
    for p in extra:
        bpy.data.objects.remove(p, do_unlink=True)
    n = nl
    c = c.reshape(n, 4)
    ao = np.clip(np.nan_to_num(c[:, 0], nan=1.0), 0, 1).reshape(npoly, 3)
    ao = np.maximum(ao, ao.max(1, keepdims=True) * 0.6).reshape(-1)     # 一个角完全被挡住时也不让整块面跟着黑
    # 同一顶点、同一法线的角取面积加权平均，圆滑表面上不留三角形的痕迹
    key = np.concatenate([li[:, None], np.round(nrm * 50).astype(np.int32)], 1)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    weight = np.repeat(area + 1e-10, 3)
    ao = (np.bincount(inv, ao * weight) / np.bincount(inv, weight))[inv]
    vn = np.empty(len(mesh.vertices) * 3, np.float32)
    mesh.vertices.foreach_get("normal", vn)
    vn = vn.reshape(-1, 3)
    ed = np.empty(len(mesh.edges) * 2, np.int32)
    mesh.edges.foreach_get("vertices", ed)
    ed = ed.reshape(-1, 2)
    d = v[ed[:, 1]] - v[ed[:, 0]]
    length = np.linalg.norm(d, axis=1) + 1e-9
    d = d / length[:, None]
    w = np.clip(0.01 / length, 0, 1)
    acc, cnt = np.zeros(len(v)), np.zeros(len(v))
    np.add.at(acc, ed[:, 0], -(d * vn[ed[:, 0]]).sum(1) * w)
    np.add.at(acc, ed[:, 1], (d * vn[ed[:, 1]]).sum(1) * w)
    np.add.at(cnt, ed[:, 0], w)
    np.add.at(cnt, ed[:, 1], w)
    edge = np.clip(acc / np.maximum(cnt, 1e-6) * 2.2, 0, 1) * (cnt > 0.15)
    c[:, 0], c[:, 1] = ao, edge[li]
    c[:, 2] = np.clip((v[li, 2] - lo[2]) / max(hi[2] - lo[2], 1e-6), 0, 1)
    c[:, 3] = 1
    col.data.foreach_set("color", c.reshape(-1))


def export_glb(ob, path, mats, joints=None, pack=None, pack_area=None, uv1=None):
    """写glb：每种材质一个primitive(UE里一个材质槽，槽名=材质名)。返回(用到的材质, 三角形数)。
    joints=[(名字, 父名, 位置)](finish之后的a.joints_out)：写成骨骼网格，每个面100%绑在它的骨骼上，骨骼只有平移。
    pack=(材质名 -> 编号或None, 合并槽名)：编号不是None的材质的面全部并进合并槽这一个primitive，编号写进TEXCOORD_1.x
    (载具材质合并，见Tools/Internal/Props/packed.py)。所有primitive都带TEXCOORD_1(不合并的写0)，UE里UV通道数一致。
    pack_area=dict：填入合并进去的每种材质的面积(平方米)，导入时按它算整辆车的平均颜色(渐变用，见packed.py)。
    uv1=(面角数, 2)：直接给第二套 UV(树的风摆数据，见 Tools/Internal/Props/treelib.py)，和 pack 不同时用。"""
    mesh = ob.data
    n, np_ = len(mesh.loops), len(mesh.polygons)

    def grab(coll, attr, count, width, dtype=np.float32):
        x = np.empty(count * width, dtype)
        coll.foreach_get(attr, x)
        return x.reshape(-1, width) if width > 1 else x
    li = grab(mesh.loops, "vertex_index", n, 1, np.int32)
    nrm = grab(mesh.corner_normals, "vector", n, 3)
    uv = grab(mesh.uv_layers["UVMap"].uv, "vector", n, 2)
    cl = grab(mesh.color_attributes["Col"].data, "color", n, 4)
    mi = grab(mesh.polygons, "material_index", np_, 1, np.int32)
    ls = grab(mesh.polygons, "loop_start", np_, 1, np.int32)
    pb = grab(mesh.attributes["bone"].data, "value", np_, 1, np.int32) if joints else None
    pos = vertices(ob)[li]
    pos = np.stack([pos[:, 0], pos[:, 2], -pos[:, 1]], 1)
    nrm = np.stack([nrm[:, 0], nrm[:, 2], -nrm[:, 1]], 1)
    nrm /= np.maximum(np.linalg.norm(nrm, axis=1, keepdims=True), 1e-9)
    col8 = (np.clip(cl, 0, 1) * 255 + 0.5).astype(np.uint8)
    blobs, views, accs, prims, used, off = [], [], [], [], [], 0

    def add(arr, ctype, typ, target, normalized=False, bounds=False):
        nonlocal off
        b = arr.tobytes()
        b += b"\0" * ((4 - len(b) % 4) % 4)
        views.append({"buffer": 0, "byteOffset": off, "byteLength": len(b), "target": target})
        ac = {"bufferView": len(views) - 1, "componentType": ctype, "count": len(arr), "type": typ}
        if normalized:
            ac["normalized"] = True
        if bounds:
            ac["min"], ac["max"] = arr.min(0).tolist(), arr.max(0).tolist()
        accs.append(ac)
        blobs.append(b)
        off += len(b)
        return len(accs) - 1
    tris = 0
    # 分组：(槽名, 这组包含的材质下标)。合并的材质都进合并槽(放在第一个合并材质出现的位置)，其余每种材质一组。
    groups, packed_ids = [], np.zeros(np_, np.float32)
    pack_fn, pack_slot = pack if pack else (None, None)
    pa = None   # 每个面的面积，只在要统计合并面积时取
    for k, name in enumerate(mats):
        pid = pack_fn(name) if pack_fn else None
        if pid is None:
            groups.append((name, [k]))
            continue
        packed_ids[mi == k] = pid
        if pack_area is not None:
            if pa is None:
                pa = grab(mesh.polygons, "area", np_, 1)
            pack_area[name] = round(float(pa[mi == k].sum()), 4)
        g = next((x for x in groups if x[0] == pack_slot), None)
        if g is None:
            groups.append((pack_slot, [k]))
        else:
            g[1].append(k)
    for name, members in groups:
        sel = np.isin(mi, members)
        f = ls[sel]
        if len(f) == 0:
            continue
        corner = (f[:, None] + np.arange(3)[None, :]).reshape(-1)
        cb = np.repeat(pb[sel], 3) if joints else np.zeros(len(corner), np.int32)
        cid = np.repeat(packed_ids[sel], 3)
        key = np.concatenate([np.round(pos[corner] * 1e5), np.round(nrm[corner] * 200), np.round(uv[corner] * 1e4), col8[corner][:, :3].astype(np.float32), cb[:, None].astype(np.float32), cid[:, None]]
                             + ([col8[corner][:, 3:].astype(np.float32), np.round(np.asarray(uv1)[corner] * 255)] if uv1 is not None else []), axis=1).astype(np.int64)
        _, first, inv = np.unique(key, axis=0, return_index=True, return_inverse=True)
        s = corner[first]
        tri = inv.reshape(-1, 3)
        tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 1] != tri[:, 2]) & (tri[:, 0] != tri[:, 2])]
        used.append(name)
        tris += len(tri)
        attrs = {"POSITION": add(pos[s].astype(np.float32), 5126, "VEC3", 34962, bounds=True), "NORMAL": add(nrm[s].astype(np.float32), 5126, "VEC3", 34962),
                 "TEXCOORD_0": add(uv[s].astype(np.float32), 5126, "VEC2", 34962), "COLOR_0": add(col8[s], 5121, "VEC4", 34962, True)}
        if pack:
            puv = np.zeros((len(s), 2), np.float32)
            puv[:, 0] = cid[first]
            attrs["TEXCOORD_1"] = add(puv, 5126, "VEC2", 34962)
        elif uv1 is not None:
            attrs["TEXCOORD_1"] = add(np.asarray(uv1, np.float32)[s], 5126, "VEC2", 34962)
        if joints:
            first_bone = cb[first]
            jt = np.zeros((len(s), 4), np.uint16)
            jt[:, 0] = first_bone
            wt = np.zeros((len(s), 4), np.float32)
            wt[:, 0] = 1.0
            attrs["JOINTS_0"] = add(jt, 5123, "VEC4", 34962)
            attrs["WEIGHTS_0"] = add(wt, 5126, "VEC4", 34962)
        prims.append({"attributes": attrs, "indices": add(tri.reshape(-1).astype(np.uint32), 5125, "SCALAR", 34963), "material": len(used) - 1})
    gltf = {"asset": {"version": "2.0", "generator": "forever furniture"}, "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "name": ob.name}],
            "meshes": [{"name": ob.name, "primitives": prims}], "materials": [{"name": x, "pbrMetallicRoughness": {"metallicFactor": 0.0}} for x in used],
            "buffers": [{"byteLength": off}], "bufferViews": views, "accessors": accs}
    if joints:
        # 骨骼节点在前(下标=骨骼序号)，网格节点在最后；骨骼只写平移(glTF坐标=(x, z, -y))，逆绑定矩阵是纯平移。
        names = [j[0] for j in joints]
        world = [(p[0], p[2], -p[1]) for _, _, p in joints]
        nodes = []
        for i, (name, parent, _) in enumerate(joints):
            base = world[names.index(parent)] if parent else (0.0, 0.0, 0.0)
            nodes.append({"name": name, "translation": [world[i][c] - base[c] for c in range(3)]})
        for i, (_, parent, _) in enumerate(joints):
            if parent:
                nodes[names.index(parent)].setdefault("children", []).append(i)
        ibm = np.zeros((len(joints), 16), np.float32)
        ibm[:, [0, 5, 10, 15]] = 1.0
        ibm[:, 12:15] = -np.array(world, np.float32)
        off_before = off
        b = ibm.tobytes()
        views.append({"buffer": 0, "byteOffset": off_before, "byteLength": len(b)})
        accs.append({"bufferView": len(views) - 1, "componentType": 5126, "count": len(joints), "type": "MAT4"})
        blobs.append(b)
        off += len(b)
        nodes.append({"mesh": 0, "skin": 0, "name": ob.name})
        gltf["nodes"] = nodes
        gltf["scenes"] = [{"nodes": [0, len(nodes) - 1]}]
        gltf["skins"] = [{"joints": list(range(len(joints))), "inverseBindMatrices": len(accs) - 1, "skeleton": 0}]
        gltf["buffers"] = [{"byteLength": off}]
    js = json.dumps(gltf).encode()
    js += b" " * ((4 - len(js) % 4) % 4)
    body = b"".join(blobs)
    with open(path, "wb") as fh:
        fh.write(struct.pack("<III", 0x46546C67, 2, 28 + len(js) + len(body)) + struct.pack("<II", len(js), 0x4E4F534A) + js + struct.pack("<II", len(body), 0x004E4942) + body)
    return used, tris


# -------------------------------------------------------------------- 预览
def render(ob, hits, path, size=420, samples=48, show_hits=False, azimuth=32, elevation=18):
    """三点布光的棚拍图。azimuth=相机绕Z偏离正面的角度。show_hits=叠加半透明的碰撞体。"""
    scene = bpy.context.scene
    added = []
    v = vertices(ob)
    lo, hi = v.min(0), v.max(0)
    c = Vector([float(x) for x in (lo + hi) / 2])
    rad = float(np.linalg.norm(hi - lo)) / 2

    def link(o):
        scene.collection.objects.link(o)
        added.append(o)
        return o

    def simple(name, color, rough, alpha=1.0):
        m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
        m.use_nodes = True
        b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = (*color, 1)
        b.inputs["Roughness"].default_value = rough
        b.inputs["Alpha"].default_value = alpha
        return m
    pm = bpy.data.meshes.new("floor")
    e, z = rad * 14, float(lo[2]) - 0.001
    pm.from_pydata([(-e, -e, z), (e, -e, z), (e, e, z), (-e, e, z)], [], [(0, 1, 2, 3)])
    pm.materials.append(simple("floor", (0.42, 0.41, 0.39), 0.7))
    link(bpy.data.objects.new("floor", pm))
    for loc, power, s, color in (((2.2, -2.6, 3.0), 260, 2.0, (1, 0.95, 0.88)), ((2.0, 3.2, 1.8), 90, 3.0, (0.85, 0.92, 1)), ((-3.0, 0.5, 3.2), 120, 2.0, (1, 1, 1))):
        ld = bpy.data.lights.new("l", "AREA")
        ld.energy, ld.size, ld.color = power * rad * rad, s * rad, color
        lamp = link(bpy.data.objects.new("l", ld))
        lamp.location = c + Vector(loc) * rad
        lamp.rotation_euler = (c - lamp.location).to_track_quat("-Z", "Y").to_euler()
    scene.world.use_nodes = True
    bg = scene.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.75, 0.82, 0.92, 1)
    bg.inputs[1].default_value = 0.35
    cd = bpy.data.cameras.new("c")
    cd.lens = 70
    cam = link(bpy.data.objects.new("c", cd))
    az, el = math.radians(-azimuth), math.radians(elevation)
    d = Vector((math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), math.sin(el)))
    cam.location = c + d * rad * 4.4
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    scene.camera = cam
    for h in hits if show_hits else []:
        bm = bmesh.new()
        if h["kind"] == "box":
            bmesh.ops.create_cube(bm, size=1.0)
            bm.transform(Matrix.Translation(h["center"]) @ euler(h["rot"]) @ Matrix.Diagonal((*h["size"], 1)))
        else:
            p0, p1 = Vector(h["p0"]), Vector(h["p1"])
            bmesh.ops.create_cone(bm, cap_ends=True, segments=16, radius1=h["r"], radius2=h["r"], depth=(p1 - p0).length)
            bm.transform(frame((p0 + p1) / 2, p1 - p0))
        hm = bpy.data.meshes.new("h")
        bm.to_mesh(hm)
        bm.free()
        hm.materials.append(simple("hit", (0.05, 0.9, 0.2), 0.5, 0.32))
        link(bpy.data.objects.new("h", hm))
    scene.render.resolution_x = scene.render.resolution_y = size
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.denoiser = "OPTIX"
    scene.view_settings.view_transform = "AgX"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    for o in added:
        bpy.data.objects.remove(o, do_unlink=True)
