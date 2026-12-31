# 树 10 棵：杨树、樱树、松树、梧桐(悬铃木)、槐树，各有 4 米左右的小树(_S)和 10 米左右的大树(_L)。按归属在 /Game/Asset/{Core|Basic}/Vegetation，类别 tree。
# 杨树大树是行道树，其余种在园区、建筑院子和公园里(Source/Basic/map/plant_style.h)。生成方法和顶点上的风摆数据见 treelib.py。
# 叶簇内芯要小(用户 2026-12-19 两次嫌大)：只垫在枝条紧跟前挡缝，不能鼓成看得见的一团。
# 原点在树根的地面中心(z=0)，树干往地下多埋 15 厘米；只给树干一个胶囊碰撞。小树按幼树做(干细、枝少、更挺)，不是大树缩小。
import math

from props import prop
from treelib import DELTA, KITE, LANCE, NEEDLE, PALM, PETAL, fork_tree, leader_tree


def leafset(name, kind="Leaf"):
    base = "Tree%s%s" % (name, kind)
    return [base + "Dark", base, base + "Light"]


# ------------------------------------------------------------------ 杨树：主干通顶，枝条贴着主干斜向上，窄高的柱形树冠
def poplar(big):
    k = 1.0 if big else 0.42
    return dict(
        bark="TreeBarkPoplar", H=10.5 if big else 4.5, clear=2.7 if big else 1.0, r0=0.17 if big else 0.05, R=2.0 if big else 0.85,
        prof=lambda u: (math.sin(math.pi * u ** 0.62) ** 0.75) * (0.55 + 0.45 * (1 - u)), crown_z0=2.3 if big else 0.85, trunk_wobble=0.03,
        n1=36 if big else 16, a1=(42, 22), up1=0.5, reach=1.3, r1=0.42, n1seg=6 if big else 4, zpow=0.9,
        subs=[dict(dens=2.2 if big else 2.6, t0=0.2, ang=(0.45, 0.85), len=0.42, taper=0.5, up=0.45, seg=3, r=0.5, leafy=0.5)],
        leaf=dict(mats=leafset("Poplar"), shape=DELTA, size=(0.17, 0.15) if big else (0.14, 0.125), spacing=0.034 if big else 0.02, per=2, ang=(0.8, 1.4), hang=0.45, fold=0.2, droop=0.2,
                  spread=0.32 if big else 0.2, bias=1.2), max_leaves=9000 if big else 3200,
        cores=[dict(depth=1, r=0.15 if big else 0.09, step=3.0, squash=(1.0, 1.0, 1.1), mat="TreePoplarLeafCore", lmin=0.25),
               dict(depth=0, r=0.14 if big else 0.08, step=3.2, t0=0.35, squash=(1.0, 1.0, 1.2), mat="TreePoplarLeafCore", lmin=0.5)],
    )


@prop("SM_Tree_Poplar_L", "tree", keep_origin=True)
def tree_poplar_l(a):
    """杨树大树(行道树)，高约 10.5 米、冠幅约 3.8 米。"""
    leader_tree(a, poplar(True))


@prop("SM_Tree_Poplar_S", "tree", keep_origin=True)
def tree_poplar_s(a):
    """杨树小树，高约 4.5 米、冠幅约 1.6 米。"""
    leader_tree(a, poplar(False))


def dome(mid, half):
    """圆顶树冠的包络：最宽处在树冠高度的 mid，上下各 half。"""
    return lambda u: math.sqrt(max(0.0, 1.0 - ((u - mid) / half) ** 2))


def register(name, doc, builder, spec):
    for big in (True, False):
        def fn(a, big=big):
            builder(a, spec(big))
        fn.__doc__ = doc[0 if big else 1]
        prop("SM_Tree_%s_%s" % (name, "L" if big else "S"), "tree", keep_origin=True)(fn)


# ------------------------------------------------------------------ 樱树：低分叉，大枝向外平展成宽伞形，满树粉花
def cherry(big):
    return dict(
        bark="TreeBarkCherry", H=8.5 if big else 3.8, fork=1.6 if big else 0.9, r0=0.21 if big else 0.05, R=4.3 if big else 1.65, crown_z0=1.9 if big else 1.0,
        prof=dome(0.42, 0.6), center=0.25, n1=5 if big else 4, a1=(30, 60), L1=5.6 if big else 2.4, leader=4.2 if big else 1.9, up1=0.42, wobble1=0.2, r1=0.6, flare=0.5,
        subs=[dict(dens=1.7 if big else 2.6, t0=0.22, ang=(0.5, 0.95), len=0.5, taper=0.4, up=0.22, flat=0.35, wobble=0.2, seg=4, r=0.55, leafy=0.6),
              dict(dens=2.0 if big else 2.6, t0=0.2, ang=(0.5, 1.0), len=0.5, taper=0.4, up=0.2, flat=0.3, seg=3, r=0.5, leafy=0.3, lmin=0.25)],
        leaf=dict(mats=leafset("Cherry", "Petal"), shape=PETAL, size=(0.19, 0.19) if big else (0.15, 0.15), spacing=0.03, per=3, ang=(0.6, 1.4), hang=0.1, fold=0.3, droop=0.25,
                  spread=0.30 if big else 0.2, bias=1.0), max_leaves=8800 if big else 2900,
        cores=[dict(depth=2, r=0.15 if big else 0.10, step=3.0, mat="TreeCherryPetalCore", lmin=0.25), dict(depth=1, r=0.15 if big else 0.10, step=3.2, t0=0.4, mat="TreeCherryPetalCore", lmin=0.5)],
    )


register("Cherry", ("樱树大树，高约 8.5 米、冠幅约 8.5 米。", "樱树小树，高约 3.8 米、冠幅约 3.2 米。"), fork_tree, cherry)


# ------------------------------------------------------------------ 松树：小树是一层层轮生枝的塔形；大树主干高、枝条分层平展、顶部变平
def pine(big):
    return dict(
        bark="TreeBarkPine", H=10.0 if big else 4.0, clear=3.4 if big else 0.55, r0=0.2 if big else 0.06, R=2.75 if big else 1.2, crown_z0=3.0 if big else 0.45,
        prof=(lambda u: (1 - u ** 2.4) ** 0.55 * (0.62 + 0.38 * (1 - u))) if big else (lambda u: (1 - u) ** 0.85 * 0.95 + 0.05), trunk_wobble=0.05 if big else 0.02,
        n1=28 if big else 28, whorl=4, a1=(84, 62) if big else (78, 48), up1=0.18, droop1=0.12 if big else 0.0, reach=1.0, r1=0.42, n1seg=6 if big else 4, top_gap=0.15, flare=0.3,
        subs=[dict(dens=1.9 if big else 3.0, t0=0.25, ang=(0.6, 1.1), len=0.45, taper=0.45, up=0.1, flat=0.8, seg=3, r=0.5, leafy=0.4)],
        leaf=dict(mats=leafset("Pine"), shape=NEEDLE, size=(0.24, 0.06) if big else (0.18, 0.05), spacing=0.045 if big else 0.04, per=5, ang=(0.3, 0.9), hang=-0.15, fold=0.0, droop=0.0,
                  spread=0.17 if big else 0.1, bias=0.6), max_leaves=17000 if big else 8000,
        cores=[dict(depth=1, r=0.12 if big else 0.07, step=3.0, squash=(1.0, 1.0, 0.5), mat="TreePineLeafCore", lmin=0.2),
               dict(depth=0, r=0.12 if big else 0.07, step=3.2, t0=0.3, squash=(1.0, 1.0, 0.5), mat="TreePineLeafCore", lmin=0.4)],
    )


register("Pine", ("松树大树，高约 10 米、冠幅约 6 米。", "松树小树，高约 4 米、冠幅约 2.4 米。"), leader_tree, pine)


# ------------------------------------------------------------------ 梧桐(悬铃木)：粗壮主干分成几根大枝，宽阔圆冠，斑驳树皮，三裂掌状大叶
def plane(big):
    return dict(
        bark="TreeBarkPlane", bark_size=1.0, H=10.5 if big else 4.5, fork=3.3 if big else 1.6, r0=0.3 if big else 0.065, R=4.6 if big else 1.5, crown_z0=3.1 if big else 1.5,
        prof=dome(0.4, 0.62), n1=4 if big else 3, a1=(32, 52), L1=5.8 if big else 2.2, leader=5.4 if big else 2.4, up1=0.45, wobble1=0.16, r1=0.6, flare=0.45,
        subs=[dict(dens=1.5 if big else 2.4, t0=0.25, ang=(0.55, 1.0), len=0.5, taper=0.4, up=0.3, seg=4, r=0.55, leafy=0.6),
              dict(dens=2.2 if big else 2.8, t0=0.2, ang=(0.5, 1.0), len=0.5, taper=0.4, up=0.25, seg=3, r=0.5, leafy=0.3, lmin=0.3)],
        leaf=dict(mats=leafset("Plane"), shape=PALM, size=(0.30, 0.30) if big else (0.24, 0.24), spacing=0.05 if big else 0.04, per=2, ang=(0.7, 1.4), hang=0.35, fold=0.18, droop=0.2,
                  spread=0.42 if big else 0.22, bias=1.1), max_leaves=4600 if big else 1500,
        cores=[dict(depth=2, r=0.21 if big else 0.11, step=3.0, mat="TreePlaneLeafCore", lmin=0.3), dict(depth=1, r=0.21 if big else 0.11, step=3.2, t0=0.4, mat="TreePlaneLeafCore", lmin=0.6)],
    )


register("Plane", ("梧桐(悬铃木)大树，高约 10.5 米、冠幅约 9 米。", "梧桐小树，高约 4.5 米、冠幅约 3 米。"), fork_tree, plane)


# ------------------------------------------------------------------ 槐树：枝条多而弯，浑圆饱满的树冠，深色纵裂树皮，细碎的小叶
def sophora(big):
    return dict(
        bark="TreeBarkSophora", H=9.5 if big else 4.0, fork=2.6 if big else 1.5, r0=0.27 if big else 0.06, R=4.5 if big else 1.6, crown_z0=2.5 if big else 1.4,
        prof=dome(0.44, 0.6), n1=5 if big else 4, a1=(26, 58), L1=6.0 if big else 2.3, leader=4.6 if big else 1.9, up1=0.5, wobble1=0.34, r1=0.6, flare=0.5, trunk_wobble=0.12, lean=0.05,
        subs=[dict(dens=1.6 if big else 2.6, t0=0.22, ang=(0.55, 1.05), len=0.5, taper=0.4, up=0.25, wobble=0.3, seg=4, r=0.55, leafy=0.6),
              dict(dens=1.9 if big else 2.6, t0=0.2, ang=(0.5, 1.0), len=0.5, taper=0.4, up=0.15, wobble=0.25, seg=3, r=0.5, leafy=0.3, lmin=0.25)],
        leaf=dict(mats=leafset("Sophora"), shape=LANCE, size=(0.24, 0.115) if big else (0.19, 0.09), spacing=0.026 if big else 0.022, per=2, ang=(0.7, 1.4), hang=0.4, fold=0.22, droop=0.3,
                  spread=0.36 if big else 0.2, bias=1.1), max_leaves=8400 if big else 2900,
        cores=[dict(depth=2, r=0.18 if big else 0.10, step=3.0, mat="TreeSophoraLeafCore", lmin=0.25), dict(depth=1, r=0.18 if big else 0.10, step=3.2, t0=0.4, mat="TreeSophoraLeafCore", lmin=0.5)],
    )


register("Sophora", ("槐树大树，高约 9.5 米、冠幅约 9 米。", "槐树小树，高约 4 米、冠幅约 3.2 米。"), fork_tree, sophora)
