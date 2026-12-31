# 碎窗的默认资产。窗的模型是 mod 指定的，主程序不认识，所以窗被打碎以后用这三件通用的：
#   SM_Window_BrokenGlow  发光假窗：1米×1米的竖直薄片，原点在底边中点(同窗的约定：宽沿X、高沿Z)，运行时按窗洞缩放
#   SM_Glass_Shard        飞溅的一片碎玻璃(约9厘米)，原点在中心
#   SM_Glass_Debris       落在地上的一摊碎玻璃：沿X宽2米(运行时不缩放，窗宽就多摆几摊)、进深0.7米，原点在中心地面
# 用法见 Source/Forever/Framework/ForeverWindowFrameworkComponent.md。都没有碰撞、不开 Nanite。
import math

import bmesh
from mathutils import Matrix

from props import prop

GLOW, SHARD = "WindowGlowBroken", "GlassShard"


def flake(a, pts, thickness, mat, matrix=None):
    """一片碎玻璃：平面多边形 pts=[(x, y)](逆时针，米)拉出厚度的薄片。"""
    bm = bmesh.new()
    uv = bm.loops.layers.uv.new("UVMap")
    bot = [bm.verts.new((x, y, 0.0)) for x, y in pts]
    top = [bm.verts.new((x, y, thickness)) for x, y in pts]
    n = len(pts)
    bm.faces.new(top)
    bm.faces.new(bot[::-1])
    for i in range(n):
        bm.faces.new([bot[i], bot[(i + 1) % n], top[(i + 1) % n], top[i]])
    for f in bm.faces:
        for l in f.loops:
            l[uv].uv = (l.vert.co.x * 4.0, l.vert.co.y * 4.0 + l.vert.co.z)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    a.merge(bm, mat, 20.0, matrix)


def polygon(rnd, size, sides):
    """不规则的凸多边形：角度和半径都抖一抖。"""
    step = 2 * math.pi / sides
    start = rnd.uniform(0, step)
    return [(math.cos(start + step * (i + rnd.uniform(-0.25, 0.25))) * size * rnd.uniform(0.55, 1.0),
             math.sin(start + step * (i + rnd.uniform(-0.25, 0.25))) * size * rnd.uniform(0.55, 1.0)) for i in range(sides)]


@prop("SM_Window_BrokenGlow", "window", keep_origin=True, nanite=False)
def broken_glow(a):
    """碎窗的发光假窗：一片竖直的薄片(顶点色B=高度，窗玻璃材质用它做上亮下暗)。"""
    a.cut, a.ground, a.solid_default = 99.0, False, False      # 不要碰撞
    a.span(-0.5, 0.5, -0.002, 0.002, 0.0, 1.0, GLOW, bevel=0, seg=1)


@prop("SM_Glass_Shard", "window", keep_origin=True, nanite=False)
def shard(a):
    """飞溅的一片碎玻璃。"""
    a.ground = False
    flake(a, [(-0.045, -0.020), (0.010, -0.032), (0.048, 0.004), (0.006, 0.030), (-0.034, 0.016)], 0.005, SHARD, Matrix.Translation((0, 0, -0.0025)))


@prop("SM_Glass_Debris", "window", keep_origin=True, nanite=False)
def debris(a):
    """地上的一摊碎玻璃：几十片大小不一的碎片，靠近中线(墙根一侧)密、往外稀；每片略微翘起、高度错开，不叠在同一个平面上。"""
    rnd = a.rnd
    count = 110
    for i in range(count):
        x = rnd.uniform(-0.97, 0.97)
        y = max(-0.33, min(0.33, rnd.gauss(0.0, 0.14)))
        size = rnd.choice((0.03, 0.04, 0.05, 0.065, 0.08, 0.10, 0.12))      # 半径；2026-12-22 用户嫌小，放大到和飞溅的碎片差不多
        m = (Matrix.Translation((x, y, 0.001 + 0.00008 * i)) @ Matrix.Rotation(rnd.uniform(0, 6.283), 4, "Z")
             @ Matrix.Rotation(math.radians(rnd.uniform(-4, 4)), 4, "X") @ Matrix.Rotation(math.radians(rnd.uniform(-4, 4)), 4, "Y"))
        flake(a, polygon(rnd, size, rnd.choice((3, 4, 4, 5))), 0.005, SHARD, m)
