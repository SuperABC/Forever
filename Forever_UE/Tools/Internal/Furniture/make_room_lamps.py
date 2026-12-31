# 给 fam_lamp.py 的四种灯建灯蓝图(无界面)：/Game/Asset/Basic/Room/Lamp/BP_Lamp_<名字>，父类 ALampElement。
# 蓝图里只有外形(一个静态网格组件)和光源参数(lights)，什么时候亮由房间 mod 决定(Source/Core/map/room_light.md)。可重复跑(已存在就原地更新)。
# 先导入网格和材质(import_furniture.py)。运行(先关掉编辑器)：
#   UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 ROOMLAMP；最后一行是 "done ok" 才算成功。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
MESH, LAMP = "/Game/Asset/Basic/Room/Mesh/", "/Game/Asset/Basic/Room/Lamp/"
# 名字 -> 色温颜色、光强(cd)、衰减半径(cm)、内外锥角(度)、光源离网格底面的高度(cm，负=在灯下面)。
# 一间房只有一两盏，一盏要照亮整间。灯在房间里会放大1.5~3倍：照射范围同倍数变大，光强按平方变大(ForeverRoomLightFrameworkComponent)。
LAMPS = {
    "Home": ((1.00, 0.87, 0.71), 900.0, 1600.0, 60.0, 80.0, -4.0),
    "Office": ((0.92, 0.96, 1.00), 1100.0, 1700.0, 60.0, 80.0, -4.0),
    "Shop": ((1.00, 0.90, 0.76), 1100.0, 1600.0, 60.0, 80.0, -3.0),
    "Pendant": ((1.00, 0.95, 0.86), 5000.0, 2600.0, 60.0, 80.0, -4.0),
}


def log(text):
    unreal.log_warning("ROOMLAMP " + str(text))


def need(value, what):
    if not value:
        raise RuntimeError("failed: " + what)
    return value


def components(blueprint):
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    out = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        out.append((handle, unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)))
    return out


def mesh_component(blueprint):
    parts = components(blueprint)
    for _, obj in parts:
        if isinstance(obj, unreal.StaticMeshComponent):
            return obj
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    params = unreal.AddNewSubobjectParams(parent_handle=parts[0][0], new_class=unreal.StaticMeshComponent, blueprint_context=blueprint)
    handle, reason = subsystem.add_new_subobject(params)
    if not unreal.SubobjectDataBlueprintFunctionLibrary.is_handle_valid(handle):
        raise RuntimeError("add component: %s" % reason)
    return unreal.SubobjectDataBlueprintFunctionLibrary.get_object(unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))


def make(name, color, intensity, radius, inner, outer, z):
    mesh = need(eal.load_asset(MESH + "Lamp_" + name), "mesh Lamp_" + name)
    blueprint = need(tools.get_or_create_blueprint(LAMP + "BP_Lamp_" + name, unreal.LampElement), "blueprint " + name)
    part = need(mesh_component(blueprint), "mesh component of " + name)
    part.set_editor_property("static_mesh", mesh)
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (name, errors))
    cdo = unreal.get_default_object(blueprint.generated_class())
    light = unreal.LampLightSettings()
    for key, value in dict(type=unreal.LampLightType.SPOT, color=unreal.LinearColor(color[0], color[1], color[2], 1), intensity=intensity, attenuation_radius=radius,
                           inner_cone_angle=inner, outer_cone_angle=outer, relative_location=unreal.Vector(0, 0, z),
                           relative_rotation=unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0), cast_shadows=True).items():
        light.set_editor_property(key, value)
    cdo.set_editor_property("lights", [light])
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile %s: %s" % (name, errors))
    back = unreal.get_default_object(blueprint.generated_class()).get_editor_property("lights")
    log("BP_Lamp_%s: lights=%d intensity=%.0f slots=%d" % (name, len(back), back[0].get_editor_property("intensity"), len(mesh.static_materials)))


def main():
    eal.make_directory(LAMP)
    for name, values in LAMPS.items():
        make(name, *values)
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
