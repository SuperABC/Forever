# 第一步(UE 无界面)：导出 Mannequin 两个网格的骨架参考姿势(JSON)和网格+权重(FBX)，给 make_human.py 当基准。
# 输出到 Saved/Human/ref(不进 git)。跑完再用 bpy 跑 ref_npz.py 把 FBX 转成 npz。
#   UnrealEditor-Cmd.exe Forever.uproject -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 HDUMP，最后一行 "done ok" 才算成功。
import json
import os
import traceback

import unreal

OUT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "Saved", "Human", "ref")).replace("\\", "/")
os.makedirs(OUT, exist_ok=True)
eal = unreal.EditorAssetLibrary


def log(t):
    unreal.log_warning("HDUMP " + str(t))


def tr(t):
    return {"t": [t.translation.x, t.translation.y, t.translation.z], "q": [t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w],
            "s": [t.scale3d.x, t.scale3d.y, t.scale3d.z]}


def main():
    for name in ("SKM_Manny_Simple", "SKM_Quinn_Simple"):
        mesh = eal.load_asset("/Game/Asset/Core/Characters/Mannequins/Meshes/" + name)
        mod = unreal.SkeletonModifier()
        mod.set_skeletal_mesh(mesh)
        bones = []
        for b in mod.get_all_bone_names():
            bones.append({"name": str(b), "parent": str(mod.get_parent_name(b)), "local": tr(mod.get_bone_transform(b, False)),
                          "global": tr(mod.get_bone_transform(b, True))})
        info = {"bones": bones}
        sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        info["lods"] = [{"verts": sub.get_num_verts(mesh, i), "sections": sub.get_num_sections(mesh, i)} for i in range(sub.get_lod_count(mesh))]
        b = mesh.get_bounds()
        info["bounds"] = {"origin": [b.origin.x, b.origin.y, b.origin.z], "extent": [b.box_extent.x, b.box_extent.y, b.box_extent.z]}
        info["physics"] = mesh.get_editor_property("physics_asset").get_path_name() if mesh.get_editor_property("physics_asset") else ""
        info["materials"] = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("materials")]
        info["skeleton"] = mesh.get_editor_property("skeleton").get_path_name()
        json.dump(info, open(OUT + "/" + name + ".json", "w"), indent=1)
        log("%s bones=%d lods=%s" % (name, len(bones), info["lods"]))
        task = unreal.AssetExportTask()
        task.object = mesh
        task.filename = OUT + "/" + name + ".fbx"
        task.automated = True
        task.replace_identical = True
        task.prompt = False
        opt = unreal.FbxExportOption()
        opt.level_of_detail = True
        opt.vertex_color = False
        opt.collision = False
        task.options = opt
        log("export %s -> %s" % (name, unreal.Exporter.run_asset_export_task(task)))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
