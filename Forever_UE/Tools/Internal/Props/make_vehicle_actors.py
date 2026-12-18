# 给 import_rigs.py 导入的载具骨骼网格建载具蓝图(无界面)：复制同类的现成蓝图(父类、轮子类、质量、扭矩、相机、车灯事件图都跟着来)，
# 只换：CarMesh 的骨骼网格、wheelRadius、Lamps 组件的灯罩网格、前灯 SpotLight 的位置，以及表里 props 写的个别默认值。
# 蓝图放 /Game/Asset/Vehicle/Actor/BP_<名字>。目标蓝图已存在就原地更新(可重复跑)。
# 模板：同类里表中排第一的那个蓝图(每类的第一个蓝图最早是从当时的第三方载具蓝图复制来的，那些资源已经删了，
# 所以每类的第一个蓝图不能删；要加新的一类载具，先在编辑器里手工做出这一类的第一个蓝图)。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 环境变量 VEHICLE_ONLY=名字1,名字2 只处理这几个。日志前缀 VEHICLEACTOR；最后一行是 "done ok" 才算成功。
import os
import traceback

import unreal

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MESH = "/Game/Asset/Vehicle/Mesh/"
ACTOR = "/Game/Asset/Vehicle/Actor/"

def spots(x, y, z, names=("HeadLightL", "HeadLightR")):
    """前灯 SpotLight 的位置(车身坐标 cm，车头 +X、右 +Y)。模板蓝图里已有这些组件，这里只挪位置。"""
    if len(names) == 1:
        return {names[0]: (x, 0.0, z)}
    return {names[0]: (x, -y, z), names[1]: (x, y, z)}


# 名字 -> family(模板族)、mesh(骨骼网格)、radius(轮半径 cm，没有轮子的不写)、spots、props(CDO 上要改的默认值)
VEHICLES = {
    "BP_Car_Sedan": dict(family="car", mesh="SKM_Car_Sedan", radius=32.5, spots=spots(228, 57, 66)),
    "BP_Car_Hatch": dict(family="car", mesh="SKM_Car_Hatch", radius=30.5, spots=spots(198, 57, 67)),
    "BP_Car_Suv": dict(family="car", mesh="SKM_Car_Suv", radius=36.5, spots=spots(223, 62, 85)),
    "BP_Truck_Box": dict(family="truck", mesh="SKM_Truck_Box", radius=45.0, spots=spots(354, 78, 100)),
    "BP_Truck_Flatbed": dict(family="truck", mesh="SKM_Truck_Flatbed", radius=45.0, spots=spots(354, 78, 100)),
    "BP_Truck_Dump": dict(family="truck", mesh="SKM_Truck_Dump", radius=45.0, spots=spots(354, 78, 100)),
    "BP_Truck_Tanker": dict(family="truck", mesh="SKM_Truck_Tanker", radius=45.0, spots=spots(354, 78, 100)),
    "BP_Truck_Reefer": dict(family="truck", mesh="SKM_Truck_Reefer", radius=45.0, spots=spots(354, 78, 100)),
    "BP_Bus_City": dict(family="bus", mesh="SKM_Bus_City", radius=48.0, spots=spots(526, 76, 77)),
    # 着陆灯在前起落架上，两盏并排
    "BP_Plane_Prop": dict(family="plane", mesh="SKM_Plane_Prop", spots=spots(658, 8, 53),
                          props=dict(center_of_mass_offset=unreal.Vector(210, 0, 0))),   # 重心往前挪(旧模板300，飞机缩到0.7倍)
    # 探照灯：渔船在驾驶室顶前沿，快艇在船头
    "BP_Boat_Trawler": dict(family="boat", mesh="SKM_Boat_Trawler", spots=spots(435, 0, 395, ("SearchLight",))),
    # 快艇船底只在原点下0.84米：吃水按0.6米算(默认1.5米会沉到甲板)
    "BP_Boat_Speed": dict(family="boat", mesh="SKM_Boat_Speed", spots=spots(290, 0, 80, ("SearchLight",)), props=dict(draft=60.0,
                          # 往前开船头翘起：推力点放到船尾、比重心(约-25cm)低1.8米，力臂全保留(只用现有推力力臂机制，重心不动)
                          custom_thrust_point=True, thrust_point=unreal.Vector(-340, 0, -205), thrust_lever_ratio=1.0)),
}


def log(text):
    unreal.log_warning("VEHICLEACTOR " + str(text))


def need(value, what):
    if not value:
        raise RuntimeError("failed: " + what)
    return value


def template_of(name):
    family = VEHICLES[name]["family"]
    first = next(n for n, v in VEHICLES.items() if v["family"] == family)
    need(first != name, "%s is the first blueprint of family %s and does not exist: nothing to copy it from" % (name, family))
    return ACTOR + first


def make(name, spec):
    path = ACTOR + name
    if not eal.does_asset_exist(path):
        source = template_of(name)
        need(eal.does_asset_exist(source), "template %s for %s" % (source, name))
        need(eal.duplicate_asset(source, path), "duplicate %s -> %s" % (source, path))
        log("%s: copied from %s" % (name, source))
    blueprint = need(eal.load_asset(path), "load " + path)
    cdo = unreal.get_default_object(blueprint.generated_class())
    mesh = need(eal.load_asset(MESH + spec["mesh"]), "mesh " + spec["mesh"])
    car_mesh = cdo.get_editor_property("car_mesh")
    car_mesh.set_editor_property("skeletal_mesh_asset", mesh)
    car_mesh.set_editor_property("physics_asset_override", None)   # 模板蓝图可能指定了旧模型的物理资产；新网格用自己带的那个
    if "radius" in spec:
        cdo.set_editor_property("wheel_radius", spec["radius"])
    for key, value in spec.get("props", {}).items():
        cdo.set_editor_property(key, value)
    lamps = need(tools.add_component(blueprint, unreal.StaticMeshComponent, "Lamps", "CarMesh", "None"), "Lamps component")
    base = spec["mesh"][4:] if spec["mesh"].startswith("SKM_") else spec["mesh"]
    lamps.set_editor_property("static_mesh", need(eal.load_asset(MESH + "SM_%s_Lamps" % base), "lamp mesh of " + name))
    lamps.set_editor_property("cast_shadow", False)
    lamps.set_collision_profile_name("NoCollision")
    for spot_name, location in spec.get("spots", {}).items():
        spot = need(tools.add_component(blueprint, unreal.SpotLightComponent, spot_name, "CarMesh", "None"), "spot " + spot_name)
        spot.set_editor_property("relative_location", unreal.Vector(*location))
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (name, errors))
    b = mesh.get_bounds()
    log("%s: mesh %s size (%.0f, %.0f, %.0f) radius %s" % (name, spec["mesh"], b.box_extent.x * 2, b.box_extent.y * 2, b.box_extent.z * 2, spec.get("radius", "-")))


def main():
    only = [k for k in os.environ.get("VEHICLE_ONLY", "").split(",") if k]
    for name, spec in VEHICLES.items():
        if only and name not in only:
            continue
        make(name, spec)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
