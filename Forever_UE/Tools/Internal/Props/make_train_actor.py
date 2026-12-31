# 火车车头的载具蓝图(无界面)：/Game/Asset/Basic/Vehicle/Actor/BP_Train_Coach，父类 AVehicleElement，车身是 import_rigs.py 导入的 SKM_Train_Coach。
# 和 make_vehicle_actors.py 的区别：火车不复制别的载具蓝图(没有轮子、发动机、车灯事件图；车灯并在网格里常亮)，直接新建，只设：
#   只做运动学(kinematic_only：不注册 Chaos 载具组件，永远按 Core 的时刻表/轨道摆)、不走路网(road_vehicle=False)、
#   第一视角(座位骨骼 seat_driver 往前 10、往上 75 cm)、第三视角弹簧臂(车顶中心、臂长按车长)。
# 后面的车厢不归蓝图管：主程序按 vehicle_train 的 transitCars 拼只给网格的车厢(见 Source/Forever/Framework/ForeverTrafficFrameworkComponent.md)。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 TRAINACTOR；最后一行是 "done ok" 才算成功。目标蓝图已存在就原地更新(可重复跑)。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MESH = "/Game/Asset/Basic/Vehicle/Mesh/SKM_Train_Coach"
BLUEPRINT = "/Game/Asset/Basic/Vehicle/Actor/BP_Train_Coach"


def log(text):
    unreal.log_warning("TRAINACTOR " + str(text))


def need(value, what):
    if not value:
        raise RuntimeError("failed: " + what)
    return value


def main():
    mesh = need(eal.load_asset(MESH), "mesh " + MESH)
    blueprint = need(tools.get_or_create_blueprint(BLUEPRINT, unreal.VehicleElement), "blueprint " + BLUEPRINT)
    car_mesh = need(tools.get_inherited_component(blueprint, "CarMesh"), "CarMesh")
    car_mesh.set_editor_property("skeletal_mesh_asset", mesh)
    car_mesh.set_editor_property("physics_asset_override", None)
    b = mesh.get_bounds()
    boom = need(tools.get_inherited_component(blueprint, "CameraBoom"), "CameraBoom")
    boom.set_editor_property("relative_location", unreal.Vector(b.origin.x, 0.0, b.origin.z + b.box_extent.z))
    boom.set_editor_property("target_arm_length", max(600.0, (b.box_extent.x ** 2 + b.box_extent.y ** 2) ** 0.5))
    cdo = unreal.get_default_object(blueprint.generated_class())
    cdo.set_editor_property("kinematic_only", True)
    cdo.set_editor_property("road_vehicle", False)
    cdo.set_editor_property("first_person_socket", "seat_driver")
    cdo.set_editor_property("first_person_offset", unreal.Vector(10.0, 0.0, 75.0))
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile: " + errors)
    cdo = unreal.get_default_object(blueprint.generated_class())
    log("BP_Train_Coach: mesh size (%.0f, %.0f, %.0f) kinematic_only %s road_vehicle %s first_person %s %s" % (
        b.box_extent.x * 2, b.box_extent.y * 2, b.box_extent.z * 2, cdo.get_editor_property("kinematic_only"),
        cdo.get_editor_property("road_vehicle"), cdo.get_editor_property("first_person_socket"), cdo.get_editor_property("first_person_offset")))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
