# 把 make_props.py 生成的骨骼网格(props.json 里 skeletal=true 的：门、载具)导入主工程。材质实例先用 import_props.py 建好
# (PROPS_PART=masters,textures,materials)，这里只导网格：
#   <folder><mesh>/<名字>            骨骼网格(名字以 SKM_ 开头)
#   <folder><mesh>/SK_<去掉SKM_>     骨架
#   <folder><mesh>/<名字>_Physics    物理资产(只有盒体)：
#       门    每根带部件的非根骨骼一个盒(跟随动画)，包住绑在它上面的门扇；门框不建碰撞(挡人靠 DoorElement 的挡板)
#             root 上再挂建模时 a.hit 写的固定部分(侧板、亮子、门柱)
#       载具  root 上一个盒(参与模拟)，rig_physics.py 里写了就按它(车身、驾驶室、机翼等几个盒)；没写就是车身的包围盒、底面抬到轮半径的 0.7 倍
# 材质槽按槽名指到 <folder><material>/<前缀><槽名>(kinds.EXISTING 里的名字指到现成材质)。
# 运行(关掉编辑器；可重复运行，已存在则覆盖)：
#   set PROPS_DIR=<make_props.py的输出目录>
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<绝对路径>/Tools/Internal/Props/import_rigs.py" -unattended -stdout -FullStdOutLogOutput -nosplash
# 可选：PROPS_ONLY=<名字或前缀,...>。日志前缀 RIGS，最后一行 "done ok" 才算成功。
import importlib
import json
import os
import sys
import traceback

import unreal

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, ".."))
import kinds  # noqa: E402
from content_paths import asset_path  # noqa: E402
from rig_physics import PHYSICS  # noqa: E402

# Sample mod 的类别(路径以 /Sample 开头)：把它的插件内容目录挂进主工程编辑器(同 import_props.py 的 PROPS_PROJECT=sample)。
if os.environ.get("PROPS_PROJECT", "") == "sample":
    unreal.ForeverAssetTools.mount_content("/Sample/", os.path.abspath(os.path.join(HERE, "..", "..", "..", "..", "Forever_Mod", "Sample", "UE", "Sample", "Plugins", "Sample", "Content")).replace("\\", "/"))
    kinds.EXISTING = {k: v.replace("/Game/Asset/Basic/Vehicle/Material/", "/Sample/Material/") for k, v in kinds.EXISTING.items()}

sys.modules["props"] = kinds
for _f in sorted(os.listdir(HERE)):
    if _f.startswith("mats_") and _f.endswith(".py"):
        importlib.import_module(_f[:-3])
import packed  # noqa: E402  载具材质合并：登记 VehiclePacked 槽(EXISTING)和 LOD 参数

SRC = os.environ.get("PROPS_DIR", ".")
TEMP = "/Game/Asset/Core/_rigs_import"
eal = unreal.EditorAssetLibrary
catalog = json.load(open(os.path.join(SRC, "props.json"), encoding="utf-8"))


def log(text):
    unreal.log_warning("RIGS " + str(text))


def chosen():
    only = [x for x in os.environ.get("PROPS_ONLY", "").split(",") if x]
    return [n for n in sorted(catalog) if catalog[n].get("skeletal") and (not only or any(n == o or n.startswith(o) for o in only))]


def mi_path(kind, slot):
    if slot in kinds.EXISTING:
        return kinds.EXISTING[slot]
    k = kinds.KINDS[kind]
    path = "%s%s/%s%s" % (k["folder"], k["material"], k["prefix"], slot)
    return path if path.startswith("/Sample") else asset_path(path)


def box(bone, lo, hi, follow):
    b = unreal.ForeverBoxBody()
    b.set_editor_property("bone", bone)
    b.set_editor_property("center", unreal.Vector(*[(lo[i] + hi[i]) * 50 for i in range(3)]))
    b.set_editor_property("half_extent", unreal.Vector(*[max((hi[i] - lo[i]) * 50, 1.0) for i in range(3)]))
    b.set_editor_property("follow_animation", follow)
    return b


def physics_boxes(name, info):
    bounds = info["bone_bounds"]
    if name in PHYSICS:                                     # rig_physics.py：建模坐标，Y 取反成 UE 轴向
        return [box(p["bone"], [p["min"][0], -p["max"][1], p["min"][2]], [p["max"][0], -p["min"][1], p["max"][2]], False) for p in PHYSICS[name]]
    if "physics" in info:                                   # [{bone, min, max, follow}]，米，UE轴向
        return [box(p["bone"], p["min"], p["max"], p.get("follow", False)) for p in info["physics"]]
    if info["kind"] == "door":
        boxes = [box(bone, lo, hi, True) for bone, (lo, hi) in bounds.items() if bone != "root"]
        whole = [info["max"][i] - info["min"][i] for i in range(3)]
        for hit in info.get("collision", []):               # 固定部分(侧板、亮子、门柱)：建模时写的a.hit，挂在root上
            c, s = hit["center"], hit["size"]
            if hit["kind"] != "box" or all(abs(s[i] - whole[i]) < 0.002 for i in range(3)):
                continue                                    # 没写a.hit时make_props自动给的整包围盒，不能用(会堵住门洞)
            boxes.append(box("root", [c[0] - s[0] / 2, -c[1] - s[1] / 2, c[2] - s[2] / 2], [c[0] + s[0] / 2, -c[1] + s[1] / 2, c[2] + s[2] / 2], False))
        return boxes
    lo, hi = [list(v) for v in bounds["root"]]
    wheels = [j["pos"][2] for j in info["joints"] if j["name"].startswith("Phys_Wheel")]
    if wheels:
        lo[2] = max(lo[2], min(wheels) * 0.7)               # 底面离地：让轮子去接触地面
    return [box("root", lo, hi, False)]


def import_one(name):
    info = catalog[name]
    k = kinds.KINDS[info["kind"]]
    folder = k["folder"] + k["mesh"]
    base = name[4:] if name.startswith("SKM_") else name
    def asset_path_in_kind(suffix):
        path = "%s/%s" % (folder, suffix)
        return path if path.startswith("/Sample") else asset_path(path)
    mesh_path, skeleton_path, physics_path = asset_path_in_kind(name), asset_path_in_kind("SK_%s" % base), asset_path_in_kind("%s_Physics" % name)
    temp = TEMP + "/" + name
    if eal.does_directory_exist(temp):
        eal.delete_directory(temp)
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    manager.import_asset(temp, unreal.InterchangeManager.create_source_data(os.path.join(SRC, name + ".glb")), params)
    found = eal.list_assets(temp, True, False)
    meshes = [p for p in found if str(eal.find_asset_data(p).asset_class_path.asset_name) == "SkeletalMesh"]
    if len(meshes) != 1:
        raise RuntimeError("%s: expected one skeletal mesh, got %s" % (name, found))
    mesh = eal.load_asset(meshes[0])
    skeleton = mesh.get_editor_property("skeleton")
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    bones = sorted(str(b) for b in modifier.get_all_bone_names())
    want = sorted(j["name"] for j in info["joints"])
    if bones != want:
        raise RuntimeError("%s: bones %s want %s" % (name, bones, want))
    for path in (physics_path, mesh_path, skeleton_path):      # 覆盖旧的
        if eal.does_asset_exist(path):
            eal.delete_asset(path)
    if not eal.rename_asset(skeleton.get_path_name().split(".")[0], skeleton_path):
        raise RuntimeError(name + ": skeleton rename failed")
    if not eal.rename_asset(meshes[0].split(".")[0], mesh_path):
        raise RuntimeError(name + ": mesh rename failed")
    mesh = eal.load_asset(mesh_path)
    slots = mesh.get_editor_property("materials")
    for i in range(len(slots)):
        m = slots[i]
        slot = str(m.get_editor_property("material_slot_name"))
        if slot == packed.PACKED_SLOT:                      # 合并槽：每辆车自己的材质实例(只多一个渐变用的 BaseColor)
            pack_folder = k["folder"] + k["material"]
            mi = packed.make_instance(pack_folder if pack_folder.startswith("/Sample") else asset_path(pack_folder), name, info.get("packed_area", {}))
        else:
            mi = eal.load_asset(mi_path(info["kind"], slot))
        if mi is None:
            raise RuntimeError("%s: no material for slot %s (%s)" % (name, slot, mi_path(info["kind"], slot)))
        m.set_editor_property("material_interface", mi)
        slots[i] = m
    mesh.set_editor_property("materials", slots)
    lods = 1
    if k.get("packed"):                                     # 合并材质的载具：自动减面两级 LOD(见 packed.py)
        if not unreal.ForeverAssetTools.generate_skeletal_lods(mesh, [p for p, _ in packed.LODS], [z for _, z in packed.LODS]):
            raise RuntimeError(name + ": generate_skeletal_lods failed")
        lods = unreal.SkeletalMeshEditorSubsystem.get_lod_count(mesh)
    eal.save_asset(skeleton_path, False)
    eal.save_asset(mesh_path, False)
    boxes = physics_boxes(name, info)
    if boxes:
        if unreal.ForeverAssetTools.build_box_physics_asset(mesh, physics_path, boxes) is None:
            raise RuntimeError(name + ": build_box_physics_asset failed")
    b = eal.load_asset(mesh_path).get_bounds()
    log("%s lods=%d" % (name, lods))
    log("%s bones=%d slots=%d boxes=%d origin=(%.1f, %.1f, %.1f) extent=(%.1f, %.1f, %.1f)" % (
        name, len(bones), len(slots), len(boxes), b.origin.x, b.origin.y, b.origin.z, b.box_extent.x, b.box_extent.y, b.box_extent.z))
    eal.delete_directory(temp)


def main():
    names = chosen()
    for n in names:
        import_one(n)
        unreal.SystemLibrary.collect_garbage()
    if eal.does_directory_exist(TEMP):
        eal.delete_directory(TEMP)
    log("rigs %d" % len(names))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED\n" + traceback.format_exc())
