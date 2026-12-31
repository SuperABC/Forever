# 把 make_cow.py 生成的奶牛(骨骼网格 + 蒙皮 + 5 段原地循环动画，一个 GLB)导入主工程(无界面)：
#   /Game/Asset/Basic/Animal/Cow/SKM_Cow          骨骼网格
#   /Game/Asset/Basic/Animal/Cow/SK_Cow           骨架
#   /Game/Asset/Basic/Animal/Cow/SKM_Cow_Physics  物理资产(躯干一个盒，跟随动画)
#   /Game/Asset/Basic/Animal/Cow/A_Cow_<动作>     动画序列(Graze/Idle/LookAround/TailSwish/Chew)
#   /Game/Asset/Basic/Animal/Cow/T_Cow_D          颜色贴图
#   /Game/Asset/Basic/Animal/Cow/MI_Cow           材质实例(家具主材质 M_Furniture，粗糙度固定、不用法线)
# 运行(关掉编辑器；可重复运行，已存在则覆盖)：
#   set COW_DIR=<make_cow.py 的输出目录，里面有 SKM_Cow.glb、T_Cow_D.png、cow.json>
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 COW；最后一行是 "done ok" 才算成功。
import json
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary
mel = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
SRC = os.environ["COW_DIR"].replace("\\", "/")
DEST = "/Game/Asset/Basic/Animal/Cow"
TEMP = "/Game/_CowImportTmp"
ROOM = "/Game/Asset/Core/Room"


def log(text):
    unreal.log_warning("COW " + str(text))


def cls(path):
    return str(eal.find_asset_data(path).asset_class_path.asset_name)


def replace(path):
    if eal.does_asset_exist(path):
        eal.delete_asset(path)


def import_file(file, folder):
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    manager.import_asset(folder, unreal.InterchangeManager.create_source_data(file), params)


def main():
    info = json.load(open(SRC + "/cow.json", encoding="utf-8"))
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    import_file(SRC + "/SKM_Cow.glb", TEMP)
    found = eal.list_assets(TEMP, True, False)
    log("imported: " + ", ".join("%s:%s" % (p.rsplit("/", 1)[1].split(".")[0], cls(p)) for p in found))
    meshes = [p for p in found if cls(p) == "SkeletalMesh"]
    anims = [p for p in found if cls(p) == "AnimSequence"]
    if len(meshes) != 1:
        raise RuntimeError("expected one skeletal mesh: %s" % meshes)
    mesh = eal.load_asset(meshes[0])
    skeleton = mesh.get_editor_property("skeleton")
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    bones = sorted(str(b) for b in modifier.get_all_bone_names())
    if bones != sorted(info["bones"]):
        raise RuntimeError("bones %s want %s" % (bones, sorted(info["bones"])))
    wanted = sorted(info["animations"])
    got = {}
    for p in anims:
        short = p.rsplit("/", 1)[1].split(".")[0]
        for name in wanted:
            if name in short:
                got[name] = p
    if sorted(got) != wanted:
        raise RuntimeError("animations %s want %s" % (sorted(a.rsplit("/", 1)[1] for a in anims), wanted))

    # ---- 贴图和材质 ----
    replace(DEST + "/T_Cow_D")
    import_file(SRC + "/T_Cow_D.png", DEST)
    texture = eal.load_asset(DEST + "/T_Cow_D")
    if texture is None:
        raise RuntimeError("texture import failed")
    texture.set_editor_property("srgb", True)
    eal.save_loaded_asset(texture, False)
    mi_path = DEST + "/MI_Cow"
    mi = eal.load_asset(mi_path) if eal.does_asset_exist(mi_path) else tools.create_asset("MI_Cow", DEST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, eal.load_asset(ROOM + "/Material/M_Furniture"))
    mel.clear_all_material_instance_parameters(mi)
    mel.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(1, 1, 1, 1))
    mel.set_material_instance_texture_parameter_value(mi, "BaseColorTexture", texture)
    mel.set_material_instance_texture_parameter_value(mi, "NormalTexture", eal.load_asset(ROOM + "/Texture/T_Gloss_N"))
    mel.set_material_instance_texture_parameter_value(mi, "ORMTexture", eal.load_asset(ROOM + "/Texture/T_Gloss_ORM"))
    for key, value in dict(UVScale=1.0, RoughMul=0.0, RoughAdd=0.8, NormalStrength=0.0, Wear=0.0, Emissive=0.0).items():
        mel.set_material_instance_scalar_parameter_value(mi, key, value)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)

    # ---- 挪到正式位置 ----
    mesh_path, skeleton_path, physics_path = DEST + "/SKM_Cow", DEST + "/SK_Cow", DEST + "/SKM_Cow_Physics"
    for path in [DEST + "/A_" + n for n in wanted] + [physics_path, mesh_path, skeleton_path]:   # 先删动画：骨架没了动画资产加载不了
        replace(path)
    if not eal.rename_asset(skeleton.get_path_name().split(".")[0], skeleton_path):
        raise RuntimeError("skeleton rename failed")
    if not eal.rename_asset(meshes[0].split(".")[0], mesh_path):
        raise RuntimeError("mesh rename failed")
    for name, p in got.items():
        if not eal.rename_asset(p.split(".")[0], DEST + "/A_" + name):
            raise RuntimeError("anim rename failed: " + name)
    mesh = eal.load_asset(mesh_path)
    slots = mesh.get_editor_property("materials")
    for i in range(len(slots)):
        m = slots[i]
        m.set_editor_property("material_interface", mi)
        slots[i] = m
    mesh.set_editor_property("materials", slots)
    eal.save_asset(skeleton_path, False)
    eal.save_asset(mesh_path, False)

    # ---- 物理资产：躯干一个盒 ----
    p = info["physics"][0]
    box = unreal.ForeverBoxBody()
    lo, hi = p["min"], p["max"]                              # 米，建模坐标(+Y 左)；盒子左右对称，Y 取不取反一样
    box.set_editor_property("bone", p["bone"])
    box.set_editor_property("center", unreal.Vector(*[(lo[i] + hi[i]) * 50 for i in range(3)]))
    box.set_editor_property("half_extent", unreal.Vector(*[(hi[i] - lo[i]) * 50 for i in range(3)]))
    box.set_editor_property("follow_animation", True)
    if unreal.ForeverAssetTools.build_box_physics_asset(mesh, physics_path, [box]) is None:
        raise RuntimeError("build_box_physics_asset failed")

    for name in wanted:
        seq = eal.load_asset(DEST + "/A_" + name)
        eal.save_asset(DEST + "/A_" + name, False)
        log("A_%s length %.2fs want %.2fs" % (name, seq.get_play_length(), info["animations"][name]["seconds"]))
    b = eal.load_asset(mesh_path).get_bounds()
    log("SKM_Cow bones=%d origin=(%.1f, %.1f, %.1f) extent=(%.1f, %.1f, %.1f)" % (len(bones), b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z))
    eal.delete_directory(TEMP)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
