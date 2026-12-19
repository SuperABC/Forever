# 道具类别表和特殊材质登记：纯 Python(不依赖 bpy)，建模(props.py / make_props.py)和导入(import_props.py / import_rigs.py)共用。
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Furniture"))
import materials  # noqa: E402

KINDS = {
    "fence": dict(folder="/Game/Asset/Zone", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "traffic": dict(folder="/Game/Asset/Roadnet/Traffic", mesh="", material="", master="furniture", prefix="MI_"),
    "part": dict(folder="/Game/Asset/Building", mesh="/Mesh", material="/Material", master="part", prefix="MI_Part_"),
    # 2026-12-17 替换第三方资产时加的类别。skeletal=骨骼网格(每个面刚性绑一根骨骼，见 flib 的 joint/bone)，由 import_rigs.py 导入。
    "door": dict(folder="/Game/Asset/Door", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_", skeletal=True),
    "window": dict(folder="/Game/Asset/Window", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "plant": dict(folder="/Game/Asset/Vegetation", mesh="/Mesh", material="/Material", master="foliage", prefix="MI_"),
    # 树(fam_tree.py / treelib.py)：主材质 M_Tree(双面、三层风摆，读顶点色 G/B/A 和第二套 UV)，草和作物仍是 plant(M_Foliage)
    "tree": dict(folder="/Game/Asset/Vegetation", mesh="/Mesh", material="/Material", master="tree", prefix="MI_"),
    "weapon": dict(folder="/Game/Asset/Weapon", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "item": dict(folder="/Game/Asset/Item", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "lamp": dict(folder="/Game/Asset/Roadnet/Lamp", mesh="", material="", master="furniture", prefix="MI_"),
    "track": dict(folder="/Game/Asset/Roadnet/Track", mesh="", material="", master="furniture", prefix="MI_"),
    # packed=True：普通材质并进一个槽 VehiclePacked(载具材质合并，见 packed.py 和 Source/Basic/traffic/vehicle_common.md)，导入时另生成 LOD
    "vehicle": dict(folder="/Game/Asset/Vehicle", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_", skeletal=True, packed=True),
    "vehicle_static": dict(folder="/Game/Asset/Vehicle", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_", packed=True),
    # Sample mod 插件里的：在 Sample 的 UE 工程里导入(路径以 /Sample 开头)
    "sample_static": dict(folder="/Sample/Model", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_"),
    "sample_tree": dict(folder="/Sample/Model", mesh="/Mesh", material="/Material", master="tree", prefix="MI_"),
    "sample_vehicle": dict(folder="/Sample/Model", mesh="/Mesh", material="/Material", master="furniture", prefix="MI_", skeletal=True),
}

# 特殊材质(导入时不用家具主材质)，名字在各自的 mats_*.py 里用 materials.mat 登记(tex/tint 只给预览)，再记到这三张表里：
GLASS = {}       # 名字 -> dict(tint=(r,g,b), opacity=0~1)：半透明玻璃(车窗、窗玻璃)，主材质 M_Glass
GLOW = {}        # 名字 -> (r,g,b)：路灯灯头，主材质 M_LampGlow(发光 = 颜色 × EmissiveStrength，亮度由 LampElement 写)


def glass(name, tint="9fb4bd", opacity=0.28):
    materials.mat(name, "Gloss", tint, rough=0.3)
    GLASS[name] = dict(tint=tint, opacity=opacity)


def glow(name, color="fff2d0"):
    materials.mat(name, "Gloss", color, emissive=2.0)
    GLOW[name] = color

# 红绿灯灯片：导入时换成 M_TrafficLamp 的实例(LampColor)，这里的 tex/tint 只给 Blender 预览用
LAMPS = {"LampRed": (1.0, 0.04, 0.02), "LampYellow": (1.0, 0.55, 0.02), "LampGreen": (0.05, 1.0, 0.25)}
for _n, _c in LAMPS.items():
    materials.mat(_n, "Gloss", "%02x%02x%02x" % tuple(int(v * 255) for v in _c), emissive=2.0)

# 直接用工程里现成材质实例的名字(导入时不新建实例)，这里的 tex/tint 只给 Blender 预览用
EXISTING = {"BrickRed": "/Game/Asset/Building/Material/BrickRed", "Coping": "/Game/Asset/Building/Material/Coping"}
materials.mat("BrickRed", "Terracotta", "b85c44")
materials.mat("Coping", "Concrete", "d8d6d0")
# 载具灯罩：槽名就是这几个，导入时指到现成的车灯材质(亮度由载具蓝图的 SetLightBrightness 写)；带 Always 的是只有网格的线路车用的常亮版
for _n, _c in dict(Head="fff6dc", Tail="c8201a", Red="e02a20", Green="30d060").items():
    for _suffix in ("", "Always"):
        EXISTING[_n + _suffix] = "/Game/Asset/Vehicle/Material/MI_VehicleLamp_" + _n + _suffix
        materials.mat(_n + _suffix, "Gloss", _c, emissive=1.5)
EXISTING["RedAlways"] = EXISTING["TailAlways"]      # 常亮版只做了白(Head)和红(Tail)两种
EXISTING["GreenAlways"] = EXISTING["HeadAlways"]
