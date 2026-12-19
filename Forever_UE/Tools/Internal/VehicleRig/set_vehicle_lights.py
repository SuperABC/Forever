# 车灯流程第 3 步(UE 无界面)：按 make_lamp_mesh.py 写的 Saved/VehicleLamps/<key>_lamps.json 建灯罩网格，再给载具蓝图加灯。
#   - 有蓝图的车：建静态网格 lamp_mesh(VEHICLES[key]["lamp_mesh"]，槽 Head/Tail/Red/Green 用 /Game/Asset/Vehicle/Material/MI_VehicleLamp_<槽>)，
#     蓝图里加组件 Lamps(静态网格，挂 CarMesh，无碰撞、不投影)和 spots 里的 SpotLight(挂 CarMesh，默认隐藏、不投影)，
#     事件图里实现 SetLightBrightness(主程序调，见 Source/Forever/Element/VehicleElement.md "车灯")：
#         Lamps.SetCustomPrimitiveDataFloat(0, Brightness)；每个 SpotLight.SetVisibility(Brightness > 0 且 不是运动学)。
#     这些蓝图的事件图本来是空的，所以整张清空重建(可重复跑)；事件图里有别的节点就报错停下，不覆盖。
#   - 只给网格的车(VEHICLES[key]["mesh"]，火车)：灯罩面直接并进那个网格(新槽用常亮的 MI_VehicleLamp_<槽>Always)，没有蓝图。
#     网格里已经有 Lamp 开头的槽(并过了)就停下，要重做先从 git 恢复网格资产。
#   - 坦克(Sample mod)：只建灯罩网格；组件和事件在 Forever_Mod/Sample/UE/Sample/Scripts/make_tank_blueprints.py 里(那个脚本会清空重建坦克的事件图)，
#     跑完本脚本再跑它。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject绝对路径> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 环境变量 VEHICLE_LIGHTS_ONLY=key1,key2 只处理这几种车。日志前缀 VEHICLELIGHTS；最后一行是 "done ok" 才算成功。
import json
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vehicle_lamps import VEHICLES, SAMPLE_CONTENT, out_dir

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MATERIAL_FOLDER = "/Game/Asset/Vehicle/Material/"
LAMP_SLOT_PREFIX = "Lamp"


def log(text):
    unreal.log_warning("VEHICLELIGHTS " + str(text))


def need(condition, what):
    if not condition:
        raise RuntimeError("failed: " + what)
    return condition


def load_lamps(key):
    with open(os.path.join(out_dir(), key + "_lamps.json"), encoding="utf-8") as f:
        return json.load(f)


def add_triangles(desc, data, slot_names):
    """把 json 里的三角形加进网格描述，每个槽一个多边形组。返回新加的组。"""
    groups = []
    for slot in slot_names:
        group = desc.create_polygon_group()
        desc.set_polygon_group_material_slot_name(group, slot)
        groups.append(group)
    for tri in data["triangles"]:
        instances = []
        for corner in tri["corners"]:
            vertex = desc.create_vertex()
            desc.set_vertex_position(vertex, unreal.Vector(corner[0], corner[1], corner[2]))
            instances.append(desc.create_vertex_instance(vertex))
        desc.create_triangle(groups[tri["slot"]], instances)
    return groups


def static_material(slot, material_name):
    material = need(eal.load_asset(MATERIAL_FOLDER + material_name), "material " + material_name)
    entry = unreal.StaticMaterial()
    entry.set_editor_property("material_interface", material)
    entry.set_editor_property("material_slot_name", slot)
    return entry


def build_lamp_mesh(path, data):
    """新建(或重建)一个只有灯罩的静态网格。新资产从引擎立方体复制一份再整个重建(Python 不能直接新建静态网格资产)。"""
    if not eal.does_asset_exist(path):
        need(eal.duplicate_asset("/Engine/BasicShapes/Cube", path), "duplicate cube -> " + path)
    mesh = eal.load_asset(path)
    desc = unreal.StaticMesh.create_static_mesh_description(mesh)
    slots = [LAMP_SLOT_PREFIX + s for s in data["slots"]]
    add_triangles(desc, data, slots)
    mesh.get_num_vertices(0)  # 等刚加载的网格异步编译完再重建，不然渲染资源没释放就被删(引擎直接崩)
    mesh.modify()
    mesh.build_from_static_mesh_descriptions([desc], False, False)
    mesh.set_editor_property("static_materials", [static_material(slot, "MI_VehicleLamp_" + s) for slot, s in zip(slots, data["slots"])])
    body = mesh.get_editor_property("body_setup")
    if body:
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        body.set_editor_property("agg_geom", unreal.KAggregateGeom())  # 去掉立方体带过来的碰撞盒
    need(eal.save_asset(path, False), "save " + path)
    log("built lamp mesh %s: %d tris, slots %s" % (path, len(data["triangles"]), slots))


def merge_into_mesh(path, data):
    """灯罩面并进只给网格的车自己的网格(常亮材质)。Python 读不到多边形组的槽名，删不掉上次并进去的，所以网格里已经有 Lamp 槽就停下：
    要重做先把网格资产从 git 恢复(git checkout -- <uasset>)再跑。"""
    mesh = need(eal.load_asset(path), "mesh " + path)
    materials = list(mesh.get_editor_property("static_materials"))
    merged = [str(m.get_editor_property("material_slot_name")) for m in materials if str(m.get_editor_property("material_slot_name")).startswith(LAMP_SLOT_PREFIX)]
    need(not merged, "%s 已经并过灯罩(槽 %s)；要重做先从 git 恢复这个网格资产再跑" % (path, merged))
    desc = mesh.get_static_mesh_description(0)
    slots = [LAMP_SLOT_PREFIX + s for s in data["slots"]]
    add_triangles(desc, data, slots)
    mesh.get_num_vertices(0)  # 等刚加载的网格异步编译完再重建，不然渲染资源没释放就被删(引擎直接崩)
    mesh.modify()
    mesh.build_from_static_mesh_descriptions([desc], False, False)
    mesh.set_editor_property("static_materials", materials + [static_material(slot, "MI_VehicleLamp_%sAlways" % s) for slot, s in zip(slots, data["slots"])])
    need(eal.save_asset(path, False), "save " + path)
    log("merged %d lamp tris into %s, slots %s" % (len(data["triangles"]), path, slots))


def add_lights_to_blueprint(key, spec):
    blueprint = need(eal.load_asset(spec["blueprint"]), "blueprint " + spec["blueprint"])
    # 事件图里只允许有：蓝图自带的三个占位事件(开始运行/开始重叠/Tick，标题是本地化的)，或者上次本脚本生成的(有 SetLightBrightness)。
    graph = tools.dump_event_graph(blueprint)
    nodes = [line for line in graph.splitlines() if line.startswith("[")]
    ours = "setlightbrightness" in graph.replace(" ", "").lower()
    placeholder = ("开始运行", "开始重叠", "Tick", "BeginPlay", "BeginOverlap")
    need(ours or all(any(t in line for t in placeholder) for line in nodes), "%s 的事件图里有不是本脚本生成的节点，不覆盖：\n%s" % (key, graph))

    lamps = need(tools.add_component(blueprint, unreal.StaticMeshComponent, "Lamps", "CarMesh", "None"), "Lamps component")
    lamps.set_editor_property("static_mesh", need(eal.load_asset(spec["lamp_mesh"]), "lamp mesh"))
    lamps.set_editor_property("cast_shadow", False)
    lamps.set_collision_profile_name("NoCollision")
    lamps.set_editor_property("can_ever_affect_navigation", False)
    for s in spec.get("spots", []):
        spot = need(tools.add_component(blueprint, unreal.SpotLightComponent, s["name"], "CarMesh", "None"), "spot " + s["name"])
        spot.set_editor_property("relative_location", unreal.Vector(*s["location"]))
        spot.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=s.get("pitch", -5.0), yaw=s.get("yaw", 0.0)))
        spot.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        spot.set_editor_property("intensity", s.get("intensity", 3000.0))
        spot.set_editor_property("attenuation_radius", s.get("radius", 3000.0))
        spot.set_editor_property("inner_cone_angle", s.get("inner", 15.0))
        spot.set_editor_property("outer_cone_angle", s.get("outer", 35.0))
        spot.set_editor_property("light_color", unreal.Color(*s.get("color", (255, 240, 215, 255))))
        spot.set_editor_property("cast_shadows", False)
        spot.set_editor_property("visible", False)

    tools.clear_event_graph(blueprint)

    def connect(a, pin_a, b, pin_b):
        need(tools.connect(blueprint, a, pin_a, b, pin_b), "connect %s -> %s" % (pin_a, pin_b))

    def default(node, pin, value):
        need(tools.set_pin_default(blueprint, node, pin, value), "default " + pin)

    event = need(tools.add_event(blueprint, "SetLightBrightness"), "event SetLightBrightness")
    pins = tools.get_pins(blueprint, event)
    brightness_pin = next(p.split(" ")[0] for p in pins if p.lower().startswith("brightness"))
    kinematic_pin = next(p.split(" ")[0] for p in pins if p.lower().startswith("bkinematic"))
    set_cpd = need(tools.add_call(blueprint, unreal.PrimitiveComponent, "SetCustomPrimitiveDataFloat"), "SetCustomPrimitiveDataFloat")
    connect(need(tools.add_variable_get(blueprint, "Lamps"), "get Lamps"), "Lamps", set_cpd, "self")
    default(set_cpd, "DataIndex", "0")
    connect(event, brightness_pin, set_cpd, "Value")
    connect(event, "then", set_cpd, "execute")
    previous = set_cpd
    if spec.get("spots"):
        lit = need(tools.add_call(blueprint, unreal.MathLibrary, "Greater_DoubleDouble"), "Greater")
        connect(event, brightness_pin, lit, "A")
        default(lit, "B", "0.0")
        moving = need(tools.add_call(blueprint, unreal.MathLibrary, "Not_PreBool"), "Not")
        connect(event, kinematic_pin, moving, "A")
        show = need(tools.add_call(blueprint, unreal.MathLibrary, "BooleanAND"), "And")
        connect(lit, "ReturnValue", show, "A")
        connect(moving, "ReturnValue", show, "B")
        for s in spec["spots"]:
            visible = need(tools.add_call(blueprint, unreal.SceneComponent, "SetVisibility"), "SetVisibility")
            connect(need(tools.add_variable_get(blueprint, s["name"]), "get " + s["name"]), s["name"], visible, "self")
            connect(show, "ReturnValue", visible, "bNewVisibility")
            connect(previous, "then", visible, "execute")
            previous = visible
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (key, errors))
    log("%s: Lamps + %d spot light(s), graph:\n%s" % (key, len(spec.get("spots", [])), tools.dump_event_graph(blueprint)))


def main():
    unreal.ForeverAssetTools.mount_content("/Sample/", SAMPLE_CONTENT)
    only = [k for k in os.environ.get("VEHICLE_LIGHTS_ONLY", "").split(",") if k]
    for key, spec in VEHICLES.items():
        if only and key not in only:
            continue
        if not spec.get("lamps"):
            log("%s: 没有灯罩配置，跳过" % key)
            continue
        data = load_lamps(key)
        if spec.get("mesh"):
            merge_into_mesh(spec["mesh"], data)
            continue
        build_lamp_mesh(spec["lamp_mesh"], data)
        if spec.get("graph_elsewhere"):
            log("%s: 组件和事件由 %s 生成" % (key, spec["graph_elsewhere"]))
            continue
        add_lights_to_blueprint(key, spec)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
