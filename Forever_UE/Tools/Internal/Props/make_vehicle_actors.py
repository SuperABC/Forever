# 给 import_rigs.py 导入的载具骨骼网格建载具蓝图(无界面)：复制同类的现成蓝图(父类、轮子类、质量、扭矩、相机、车灯事件图都跟着来)，
# 只换：CarMesh 的骨骼网格、wheelRadius、Lamps 组件的灯罩网格、前灯 SpotLight 的位置，以及表里 props 写的个别默认值；
# movement 写的载具移动组件参数(质量、风阻、引擎、变速箱等，结构体字段写成嵌套 dict)、camera 写的弹簧臂参数。
# 蓝图放 /Game/Asset/Basic/Vehicle/Actor/BP_<名字>。目标蓝图已存在就原地更新(可重复跑)。
# 模板：同类里表中排第一的那个蓝图(每类的第一个蓝图最早是从当时的第三方载具蓝图复制来的，那些资源已经删了，
# 所以每类的第一个蓝图不能删；要加新的一类载具，先在编辑器里手工做出这一类的第一个蓝图)。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 环境变量 VEHICLE_ONLY=名字1,名字2 只处理这几个。日志前缀 VEHICLEACTOR；最后一行是 "done ok" 才算成功。
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import set_vehicle_lights  # noqa: E402  车灯半径上限和不进 Lumen(见该文件)

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MESH = "/Game/Asset/Basic/Vehicle/Mesh/"
ACTOR = "/Game/Asset/Basic/Vehicle/Actor/"

def spots(x, y, z, names=("HeadLightL", "HeadLightR")):
    """前灯 SpotLight 的位置(车身坐标 cm，车头 +X、右 +Y)。模板蓝图里已有这些组件，这里只挪位置。"""
    if len(names) == 1:
        return {names[0]: (x, 0.0, z)}
    return {names[0]: (x, -y, z), names[1]: (x, y, z)}


def first_person(x, z):
    """驾驶第一视角的相机位置：座位骨骼 seat_driver(坐垫上表面中心)再偏移 (x, 0, z) cm，车身坐标(+X 车头、+Z 上)。
    眼睛在臀部上方 70 多 cm；靠背后仰的座椅头在臀部后面一点(x 取负)。见 Source/Forever/Element/VehicleElement.md"第一视角"。"""
    return dict(first_person_socket="seat_driver", first_person_offset=unreal.Vector(x, 0, z))


TRUCK_FP = first_person(20, 78)      # 卡车：座椅比较直；2026-12-20 用户要求往前挪(原 -5)，挡风玻璃在座位前 1 米多
BUS_FP = first_person(-5, 78)        # 公交
BOAT_FP = first_person(0, 75)        # 渔船
SPEEDBOAT_FP = first_person(0, 85)   # 快艇：2026-12-29 按要求把第一视角抬高 10cm
PLANE_FP = first_person(0, 35)       # 飞机(整体缩到 0.7 倍，75 会冒出风挡；2026-12-20 用户要求再低，50→35)


def car(mass, torque, rpm, final, shift_up, shift_time, drag, width, height, downforce, com, steer, friction, arm, cam_z, eye):
    """私家车的手感参数(fam_auto.py 五款)：质量 kg、引擎最大扭矩和转速、主减速比、升挡转速和换挡时间、风阻系数和迎风面宽高(cm)、
    下压力系数、重心偏移(cm，相对物理盒中心)、前轮最大转向角(度)、轮胎摩擦系数(轮子类默认 3)、相机臂长和高度(cm)、
    第一视角眼睛比座位骨骼高多少(cm；x 固定往前 6，2026-12-20 用户要求往前挪(原 -12)，没过挡风玻璃；高度按截图调到车顶内衬不挡太多，超跑车顶最低)。
    悬挂和驱动轮是轮子类共用的(见 Source/Forever/Element/VehicleElement.md"重心与轮子半径")，五款一样：后驱。"""
    return dict(
        props=dict(center_of_mass_offset=unreal.Vector(*com), max_steer_angle=steer, wheel_friction=friction, **first_person(6, eye)),
        movement=dict(mass=mass, drag_coefficient=drag, chassis_width=width, chassis_height=height, downforce_coefficient=downforce,
                      engine_setup=dict(max_torque=torque, max_rpm=rpm),
                      transmission_setup=dict(final_ratio=final, change_up_rpm=shift_up, change_down_rpm=round(shift_up * 0.45), gear_change_time=shift_time)),
        camera=dict(target_arm_length=arm, relative_location=unreal.Vector(0, 0, cam_z)))


# 卡车：重心比物理盒中心前移 60、下移 60cm(2026-12-19 从下移 40 再降 20，用户嫌高)
TRUCK_PROPS = dict(center_of_mass_offset=unreal.Vector(60, 0, -60), **TRUCK_FP)
# 厢式货车货厢最高(盒顶 3.30 米)，按上面的值重心约 1.17 米，老是翻车：2026-12-20 只给它再降 30cm(约 0.87 米，比油罐车的约 0.94 米低)
TRUCK_BOX_PROPS = dict(center_of_mass_offset=unreal.Vector(60, 0, -90), **TRUCK_FP)


# 名字 -> family(模板族)、mesh(骨骼网格)、radius(轮半径 cm，没有轮子的不写)、spots、props(CDO 上要改的默认值)、movement、camera
VEHICLES = {
    # 私家车手感(模板原来五款都是 1500kg、扭矩 500、5730 转、主减速比 3.08、风阻 0.3、迎风 180x140、下压力 0.3、重心下移 20、转向 40 度、摩擦 3)。
    # 重心：物理盒中心往下挪到真实车的重心高度、往前后挪到按发动机位置算的前后配重(轴距和轴位来自 fam_auto.py)。
    # 超跑：中置、轻、扭矩大转速高、换挡快；宽胎抓地好；车身长轴距长、转向角小；前后配重 42/58，重心 0.45m
    "BP_Car_Super": dict(family="car", mesh="SKM_Car_Super", radius=35.0, spots=spots(222, 78, 30),
                         **car(1450, 750, 8000, 3.2, 7200, 0.15, 0.30, 199, 113, 0.8, (-22, 0, -26), 34, 3.6, 560, 40, 57)),
    # 行政轿车：重、扭矩平顺、换挡慢一点求平顺；前置后驱 52/48，重心 0.55m；轴距最长，转向角 38
    "BP_Car_Exec": dict(family="car", mesh="SKM_Car_Exec", radius=35.5, spots=spots(235, 65, 64),
                        **car(1800, 650, 6000, 3.08, 5200, 0.35, 0.27, 192, 150, 0.3, (17, 0, -28), 38, 3.0, 620, 55, 64)),
    # 溜背轿跑：比轿车轻、转速高一点、换挡快；风阻最小；前置 55/45，重心 0.53m
    "BP_Car_Fastback": dict(family="car", mesh="SKM_Car_Fastback", radius=34.0, spots=spots(222, 65, 61),
                            **car(1550, 560, 6500, 3.2, 5800, 0.25, 0.26, 193, 143, 0.4, (25, 0, -26), 38, 3.2, 600, 50, 62)),
    # 越野车：最重、低转大扭矩、主减速比大(起步有劲、极速低)；方盒子风阻大、迎风面最大；越野胎在公路上抓地差；
    # 前后 50/50，重心高 0.75m(仍比物理盒中心低 34cm)；大轮子转向角小一点；车高，相机抬高拉远
    "BP_Car_Offroad": dict(family="car", mesh="SKM_Car_Offroad", radius=40.0, spots=spots(232, 66, 88),
                           **car(2100, 900, 4800, 3.9, 3800, 0.45, 0.45, 206, 190, 0.1, (14, 0, -34), 36, 2.6, 680, 90, 70)),
    # 甲壳虫：很轻、马力最小、转速低、换挡慢；风阻大；后置发动机 40/60，重心 0.55m；窄胎抓地差；轴距短转向角大最灵活
    "BP_Car_Bug": dict(family="car", mesh="SKM_Car_Bug", radius=31.0, spots=spots(171, 64, 66),
                       **car(900, 260, 4500, 3.6, 3800, 0.5, 0.48, 157, 151, 0.1, (-12, 0, -32), 42, 2.6, 540, 55, 64)),
    "BP_Truck_Box": dict(family="truck", mesh="SKM_Truck_Box", radius=45.0, spots=spots(354, 78, 100), props=TRUCK_BOX_PROPS),
    "BP_Truck_Flatbed": dict(family="truck", mesh="SKM_Truck_Flatbed", radius=45.0, spots=spots(354, 78, 100), props=TRUCK_PROPS),
    "BP_Truck_Dump": dict(family="truck", mesh="SKM_Truck_Dump", radius=45.0, spots=spots(354, 78, 100), props=TRUCK_PROPS),
    "BP_Truck_Tanker": dict(family="truck", mesh="SKM_Truck_Tanker", radius=45.0, spots=spots(354, 78, 100), props=TRUCK_PROPS),
    "BP_Truck_Reefer": dict(family="truck", mesh="SKM_Truck_Reefer", radius=45.0, spots=spots(354, 78, 100), props=TRUCK_PROPS),
    "BP_Bus_City": dict(family="bus", mesh="SKM_Bus_City", radius=48.0, spots=spots(526, 76, 77), props=BUS_FP),
    # 着陆灯在前起落架上，两盏并排
    "BP_Plane_Prop": dict(family="plane", mesh="SKM_Plane_Prop", spots=spots(658, 8, 53),
                          props=dict(center_of_mass_offset=unreal.Vector(210, 0, 0), **PLANE_FP)),   # 重心往前挪(旧模板300，飞机缩到0.7倍)
    # 探照灯：渔船在驾驶室顶前沿，快艇在船头
    "BP_Boat_Trawler": dict(family="boat", mesh="SKM_Boat_Trawler", spots=spots(435, 0, 395, ("SearchLight",)), props=BOAT_FP),
    # 快艇船底只在原点下0.84米：吃水按0.6米算(默认1.5米会沉到甲板)
    "BP_Boat_Speed": dict(family="boat", mesh="SKM_Boat_Speed", spots=spots(290, 0, 80, ("SearchLight",)), props=dict(draft=60.0, **SPEEDBOAT_FP,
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


def set_props(obj, values):
    """按 dict 设属性；值是 dict 的当结构体：取出来改字段再写回(Python 拿到的结构体是副本)。"""
    for key, value in values.items():
        if isinstance(value, dict):
            struct = obj.get_editor_property(key)
            for k, v in value.items():
                struct.set_editor_property(k, v)
            obj.set_editor_property(key, struct)
        else:
            obj.set_editor_property(key, value)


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
    if "movement" in spec:
        set_props(cdo.get_editor_property("vehicle_movement"), spec["movement"])
    if "camera" in spec:
        set_props(cdo.get_editor_property("camera_boom"), spec["camera"])
    lamps = need(tools.add_component(blueprint, unreal.StaticMeshComponent, "Lamps", "CarMesh", "None"), "Lamps component")
    base = spec["mesh"][4:] if spec["mesh"].startswith("SKM_") else spec["mesh"]
    lamps.set_editor_property("static_mesh", need(eal.load_asset(MESH + "SM_%s_Lamps" % base), "lamp mesh of " + name))
    lamps.set_editor_property("cast_shadow", False)
    lamps.set_collision_profile_name("NoCollision")
    for spot_name, location in spec.get("spots", {}).items():
        spot = need(tools.add_component(blueprint, unreal.SpotLightComponent, spot_name, "CarMesh", "None"), "spot " + spot_name)
        spot.set_editor_property("relative_location", unreal.Vector(*location))
    set_vehicle_lights.apply(blueprint)
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (name, errors))
    b = mesh.get_bounds()
    log("%s: mesh %s size (%.0f, %.0f, %.0f) radius %s" % (name, spec["mesh"], b.box_extent.x * 2, b.box_extent.y * 2, b.box_extent.z * 2, spec.get("radius", "-")))
    if "movement" in spec:
        vm = cdo.get_editor_property("vehicle_movement")
        e, t = vm.get_editor_property("engine_setup"), vm.get_editor_property("transmission_setup")
        log("%s: mass %.0f torque %.0f rpm %.0f final %.2f up %.0f drag %.2f com %s steer %s friction %s" % (
            name, vm.get_editor_property("mass"), e.get_editor_property("max_torque"), e.get_editor_property("max_rpm"), t.get_editor_property("final_ratio"),
            t.get_editor_property("change_up_rpm"), vm.get_editor_property("drag_coefficient"), cdo.get_editor_property("center_of_mass_offset"),
            cdo.get_editor_property("max_steer_angle"), cdo.get_editor_property("wheel_friction")))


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
