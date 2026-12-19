# 车灯流程第 1 步(UE 无界面)：把各载具在 UE 里的网格导出成 FBX，给 make_lamp_mesh.py 从里面挑灯罩面。
# 导出的是 UE 资产本身(载具蓝图 CarMesh 用的骨骼网格；火车是线路网格 SciFiTram)，所以顶点就是车身本地坐标(cm，车头 +X)，
# 只差 FBX 导出器做的 Y 取反(make_lamp_mesh.py 负责翻回来)。
# 输出：Forever_UE/Saved/VehicleLamps/<key>.fbx，日志里打每个网格的 UE 包围盒，用来核对坐标换算。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 环境变量 VEHICLE_LIGHTS_ONLY=key1,key2 只导出这几种车。日志前缀 VEHICLEEXPORT；最后一行是 "done ok" 才算成功。
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vehicle_lamps import VEHICLES, SAMPLE_CONTENT, out_dir

eal = unreal.EditorAssetLibrary


def log(text):
    unreal.log_warning("VEHICLEEXPORT " + str(text))


def mesh_of(vehicle):
    if vehicle.get("mesh"):
        return eal.load_asset(vehicle["mesh"])
    blueprint = eal.load_asset(vehicle["blueprint"])
    cdo = unreal.get_default_object(blueprint.generated_class())
    return cdo.get_editor_property("car_mesh").get_editor_property("skeletal_mesh_asset")


def main():
    unreal.ForeverAssetTools.mount_content("/Sample/", SAMPLE_CONTENT)
    os.makedirs(out_dir(), exist_ok=True)
    only = [k for k in os.environ.get("VEHICLE_LIGHTS_ONLY", "").split(",") if k]
    for key, vehicle in VEHICLES.items():
        if only and key not in only:
            continue
        mesh = mesh_of(vehicle)
        if not mesh:
            raise RuntimeError("%s: 找不到网格" % key)
        task = unreal.AssetExportTask()
        task.object = mesh
        task.filename = os.path.join(out_dir(), key + ".fbx").replace("\\", "/")
        task.automated = True
        task.prompt = False
        task.replace_identical = True
        if not unreal.Exporter.run_asset_export_task(task):
            raise RuntimeError("%s: 导出失败 %s" % (key, list(task.errors)))
        bounds = mesh.get_bounds()
        log("%s: %s -> %s, bounds origin %s extent %s" % (key, mesh.get_path_name(), task.filename, bounds.origin, bounds.box_extent))
        for name, texture in vehicle.get("textures", {}).items():
            # 规则里要用的贴图(比如自发光贴图)，导出成 <key>_<name>.tga。
            export = unreal.AssetExportTask()
            export.object = eal.load_asset(texture)
            export.filename = os.path.join(out_dir(), "%s_%s.tga" % (key, name)).replace("\\", "/")
            export.automated = True
            export.prompt = False
            export.replace_identical = True
            if not unreal.Exporter.run_asset_export_task(export):
                raise RuntimeError("%s: 导出贴图失败 %s" % (key, texture))
            log("%s: texture %s -> %s" % (key, texture, export.filename))
        if vehicle.get("mesh"):
            for material in mesh.get_editor_property("static_materials"):
                interface = material.get_editor_property("material_interface")
                log("%s material %s: %s" % (key, interface.get_path_name(), unreal.ForeverAssetTools.list_subobjects(interface.get_base_material(), "MaterialExpression")))
        if vehicle.get("blueprint"):
            # set_vehicle_lights.py 会重建事件图，先看看里面原来有什么。
            log("%s event graph: %s" % (key, unreal.ForeverBlueprintTools.dump_event_graph(eal.load_asset(vehicle["blueprint"]))))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
