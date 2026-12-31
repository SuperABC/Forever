# 核对导入结果(只读)：每个家具网格的尺寸、材质槽、Nanite、简单碰撞；主材质的使用标志。
# 运行方式同 import_furniture.py(编辑器须关闭，环境变量 FURNITURE_DIR=furniture.json所在目录)。日志前缀 FURNITURE-INSPECT，有问题的行带 BAD。
import json
import os

import unreal

eal = unreal.EditorAssetLibrary
catalog = json.load(open(os.path.join(os.environ.get("FURNITURE_DIR", "."), "furniture.json"), encoding="utf-8"))


def log(text):
    unreal.log_warning("FURNITURE-INSPECT " + text)


for name in ("M_Furniture", "M_FurnitureGlass"):
    path = next((p for p in ("/Game/Asset/Core/Room/Material/" + name, "/Game/Asset/Basic/Room/Material/" + name) if eal.does_asset_exist(p)), None)
    m = eal.load_asset(path)
    flags = {f: m.get_editor_property(f) for f in ("used_with_instanced_static_meshes", "used_with_nanite", "blend_mode")}
    log("%s%s %s" % ("" if flags["used_with_instanced_static_meshes"] and flags["used_with_nanite"] else "BAD ", name, flags))
bad = 0
for name, info in sorted(catalog.items()):
    mesh = eal.load_asset("/Game/Asset/Basic/Room/Mesh/" + name)
    if not mesh:
        log("BAD missing " + name)
        bad += 1
        continue
    box = mesh.get_bounding_box()
    size = [round(v, 1) for v in (box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z)]
    want = [round((info["max"][i] - info["min"][i]) * 100, 1) for i in range(3)]
    agg = mesh.get_editor_property("body_setup").get_editor_property("agg_geom")
    hits = len(agg.get_editor_property("box_elems")) + len(agg.get_editor_property("sphyl_elems"))
    nanite = mesh.get_editor_property("nanite_settings").get_editor_property("enabled")
    slots = [str(s.material_interface.get_name()) if s.material_interface else "None" for s in mesh.static_materials]
    problem = []
    if max(abs(a - b) for a, b in zip(size, want)) > 1.0:
        problem.append("size want %s" % want)
    if hits != len(info["collision"]):
        problem.append("collision want %d" % len(info["collision"]))
    if not nanite:
        problem.append("nanite off")
    if any(not s.startswith("MI_") for s in slots):
        problem.append("slots %s" % slots)
    bad += bool(problem)
    log("%s%s size=%s slots=%d hits=%d nanite=%s %s" % ("BAD " if problem else "", name, size, len(slots), hits, nanite, "; ".join(problem)))
log("done %d meshes, %d bad" % (len(catalog), bad))
