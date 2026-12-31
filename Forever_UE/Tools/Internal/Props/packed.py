# 载具材质合并(纯 Python，不依赖 bpy/unreal)：建模导出(flib.export_glb)和 UE 导入(import_props.py 建主材质)共用。
# 方法说明见 Source/Basic/traffic/vehicle_common.md。要点：
#   - 类别表(kinds.KINDS)里 packed=True 的类别(主程序的载具)，导出时把"普通家具材质"(一套平铺贴图 + 颜色/粗糙度等参数)
#     的面全部并进一个材质槽 PACKED_SLOT，每个面的材质编号写进第二套 UV(TEXCOORD_1.x)。
#   - 玻璃、车灯、发光、图集、抖动镂空这些特殊材质不合并，照旧各自一个槽(本来就少)。
#   - 主材质 M_VehiclePacked 按编号查参数表(颜色、粗糙度、法线强度、磨损、自发光、平铺尺寸、贴图编号)，
#     再从三张贴图数组(颜色/法线/ORM)里取那一层；所有合并的车共用这一个主材质。
#   - 编号表 packed_palette.json 只增不删：新材质/新贴图套接在末尾，已有车的编号不变(不用重新导出)；
#     加了新编号就要在 UE 里重建主材质和贴图数组(import_props.py 的 masters 步骤会自动做)。
import json
import os

import kinds
import materials

HERE = os.path.dirname(os.path.abspath(__file__))
PALETTE_FILE = os.path.join(HERE, "packed_palette.json")
PACKED_SLOT = "VehiclePacked"
PACKED_MASTER = "/Game/Asset/Basic/Vehicle/Material/M_VehiclePacked"

# 合并材质的载具导入时自动减面生成的 LOD：(三角形比例, 切换屏幕尺寸)，LOD1、LOD2。骨骼网格见 import_rigs.py，静态网格见 import_props.py。
LODS = [(0.4, 0.3), (0.12, 0.1)]
LODS_WITH_BASE = [(1.0, 1.0)] + LODS

kinds.EXISTING[PACKED_SLOT] = PACKED_MASTER           # 导入时槽名直接指到主材质，不建材质实例
materials.mat(PACKED_SLOT, "Gloss", "808080")          # 只给 Blender 预览/登记用


def lin(c):
    return [v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c]


def average_color(areas):
    """合并槽里各材质按面积加权的平均颜色(线性)。给每辆车的材质实例写 BaseColor：主材质不用它，
    只让流式渐显渐隐(UE 的 UStreamFadeMaterials 按参数名认颜色)显示成这辆车的大致颜色，而不是默认灰。"""
    total, acc = 0.0, [0.0, 0.0, 0.0]
    for name, area in areas.items():
        s = materials.M.get(name)
        if not s:
            continue
        c = lin(s["tint"])
        for i in range(3):
            acc[i] += c[i] * area
        total += area
    return [v / total for v in acc] if total > 0 else [0.35, 0.35, 0.35]


def instance_name(mesh_name):
    """每个合并网格自己的材质实例名(父材质 PACKED_MASTER，只多一个 BaseColor)。"""
    return "MI_%s_Packed" % (mesh_name[4:] if mesh_name.startswith("SKM_") else mesh_name[3:] if mesh_name.startswith("SM_") else mesh_name)


def make_instance(folder, mesh_name, areas):
    """(只在 UE 编辑器脚本里调)建或更新 <folder>/MI_<车>_Packed：父材质 PACKED_MASTER，BaseColor=average_color(areas)。返回材质实例。"""
    import unreal
    eal, mel = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
    path = "%s/%s" % (folder, instance_name(mesh_name))
    if eal.does_asset_exist(path):
        mi = eal.load_asset(path)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(instance_name(mesh_name), folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, eal.load_asset(PACKED_MASTER))
    mel.clear_all_material_instance_parameters(mi)
    c = average_color(areas)
    mel.set_material_instance_vector_parameter_value(mi, "BaseColor", unreal.LinearColor(c[0], c[1], c[2], 1.0))
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    return mi


def load():
    if os.path.exists(PALETTE_FILE):
        return json.load(open(PALETTE_FILE, encoding="utf-8"))
    return {"materials": [], "textures": []}


def save(palette):
    with open(PALETTE_FILE, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(palette, fh, indent=1, ensure_ascii=False)
        fh.write("\n")


def packable(name):
    """普通家具材质(一套平铺贴图 + 参数)才合并；特殊材质照旧单独一个槽。"""
    if name in kinds.EXISTING or name in kinds.GLASS or name in kinds.GLOW or name in kinds.LAMPS:
        return False
    s = materials.M.get(name)
    return s is not None and not s.get("atlas") and s.get("glass") is None


class Assigner:
    """导出时用：材质名 -> 编号(没有就接在末尾并登记它的贴图套)。用完调 commit() 写回 json。"""

    def __init__(self):
        self.palette = load()
        self.changed = False

    def __call__(self, name):
        if not packable(name):
            return None
        mats, texs = self.palette["materials"], self.palette["textures"]
        if name not in mats:
            mats.append(name)
            self.changed = True
        tex = materials.M[name]["tex"]
        if tex not in texs:
            texs.append(tex)
            self.changed = True
        return mats.index(name)

    def commit(self):
        if self.changed:
            save(self.palette)
            self.changed = False
