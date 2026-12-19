# 用 bpy 做一头荷斯坦奶牛：建模(放样)、程序贴图、骨骼、解析权重、5 段原地循环动画，导出带蒙皮和全部动作的 GLB。
# 不依赖 flib/props(牛要平滑蒙皮和动画，和家具那套"每个面100%绑一根骨骼"不是一回事)。
#
# 运行：
#   ../bpy_env/Scripts/python.exe make_cow.py [输出目录=本目录下的 Out/cow] [--no-render] [--only model|anims]
# 输出：
#   <目录>/SKM_Cow.glb      骨骼网格 + 5 段动画(Cow_Graze/Cow_Idle/Cow_LookAround/Cow_TailSwish/Cow_Chew，30fps)
#   <目录>/T_Cow_D.png      1024 颜色贴图
#   <目录>/cow.json         尺寸/三角形数/骨骼/动画长度/物理盒(import_cow.py 读)
#   <目录>/prev/*.png       模型多角度图和每段动画的分帧图
#
# 约定：单位米，+X 头的方向，+Z 上，+Y 是牛的左手边；原点在四蹄中间的地面。导出走 Blender 自带 glTF 导出器(Y-up)，
# 进 UE 后 = (x, -y, z) 厘米，头朝 +X。
#
# 做法：
#   模型  全部是"放样"：一串截面(超椭圆)沿中心线排开，样条加密。躯干+颈+头是一条放样(截面用上缘点T/下缘点B定)，
#         四条腿、尾巴、角、耳朵、乳房、眼睛各自一条，插进躯干里。
#   贴图  每条放样在图集里占一个矩形(u=沿放样方向，v=绕一圈)；每个像素先算出它在模型上的三维位置，再用三维噪声定黑白斑，
#         所以斑块跨部件连续、没有接缝。
#   权重  不用自动权重(互相穿插的壳体热扩散权重不可靠)：每个顶点按它在放样上的位置对骨骼链做平滑过渡，腿不会带动肚子。
#   动画  每帧用函数算各骨骼"模型轴向上的转角"(绕Y=俯仰，正值低头；绕Z=偏航，正值向左；绕X=横滚)，换算到骨骼局部后逐帧打关键帧。
#         脊柱和 root 不动(没有 IK，脊柱一动蹄子就滑)，呼吸靠 belly 骨骼缩放。
import argparse
import json
import math
import os
import struct
import sys

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector

TS = 1024          # 贴图边长
PAD = 5            # 图集里每块四周留的像素
FPS = 30
UY = np.array([0.0, 1.0, 0.0])


# ============================================================================ 小工具
def smooth(x):
    x = np.clip(x, 0.0, 1.0)
    return x * x * (3 - 2 * x)


def sstep(a, b, x):
    """x 从 a 到 b 时 0→1 的平滑台阶(a 可以大于 b)。"""
    return smooth((np.asarray(x, float) - a) / (b - a))


def cr(P, sub):
    """Catmull-Rom 加密：每两个控制点之间插成 sub 段。"""
    P = np.asarray(P, float)
    if sub <= 1:
        return P.copy()
    ext = np.vstack([2 * P[0] - P[1], P, 2 * P[-1] - P[-2]])
    out = []
    for i in range(len(P) - 1):
        p0, p1, p2, p3 = ext[i], ext[i + 1], ext[i + 2], ext[i + 3]
        for j in range(sub):
            t = j / sub
            out.append(0.5 * (2 * p1 + (-p0 + p2) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t + (-p0 + 3 * p1 - 3 * p2 + p3) * t ** 3))
    out.append(P[-1])
    return np.array(out)


def ring(c, u, v, w, ht, hb, n, tp, S, th0):
    """一圈截面：超椭圆，u 方向半宽 w，v 方向上 ht 下 hb，n=方度(2=椭圆)，tp>0 上窄下宽。返回(点, 归一化高度, 角度)。"""
    th = th0 + np.arange(S) * 2 * math.pi / S
    cs, sn = np.cos(th), np.sin(th)
    cs[np.abs(cs) < 1e-9] = 0.0
    sn[np.abs(sn) < 1e-9] = 0.0
    e = 2.0 / n
    zn = np.sign(sn) * np.abs(sn) ** e
    yy = w * np.sign(cs) * np.abs(cs) ** e * (1 - tp * zn)
    zz = np.where(sn >= 0, ht, hb) * zn
    return c + np.outer(yy, u) + np.outer(zz, v), zn, th


class Part:
    """一条放样：grid[R,S,3] 顶点，cen[R,3] 中心线，W{骨骼名: [R,S]权重}。"""

    def __init__(self, name, region, grid, cen, th, hn, sub=1, cap0=0.0, cap1=0.0):
        self.name, self.region, self.grid, self.cen, self.th, self.hn, self.sub = name, region, grid, cen, th, hn, sub
        self.R, self.S = grid.shape[:2]
        self.cap0, self.cap1 = cap0, cap1      # 两端封口的鼓出量(None=不封)
        self.W = {}
        self.rect = None
        self.tex_scale = 1.0
        self.extra = {}

    def rigid(self, bone):
        self.W = {bone: np.ones((self.R, self.S))}
        return self

    def mirrored(self, name):
        g, c = self.grid.copy(), self.cen.copy()
        g[..., 1] *= -1
        c[..., 1] *= -1
        p = Part(name, self.region, g, c, self.th, self.hn, self.sub, self.cap0, self.cap1)
        p.W = {(k[:-2] + "_r" if k.endswith("_l") else k): v.copy() for k, v in self.W.items()}
        p.tex_scale = self.tex_scale
        p.extra = dict(self.extra)
        return p

    def length(self):
        return float(np.linalg.norm(np.diff(self.cen, axis=0), axis=1).sum())

    def girth(self):
        g = np.concatenate([self.grid, self.grid[:, :1]], 1)
        return float(np.linalg.norm(np.diff(g, axis=1), axis=2).sum(1).max())


def loft_tb(name, region, st, sub, S, th0=-math.pi / 2, **kw):
    """躯干式放样。站点 = (上缘x, 上缘z, 下缘x, 下缘z, 半宽, 方度, 上窄, 最宽处离下缘的比例)。"""
    a = cr(st, sub)
    R = len(a)
    grid, cen = np.zeros((R, S, 3)), np.zeros((R, 3))
    for i, (tx, tz, bx, bz, w, n, tp, f) in enumerate(a):
        T, B = np.array([tx, 0, tz]), np.array([bx, 0, bz])
        d = T - B
        L = np.linalg.norm(d)
        cen[i] = B + f * d
        grid[i], hn, th = ring(cen[i], UY, d / L, w, (1 - f) * L, f * L, n, tp, S, th0)
    return Part(name, region, grid, cen, th, hn, sub, **kw)


def loft_path(name, region, st, sub, S, side=(0, 1, 0), th0=0.0, n=2.0, flat=False, **kw):
    """沿中心线放样。站点 = (x, y, z, a, b)：a=v方向半径，b=u方向半径；v=切线×side，u=v×切线。
    腿(切线朝下、side=+Y)：u=+Y(外侧)，v=+X(前)。flat=截面保持水平。"""
    a = cr(st, sub)
    R = len(a)
    cen = a[:, :3].copy()
    tan = np.gradient(cen, axis=0)
    tan /= np.linalg.norm(tan, axis=1, keepdims=True)
    side = np.asarray(side, float)
    grid = np.zeros((R, S, 3))
    for i in range(R):
        if flat:
            u, v = UY, np.array([1.0, 0, 0])
        else:
            v = np.cross(tan[i], side)
            v /= np.linalg.norm(v)
            u = np.cross(v, tan[i])
        grid[i], hn, th = ring(cen[i], u, v, a[i, 4], a[i, 3], a[i, 3], n, 0.0, S, th0)
    return Part(name, region, grid, cen, th, hn, sub, **kw)


def ellipsoid(name, region, c, r, rings, S, **kw):
    st = []
    for j in range(rings):
        ph = math.pi * (j + 0.6) / (rings + 0.2)
        st.append((c[0] - r[0] * math.cos(ph), c[1], c[2], r[2] * math.sin(ph), r[1] * math.sin(ph)))
    return loft_path(name, region, st, 1, S, cap0=r[0] * 0.12, cap1=r[0] * 0.12, **kw)


def chain(s, spec):
    """骨骼链权重。spec=[骨0, (关节位置, 过渡宽度, 骨1), ...]，s 递增方向和链一致。"""
    names = [spec[0]] + [j[2] for j in spec[1:]]
    B = [np.ones_like(s)] + [sstep(j[0] - j[1] / 2, j[0] + j[1] / 2, s) for j in spec[1:]]
    out = {}
    for i, nm in enumerate(names):
        w = B[i] * (1 - B[i + 1]) if i + 1 < len(B) else B[i]
        out[nm] = out.get(nm, 0) + w
    tot = sum(out.values())
    return {k: v / tot for k, v in out.items()}


def bumps(part, items):
    """鼓包/凹坑：(中心, 半径, 幅度)，沿"离中心线向外"的方向推顶点；y≠0 的自动左右各一个。"""
    for (c, rad, amp) in items:
        for sy in ((1, -1) if abs(c[1]) > 1e-6 else (1,)):
            cc = np.array([c[0], c[1] * sy, c[2]])
            d = part.grid - cc
            g = amp * np.exp(-(d ** 2).sum(-1) / (rad * rad))
            out = part.grid - part.cen[:, None, :]
            out /= np.maximum(np.linalg.norm(out, axis=-1, keepdims=True), 1e-9)
            part.grid = part.grid + out * g[..., None]


# ============================================================================ 模型
SUB_T, S_T = 3, 32          # 躯干：每站加密3段，一圈32点
HEAD0, HEAD1 = 15, 20       # 头的站号范围(枕部→口鼻)


def torso_stations():
    #        上缘x   上缘z   下缘x   下缘z   半宽   方度  上窄   f
    body = [(-0.915, 1.330, -0.905, 1.020, 0.100, 2.3, 0.00, 0.50),    # 0 臀端
            (-0.890, 1.400, -0.890, 0.920, 0.190, 2.5, 0.00, 0.50),    # 1 坐骨
            (-0.780, 1.435, -0.800, 0.820, 0.250, 2.7, 0.00, 0.48),    # 2
            (-0.600, 1.445, -0.620, 0.750, 0.285, 2.8, 0.00, 0.46),    # 3 髋
            (-0.420, 1.450, -0.440, 0.690, 0.310, 3.0, 0.00, 0.45),    # 4 腰角(髋骨最宽)
            (-0.220, 1.440, -0.230, 0.630, 0.355, 2.5, 0.15, 0.45),    # 5 腰
            (0.000, 1.430, 0.000, 0.595, 0.385, 2.4, 0.18, 0.45),      # 6 肚子最粗
            (0.220, 1.430, 0.220, 0.600, 0.375, 2.4, 0.18, 0.45),      # 7
            (0.400, 1.440, 0.420, 0.625, 0.330, 2.4, 0.20, 0.45),      # 8 胸围
            (0.550, 1.455, 0.600, 0.655, 0.270, 2.3, 0.25, 0.45),      # 9 鬐甲
            (0.660, 1.440, 0.760, 0.700, 0.225, 2.3, 0.30, 0.45),      # 10 肩前
            (0.780, 1.400, 0.880, 0.790, 0.175, 2.2, 0.20, 0.47),      # 11 颈根/胸垂
            (0.920, 1.385, 0.990, 0.900, 0.130, 2.2, 0.10, 0.50),      # 12
            (1.050, 1.385, 1.090, 0.990, 0.108, 2.2, 0.00, 0.50),      # 13
            (1.160, 1.400, 1.170, 1.070, 0.100, 2.2, 0.00, 0.52)]      # 14 喉
    P, J, N, C = (1.250, 1.425), (1.215, 1.115), (1.560, 0.990), (1.470, 0.900)   # 枕、下颌角、鼻尖、下巴
    head = []
    for t, w, n in ((0.0, 0.115, 2.6), (0.25, 0.120, 2.6), (0.5, 0.098, 2.5), (0.75, 0.085, 2.6), (0.92, 0.088, 2.8), (1.0, 0.078, 2.8)):
        head.append((P[0] + (N[0] - P[0]) * t, P[1] + (N[1] - P[1]) * t, J[0] + (C[0] - J[0]) * t, J[1] + (C[1] - J[1]) * t, w, n, 0.0, 0.55))
    head.append((1.556, 0.944, 1.516, 0.904, 0.035, 2.4, 0.0, 0.5))        # 21 口鼻前端收口
    return body + head


def build_parts():
    parts = []
    # ---------------- 躯干 + 颈 + 头
    t = loft_tb("torso", "torso", torso_stations(), SUB_T, S_T, cap0=0.012, cap1=0.004)
    bumps(t, [((-0.42, 0.27, 1.40), 0.085, 0.035),      # 腰角
              ((-0.89, 0.13, 1.37), 0.065, 0.028),      # 坐骨端
              ((-0.86, 0.0, 1.43), 0.07, 0.018),        # 尾根
              ((-0.23, 0.33, 1.26), 0.12, -0.030),      # 肷窝
              ((0.50, 0.0, 1.455), 0.12, 0.012),        # 鬐甲
              ((1.325, 0.105, 1.300), 0.040, 0.012),    # 眉弓
              ((1.300, 0.115, 1.130), 0.060, 0.010),    # 腮
              ((1.530, 0.050, 1.000), 0.030, 0.008)])   # 鼻孔鼓起
    sidx = np.arange(t.R) / SUB_T
    th_h = np.clip((sidx - HEAD0) / (HEAD1 - HEAD0), 0, 1.2)[:, None]       # 头上的位置 0枕→1口鼻
    s = t.cen[:, 0][:, None] - 0.12 * np.maximum(0, -t.hn)[None, :]            # 下半圈的关节往后挪：胸垂跟胸不跟颈
    W = chain(s, ["pelvis", (-0.38, 0.22, "spine_01"), (-0.05, 0.24, "spine_02"), (0.30, 0.24, "spine_03"),
                  (0.74, 0.26, "neck_01"), (0.90, 0.16, "neck_02"), (1.06, 0.14, "neck_03"), (1.195, 0.07, "head")])
    # 下颌：后半段柔和过渡(腮)，前半段在嘴线那一排四边形上一刀切(嘴线=离底 67.5°~78.75° 之间)
    ang = np.abs(np.degrees(t.th) + 90.0)
    ang = np.minimum(ang, 360 - ang)[None, :]                                   # 离最底下那个点的角度 0..180
    soft = sstep(0.15, -0.6, t.hn)[None, :] * np.ones_like(th_h)
    sharp = (ang <= 67.5 + 1.0).astype(float) * np.ones_like(th_h)
    mixf = sstep(0.45, 0.65, th_h)
    wj = (soft * (1 - mixf) + sharp * mixf) * sstep(0.0, 0.35, th_h)
    # 呼吸：肚子那一段分一部分权重给 belly
    x = t.cen[:, 0][:, None]
    wb = 0.65 * sstep(-0.42, -0.15, x) * sstep(0.60, 0.35, x) * (1 - 0.6 * np.maximum(0, t.hn)[None, :])
    W = {k: v * (1 - wj - wb) for k, v in W.items()}
    W["jaw"], W["belly"] = wj, wb
    t.W = W
    t.extra["sidx"] = sidx
    parts.append(t)

    def at(si, k):      # 躯干表面上的点和朝外方向
        i = int(round(si * SUB_T))
        o = t.grid[i, k] - t.cen[i]
        return t.grid[i, k].copy(), o / np.linalg.norm(o)
    anchors = {}

    def thick(z):       # 膝/跗以下加粗一成(蹄冠处不变，要套进蹄子里)
        return 1.12 if 0.12 < z < 0.70 else 1.0

    # ---------------- 前腿(左)
    fl = [(0.580, 0.120, 1.260, 0.080, 0.030), (0.600, 0.150, 1.150, 0.150, 0.050), (0.630, 0.200, 0.950, 0.165, 0.100),
          (0.620, 0.200, 0.780, 0.115, 0.085), (0.620, 0.190, 0.650, 0.085, 0.066), (0.625, 0.185, 0.520, 0.062, 0.052),
          (0.632, 0.185, 0.430, 0.058, 0.054), (0.638, 0.185, 0.385, 0.061, 0.056), (0.632, 0.185, 0.330, 0.046, 0.044),
          (0.628, 0.185, 0.220, 0.038, 0.036), (0.630, 0.185, 0.145, 0.046, 0.043), (0.645, 0.185, 0.100, 0.042, 0.042),
          (0.655, 0.185, 0.065, 0.030, 0.029)]
    fl = [(x, y, z, a * thick(z), b * thick(z)) for x, y, z, a, b in fl]
    p = loft_path("leg_f_l", "leg", fl, 2, 16, th0=math.pi, n=2.2)
    p.W = chain(-p.grid[..., 2], ["spine_03", (-1.10, 0.25, "upperarm_l"), (-0.78, 0.14, "forearm_l"), (-0.385, 0.08, "cannon_f_l"), (-0.145, 0.05, "foot_f_l")])
    parts += [p, p.mirrored("leg_f_r")]
    # ---------------- 后腿(左)
    hl = [(-0.610, 0.120, 1.300, 0.100, 0.030), (-0.630, 0.160, 1.190, 0.200, 0.055), (-0.620, 0.205, 1.000, 0.235, 0.105),
          (-0.590, 0.210, 0.850, 0.190, 0.095), (-0.650, 0.200, 0.720, 0.120, 0.075), (-0.730, 0.190, 0.600, 0.078, 0.058),
          (-0.790, 0.185, 0.520, 0.070, 0.050), (-0.790, 0.185, 0.450, 0.055, 0.045), (-0.765, 0.185, 0.360, 0.042, 0.038),
          (-0.740, 0.185, 0.240, 0.038, 0.036), (-0.725, 0.185, 0.150, 0.046, 0.043), (-0.700, 0.185, 0.100, 0.042, 0.042),
          (-0.685, 0.185, 0.065, 0.030, 0.029)]
    hl = [(x, y, z, a * thick(z), b * thick(z)) for x, y, z, a, b in hl]
    p = loft_path("leg_h_l", "leg", hl, 2, 16, th0=math.pi, n=2.2)
    p.W = chain(-p.grid[..., 2], ["pelvis", (-1.12, 0.30, "thigh_l"), (-0.85, 0.16, "shin_l"), (-0.52, 0.09, "cannon_h_l"), (-0.15, 0.05, "foot_h_l")])
    parts += [p, p.mirrored("leg_h_r")]
    # ---------------- 蹄(前面开一道缝=偶蹄)
    for nm, x0, bone in (("hoof_f_l", 0.655, "foot_f_l"), ("hoof_h_l", -0.685, "foot_h_l")):
        hs = [(x0, 0.185, 0.085, 0.050, 0.048), (x0 + 0.010, 0.185, 0.045, 0.061, 0.055), (x0 + 0.015, 0.185, 0.0, 0.067, 0.059)]
        p = loft_path(nm, "hoof", hs, 2, 16, th0=math.pi, n=2.4, flat=True).rigid(bone)
        d = np.degrees(p.th) % 360
        notch = 1 - 0.30 * np.exp(-((d - 90) / 16) ** 2) - 0.12 * np.exp(-((d - 270) / 16) ** 2)
        p.grid = p.cen[:, None, :] + (p.grid - p.cen[:, None, :]) * notch[None, :, None]
        parts += [p, p.mirrored(nm[:-2] + "_r")]
    # ---------------- 乳房 + 乳头
    parts.append(ellipsoid("udder", "udder", (-0.50, 0.0, 0.745), (0.25, 0.15, 0.20), 9, 16, th0=-math.pi / 2).rigid("pelvis"))
    for i, (x, y) in enumerate(((-0.40, 0.065), (-0.40, -0.065), (-0.60, 0.060), (-0.60, -0.060))):
        ts = [(x, y, 0.590, 0.020, 0.020), (x, y, 0.555, 0.017, 0.017), (x, y, 0.520, 0.015, 0.015), (x, y, 0.502, 0.009, 0.009)]
        parts.append(loft_path("teat_%d" % i, "teat", ts, 1, 8, flat=True, cap1=0.004).rigid("pelvis"))
    # ---------------- 尾巴 + 尾梢毛簇
    tl = [(-0.860, 0, 1.400, 0.040, 0.045), (-0.930, 0, 1.385, 0.038, 0.042), (-0.985, 0, 1.320, 0.033, 0.035), (-1.000, 0, 1.200, 0.027, 0.029),
          (-1.002, 0, 1.050, 0.023, 0.024), (-1.000, 0, 0.900, 0.019, 0.020), (-0.995, 0, 0.760, 0.017, 0.017), (-0.990, 0, 0.672, 0.016, 0.016)]
    p = loft_path("tail", "tail", tl, 2, 8, th0=math.pi / 2)
    arc = np.concatenate([[0], np.cumsum(np.linalg.norm(np.diff(p.cen, axis=0), axis=1))])
    tail_heads = [(-0.920, 0, 1.390), (-0.998, 0, 1.240), (-1.002, 0, 1.020), (-0.998, 0, 0.820), (-0.990, 0, 0.620)]
    spec = ["pelvis"]
    for i, h in enumerate(tail_heads):
        sj = arc[np.argmin(np.linalg.norm(p.cen - np.array(h), axis=1))]
        spec.append((sj, 0.05 if i == 0 else 0.14, "tail_%02d" % (i + 1)))
    p.W = chain(arc[:, None] * np.ones((1, p.S)), spec)
    parts.append(p)
    tf = [(-0.990, 0, 0.690, 0.010, 0.010), (-0.990, 0, 0.660, 0.027, 0.026), (-0.989, 0, 0.600, 0.036, 0.032), (-0.987, 0, 0.510, 0.042, 0.037), (-0.985, 0, 0.410, 0.036, 0.031), (-0.984, 0, 0.335, 0.016, 0.014)]
    parts.append(loft_path("tuft", "tuft", tf, 2, 10, th0=math.pi / 2, cap1=0.03).rigid("tail_05"))
    # ---------------- 耳朵(左)：扁叶片，朝外略朝后
    base, out = at(14.8, 11)
    d = np.array([-0.28, 1.0, 0.04])
    d /= np.linalg.norm(d)
    es = []
    for f, a, b in ((-0.10, 0.020, 0.016), (0.10, 0.045, 0.016), (0.35, 0.062, 0.013), (0.62, 0.056, 0.010), (0.85, 0.036, 0.008), (1.0, 0.012, 0.005)):
        c = base + d * 0.20 * f
        es.append((c[0], c[1], c[2], a, b))
    p = loft_path("ear_l", "ear", es, 2, 10, side=(1, 0, 0), n=2.0, cap1=0.006).rigid("ear_l")
    anchors["ear_l"] = (base.tolist(), (base + d * 0.20).tolist())
    parts += [p, p.mirrored("ear_r")]
    # ---------------- 角(左)：短，朝外上再略朝前
    base, out = at(15.1, 13)
    hs = [(-0.004, -0.012, -0.012, 0.025), (0.000, 0.035, 0.030, 0.022), (0.018, 0.075, 0.078, 0.015), (0.042, 0.092, 0.128, 0.005)]
    p = loft_path("horn_l", "horn", [(base[0] + a, base[1] + b, base[2] + c, r, r) for a, b, c, r in hs], 2, 8, side=(1, 0, 0), cap1=0.004).rigid("head")
    parts += [p, p.mirrored("horn_r")]
    # ---------------- 眼(左)
    base, out = at(16.0, 11)
    c = base - out * 0.010
    p = ellipsoid("eye_l", "eye", c, (0.024, 0.022, 0.024), 5, 10).rigid("head")
    p.tex_scale = 2.0
    parts += [p, p.mirrored("eye_r")]
    anchors["eye_l"] = c.tolist()
    anchors["nostril_l"] = at(19.9, 12)[0].tolist()
    return parts, anchors


# ============================================================================ 图集 + 贴图
def pack(parts):
    order = sorted(parts, key=lambda p: -p.girth() * p.tex_scale)
    dens = 400.0
    while True:
        x, y, rowh, ok = PAD, PAD, 0, True
        for p in order:
            pw = max(10, int(round(p.length() * dens * p.tex_scale)))
            ph = max(10, int(round(p.girth() * dens * p.tex_scale)))
            if pw + 2 * PAD > TS:
                ok = False
                break
            if x + pw + PAD > TS:
                x, y, rowh = PAD, y + rowh + 2 * PAD, 0
            p.rect = (x, y, pw, ph)
            x += pw + 2 * PAD
            rowh = max(rowh, ph)
            if y + rowh + PAD > TS:
                ok = False
                break
        if ok:
            return dens
        dens *= 0.98


class Noise:
    def __init__(self, seed):
        r = np.random.RandomState(seed)
        self.perm = r.permutation(256).astype(np.int64)
        self.val = r.rand(256) * 2 - 1

    def __call__(self, P):
        i = np.floor(P).astype(np.int64)
        f = P - i
        f = f * f * (3 - 2 * f)
        out = 0.0
        for dx in (0, 1):
            hx = self.perm[(i[..., 0] + dx) & 255]
            wx = f[..., 0] if dx else 1 - f[..., 0]
            for dy in (0, 1):
                hy = self.perm[(hx + i[..., 1] + dy) & 255]
                wy = f[..., 1] if dy else 1 - f[..., 1]
                for dz in (0, 1):
                    h = self.perm[(hy + i[..., 2] + dz) & 255]
                    out = out + self.val[h] * wx * wy * (f[..., 2] if dz else 1 - f[..., 2])
        return out


_noises = {}


def fbm(P, seed, octaves=3, lac=2.0, gain=0.5):
    out, amp, tot = 0.0, 1.0, 0.0
    for o in range(octaves):
        nz = _noises.setdefault((seed, o), Noise(seed * 31 + o))
        out = out + amp * nz(P * (lac ** o) + 17.3 * o)
        tot += amp
        amp *= gain
    return out / tot


WHITE = np.array([0.900, 0.880, 0.840])
BLACK = np.array([0.045, 0.042, 0.040])
PINK = np.array([0.800, 0.560, 0.530])


def lerp(a, b, m):
    return a + (b - a) * m[..., None]


def black_mask(P, extra=0.0):
    """这一点是黑斑的程度 0..1。三维噪声 + 人为的偏置(头颈肩和臀偏黑，腹和四肢偏白，脸上一道白)。"""
    x, y, z = P[..., 0], P[..., 1], P[..., 2]
    warp = np.stack([fbm(P * 2.2 + 11.0, 1), fbm(P * 2.2 + 23.0, 2), fbm(P * 2.2 + 37.0, 3)], -1) * 0.30
    F = fbm((P + warp) * 1.6 + 4.2, 7, 3) * 2.6
    F = F + 0.10 * fbm(P * 11.0, 9, 2)
    body = sstep(1.12, 1.00, x)                                     # 1=躯干和腿，0=头
    B = -1.6 * sstep(0.95, 0.50, z) * body                          # 腹、腿：白
    B = B + 0.20 * np.exp(-((x - 0.80) / 0.30) ** 2)                # 颈肩：偏黑
    B = B + 0.25 * sstep(-0.45, -0.75, x) * sstep(0.9, 1.1, z)      # 臀：偏黑
    B = B - 0.12 * np.exp(-((x - 0.22) / 0.18) ** 2)                # 肩后一道白
    head = 1 - body
    B = B + 0.55 * head
    sig = 0.022 + 0.045 * np.exp(-((x - 1.33) / 0.07) ** 2)         # 脸上的白流星：额头宽，往鼻梁收窄
    B = B - 2.5 * head * np.exp(-(y / sig) ** 2) * sstep(1.20, 1.27, x)
    return sstep(-0.05, 0.05, F + B + extra)


def fur(P, extra=0.0):
    m = black_mask(P, extra)
    col = lerp(WHITE, BLACK, m)
    g = 1 + 0.07 * fbm(P * 45.0, 21, 2) + 0.05 * fbm(P * 9.0, 22, 2)
    return col * g[..., None]


def shade(part, P, FI, FK, anchors):
    reg = part.region
    t = FI / (part.R - 1)
    thd = np.degrees(part.th[0]) + FK * 360.0 / part.S
    x, y, z = P[..., 0], P[..., 1], P[..., 2]
    if reg == "torso":
        col = fur(P)
        si = FI / part.sub
        nz = fbm(P * 30.0, 31, 2)
        pink = sstep(19.15, 19.55, si + 0.35 * nz)
        pc = PINK * (1 + 0.10 * fbm(P * 60.0, 32, 2))[..., None]
        pc = lerp(pc, np.array([0.25, 0.17, 0.17]), 0.55 * sstep(0.1, 0.5, fbm(P * 22.0, 33, 2)))     # 口鼻上的深色斑
        col = lerp(col, pc, pink)
        for sy in (1, -1):                                               # 鼻孔
            n = np.array(anchors["nostril_l"]) * np.array([1, sy, 1])
            d = (P - n) * np.array([1.0, 0.7, 1.4])
            col = lerp(col, np.array([0.05, 0.03, 0.03]), np.exp(-(d ** 2).sum(-1) / 0.013 ** 2))
        for sy in (1, -1):
            e = np.array(anchors["eye_l"]) * np.array([1, sy, 1])
            col = lerp(col, np.array([0.30, 0.24, 0.21]), 0.8 * np.exp(-((P - e) ** 2).sum(-1) / 0.034 ** 2))
        line = np.maximum(np.exp(-((FK - 6.5) / 0.22) ** 2), np.exp(-((FK - 25.5) / 0.22) ** 2)) * sstep(17.6, 18.0, si)   # 嘴线
        col = lerp(col, np.array([0.10, 0.05, 0.05]), line)
        return col
    if reg == "leg":
        col = fur(P)
        dirt = sstep(0.16, 0.06, z) * 0.35
        return lerp(col, np.array([0.55, 0.47, 0.38]), dirt)
    if reg == "tail":
        return fur(P, 0.15)
    if reg == "tuft":
        c = np.array([0.900, 0.860, 0.760]) * (1 + 0.07 * fbm(np.stack([thd / 9.0, z * 6.0, x * 0], -1), 41, 2))[..., None]
        return c
    if reg == "hoof":
        g = 1 + 0.25 * fbm(np.stack([thd / 14.0, z * 60.0, x * 0], -1), 42, 2)
        return np.array([0.150, 0.125, 0.110]) * g[..., None]
    if reg == "udder":
        g = 1 + 0.06 * fbm(P * 25.0, 43, 2)
        return np.array([0.880, 0.660, 0.620]) * g[..., None]
    if reg == "teat":
        return np.array([0.820, 0.540, 0.520]) * np.ones(P.shape[:2] + (1,))
    if reg == "ear":
        col = fur(P, 0.9)
        inner = sstep(0.25, 0.75, np.cos(np.radians(thd))) * sstep(0.12, 0.3, t) * sstep(1.0, 0.85, t)
        return lerp(col, np.array([0.62, 0.45, 0.42]), inner * 0.85)
    if reg == "horn":
        return lerp(np.array([0.82, 0.77, 0.63]) * np.ones(P.shape[:2] + (1,)), np.array([0.16, 0.13, 0.11]), sstep(0.62, 0.98, t))
    if reg == "eye":
        return np.array([0.030, 0.022, 0.018]) * np.ones(P.shape[:2] + (1,))
    return np.ones(P.shape[:2] + (3,)) * 0.5


def make_texture(parts, anchors, path):
    from PIL import Image
    img = np.zeros((TS, TS, 3))
    img[:] = WHITE * 0.9
    for p in parts:
        x0, y0, pw, ph = p.rect
        xs = np.arange(max(0, x0 - PAD), min(TS, x0 + pw + PAD))
        ys = np.arange(max(0, y0 - PAD), min(TS, y0 + ph + PAD))
        fi = np.clip((xs + 0.5 - x0) / pw, 0, 1) * (p.R - 1)
        fk = ((ys + 0.5 - y0) / ph * p.S) % p.S
        i0 = np.minimum(np.floor(fi).astype(int), p.R - 2)
        a = (fi - i0)[None, :, None]
        k0 = np.floor(fk).astype(int) % p.S
        k1 = (k0 + 1) % p.S
        b = (fk - np.floor(fk))[:, None, None]
        G = p.grid
        P = (G[i0][:, k0].transpose(1, 0, 2) * (1 - a) + G[i0 + 1][:, k0].transpose(1, 0, 2) * a) * (1 - b) + \
            (G[i0][:, k1].transpose(1, 0, 2) * (1 - a) + G[i0 + 1][:, k1].transpose(1, 0, 2) * a) * b
        FI = np.broadcast_to(fi[None, :], P.shape[:2])
        FK = np.broadcast_to(fk[:, None], P.shape[:2])
        img[ys[0]:ys[-1] + 1, xs[0]:xs[-1] + 1] = shade(p, P, FI, FK, anchors)
    Image.fromarray((np.clip(img, 0, 1) * 255 + 0.5).astype(np.uint8)).save(path)


# ============================================================================ 网格
def build_mesh(parts):
    verts, faces, uvs, wts = [], [], [], []
    tris = 0
    ranges = {}
    for p in parts:
        base = len(verts)
        R, S = p.R, p.S
        x0, y0, pw, ph = p.rect
        verts += p.grid.reshape(-1, 3).tolist()
        names = list(p.W)
        Wa = np.stack([p.W[n] for n in names], -1).reshape(R * S, -1)
        for row in Wa:
            wts.append({names[j]: float(row[j]) for j in range(len(names)) if row[j] > 1e-4})

        def uv(i, k):
            return ((x0 + pw * i / (R - 1)) / TS, 1 - (y0 + ph * k / S) / TS)
        pf, pu = [], []
        for i in range(R - 1):
            for k in range(S):
                k1 = (k + 1) % S
                pf.append((base + i * S + k, base + (i + 1) * S + k, base + (i + 1) * S + k1, base + i * S + k1))
                pu.append((uv(i, k), uv(i + 1, k), uv(i + 1, k + 1), uv(i, k + 1)))
        for end, bulge in ((0, p.cap0), (R - 1, p.cap1)):
            if bulge is None:
                continue
            tan = p.cen[1] - p.cen[0] if end == 0 else p.cen[-1] - p.cen[-2]
            tan = tan / np.linalg.norm(tan) * (-1 if end == 0 else 1)
            ci = len(verts)
            verts.append((p.grid[end].mean(0) + tan * bulge).tolist())
            acc = {}
            for k in range(S):
                for n, w in wts[base + end * S + k].items():
                    acc[n] = acc.get(n, 0) + w / S
            wts.append(acc)
            for k in range(S):
                k1 = (k + 1) % S
                pf.append((ci, base + end * S + k, base + end * S + k1))
                pu.append((uv(end, k + 0.5), uv(end, k), uv(end, k + 1)))
        # 朝向：按封闭壳体的有向体积判断，负的整体翻面
        V = np.array(verts)
        vol = 0.0
        for f in pf:
            for j in range(1, len(f) - 1):
                vol += np.dot(V[f[0]], np.cross(V[f[j]], V[f[j + 1]]))
        if vol < 0:
            pf = [f[::-1] for f in pf]
            pu = [u[::-1] for u in pu]
        tris += sum(len(f) - 2 for f in pf)
        ranges[p.name] = (base, len(verts), len(faces), len(faces) + len(pf))
        faces += pf
        uvs += pu
    return verts, faces, uvs, wts, tris, ranges


def overlap_check(me, ranges, th=0.004):
    """叠层自查：某个部件露在外面的顶点，离另一个部件的表面不到 th 且朝向相同(夹角<30度)的个数。"""
    from mathutils.bvhtree import BVHTree
    co = [v.co.copy() for v in me.vertices]
    no = [v.normal.copy() for v in me.vertices]
    trees = {}
    for name, (v0, v1, f0, f1) in ranges.items():
        trees[name] = BVHTree.FromPolygons(co[v0:v1], [[i - v0 for i in me.polygons[f].vertices] for f in range(f0, f1)])
    total = 0
    for a, (v0, v1, _, _) in ranges.items():
        for b in ranges:
            if a == b:
                continue
            n = 0
            for i in range(v0, v1):
                loc, nrm, _, _ = trees[b].find_nearest(co[i], th)
                if loc is not None and nrm.dot(no[i]) > 0.87:
                    n += 1
            if n:
                total += n
                print("COW overlap %s on %s: %d verts within %.0f mm" % (a, b, n, th * 1000))
    print("COW overlap total %d" % total)


# ============================================================================ 骨骼
def bone_table(anchors):
    L = [("root", None, (0, 0, 0), (0, 0, 0.15)),
         ("pelvis", "root", (-0.50, 0, 1.22), (-0.85, 0, 1.26)),
         ("spine_01", "pelvis", (-0.38, 0, 1.20), (-0.05, 0, 1.18)),
         ("spine_02", "spine_01", (-0.05, 0, 1.18), (0.30, 0, 1.18)),
         ("spine_03", "spine_02", (0.30, 0, 1.18), (0.64, 0, 1.10)),
         ("belly", "spine_02", (0.00, 0, 1.05), (0.25, 0, 1.05)),
         ("neck_01", "spine_03", (0.64, 0, 1.10), (0.86, 0, 1.16)),
         ("neck_02", "neck_01", (0.86, 0, 1.16), (1.05, 0, 1.215)),
         ("neck_03", "neck_02", (1.05, 0, 1.215), (1.205, 0, 1.27)),
         ("head", "neck_03", (1.205, 0, 1.27), (1.50, 0, 0.99)),
         ("jaw", "head", (1.23, 0, 1.16), (1.47, 0, 0.93)),
         ("ear_l", "head", tuple(anchors["ear_l"][0]), tuple(anchors["ear_l"][1])),
         ("tail_01", "pelvis", (-0.920, 0, 1.390), (-0.998, 0, 1.240)),
         ("tail_02", "tail_01", (-0.998, 0, 1.240), (-1.002, 0, 1.020)),
         ("tail_03", "tail_02", (-1.002, 0, 1.020), (-0.998, 0, 0.820)),
         ("tail_04", "tail_03", (-0.998, 0, 0.820), (-0.990, 0, 0.620)),
         ("tail_05", "tail_04", (-0.990, 0, 0.620), (-0.984, 0, 0.335)),
         ("upperarm_l", "spine_03", (0.620, 0.180, 1.050), (0.620, 0.200, 0.780)),
         ("forearm_l", "upperarm_l", (0.620, 0.200, 0.780), (0.638, 0.185, 0.385)),
         ("cannon_f_l", "forearm_l", (0.638, 0.185, 0.385), (0.630, 0.185, 0.145)),
         ("foot_f_l", "cannon_f_l", (0.630, 0.185, 0.145), (0.670, 0.185, 0.0)),
         ("thigh_l", "pelvis", (-0.650, 0.190, 1.120), (-0.510, 0.210, 0.850)),
         ("shin_l", "thigh_l", (-0.510, 0.210, 0.850), (-0.790, 0.185, 0.520)),
         ("cannon_h_l", "shin_l", (-0.790, 0.185, 0.520), (-0.725, 0.185, 0.150)),
         ("foot_h_l", "cannon_h_l", (-0.725, 0.185, 0.150), (-0.670, 0.185, 0.0))]
    out = []
    for n, par, h, t in L:
        out.append((n, par, h, t))
        if n.endswith("_l"):
            rp = par[:-2] + "_r" if par.endswith("_l") else par
            out.append((n[:-2] + "_r", rp, (h[0], -h[1], h[2]), (t[0], -t[1], t[2])))
    return out


# ============================================================================ 动画
def Q(rx=0.0, ry=0.0, rz=0.0):
    """模型轴向上的转动：先绕X横滚，再绕Y俯仰(正=朝前的东西往下)，再绕Z偏航(正=朝左)。"""
    return (Matrix.Rotation(math.radians(rz), 3, "Z") @ Matrix.Rotation(math.radians(ry), 3, "Y") @ Matrix.Rotation(math.radians(rx), 3, "X")).to_quaternion()


def QA(axis, deg):
    return Quaternion(Vector(axis).normalized(), math.radians(deg))


def wave(t, freq, phase=0.0):
    return math.sin(2 * math.pi * (freq * t + phase))


def pulse(t, c, w):
    """以 c 为中心、半宽 w 的一个鼓包(按 1 周期循环)。"""
    d = ((t - c + 0.5) % 1.0) - 0.5
    return math.cos(0.5 * math.pi * d / w) ** 2 if abs(d) < w else 0.0


def ease(t, knots):
    """分段平滑插值的周期曲线，knots=[(t, 值), ...]，首尾值要相同。"""
    t = t % 1.0
    for (t0, v0), (t1, v1) in zip(knots, knots[1:]):
        if t0 <= t <= t1:
            return v0 + (v1 - v0) * float(smooth((t - t0) / (t1 - t0)))
    return knots[-1][1]


JAW_N = (0.69, 0.0, 0.72)        # 嘴的平面的法线(下颌左右磨动绕它转)


def tail(p, t, amp, freq, lag=0.09, lift=0.0, phase=0.0):
    for i, a in enumerate((0.35, 0.6, 0.8, 1.0, 1.1)):
        p["tail_%02d" % (i + 1)] = Q(rx=amp * a * wave(t, freq, phase - lag * i), ry=lift if i == 0 else lift * 0.3)


def ears(p, t, flicks, base=(0.0, 0.0), amp=26.0):
    """flicks=[(哪只 l/r, 中心, 半宽)]：耳朵快速前后抖两下。base=(往后收的角度, 往上抬的角度)。"""
    for side, sgn in (("l", 1.0), ("r", -1.0)):
        a = base[0] + 2.0 * wave(t, 2, 0.1 if side == "l" else 0.45)
        for s, c, w in flicks:
            if s == side:
                a += amp * pulse(t, c, w) * math.sin(2 * math.pi * 2.0 * ((t - c + 0.5) % 1.0 - 0.5) / (2 * w))
        p["ear_" + side] = Q(rz=sgn * a, rx=sgn * base[1])


def breathe(sc, t, n, amount=0.05):
    s = 1 + amount * (0.5 - 0.5 * math.cos(2 * math.pi * n * t))
    sc["belly"] = (s, 1.0, s)


def chew(p, t, n, opening, grind, base=1.0, env=1.0):
    c = 2 * math.pi * n * t
    p["jaw"] = QA(JAW_N, env * grind * math.sin(c)) @ Q(ry=env * (base + opening * (0.5 + 0.5 * math.sin(c + 1.2))))


def anim_graze(t):
    p, sc = {}, {}
    sway, nod = wave(t, 1), wave(t, 3)
    p["neck_01"] = Q(ry=46 + 1.5 * nod, rz=3 * sway)
    p["neck_02"] = Q(ry=28 + 1.0 * nod, rz=5 * sway)
    p["neck_03"] = Q(ry=20, rz=5 * sway)
    p["head"] = Q(ry=-50 - 3.0 * wave(t, 3, 0.2), rz=4 * sway, rx=3 * wave(t, 2))
    chew(p, t, 8, 5.0, 5.0, base=1.0)
    tail(p, t, 5.0 + 20.0 * pulse(t, 0.72, 0.14), 2, lift=4.0 * pulse(t, 0.72, 0.14))
    ears(p, t, [("l", 0.30, 0.05)], base=(12.0, -6.0))
    breathe(sc, t, 3)
    return p, sc


def anim_idle(t):
    p, sc = {}, {}
    b = wave(t, 2, -0.25)
    p["neck_01"] = Q(ry=1.2 * wave(t, 1) - 0.8 * b, rz=1.0 * wave(t, 1, 0.3))
    p["neck_02"] = Q(ry=0.8 * wave(t, 1, 0.1))
    p["head"] = Q(ry=1.5 * wave(t, 1, 0.2), rz=1.5 * wave(t, 1, 0.4))
    tail(p, t, 5.0, 1, lag=0.07)
    ears(p, t, [("l", 0.24, 0.04), ("r", 0.63, 0.04), ("l", 0.70, 0.035)])
    breathe(sc, t, 2)
    return p, sc


def anim_look(t):
    p, sc = {}, {}
    yaw = ease(t, [(0.0, 0.0), (0.17, 1.0), (0.30, 1.0), (0.50, 0.0), (0.67, -1.0), (0.80, -1.0), (1.0, 0.0)])
    up = abs(yaw) ** 0.7
    p["neck_01"] = Q(ry=-9 * up, rz=13 * yaw)
    p["neck_02"] = Q(ry=-6 * up, rz=15 * yaw)
    p["neck_03"] = Q(ry=-4 * up, rz=13 * yaw)
    p["head"] = Q(ry=6 * up + 1.0 * wave(t, 2), rz=14 * yaw, rx=-4 * yaw)
    tail(p, t, 4.0, 1, lag=0.07)
    ears(p, t, [("r", 0.42, 0.035)], base=(-10.0 * up, 6.0 * up))
    breathe(sc, t, 3)
    return p, sc


def anim_swish(t):
    p, sc = {}, {}
    env = 0.55 + 0.45 * (0.5 - 0.5 * math.cos(2 * math.pi * t))
    tail(p, t, 24.0 * env, 3, lag=0.10, lift=7.0 * env)
    # 左后腿：抬起(髋屈、膝屈、跗屈)再跺下去
    L = ease(t, [(0.0, 0.0), (0.50, 0.0), (0.60, 1.0), (0.645, -0.04), (0.70, 0.0), (1.0, 0.0)])
    p["thigh_l"] = Q(ry=-10 * L)
    p["shin_l"] = Q(ry=24 * L)
    p["cannon_h_l"] = Q(ry=-26 * L)
    p["foot_h_l"] = Q(ry=20 * max(L, 0))
    back = pulse(t, 0.50, 0.22)
    p["neck_01"] = Q(rz=6 * back, ry=1.0 * wave(t, 1))
    p["neck_02"] = Q(rz=6 * back)
    p["head"] = Q(rz=6 * back, ry=1.5 * wave(t, 1, 0.2))
    ears(p, t, [("l", 0.15, 0.05), ("r", 0.40, 0.05), ("l", 0.80, 0.05)])
    breathe(sc, t, 2)
    return p, sc


def anim_chew(t):
    p, sc = {}, {}
    p["neck_01"] = Q(ry=-3 + 0.8 * wave(t, 1))
    p["neck_02"] = Q(ry=-3)
    p["neck_03"] = Q(ry=-2, rz=1.0 * wave(t, 1, 0.3))
    p["head"] = Q(ry=-14 + 1.0 * wave(t, 5, 0.1), rz=1.5 * wave(t, 1, 0.2), rx=1.5 * wave(t, 5))
    chew(p, t, 5, 4.0, 8.0, base=1.5)
    tail(p, t, 5.0, 1, lag=0.07)
    ears(p, t, [("r", 0.55, 0.05)])
    breathe(sc, t, 2)
    return p, sc


ANIMS = [("Cow_Graze", 6.0, anim_graze, 62, (0.0, 0.25, 0.5, 0.72)),
         ("Cow_Idle", 5.0, anim_idle, 55, (0.0, 0.24, 0.5, 0.75)),
         ("Cow_LookAround", 6.0, anim_look, 20, (0.0, 0.24, 0.5, 0.74)),
         ("Cow_TailSwish", 4.0, anim_swish, 150, (0.08, 0.42, 0.60, 0.75)),
         ("Cow_Chew", 4.0, anim_chew, 70, (0.0, 0.25, 0.55, 0.8))]


def make_actions(aob):
    rest = {b.name: b.matrix_local.to_3x3() for b in aob.data.bones}
    animated = [b.name for b in aob.data.bones if b.name != "root"]
    aob.animation_data_create()
    acts = []
    for name, seconds, fn, _, _ in ANIMS:
        n = int(round(seconds * FPS))
        act = bpy.data.actions.new(name)
        aob.animation_data.action = act
        prev = {}
        for f in range(n + 1):
            pose, scales = fn((f % n) / n)
            for bn in animated:
                pb = aob.pose.bones[bn]
                R = rest[bn]
                q = (R.inverted() @ pose.get(bn, Quaternion()).to_matrix() @ R).to_quaternion()
                if bn in prev and prev[bn].dot(q) < 0:
                    q.negate()
                prev[bn] = q.copy()
                pb.rotation_quaternion = q
                pb.keyframe_insert("rotation_quaternion", frame=f)
                if bn == "belly":
                    pb.scale = scales.get(bn, (1, 1, 1))
                    pb.keyframe_insert("scale", frame=f)
        act.use_fake_user = True
        acts.append((name, act, n))
    return acts


def use_action(aob, act):
    aob.animation_data.action = act
    if act is not None and hasattr(aob.animation_data, "action_slot") and len(act.slots) and aob.animation_data.action_slot is None:
        aob.animation_data.action_slot = act.slots[0]


def deformed(mob):
    dg = bpy.context.evaluated_depsgraph_get()
    ev = mob.evaluated_get(dg)
    me = ev.to_mesh()
    v = np.empty(len(me.vertices) * 3, np.float32)
    me.vertices.foreach_get("co", v)
    ev.to_mesh_clear()
    return v.reshape(-1, 3)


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
    except Exception as e:      # 没有显卡就用CPU
        print("GPU unavailable:", e)
    sc.cycles.samples = 40
    sc.cycles.use_denoising = True
    sc.view_settings.view_transform = "Standard"
    sc.world = bpy.data.worlds.new("w")
    sc.world.use_nodes = True
    bg = sc.world.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.70, 0.80, 0.95, 1)
    bg.inputs[1].default_value = 0.9
    added = []

    def link(o):
        sc.collection.objects.link(o)
        added.append(o)
        return o
    pm = bpy.data.meshes.new("floor")
    e = 30
    pm.from_pydata([(-e, -e, 0), (e, -e, 0), (e, e, 0), (-e, e, 0)], [], [(0, 1, 2, 3)])
    m = bpy.data.materials.new("floor")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.20, 0.30, 0.14, 1)
    m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.9
    pm.materials.append(m)
    link(bpy.data.objects.new("floor", pm))
    ld = bpy.data.lights.new("sun", "SUN")
    ld.energy, ld.angle = 3.2, math.radians(4)
    sun = link(bpy.data.objects.new("sun", ld))
    sun.rotation_euler = (math.radians(50), math.radians(8), math.radians(35))
    cd = bpy.data.cameras.new("cam")
    cd.lens = 70
    cam = link(bpy.data.objects.new("cam", cd))
    sc.camera = cam
    return added


def shot(path, az, el=10.0, dist=6.9, target=(0.25, 0, 0.78), size=(520, 400), lens=70):
    sc = bpy.context.scene
    cam = sc.camera
    cam.data.lens = lens
    a, e = math.radians(az), math.radians(el)
    d = Vector((math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)))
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


# ============================================================================ 主流程
def glb_summary(path):
    with open(path, "rb") as fh:
        fh.read(12)
        n, _ = struct.unpack("<II", fh.read(8))
        g = json.loads(fh.read(n))
    acc = g["accessors"]
    out = {"nodes": [x.get("name") for x in g["nodes"]], "joints": len(g["skins"][0]["joints"]), "animations": {}}
    for a in g.get("animations", []):
        tmax = max(acc[s["input"]]["max"][0] for s in a["samplers"])
        keys = max(acc[s["input"]]["count"] for s in a["samplers"])
        paths = sorted({c["target"]["path"] for c in a["channels"]})
        out["animations"][a["name"]] = {"seconds": round(tmax, 4), "keys": keys, "channels": len(a["channels"]), "paths": paths}
    out["tris"] = sum(acc[p["indices"]]["count"] for m in g["meshes"] for p in m["primitives"]) // 3
    out["verts"] = sum(acc[p["attributes"]["POSITION"]]["count"] for m in g["meshes"] for p in m["primitives"])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("out", nargs="?", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "Out", "cow"))
    ap.add_argument("--no-render", action="store_true")
    ap.add_argument("--only", default="", help="model / anims / 某段动画名：只渲这一部分")
    args = ap.parse_args()
    out = args.out
    prev = os.path.join(out, "prev")
    os.makedirs(prev, exist_ok=True)

    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.render.fps = FPS

    parts, anchors = build_parts()
    dens = pack(parts)
    tex_path = os.path.join(out, "T_Cow_D.png")
    make_texture(parts, anchors, tex_path)
    verts, faces, uvs, wts, tris, ranges = build_mesh(parts)
    V = np.array(verts)
    print("COW mesh verts %d tris %d  texel density %.0f px/m" % (len(verts), tris, dens))
    print("COW bounds min %s max %s" % (np.round(V.min(0), 3).tolist(), np.round(V.max(0), 3).tolist()))

    me = bpy.data.meshes.new("SKM_Cow")
    me.from_pydata(verts, [], faces)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    uvl = me.uv_layers.new(name="UVMap")
    uvl.data.foreach_set("uv", np.array([c for f in uvs for c in f], np.float32).reshape(-1))
    mat = bpy.data.materials.new("M_Cow")
    mat.use_nodes = True
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    tex = mat.node_tree.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(tex_path)
    mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = 0.8
    me.materials.append(mat)
    me.update()
    mob = bpy.data.objects.new("SKM_Cow", me)
    overlap_check(me, ranges)
    scene.collection.objects.link(mob)

    # ---- 骨架
    table = bone_table(anchors)
    arm = bpy.data.armatures.new("SK_Cow")
    aob = bpy.data.objects.new("Cow", arm)
    scene.collection.objects.link(aob)
    bpy.context.view_layer.objects.active = aob
    bpy.ops.object.mode_set(mode="EDIT")
    for n, par, h, t in table:
        eb = arm.edit_bones.new(n)
        eb.head, eb.tail, eb.roll = h, t, 0.0
        if par:
            eb.parent = arm.edit_bones[par]
    bpy.ops.object.mode_set(mode="OBJECT")
    names = [b[0] for b in table]
    groups = {n: mob.vertex_groups.new(name=n) for n in names}
    for i, w in enumerate(wts):
        top = sorted(w.items(), key=lambda kv: -kv[1])[:4]
        tot = sum(v for _, v in top)
        for n, v in top:
            groups[n].add([i], v / tot, "REPLACE")
    mob.parent = aob
    mod = mob.modifiers.new("Armature", "ARMATURE")
    mod.object = aob

    # ---- 动画
    acts = make_actions(aob)
    report = {}
    for name, act, n in acts:
        use_action(aob, act)
        lo, mz, loop = 1e9, None, 0.0
        first = None
        for f in sorted(set(list(range(0, n + 1, max(1, n // 12))) + [n])):
            scene.frame_set(f)
            d = deformed(mob)
            if first is None:
                first = d.copy()
            lo = min(lo, float(d[:, 2].min()))
            if f == n:
                loop = float(np.abs(d - first).max())
        report[name] = {"frames": n, "seconds": n / FPS, "min_z": round(lo, 4), "loop_gap": round(loop, 6)}
        print("COW action %-15s frames %d  min z %.3f  first/last gap %.5f" % (name, n, lo, loop))

    # ---- 预览
    if not args.no_render:
        added = setup_render()
        use_action(aob, None)
        for pb in aob.pose.bones:
            pb.rotation_quaternion, pb.scale = Quaternion(), (1, 1, 1)
        scene.frame_set(0)
        if args.only in ("", "model"):
            views = [("side", 90, 4), ("front34", 35, 12), ("rear34", 145, 14), ("front", 0, 6), ("rear", 180, 8), ("top", 90, 75), ("right34", -40, 10), ("low", 60, -4)]
            ps = []
            for nm, az, el in views:
                pth = os.path.join(prev, "_m_%s.png" % nm)
                shot(pth, az, el)
                ps.append(pth)
            sheet(ps, os.path.join(prev, "model.png"), cols=4)
            ps = []
            for nm, az, el, dist, tgt in (("head_l", 60, 8, 3.2, (1.35, 0, 1.2)), ("head_f", 5, 5, 3.2, (1.35, 0, 1.2)), ("udder", 110, -2, 3.6, (-0.5, 0, 0.6)), ("hoof", 70, 6, 2.6, (0.66, 0.1, 0.15))):
                pth = os.path.join(prev, "_d_%s.png" % nm)
                shot(pth, az, el, dist, tgt)
                ps.append(pth)
            sheet(ps, os.path.join(prev, "detail.png"))
        for name, act, n in acts:
            if args.only not in ("", "anims", name):
                continue
            cfg = [a for a in ANIMS if a[0] == name][0]
            use_action(aob, act)
            ps = []
            for ph in cfg[4]:
                scene.frame_set(int(round(ph * n)))
                pth = os.path.join(prev, "_a_%s_%02d.png" % (name, int(ph * 100)))
                shot(pth, cfg[3], 10)
                ps.append(pth)
            sheet(ps, os.path.join(prev, name + ".png"))
        for o in added:
            bpy.data.objects.remove(o, do_unlink=True)

    # ---- 导出：每段动作一条 NLA 轨道，轨道名=动画名
    use_action(aob, None)
    for pb in aob.pose.bones:
        pb.rotation_quaternion, pb.scale = Quaternion(), (1, 1, 1)
    scene.frame_set(0)
    for name, act, n in acts:
        tr = aob.animation_data.nla_tracks.new()
        tr.name = name
        st = tr.strips.new(name, 0, act)
        st.name = name
    glb = os.path.join(out, "SKM_Cow.glb")
    bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB", export_yup=True, export_apply=False, export_skins=True,
                              export_animations=True, export_animation_mode="NLA_TRACKS", export_force_sampling=True,
                              export_frame_range=False, export_optimize_animation_size=False, export_anim_slide_to_zero=True,
                              export_def_bones=False, export_armature_object_remove=True, export_morph=False,
                              export_cameras=False, export_lights=False, export_tangents=False, export_image_format="AUTO")
    summ = glb_summary(glb)
    print("COW glb nodes %d joints %d verts %d tris %d" % (len(summ["nodes"]), summ["joints"], summ["verts"], summ["tris"]))
    for k, v in summ["animations"].items():
        print("COW glb animation %-15s %.3fs keys %d channels %d %s" % (k, v["seconds"], v["keys"], v["channels"], v["paths"]))
    info = {"size_m": (V.max(0) - V.min(0)).round(3).tolist(), "min_m": V.min(0).round(3).tolist(), "max_m": V.max(0).round(3).tolist(),
            "tris": summ["tris"], "verts": len(verts), "bones": names, "animations": report, "glb": summ,
            # 物理盒(米，模型坐标)：包住躯干，挂在不动的 spine_02 上
            "physics": [{"bone": "spine_02", "min": [-0.93, -0.38, 0.58], "max": [0.88, 0.38, 1.46]}]}
    json.dump(info, open(os.path.join(out, "cow.json"), "w", encoding="utf-8"), indent=1)
    print("COW done ok")


if __name__ == "__main__":
    main()
