# 把重新生成的载具GLB重新导入到已有的骨骼网格体上(骨架/材质槽/物理资产/蓝图引用都保留)，并可顺带改物理资产root上Box的中心高度。
# make_vehicle_glb.py 改了参数(比如 --body-lift 抬高底盘)之后用它更新UE里的资产，不用在编辑器里手动重导。
# 运行(先关掉编辑器)：
#   set VEHICLE_SKM=/Game/3rdParty/XXX/StaticMeshes/SKM_Car      要更新的骨骼网格体
#   set VEHICLE_GLB=C:/Users/xxx/car_skinned.glb                 新的GLB(一般就覆盖原来导入用的那个文件)；不设=不重新导入网格，只改Box
#   set VEHICLE_BOX_CENTER_Z=98.2                                可选：物理资产root上第一个Box的中心Z(绝对值，厘米)，不设就不动
#   set VEHICLE_BOX_SIZE_Z=115                                   可选：这个Box的Z向总高度(绝对值，厘米)，不设就不动。只收高底面=高度减d、中心加d/2
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 命令行里print不显示，日志用unreal.log_warning，前缀 VEHICLEREIMPORT；最后一行是 "done ok" 才算成功。
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary


def log(text):
    unreal.log_warning("VEHICLEREIMPORT " + str(text))


def describe(skm):
    b = skm.get_bounds()
    mats = []
    for m in skm.get_editor_property("materials"):
        mi = m.get_editor_property("material_interface")
        mats.append("%s=%s" % (m.get_editor_property("material_slot_name"), mi.get_name() if mi else None))
    pa = skm.get_editor_property("physics_asset")
    return "bounds z[%.1f, %.1f] x+-%.1f y+-%.1f | skeleton %s | physics %s | materials %s" % (
        b.origin.z - b.box_extent.z, b.origin.z + b.box_extent.z, b.box_extent.x, b.box_extent.y,
        skm.get_editor_property("skeleton").get_name(), pa.get_name() if pa else None, ", ".join(mats))


def main():
    skm_path = os.environ.get("VEHICLE_SKM", "")
    glb = os.environ.get("VEHICLE_GLB", "").replace("\\", "/")
    box_z = os.environ.get("VEHICLE_BOX_CENTER_Z", "")
    box_size_z = os.environ.get("VEHICLE_BOX_SIZE_Z", "")
    if not skm_path or (glb and not os.path.isfile(glb)):
        raise RuntimeError("需要环境变量 VEHICLE_SKM(资产路径)；VEHICLE_GLB设了就必须是存在的文件: %r %r" % (skm_path, glb))
    if not glb and not box_z and not box_size_z:
        raise RuntimeError("VEHICLE_GLB / VEHICLE_BOX_CENTER_Z / VEHICLE_BOX_SIZE_Z 至少设一个")
    skm = eal.load_asset(skm_path)
    if skm is None or not isinstance(skm, unreal.SkeletalMesh):
        raise RuntimeError("不是骨骼网格体: " + skm_path)
    skeleton_before = skm.get_editor_property("skeleton")
    physics_before = skm.get_editor_property("physics_asset")
    materials_before = [(m.get_editor_property("material_slot_name"), m.get_editor_property("material_interface"))
                        for m in skm.get_editor_property("materials")]
    log("before: " + describe(skm))

    # ---- Interchange 重新导入 ----
    if glb:
        manager = unreal.InterchangeManager.get_interchange_manager_scripted()
        source = unreal.InterchangeManager.create_source_data(glb)
        params = unreal.ImportAssetParameters()
        params.set_editor_property("reimport_asset", skm)
        params.set_editor_property("is_automated", True)
        content_dir = skm_path.rsplit("/", 1)[0]
        ok = manager.import_asset(content_dir, source, params)
        log("import_asset returned %s" % (ok,))
    else:
        log("no VEHICLE_GLB, mesh not reimported")

    skm = eal.load_asset(skm_path)
    log("after reimport: " + describe(skm))
    if skm.get_editor_property("skeleton") != skeleton_before:
        raise RuntimeError("重新导入后骨架变了")
    if skm.get_editor_property("physics_asset") != physics_before:
        log("physics asset changed by reimport, restoring")
        skm.set_editor_property("physics_asset", physics_before)

    # 材质槽：按槽名把原来的材质指回去(重新导入可能把没导入材质的槽清空)。
    by_slot = {str(name): mi for name, mi in materials_before}
    materials = skm.get_editor_property("materials")
    restored = 0
    for i in range(len(materials)):
        m = materials[i]
        slot = str(m.get_editor_property("material_slot_name"))
        want = by_slot.get(slot)
        if want is not None and m.get_editor_property("material_interface") != want:
            m.set_editor_property("material_interface", want)
            materials[i] = m
            restored += 1
    if restored:
        skm.set_editor_property("materials", materials)
        log("restored %d material slots" % restored)
    if sorted(by_slot) != sorted(str(m.get_editor_property("material_slot_name")) for m in materials):
        raise RuntimeError("重新导入后材质槽名对不上: %s" % [str(m.get_editor_property("material_slot_name")) for m in materials])

    # ---- 物理资产root上的Box ----
    physics = skm.get_editor_property("physics_asset")
    if (box_z or box_size_z) and physics:
        done = False
        for body in unreal.ObjectIterator(unreal.BodySetup):   # USkeletalBodySetup没暴露给Python，按父类遍历
            if body.get_outer() != physics or str(body.get_editor_property("bone_name")) != "root":
                continue
            agg = body.get_editor_property("agg_geom")
            boxes = agg.get_editor_property("box_elems")
            if len(boxes) == 0:
                continue
            box = boxes[0]
            center = box.get_editor_property("center")
            size_z = box.get_editor_property("z")
            new_center = float(box_z) if box_z else center.z
            new_size = float(box_size_z) if box_size_z else size_z
            log("box center z %.2f -> %.2f, size z %.2f -> %.2f, bottom %.2f -> %.2f, top %.2f -> %.2f (x %.1f, y %.1f)" % (
                center.z, new_center, size_z, new_size, center.z - size_z / 2, new_center - new_size / 2,
                center.z + size_z / 2, new_center + new_size / 2, box.get_editor_property("x"), box.get_editor_property("y")))
            center.z = new_center
            box.set_editor_property("center", center)
            box.set_editor_property("z", new_size)
            boxes[0] = box
            agg.set_editor_property("box_elems", boxes)
            body.modify()
            body.set_editor_property("agg_geom", agg)
            done = True
        if not done:
            raise RuntimeError("物理资产里没找到root上的Box: " + physics.get_path_name())
        physics.modify()
        eal.save_asset(physics.get_path_name().split(".")[0], False)

    if glb:
        eal.save_asset(skm_path, False)
        eal.save_asset(skm.get_editor_property("skeleton").get_path_name().split(".")[0], True)
    log("final: " + describe(skm))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
