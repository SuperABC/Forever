# 道具登记表：复用 Tools/Internal/Furniture 的建模库(flib)、贴图和材质表，额外记每件道具导到哪、怎么导。
# 类别(kind)：
#   fence    园区围栏      -> /Game/Asset/Zone/{Mesh,Material}，材质实例父材质 M_Furniture(网格UV，单位米)
#   traffic  红绿灯        -> /Game/Asset/Roadnet/Traffic，框架用 M_Furniture；灯片用 M_TrafficLamp(亮度读逐实例数据0)
#   part     楼梯/坡道/轿厢 -> /Game/Asset/Building/{Mesh,Material}，父材质 M_BuildingPart(局部坐标三向投影，乘物体缩放，
#                              网格被拉伸或移动时贴图不变形、不滑动)。网格按真实尺寸建模、烘遮蔽，导出前缩成边长1米的
#                              单位方块(UE里边长100，x,y∈[-50,50]，z∈[0,100])，开口朝UE的-Y(建模坐标的+Y)。
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "Furniture"))
import flib       # noqa: E402
import materials  # noqa: E402

KINDS = {
    "fence": dict(folder="/Game/Asset/Zone", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "traffic": dict(folder="/Game/Asset/Roadnet/Traffic", mesh="", material="", master="furniture", prefix="MI_"),
    "part": dict(folder="/Game/Asset/Building", mesh="/Mesh", material="/Material", master="part", prefix="MI_Part_"),
}

# 红绿灯灯片：导入时换成 M_TrafficLamp 的实例(LampColor)，这里的 tex/tint 只给 Blender 预览用
LAMPS = {"LampRed": (1.0, 0.04, 0.02), "LampYellow": (1.0, 0.55, 0.02), "LampGreen": (0.05, 1.0, 0.25)}
for _n, _c in LAMPS.items():
    materials.mat(_n, "Gloss", "%02x%02x%02x" % tuple(int(v * 255) for v in _c), emissive=2.0)

# 直接用工程里现成材质实例的名字(导入时不新建实例)，这里的 tex/tint 只给 Blender 预览用
EXISTING = {"BrickRed": "/Game/Asset/Building/Material/BrickRed", "Coping": "/Game/Asset/Building/Material/Coping"}
materials.mat("BrickRed", "Terracotta", "b85c44")
materials.mat("Coping", "Concrete", "d8d6d0")

META = {}   # 名字 -> dict(kind, unit(W,L,H)或None, complex, nanite)


def prop(name, kind, unit=None, keep_origin=False, complex_collision=False, nanite=True):
    """登记一件道具。unit=(宽X, 长Y, 高Z)米：part 类按这个真实尺寸建模，导出时缩成单位方块(此时原点必须在底面中心)。
    complex_collision=True：不写简单碰撞，导入后用"复杂碰撞当简单碰撞"(坡道、轿厢：斜面和凹形走得进去)。"""
    assert kind in KINDS, kind

    def wrap(fn):
        def run(a, **kw):
            a.keep_origin = keep_origin or unit is not None
            fn(a, **kw)
        run.__doc__ = fn.__doc__
        flib.asset(name)(run)
        META[name] = dict(kind=kind, unit=unit, complex=complex_collision, nanite=nanite)
        return fn
    return wrap
