# 用 bpy 做人物素体(一男一女)：隐式曲面拼出身体和头脸 -> 提取网格 -> 减面 -> 从 Mannequin 搬蒙皮权重 -> 变形目标 -> GLB。
# 网格绑在 UE Mannequin 的骨架上(骨骼名、层级、参考姿势完全照搬)，所以现有动画直接能用。
#
# 运行(先跑过 dump_reference.py，Saved/Human/ref 里有参考骨架)：
#   ../bpy_env/Scripts/python.exe make_human.py [输出目录=Saved/Human/out] [--sex male|female|both] [--draft] [--only body|head] [--no-render]
# 输出：
#   <目录>/SKM_Human_Male.glb、SKM_Human_Female.glb   骨骼网格(带变形目标)
#   <目录>/T_Human_Male_D.png 等                      头部贴图(眉毛、嘴唇、眼线；乘在肤色上)
#   <目录>/human.json                                  面数、材质段、变形目标、身高
#   <目录>/prev/*.png                                  预览图
import argparse
import json
import math
import os
import sys
import time

import bpy
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.dont_write_bytecode = True
import body as B          # noqa: E402
import head as Hd         # noqa: E402
import meshing as M       # noqa: E402
import sdf                # noqa: E402

SEXES = {"male": ("SKM_Manny_Simple", B.MALE, Hd.MALE, Hd.male_hair, Hd.PAINT_MALE), "female": ("SKM_Quinn_Simple", B.FEMALE, Hd.FEMALE, Hd.female_hair, Hd.PAINT_FEMALE)}
T0 = time.time()


def log(*a):
    print("[%6.1fs]" % (time.time() - T0), *a, flush=True)


# ============================================================================ 渲染
def setup_render():
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == "OPTIX"
        sc.cycles.device = "GPU"
        sc.cycles.denoiser = "OPTIX"
    except Exception as e:
        print("GPU unavailable:", e)
    sc.cycles.samples = 48
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    bg = sc.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.55, 0.58, 0.62, 1)
    bg.inputs[1].default_value = 0.35
    for loc, power, size, color in (((1.6, -3.0, 2.6), 90, 2.5, (1, 0.96, 0.90)), ((-2.6, -1.6, 1.6), 30, 3.0, (0.88, 0.93, 1)), ((0.5, 3.0, 2.8), 60, 2.0, (1, 1, 1))):
        ld = bpy.data.lights.new("l", "AREA")
        ld.energy, ld.size, ld.color = power, size, color
        o = bpy.data.objects.new("l", ld)
        o.location = loc
        o.rotation_euler = (Vector((0, 0, 1.0)) - Vector(loc)).to_track_quat("-Z", "Y").to_euler()
        sc.collection.objects.link(o)
    pm = bpy.data.meshes.new("floor")
    e = 20
    pm.from_pydata([(-e, -e, 0), (e, -e, 0), (e, e, 0), (-e, e, 0)], [], [(0, 1, 2, 3)])
    pm.materials.append(simple_mat("floor", (0.36, 0.36, 0.36), 0.8))
    sc.collection.objects.link(bpy.data.objects.new("floor", pm))
    cd = bpy.data.cameras.new("cam")
    cam = bpy.data.objects.new("cam", cd)
    sc.collection.objects.link(cam)
    sc.camera = cam


def simple_mat(name, color, rough, image=None, glow=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    if image is not None:
        tex = m.node_tree.nodes.new("ShaderNodeTexImage")
        image.alpha_mode = "CHANNEL_PACKED"
        tex.image = image
        mix = m.node_tree.nodes.new("ShaderNodeMixRGB")
        mix.blend_type = "MULTIPLY"
        mix.inputs[0].default_value = 1.0
        mix.inputs[1].default_value = (*color, 1)
        m.node_tree.links.new(tex.outputs["Color"], mix.inputs[2])
        m.node_tree.links.new(mix.outputs["Color"], b.inputs["Base Color"])
        if glow:
            m.node_tree.links.new(mix.outputs["Color"], b.inputs["Emission Color"])
            b.inputs["Emission Strength"].default_value = glow
    return m


def eye_mat(image, iris):
    """预览用的眼睛材质：贴图 A 通道里的虹膜区域乘上瞳色，再加一点自发光。"""
    m = bpy.data.materials.new("eye")
    m.use_nodes = True
    nt = m.node_tree
    b = nt.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = 0.25
    image.alpha_mode = "CHANNEL_PACKED"
    tex = nt.nodes.new("ShaderNodeTexImage")
    tex.image = image
    tint = nt.nodes.new("ShaderNodeMixRGB")
    tint.inputs[1].default_value = (1, 1, 1, 1)
    tint.inputs[2].default_value = (*iris, 1)
    nt.links.new(tex.outputs["Alpha"], tint.inputs[0])
    mul = nt.nodes.new("ShaderNodeMixRGB")
    mul.blend_type = "MULTIPLY"
    mul.inputs[0].default_value = 1.0
    nt.links.new(tint.outputs["Color"], mul.inputs[1])
    nt.links.new(tex.outputs["Color"], mul.inputs[2])
    nt.links.new(mul.outputs["Color"], b.inputs["Base Color"])
    nt.links.new(mul.outputs["Color"], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = 0.25
    return m


def shot(path, az, el, dist, target, size=(420, 720), lens=85):
    sc = bpy.context.scene
    cam = sc.camera
    cam.data.lens = lens
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e)))     # az=0 正面(相机在 -Y)
    cam.location = Vector(target) + d * dist
    cam.rotation_euler = (-d).to_track_quat("-Z", "Y").to_euler()
    sc.render.resolution_x, sc.render.resolution_y = size
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)


def sheet(paths, out, cols=None):
    from PIL import Image
    ims = [Image.open(p) for p in paths]
    cols = cols or len(ims)
    rows = (len(ims) + cols - 1) // cols
    w, h = ims[0].size
    s = Image.new("RGB", (w * cols, h * rows), (30, 30, 30))
    for i, im in enumerate(ims):
        s.paste(im, ((i % cols) * w, (i // cols) * h))
    s.save(out)
    for p in paths:
        os.remove(p)


class Scene:
    """预览用：把一组(顶点, 法线, 三角形, 材质)放进场景，拍完删掉。"""

    def __init__(self):
        self.obs = []

    def add(self, v, n, tri, mat, uv=None):
        me = M.to_blender(v, tri)
        for p in me.polygons:
            p.use_smooth = True
        if n is not None:
            me.normals_split_custom_set_from_vertices(np.asarray(n, np.float32).tolist())
        if uv is not None:
            layer = me.uv_layers.new(name="UVMap")
            layer.data.foreach_set("uv", np.asarray(uv, np.float32)[np.asarray(tri).ravel()].ravel())
        me.materials.append(mat)
        ob = bpy.data.objects.new("h", me)
        bpy.context.scene.collection.objects.link(ob)
        self.obs.append(ob)

    def clear(self):
        for ob in self.obs:
            me = ob.data
            bpy.data.objects.remove(ob)
            bpy.data.meshes.remove(me)
        self.obs = []


# ============================================================================ 贴图
def eye_texture(path, size=256):
    """眼睛贴图(正面投影，球面半径 30 毫米时 1 毫米 = 1/60)：眼白、竖椭圆的大虹膜、瞳孔、两点高光。
    虹膜画成浅灰，颜色由材质的 IrisTint 染；A 通道 = 虹膜区域(高光不染)。"""
    from PIL import Image
    y, x = np.mgrid[0:size, 0:size]
    mm = 68.0                                                                     # 球面半径 34 毫米：uv 一个单位 = 68 毫米
    u, v = ((x + 0.5) / size - 0.5) * mm, (0.5 - (y + 0.5) / size) * mm           # 毫米，v 向上
    rx, ry, cy = 6.6, 8.6, 0.0
    e = np.sqrt((u / rx) ** 2 + ((v - cy) / ry) ** 2)                             # 虹膜椭圆内 < 1
    t = np.clip((v - cy) / ry * 0.5 + 0.5, 0, 1)                                  # 0 底 1 顶
    val = 0.95 - 0.60 * t ** 1.3                                                  # 上暗下亮
    val = val * (1 - 0.55 * np.clip((e - 0.82) / 0.18, 0, 1))                     # 外圈一道深色边
    pe = np.sqrt((u / 2.5) ** 2 + ((v - cy - 0.6) / 3.6) ** 2)
    val = val * (1 - 0.80 * np.clip((1.0 - pe) / 0.25, 0, 1))                     # 瞳孔
    val = val + 0.30 * np.clip(1 - np.sqrt((u / 4.0) ** 2 + ((v - cy + 5.5) / 2.4) ** 2), 0, 1)       # 底部一弯亮
    m_iris = np.clip((1.0 - e) / 0.05, 0, 1)
    white = 0.97 - 0.30 * np.clip((v - 2.5) / 7.0, 0, 1)                           # 眼白，上面被睫毛压暗
    hl = np.clip((1 - np.sqrt((u + 2.6) ** 2 + (v - cy - 3.9) ** 2) / 2.1) / 0.25, 0, 1)
    hl = np.maximum(hl, np.clip((1 - np.sqrt((u - 2.7) ** 2 + (v - cy + 3.3) ** 2) / 1.0) / 0.3, 0, 1))
    g = white * (1 - m_iris) + np.clip(val, 0, 1) * m_iris
    g = g * (1 - hl) + hl
    img = np.zeros((size, size, 4), np.float32)
    img[..., 0], img[..., 1], img[..., 2] = g, g, g * (1 + 0.03 * (1 - m_iris))
    img[..., 3] = m_iris * (1 - hl)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path)


# ============================================================================ 贴图(头部)
TEX_W, TEX_H, V0 = 2048, 1024, 0.06          # 头部贴图尺寸；v 在 V0 以下是给身体用的空白


def head_uv(F, P):
    """头部柱面展开：u=绕头的方位角(0.5 是正前)，v=高度(V0~1，向上)。"""
    q = P - F["O"]
    phi = np.arctan2(q[:, 0], -q[:, 1])
    v = V0 + (1 - V0) * (P[:, 2] - F["cut"]) / (F["O"][2] + 0.20 - F["cut"])
    return np.stack([0.5 + phi / (2 * math.pi), np.clip(v, V0, 1.0)], 1)


def surface_y(F, x, z):
    """从脸的正前方沿 +Y 找表面：返回每个 (x, z) 处脸表面的 y。"""
    x, z = np.asarray(x, np.float32), np.asarray(z, np.float32)
    lo = np.full(len(x), F["O"][1] - 0.15, np.float32)
    hi = np.full(len(x), F["O"][1] - 0.02, np.float32)
    for _ in range(26):
        mid = (lo + hi) / 2
        inside = F["whole"].ev(np.stack([x, mid, z], 1)) < 0
        hi = np.where(inside, mid, hi)
        lo = np.where(inside, lo, mid)
    return (lo + hi) / 2


def head_texture(F, path):
    """头部贴图：RGB 乘在肤色上(白=不变)，A=粗糙度。画眉毛、睫毛、嘴缝和下唇、腮红，左右对称。"""
    from PIL import Image, ImageChops, ImageDraw, ImageFilter
    P, O, s = F["paint"], F["O"], F["s"]
    S = 2
    W, H = TEX_W * S, TEX_H * S
    col = Image.new("RGB", (W, H), (255, 255, 255))
    rough = Image.new("L", (W, H), 160)
    ppm = W / (2 * math.pi * 0.085)                  # 脸上每米多少像素
    c8 = lambda c: tuple(int(x * 255 + 0.5) for x in c)      # noqa: E731

    def px(pts):
        """局部 (x, z) -> 像素坐标(左右两份)。"""
        a = np.asarray(pts, float) * s
        x, z = a[:, 0], a[:, 1] + O[2]
        y = surface_y(F, x, z)
        out = []
        for sx in (1.0, -1.0):
            uv = head_uv(F, np.stack([x * sx, y, z], 1))
            out.append([(float(u * W), float((1 - v) * H)) for u, v in uv])
        return out

    def dense(pts, n=48):
        a = np.asarray(pts, float)
        t = np.linspace(0, len(a) - 1, n)
        return np.stack([np.interp(t, np.arange(len(a)), a[:, k]) for k in (0, 1)], 1)

    def stroke(draw, pts, w0, w1, color, power=1.0):
        """沿折线盖一串圆：从 w0 粗渐变到 w1 粗(米)。"""
        for line in px(dense(pts)):
            for i, (x, y) in enumerate(line):
                r = (w0 + (w1 - w0) * (i / (len(line) - 1)) ** power) * s * ppm / 2
                draw.ellipse([x - r, y - r, x + r, y + r], fill=color)

    if P["blush"]:
        (bx, bz), br, bc = P["blush"]
        layer = Image.new("RGB", (W, H), (255, 255, 255))
        d = ImageDraw.Draw(layer)
        for pts in px([(bx, bz)]):
            r = br * s * ppm
            d.ellipse([pts[0][0] - r, pts[0][1] - r * 0.7, pts[0][0] + r, pts[0][1] + r * 0.7], fill=c8(bc))
        col = ImageChops.multiply(col, layer.filter(ImageFilter.GaussianBlur(br * s * ppm * 0.6)))
    mw, mz = P["mouth"]
    layer = Image.new("RGB", (W, H), (255, 255, 255))               # 下唇一点淡淡的唇色
    d = ImageDraw.Draw(layer)
    for pts in px([(0.0, mz - 0.0042)]):
        rx, ry = mw * 0.62 * s * ppm, 0.0034 * s * ppm
        d.ellipse([pts[0][0] - rx, pts[0][1] - ry, pts[0][0] + rx, pts[0][1] + ry], fill=c8(P["lip_color"]))
    col = ImageChops.multiply(col, layer.filter(ImageFilter.GaussianBlur(0.0016 * s * ppm)))
    d, dr = ImageDraw.Draw(col), ImageDraw.Draw(rough)
    stroke(d, [(x, mz + 0.0012 * (x / mw) ** 2) for x in np.linspace(0, mw, 12)], 0.0012, 0.0007, c8(P["mouth_color"]))      # 嘴缝，嘴角微微上扬
    bpts, w0, w1, bc = P["brow"]
    stroke(d, bpts, w0, w1, c8(bc), 1.3)
    stroke(dr, bpts, w0, w1, 200, 1.3)
    half, up, low, tilt = F["hp"]["opening"]
    ex, _, ez = F["hp"]["eye"][0]
    lw, wing, lower = P["lash"]
    ta = math.radians(tilt)

    def on_eye(lx, lz):
        return (ex + lx * math.cos(ta) - lz * math.sin(ta), ez + lx * math.sin(ta) + lz * math.cos(ta))
    Ru = (half * half + up * up) / (2 * up)
    # 上睫毛：沿上弧，内眼角细、中间到外眼角粗；女的在外眼角多甩出一小段
    ts = np.linspace(-1.0, 1.0, 40)
    arc = [on_eye(half * t, math.sqrt(Ru * Ru - (half * t) ** 2) - (Ru - up) + lw * 0.45) for t in ts]
    for line in px(arc):
        for i, (x, y) in enumerate(line):
            t = ts[i]
            r = lw * (0.45 + 0.55 * min(1.0, (t + 1) / 0.8)) * s * ppm / 2
            d.ellipse([x - r, y - r, x + r, y + r], fill=c8(P["lash_color"]))
    if wing:
        stroke(d, [on_eye(half, lw * 0.45), on_eye(half + 0.0036, 0.0030)], lw, 0.0006, c8(P["lash_color"]))
    crease = [on_eye(half * t, math.sqrt(Ru * Ru - (half * t) ** 2) - (Ru - up) + lw + 0.0022) for t in np.linspace(-0.6, 0.85, 24)]
    stroke(d, crease, 0.0006, 0.0006, c8((0.72, 0.56, 0.52)))                                     # 双眼皮的线
    if lower:
        Rl = (half * half + low * low) / (2 * low)
        low_arc = [on_eye(half * t, -(math.sqrt(Rl * Rl - (half * t) ** 2) - (Rl - low)) - 0.0004) for t in np.linspace(0.25, 1.0, 20)]
        stroke(d, low_arc, 0.0005, 0.0011, c8(P["lash_color"]))
    col = col.filter(ImageFilter.GaussianBlur(S * 0.8)).resize((TEX_W, TEX_H), Image.LANCZOS)
    rough = rough.filter(ImageFilter.GaussianBlur(S * 0.8)).resize((TEX_W, TEX_H), Image.LANCZOS)
    col.putalpha(rough)
    col.save(path)


def split_seam(uv, f):
    """跨过 u 接缝(后脑勺)的三角形：把 u 小的那几个角复制成新顶点、u 加 1。返回 (uv, 三角形, 新顶点各自来自哪个旧顶点)。"""
    uv, f = uv.copy(), f.copy()
    src = list(range(len(uv)))
    extra, made = [], {}
    tu = uv[f, 0]
    for t in np.nonzero(tu.max(1) - tu.min(1) > 0.5)[0]:
        for k in range(3):
            i = int(f[t, k])
            if uv[i, 0] < 0.5:
                if i not in made:
                    made[i] = len(uv) + len(extra)
                    extra.append((uv[i, 0] + 1.0, uv[i, 1]))
                    src.append(i)
                f[t, k] = made[i]
    if extra:
        uv = np.concatenate([uv, np.array(extra)])
    return uv, f, np.array(src)


# ============================================================================ 主流程
def fields(sex):
    ref, bp, hp, hair_fn, paint = SEXES[sex]
    skel = M.Skeleton(ref)
    J = skel.J
    O = np.array([0.0, J["head"][1] + 0.004, J["head"][2]])
    head_half, eye_c, eye_r, skull = Hd.build_head(O, hp)
    body_half = B.build_body(J, bp)
    whole_half = sdf.U([body_half, head_half], 0.014)
    targets = {"Immature": sdf.MirrorX(sdf.U([B.build_body(J, B.immature(bp, sex)), head_half], 0.014)),
               "ChildFace": sdf.MirrorX(sdf.U([body_half, Hd.build_head(O, Hd.child_face(hp))[0]], 0.014))}
    hair_half = hair_fn(O, hp["s"], skull, head_half)
    return dict(sex=sex, skel=skel, O=O, s=hp["s"], hp=hp, paint=paint, targets=targets, whole_half=whole_half, whole=sdf.MirrorX(whole_half), hair_half=hair_half, hair=sdf.MirrorX(hair_half),
                eye_c=eye_c, eye_r=eye_r, cut=J["neck_01"][2] + 0.028)


def build_head_mesh(F, args):
    O, cut = F["O"], F["cut"]
    step = 0.002 if args.draft else 0.00125
    hv, hf = M.extract(F["whole_half"], (0.0, O[1] - 0.15, cut), (0.125, O[1] + 0.135, O[2] + 0.215), step, z_bottom=cut)
    raw = len(hf)
    q = hv - O
    keep = 0.6 * np.clip((-0.035 - q[:, 1]) / 0.03, 0, 1) * (np.abs(q[:, 2] - 0.03) < 0.075)        # 脸正面少减，眼裂一圈更少减
    ex, _, ez = F["hp"]["eye"][0]
    eye = np.sqrt((np.abs(q[:, 0]) - ex * F["s"]) ** 2 + (q[:, 2] - ez * F["s"]) ** 2) < 0.030
    keep = np.where(eye & (q[:, 1] < -0.05), 0.85, keep)
    ea = np.array(F["hp"]["ear"][0]) * F["s"]                # 耳朵很薄，不多留面会被减成一块方片
    ear = (np.abs(q[:, 0]) > ea[0] - 0.004) & (np.abs(q[:, 1] - ea[1] - 0.012) < 0.028) & (np.abs(q[:, 2] - ea[2]) < 0.040)
    keep = np.where(ear, 0.8, keep)
    hv, hf = M.decimate(hv, hf, args.head_tris, keep)
    log(F["sex"], "head tris", raw, "->", len(hf))
    return hv, hf


def build_extras(F, args):
    """头发和眼球(都 100% 绑头骨骼)。返回 {名字: (顶点, 法线, uv 或 None, 三角形)}。"""
    O = F["O"]
    step = 0.0025 if args.draft else 0.0015
    v, f = M.extract(F["hair_half"], (0.0, O[1] - 0.16, O[2] - 0.13), (0.145, O[1] + 0.17, O[2] + 0.25), step)
    raw = len(f)
    v, f = M.decimate(v, f, args.hair_tris)
    log(F["sex"], "hair tris", raw, "->", len(f))
    out = {"Hair": (v, sdf.gradient(F["hair"], v), None, f)}
    ev, en, euv, et = Hd.eyeball(F["eye_c"], F["eye_r"], F["hp"]["eye_span"])
    mir = np.array([-1.0, 1.0, 1.0])
    out["Eye"] = (np.concatenate([ev, ev * mir]), np.concatenate([en, en * mir]), np.concatenate([euv, euv * [-1, 1] + [1, 0]]), np.concatenate([et, et[:, ::-1] + len(ev)]))
    out["Eye"] = out["Eye"][:3] + (M.orient_like(out["Eye"][0], out["Eye"][3].copy(), out["Eye"][1]),)
    return out


def build(F, args):
    sex, skel, cut = F["sex"], F["skel"], F["cut"]
    step_b = 0.005 if args.draft else 0.003
    log(sex, "extract body")
    bv, bf = M.extract(F["whole_half"], (0.0, -0.30, -0.012), (0.60, 0.17, cut), step_b, z_top=cut - 0.004)       # 留 4 毫米给缝合带
    raw = len(bf)
    bv, bf = M.decimate(bv, bf, args.body_tris)
    log(sex, "body tris", raw, "->", len(bf))
    hv, hf = build_head_mesh(F, args)
    lb, lh = M.boundary_loops(bf), M.boundary_loops(hf)
    log(sex, "boundary loops body", [len(x) for x in lb], "head", [len(x) for x in lh])
    v = np.concatenate([bv, hv])
    nrm = sdf.gradient(F["whole"], v)
    zt = M.orient_like(v, M.zipper(bv, max(lb, key=len), hv, max(lh, key=len), len(bv)), nrm)
    f = np.concatenate([bf, hf + len(bv), zt])
    log(sex, "skin tris", len(f), "verts", len(v), "height %.3f" % v[:, 2].max())
    # 自检：眼睛那块球冠有没有从脸皮里穿出来——球冠范围内、眼裂以外、朝外的皮肤顶点落到了球面里面(眼裂以内的是洞壁和洞底，被球冠挡着，不算)
    ec, axis = F["eye_c"]
    half, up, low, _ = F["hp"]["opening"]
    for sx in (1.0, -1.0):
        mir = np.array([sx, 1, 1])
        ax = axis * mir
        q = v - ec * mir
        dist = np.linalg.norm(q, axis=1)
        side = q @ np.array([-ax[1], ax[0], 0.0])
        in_cap = (q @ ax) / np.maximum(dist, 1e-9) > math.cos(math.radians(F["hp"]["eye_span"]))
        in_opening = (np.abs(side) < (half + 0.0015) * F["s"]) & (q[:, 2] < (up + 0.0015) * F["s"]) & (q[:, 2] > -(low + 0.0015) * F["s"])
        bad = in_cap & ~in_opening & (np.einsum("ij,ij->i", nrm, q) > 0.3 * dist) & (dist < F["eye_r"] + 0.0004)
        if bad.any():
            log(sex, "WARNING eye pokes through skin:", int(bad.sum()), "verts, deepest %.2f mm" % ((F["eye_r"] - dist[bad].min()) * 1000))
    W = M.smooth_weights(M.transfer_weights(skel, v), f, 2)
    is_head = np.arange(len(v)) >= len(bv)
    # 下巴以上整个头 100% 跟头骨骼(和眼球、头发一样)：不然转头时脸皮相对眼球有一点滑动，眼白会从眼皮里穿出来
    t = np.clip(((v[:, 2] - F["O"][2]) / F["s"] + 0.070) / 0.040, 0, 1) * is_head
    t = (t * t * (3 - 2 * t))[:, None]
    rigid = np.zeros_like(W)
    rigid[:, skel.names.index("head")] = 1
    W = W * (1 - t) + rigid * t
    idx, w = M.prune_weights(W)
    uv = np.where(is_head[:, None], head_uv(F, v), np.array([[0.5, 0.02]]))
    uv, f, src = split_seam(uv, f)
    v, is_head = v[src], is_head[src]
    morphs = {}
    for name, field in F["targets"].items():
        d = project(field, v) - v
        d[is_head if name == "Immature" else ~is_head] = 0
        d[np.linalg.norm(d, axis=1) < 0.0002] = 0
        morphs[name] = d
        log(sex, "morph", name, "moved", int((np.abs(d).sum(1) > 0).sum()), "max %.1f mm" % (np.linalg.norm(d, axis=1).max() * 1000))
    return dict(F, v=v, n=nrm[src], f=f, uv=uv, idx=idx[src], w=w[src], is_head=is_head, morphs=morphs, extras=build_extras(F, args))


def project(field, P, iters=7):
    """把点沿目标形状的梯度挪到目标表面上(只挪离表面超过 0.3 毫米的)。"""
    P = np.asarray(P, np.float32).copy()
    sel = np.abs(field.ev(P)) > 0.0003
    Q = P[sel]
    for _ in range(iters):
        Q = Q - field.ev(Q)[:, None] * sdf.gradient(field, Q)
    P[sel] = Q
    return P.astype(np.float64)


REGIONS = [("Hands", ("hand", "index", "middle", "ring", "pinky", "thumb")), ("Forearms", ("lowerarm",)), ("UpperArms", ("upperarm",)), ("Feet", ("foot", "ball")),
           ("Calves", ("calf",)), ("Thighs", ("thigh",)), ("Hips", ("pelvis", "spine_01", "spine_02")), ("Torso", ("spine", "clavicle", "neck", "head", "root"))]
SLOTS = ["Head", "Torso", "Hips", "UpperArms", "Forearms", "Hands", "Thighs", "Calves", "Feet", "Hair", "Eye"]


def sections(h):
    """按部位拆成材质段(以后穿衣服时把被盖住的部位隐藏)。部位看每个三角形三个顶点权重最大的骨骼。"""
    skel, f = h["skel"], h["f"]
    region_of_bone = []
    for name in skel.names:
        region_of_bone.append(next((SLOTS.index(r) for r, pre in REGIONS if name.startswith(pre)), SLOTS.index("Torso")))      # ik_ 等没有权重的骨骼随便归一个
    vr = np.array(region_of_bone)[h["idx"][:, 0]]
    tr = vr[f]
    reg = np.where(tr[:, 0] == tr[:, 1], tr[:, 0], np.where(tr[:, 1] == tr[:, 2], tr[:, 1], tr[:, 0]))
    reg[h["is_head"][f].any(1)] = SLOTS.index("Head")
    names = list(h["morphs"])
    out = []
    for k, slot in enumerate(SLOTS[:9]):
        t = f[reg == k]
        used, inv = np.unique(t, return_inverse=True)
        uv = h["uv"][used].copy()
        uv[:, 1] = 1 - uv[:, 1]
        out.append(dict(name=slot, pos=h["v"][used], nrm=h["n"][used], uv=uv, joints=h["idx"][used], weights=h["w"][used], tri=inv.reshape(-1, 3),
                        morphs=[h["morphs"][n][used] for n in names]))
    hi = skel.names.index("head")
    for slot in ("Hair", "Eye"):
        v, n, uv, t = h["extras"][slot]
        uv = np.zeros((len(v), 2)) if uv is None else np.stack([uv[:, 0], 1 - uv[:, 1]], 1)
        jt = np.zeros((len(v), 4), np.uint16)
        jt[:, 0] = hi
        wt = np.zeros((len(v), 4), np.float32)
        wt[:, 0] = 1
        out.append(dict(name=slot, pos=v, nrm=n, uv=uv, joints=jt, weights=wt, tri=t, morphs=[np.zeros_like(v) for _ in names]))
    return out, names


def export(h, out):
    sex = h["sex"]
    secs, names = sections(h)
    name = "SKM_Human_" + sex.capitalize()
    M.write_glb(os.path.join(out, name + ".glb"), h["skel"], name, secs, names)
    allv = np.concatenate([s["pos"] for s in secs])
    info = dict(mesh=name, texture="T_Human_%s_D" % sex.capitalize(), skeleton_ref=SEXES[sex][0], slots=[s["name"] for s in secs],
                tris={s["name"]: int(len(s["tri"])) for s in secs}, total_tris=int(sum(len(s["tri"]) for s in secs)), verts=int(len(allv)),
                morphs=names, height=round(float(allv[:, 2].max()), 4), bones=h["skel"].names,
                skin=list(SKIN[sex]), hair=list(HAIR[sex]), iris=list(IRIS[sex]),
                eye_height=round(float(h["eye_c"][0][2]), 4), head_origin=[round(float(x), 4) for x in h["O"]])
    log(sex, "export", name, "tris", info["total_tris"], info["tris"])
    return info


SKIN = {"male": (0.90, 0.72, 0.63), "female": (0.93, 0.76, 0.68)}
HAIR = {"male": (0.16, 0.11, 0.09), "female": (0.55, 0.33, 0.20)}
IRIS = {"male": (0.22, 0.42, 0.80), "female": (0.22, 0.62, 0.42)}


def add_extras(sc, extras, sex, eye_img, xform=None):
    for name, (v, n, uv, f) in extras.items():
        if xform is not None:
            v = xform(v)
            n = None
        mat = eye_mat(eye_img, IRIS[sex]) if name == "Eye" else simple_mat("hair", HAIR[sex], 0.5)
        sc.add(v, n, f, mat, uv)


def preview_head(F, hv, hn, hf, huv, extras, out, tag, eye_img):
    sc = Scene()
    sc.add(hv, hn, hf, simple_mat("skin", SKIN[F["sex"]], 0.5, F["tex"]), huv)
    add_extras(sc, extras, F["sex"], eye_img)
    tgt = tuple(F["O"] + np.array([0, 0, 0.055 * F["s"]]))
    paths = []
    for i, (az, el) in enumerate(((0, 0), (35, 5), (90, 0), (-145, 10))):
        p = os.path.join(out, "prev", "_%s_%d.png" % (tag, i))
        shot(p, az, el, 1.75, tgt, size=(520, 620), lens=135)
        paths.append(p)
    sc.clear()
    # 不带头发、不带贴图的白模：正面、四分之三、侧面，看脸本身的起伏
    sc.add(hv, hn, hf, simple_mat("clay", (0.72, 0.72, 0.72), 0.6))
    for i, (az, el) in enumerate(((0, 0), (45, 0), (90, 0), (60, -25))):
        p = os.path.join(out, "prev", "_%s_c%d.png" % (tag, i))
        shot(p, az, el, 1.75, tgt, size=(520, 620), lens=135)
        paths.append(p)
    sc.clear()
    sheet(paths, os.path.join(out, "prev", tag + ".png"), 4)


def preview_body(h, out, tag, eye_img):
    skel, v, f, sex = h["skel"], h["v"], h["f"], h["sex"]
    skin = simple_mat("skin", SKIN[sex], 0.55, h["tex"])
    sc = Scene()
    paths = []
    tz = v[:, 2].max() / 2
    sc.add(v, h["n"], f, skin, h["uv"])
    add_extras(sc, h["extras"], sex, eye_img)
    for i, az in enumerate((0, 35, 90, 180)):
        p = os.path.join(out, "prev", "_%s_%d.png" % (tag, i))
        shot(p, az, 4, 5.6, (0, -0.02, tz))
        paths.append(p)
    sc.clear()
    # 摆姿势看蒙皮：抬臂屈肘、抬腿屈膝、握拳、转头
    R = M.rot
    rots = {"upperarm_l": R((0, 1, 0), 50), "lowerarm_l": R((0, 0, 1), -80), "upperarm_r": R((0, 1, 0), 110), "thigh_l": R((1, 0, 0), 70),
            "calf_l": R((1, 0, 0), -80), "head": R((0, 0, 1), 35), "spine_03": R((0, 0, 1), -15)}
    across = B.unit(skel.J["index_01_r"] - skel.J["pinky_01_r"])
    for fgr in ("index", "middle", "ring", "pinky"):
        for k in ("01", "02", "03"):
            rots["%s_%s_r" % (fgr, k)] = R(across, -65)
    pv = M.pose(skel, v, h["idx"], h["w"], rots)
    hi = skel.names.index("head")
    head_m = M.pose(skel, np.zeros((1, 3)), np.array([[hi, 0, 0, 0]]), np.array([[1.0, 0, 0, 0]]), rots)

    def xf(x):
        return M.pose(skel, x, np.tile(np.array([[hi, 0, 0, 0]]), (len(x), 1)), np.tile(np.array([[1.0, 0, 0, 0]]), (len(x), 1)), rots)
    sc.add(pv, None, f, skin, h["uv"])
    add_extras(sc, h["extras"], sex, eye_img, xf)
    for i, az in enumerate((0, 60, 150)):
        p = os.path.join(out, "prev", "_%s_p%d.png" % (tag, i))
        shot(p, az, 8, 5.9, (0, -0.05, tz + 0.08))
        paths.append(p)
    hand = pv[np.isin(h["idx"][:, 0], [skel.names.index("hand_r")])].mean(0)
    p = os.path.join(out, "prev", "_%s_hand.png" % tag)
    shot(p, 200, 10, 1.1, tuple(hand))
    paths.append(p)
    sc.clear()
    sheet(paths, os.path.join(out, "prev", tag + ".png"), 4)


def preview_morphs(h, out, tag, eye_img):
    """两个变形目标拉满的样子：左边两张原样，右边两张拉满；下面是脸。"""
    sex, f = h["sex"], h["f"]
    skin = simple_mat("skin", SKIN[sex], 0.55, h["tex"])
    paths = []
    tz = h["v"][:, 2].max() / 2
    tgt = tuple(h["O"] + np.array([0, 0, 0.05 * h["s"]]))
    for k, (v, tagk) in enumerate(((h["v"], "base"), (h["v"] + h["morphs"]["Immature"] + h["morphs"]["ChildFace"], "morph"))):
        sc = Scene()
        sc.add(v, None if k else h["n"], f, skin, h["uv"])
        add_extras(sc, h["extras"], sex, eye_img)
        for i, az in enumerate((20, 90)):
            p = os.path.join(out, "prev", "_%s_%s%d.png" % (tag, tagk, i))
            shot(p, az, 4, 5.0, (0, -0.02, tz + 0.25), size=(360, 520))
            paths.append(p)
        for i, az in enumerate((0, 90)):
            p = os.path.join(out, "prev", "_%s_%sh%d.png" % (tag, tagk, i))
            shot(p, az, 0, 1.45, tgt, size=(360, 520), lens=135)
            paths.append(p)
        sc.clear()
    sheet(paths, os.path.join(out, "prev", tag + ".png"), 4)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default=os.path.abspath(os.path.join(HERE, "..", "..", "..", "Saved", "Human", "out")))
    ap.add_argument("--sex", default="both")
    ap.add_argument("--only", default="")
    ap.add_argument("--draft", action="store_true")
    ap.add_argument("--no-render", action="store_true")
    ap.add_argument("--body-tris", type=int, default=6880)
    ap.add_argument("--head-tris", type=int, default=4200)
    ap.add_argument("--hair-tris", type=int, default=3600)
    args = ap.parse_args(sys.argv[1:])
    os.makedirs(os.path.join(args.out, "prev"), exist_ok=True)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    eye_path = os.path.join(args.out, "T_Human_Eye.png")
    eye_texture(eye_path)
    eye_img = None
    if not args.no_render:
        setup_render()
        eye_img = bpy.data.images.load(eye_path)
    infos = {}
    for sex in (["male", "female"] if args.sex == "both" else [args.sex]):
        F = fields(sex)
        tex_path = os.path.join(args.out, "T_Human_%s_D.png" % sex.capitalize())
        head_texture(F, tex_path)
        F["tex"] = None if args.no_render else bpy.data.images.load(tex_path)
        if args.only == "head":
            hv, hf = build_head_mesh(F, args)
            huv, hf, src = split_seam(head_uv(F, hv), hf)
            preview_head(F, hv[src], sdf.gradient(F["whole"], hv)[src], hf, huv, build_extras(F, args), args.out, "head_" + sex, eye_img)
            continue
        h = build(F, args)
        infos[sex] = export(h, args.out)
        if not args.no_render:
            preview_body(h, args.out, "body_" + sex, eye_img)
            sel = h["is_head"][h["f"]].all(1)
            preview_head(F, h["v"], h["n"], h["f"][sel], h["uv"], h["extras"], args.out, "head_" + sex, eye_img)
            preview_morphs(h, args.out, "morph_" + sex, eye_img)
    if infos and not args.only:
        json.dump(infos, open(os.path.join(args.out, "human.json"), "w", encoding="utf-8"), indent=1)
    log("done")


main()
