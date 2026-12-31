# 道具登记表：复用 Tools/Internal/Furniture 的建模库(flib)、贴图和材质表，额外记每件道具导到哪、怎么导。
# 类别(kind)：
#   fence    园区围栏      -> /Game/Asset/Basic/Zone/{Mesh,Material}，材质实例父材质 M_Furniture(网格UV，单位米)
#   traffic  红绿灯        -> /Game/Asset/Core/Roadnet/Traffic，框架用 M_Furniture；灯片用 M_TrafficLamp(亮度读逐实例数据0)
#   part     楼梯/坡道/轿厢 -> /Game/Asset/{Core|Basic}/Building/{Mesh,Material}，父材质 M_BuildingPart(局部坐标三向投影，乘物体缩放，
#                              网格被拉伸或移动时贴图不变形、不滑动)。网格按真实尺寸建模、烘遮蔽，导出前缩成边长1米的
#                              单位方块(UE里边长100，x,y∈[-50,50]，z∈[0,100])，开口朝UE的-Y(建模坐标的+Y)。
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "Furniture"))
import flib       # noqa: E402
import materials  # noqa: E402

import kinds      # noqa: E402
from kinds import KINDS, GLASS, GLOW, LAMPS, EXISTING, glass, glow  # noqa: E402,F401  (mats_*.py 里用 props.glass / props.glow)

META = {}   # 名字 -> dict(kind, unit(W,L,H)或None, complex, nanite)


def prop(name, kind, unit=None, keep_origin=False, complex_collision=False, nanite=True, dims=None):
    """登记一件道具。unit=(宽X, 长Y, 高Z)米：part 类按这个真实尺寸建模，导出时缩成单位方块(此时原点必须在底面中心)。
    complex_collision=True：不写简单碰撞，导入后用"复杂碰撞当简单碰撞"(坡道、轿厢：斜面和凹形走得进去)。"""
    assert kind in KINDS, kind

    def wrap(fn):
        def run(a, **kw):
            a.keep_origin = keep_origin or unit is not None
            fn(a, **kw)
        run.__doc__ = fn.__doc__
        flib.asset(name, dims)(run)
        META[name] = dict(kind=kind, unit=unit, complex=complex_collision, nanite=nanite and not KINDS[kind].get("skeletal", False))
        return fn
    return wrap
