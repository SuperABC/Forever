# Sample mod 的柳树(/Sample/Model，类别 sample_tree)：只种在 Sample 自己的教堂地块里(Forever_Mod/Sample/Cpp/Sample/building_church.cpp)。
# 用来演示脱离主工程的 mod 怎么带一棵会随风摆的树，依赖见 Forever_Mod/README.md"mod 里的树"。生成方法见 treelib.py。
# 柳树和别的树不一样的地方：细长的柳条从树冠外沿垂下来，摆得最大的是垂下来的梢，不是最高点。
# 枝条要圆滑地升上去、弯过来、再垂下(用户 2026-12-20：不能直线升到顶再折一个锐角)：大枝和小枝末端下弯，柳条顺着枝条的方向长出去、
# 在一米左右的弧里转成朝下(hang_path)，每根小枝的梢直接接成一根柳条。
# 所以柳条和上面的叶子带"垂条权重"(离挂点越远越大，treelib.py 的 wh -> 顶点色 B)，材质 M_Tree 按它做钟摆式的摆动。
import math

import numpy as np

from props import prop
from treelib import GOLD, LANCE, REF_HANG, TAU, fork_tree


def hang_path(rs, p, d0, arc, rest, out):
    """一根柳条的走向：先顺着 d0(枝条的方向，往外往上)长出去，在 arc 米里圆滑地弯过来，再往下垂 rest 米。
    弯的那段分 5 小段(方向从 d0 平滑过渡到朝下)，不会在挂点折出一个尖角。"""
    down = np.array([out[0] * 0.12, out[1] * 0.12, -1.0])
    down /= np.linalg.norm(down)
    d0 = d0 / np.linalg.norm(d0)
    P = [np.asarray(p, float)]
    for i in range(5):
        u = (i + 1) / 5
        w = u * u * (3 - 2 * u)
        d = d0 * (1 - w) + down * w + rs.normal(0, 0.03, 3)
        P.append(P[-1] + d / np.linalg.norm(d) * arc / 5)
    for i in range(2):
        d = down + rs.normal(0, 0.05, 3)
        P.append(P[-1] + d / np.linalg.norm(d) * rest / 2)
    return np.array(P)


def strands(T, sp):
    """柳条：从大枝和小枝的外段每隔一段长一根，每根小枝的梢也接一根(枝条自己弯过去垂下来)，上面两列细长的叶。"""
    rs = T.rs
    hosts = [lb for lb in T.limbs if lb.level in (1, 2)]
    mats = ["TreeWillowLeafDark", "TreeWillowLeaf", "TreeWillowLeafLight"]
    for lb in hosts:
        t0 = 0.55 if lb.level == 1 else 0.25
        n = int(lb.L * (1 - t0) / sp["strand_step"])
        ts = [t0 + (0.97 - t0) * (k + rs.uniform(0.2, 0.8)) / max(n, 1) for k in range(n)] + [0.995]      # 最后一个是枝梢
        for t in ts:
            tip = t > 0.99
            p, tan, r, s = lb.at(t)
            rho = math.hypot(p[0], p[1])
            if rho < sp["R"] * 0.38 and not tip:                  # 树心不垂，柳条挂在外圈
                continue
            out = np.array([p[0], p[1], 0.0]) / max(rho, 1e-6)
            d0 = tan if tip else tan * 0.5 + out * 0.6 + np.array([0.0, 0.0, 0.3])      # 枝梢顺着枝条接着长；侧面的先往外往上再弯下来
            arc = rs.uniform(*sp["strand_arc"])
            P = hang_path(rs, p, d0, arc, 1.0, out)
            rest = min(P[5][2] - sp["strand_clear"], rs.uniform(*sp["strand_len"]))     # 弯过来以后还能垂多长(梢离地 strand_clear)
            if rest < 0.6:
                continue
            P[6:] = P[5] + (P[6:] - P[5]) * rest
            L = arc + rest
            st = T.limb(P, min(0.013, r * 0.9) if tip else 0.009, 0.003, 3, (lb.phase + rs.normal(0, 0.12)) % 1.0, lb.dist0 + s, hang=L / REF_HANG)
            T.leaves(st, mats, LANCE, 0.10, 1.0, sp["strand_leaf"], (0.17, 0.048), ang=(0.35, 0.8), hang=0.7, fold=0.2, droop=0.25, per=2, center=lb.center, whang=L / REF_HANG)


WILLOW = dict(
    bark="TreeBarkWillow", H=9.0, fork=2.4, r0=0.28, R=4.3, crown_z0=2.4, prof=lambda u: math.sqrt(max(0.0, 1.0 - ((u - 0.5) / 0.56) ** 2)),
    n1=6, a1=(26, 56), L1=5.9, leader=4.4, up1=0.75, droop1=0.95, n1seg=9, wobble1=0.26, r1=0.6, flare=0.5, trunk_wobble=0.1, lean=0.06,
    subs=[dict(dens=1.6, t0=0.25, ang=(0.55, 1.05), len=0.5, taper=0.4, up=0.25, droop=0.55, wobble=0.22, seg=6, r=0.55, leafy=0.5)],
    leaf=dict(mats=["TreeWillowLeafDark", "TreeWillowLeaf", "TreeWillowLeafLight"], shape=LANCE, size=(0.21, 0.062), spacing=0.045, per=2, ang=(0.6, 1.3), hang=0.9, fold=0.2, droop=0.3,
              spread=0.3, bias=1.0), max_leaves=9000,
    cores=[],          # 柳树通透，不垫内芯
    strand_step=0.30, strand_arc=(0.8, 1.5), strand_len=(1.6, 4.2), strand_clear=1.3, strand_leaf=0.1, after=strands,
)


@prop("SM_Tree_Willow", "sample_tree", keep_origin=True)
def tree_willow(a):
    """柳树(Sample mod)，高约 9 米、冠幅约 9 米，柳条垂到离地 1.3 米左右。"""
    fork_tree(a, WILLOW)
