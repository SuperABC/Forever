# 把 make_vehicle_glb.py 生成的GLB做成一个新的可驾驶载具(不用开编辑器)：导入骨骼网格体 -> 材质槽按名字指回原材质
# -> 复制模板载具的物理资产并按新车尺寸改Box -> 复制模板载具蓝图、只换骨骼网格体和轮子半径。
# 除了外观，新车的质量、扭矩、轮子类、相机、重心偏移等全部和模板蓝图一样(复制出来的蓝图父类仍是VehicleElement)。
# 运行(先关掉编辑器)：
#   set VEHICLE_GLB=C:/Users/xxx/xxx_skinned.glb                     make_vehicle_glb.py的输出(骨骼网格体记着这个来源，以后reimport_vehicle.py用)
#   set VEHICLE_SKM=/Game/3rdParty/XXX/SkeletalMeshes/SKM_Xxx         要创建的骨骼网格体；同目录下另建 SK_Xxx(骨架)和 SKM_Xxx_Physics(物理资产)
#   set VEHICLE_MATERIAL_DIR=/Game/3rdParty/XXX/Materials             材质槽按槽名(=原材质名)到这个目录找材质，找不到就失败
#   set VEHICLE_BP=/Game/3rdParty/XXX/Actor/BP_XxxElement             要创建的载具蓝图
#   set VEHICLE_WHEEL_RADIUS=34.4                                     轮子半径(make_vehicle_glb.py打印的radius)
#   可选 VEHICLE_TEMPLATE_BP   模板蓝图，默认轿车 /Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/Actor/BP_VehicleElement
#   可选 VEHICLE_BOX_BOTTOM_Z / VEHICLE_BOX_TOP_Z  物理Box底面/顶面高度(厘米)，默认按模板车的比例换算(底面按轮子半径、顶面按车顶留空)
#   UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 VEHICLECREATE；最后一行是 "done ok" 才算成功。目标资产已存在就失败(不覆盖)，要重做先删掉。
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary
TEMP_DIR = "/Game/_VehicleImportTmp"
DEFAULT_TEMPLATE = "/Game/3rdParty/Cars_for_Arcade_Demolition_Racing_Games/Actor/BP_VehicleElement"


def log(text):
    unreal.log_warning("VEHICLECREATE " + str(text))


def env(name, default=None):
    value = os.environ.get(name, "")
    if value:
        return value
    if default is None:
        raise RuntimeError("缺少环境变量 " + name)
    return default


def root_box(physics):
    for body in unreal.ObjectIterator(unreal.BodySetup):   # USkeletalBodySetup没暴露给Python，按父类遍历
        if body.get_outer() == physics and str(body.get_editor_property("bone_name")) == "root":
            boxes = body.get_editor_property("agg_geom").get_editor_property("box_elems")
            if len(boxes) > 0:
                return body
    raise RuntimeError("物理资产里没找到root上的Box: " + physics.get_path_name())


def bounds_of(skm):
    b = skm.get_bounds()
    return (b.origin.x - b.box_extent.x, b.origin.x + b.box_extent.x, b.origin.y - b.box_extent.y,
            b.origin.y + b.box_extent.y, b.origin.z - b.box_extent.z, b.origin.z + b.box_extent.z)


def main():
    glb = env("VEHICLE_GLB").replace("\\", "/")
    skm_path = env("VEHICLE_SKM")
    material_dir = env("VEHICLE_MATERIAL_DIR").rstrip("/")
    bp_path = env("VEHICLE_BP")
    wheel_radius = float(env("VEHICLE_WHEEL_RADIUS"))
    template_path = env("VEHICLE_TEMPLATE_BP", DEFAULT_TEMPLATE)
    if not os.path.isfile(glb):
        raise RuntimeError("GLB不存在: " + glb)
    folder, skm_name = skm_path.rsplit("/", 1)
    base = skm_name[4:] if skm_name.startswith("SKM_") else skm_name
    skeleton_path = folder + "/SK_" + base
    physics_path = skm_path + "_Physics"
    for path in (skm_path, skeleton_path, physics_path, bp_path):
        if eal.does_asset_exist(path):
            raise RuntimeError("目标资产已存在，不覆盖: " + path)

    # ---- 模板 ----
    template_bp = eal.load_asset(template_path)
    template_cdo = unreal.get_default_object(template_bp.generated_class())
    template_mesh = template_cdo.get_editor_property("car_mesh").get_editor_property("skeletal_mesh_asset")
    template_physics = template_mesh.get_editor_property("physics_asset")
    template_radius = template_cdo.get_editor_property("wheel_radius")
    tbox = root_box(template_physics).get_editor_property("agg_geom").get_editor_property("box_elems")[0]
    tb = bounds_of(template_mesh)
    t_center, t_x, t_y, t_z = tbox.get_editor_property("center"), tbox.get_editor_property("x"), tbox.get_editor_property("y"), tbox.get_editor_property("z")
    log("template %s: mesh %s bounds x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f], wheel radius %.1f, box center %s size (%.1f, %.1f, %.1f)" % (
        template_path, template_mesh.get_name(), tb[0], tb[1], tb[2], tb[3], tb[4], tb[5], template_radius, t_center, t_x, t_y, t_z))

    # ---- 导入GLB到临时目录 ----
    if eal.does_directory_exist(TEMP_DIR):
        eal.delete_directory(TEMP_DIR)
    manager = unreal.InterchangeManager.get_interchange_manager_scripted()
    params = unreal.ImportAssetParameters()
    params.set_editor_property("is_automated", True)
    ok = manager.import_asset(TEMP_DIR, unreal.InterchangeManager.create_source_data(glb), params)
    log("import_asset returned %s" % (ok,))
    imported = eal.list_assets(TEMP_DIR, True, False)
    log("imported: %s" % ", ".join(p.split(".")[0].rsplit("/", 1)[1] + ":" + str(eal.find_asset_data(p).asset_class_path.asset_name) for p in imported))
    skms = [p for p in imported if str(eal.find_asset_data(p).asset_class_path.asset_name) == "SkeletalMesh"]
    if len(skms) != 1:
        raise RuntimeError("导入结果里应该正好1个骨骼网格体: %s" % skms)
    skm = eal.load_asset(skms[0])
    skeleton = skm.get_editor_property("skeleton")
    modifier = unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(skm)
    bones = [str(b) for b in modifier.get_all_bone_names()]
    if sorted(bones) != sorted(["root", "Phys_Wheel_FL", "Phys_Wheel_FR", "Phys_Wheel_BL", "Phys_Wheel_BR"]):
        raise RuntimeError("骨骼不对: %s" % bones)

    # ---- 挪到正式位置 ----
    if not eal.rename_asset(skeleton.get_path_name().split(".")[0], skeleton_path):
        raise RuntimeError("骨架改名失败")
    if not eal.rename_asset(skms[0].split(".")[0], skm_path):
        raise RuntimeError("骨骼网格体改名失败")
    skm = eal.load_asset(skm_path)

    # ---- 材质槽按名字指回原材质 ----
    materials = skm.get_editor_property("materials")
    for i in range(len(materials)):
        m = materials[i]
        slot = str(m.get_editor_property("material_slot_name"))
        mat = eal.load_asset(material_dir + "/" + slot)
        if mat is None:
            raise RuntimeError("材质目录里没有和槽同名的材质: %s/%s" % (material_dir, slot))
        m.set_editor_property("material_interface", mat)
        materials[i] = m
    skm.set_editor_property("materials", materials)

    # ---- 物理资产：复制模板的(root上一个Box)，按新车尺寸改Box ----
    physics = eal.duplicate_asset(template_physics.get_path_name().split(".")[0], physics_path)
    if physics is None:
        raise RuntimeError("复制物理资产失败")
    if hasattr(physics, "set_preview_mesh"):   # 只影响物理资产编辑器里的预览网格
        physics.set_preview_mesh(skm)
    nb = bounds_of(skm)
    bottom = float(os.environ.get("VEHICLE_BOX_BOTTOM_Z", "") or (t_center.z - t_z / 2) * wheel_radius / template_radius)
    top = float(os.environ.get("VEHICLE_BOX_TOP_Z", "") or nb[5] - (tb[5] - (t_center.z + t_z / 2)))
    body = root_box(physics)
    agg = body.get_editor_property("agg_geom")
    boxes = agg.get_editor_property("box_elems")
    box = boxes[0]
    center = box.get_editor_property("center")
    center.x = (nb[0] + nb[1]) / 2
    center.y = (nb[2] + nb[3]) / 2
    center.z = (bottom + top) / 2
    box.set_editor_property("center", center)
    box.set_editor_property("x", t_x * (nb[1] - nb[0]) / (tb[1] - tb[0]))
    box.set_editor_property("y", t_y * (nb[3] - nb[2]) / (tb[3] - tb[2]))
    box.set_editor_property("z", top - bottom)
    boxes[0] = box
    agg.set_editor_property("box_elems", boxes)
    body.modify()
    body.set_editor_property("agg_geom", agg)
    physics.modify()
    skm.set_editor_property("physics_asset", physics)
    log("box center (%.1f, %.1f, %.1f) size (%.1f, %.1f, %.1f), bottom %.1f top %.1f" % (
        center.x, center.y, center.z, box.get_editor_property("x"), box.get_editor_property("y"), top - bottom, bottom, top))

    eal.delete_directory(TEMP_DIR)   # 导入时顺带生成的材质/物理资产等都不要

    # ---- 蓝图：复制模板，只换网格和轮子半径 ----
    bp = eal.duplicate_asset(template_path, bp_path)
    if bp is None:
        raise RuntimeError("复制蓝图失败")
    cdo = unreal.get_default_object(bp.generated_class())
    mesh_component = cdo.get_editor_property("car_mesh")
    mesh_component.set_editor_property("skeletal_mesh_asset", skm)
    cdo.set_editor_property("wheel_radius", wheel_radius)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)

    for path in (skeleton_path, skm_path, physics_path, bp_path):
        if not eal.save_asset(path, False):
            raise RuntimeError("保存失败: " + path)
    b = bounds_of(skm)
    log("final: %s bounds x[%.1f,%.1f] y[%.1f,%.1f] z[%.1f,%.1f] slots %s" % (skm_path, b[0], b[1], b[2], b[3], b[4], b[5],
        ", ".join("%s=%s" % (m.get_editor_property("material_slot_name"), m.get_editor_property("material_interface").get_name()) for m in skm.get_editor_property("materials"))))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
