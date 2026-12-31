# 给自制路灯网格(/Game/Asset/Core/Roadnet/Lamp/SM_Lamp_Street，fam_infra.py)建路灯蓝图 /Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp(无界面)。
# 蓝图父类是 ALampElement(见 Source/Forever/Element/LampElement.md)。蓝图本身最早是从当时的第三方路灯蓝图复制来的(事件图 SetBrightness、
# 光斑组件都在里面)，那份资源已经删了，所以这个蓝图不能删；本脚本只在它上面原地更新(可重复跑)。只改：灯杆网格组件的网格和变换、meshSettings 的发光槽、真实光源和远处光斑的位置，并(重)建远处光斑的贴花材质 M_LampDecal。
# 运行(先关掉编辑器)：UnrealEditor-Cmd.exe <Forever.uproject> -ExecutePythonScript="<本文件绝对路径>" -unattended -stdout -FullStdOutLogOutput -nosplash
# 日志前缀 LAMPACTOR；最后一行是 "done ok" 才算成功。
import traceback

import unreal

eal = unreal.EditorAssetLibrary
tools = unreal.ForeverBlueprintTools
TARGET = "/Game/Asset/Core/Roadnet/Lamp/BP_StreetLamp"
MESH = "/Game/Asset/Core/Roadnet/Lamp/SM_Lamp_Street"
DECAL = "/Game/Asset/Core/Roadnet/Lamp/M_LampDecal"   # 远处光斑的贴花材质(ULampDecalComponent 用)
GLOW_SLOT = "StreetLampGlow"                   # 灯头发光面板的材质槽名
HEAD = unreal.Vector(192.0, 0.0, 815.0)        # 发光面板中心略靠下(cm，灯臂朝 +X)


def log(text):
    unreal.log_warning("LAMPACTOR " + str(text))


def need(value, what):
    if not value:
        raise RuntimeError("failed: " + what)
    return value


def components(blueprint):
    """蓝图自己加的组件模板(名字, 对象)。"""
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    out = []
    for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        if obj is not None and isinstance(obj, unreal.ActorComponent):
            out.append(obj)
    return out


def build_decal_material():
    """远处光斑的贴花材质：贴花域、半透明，只写发光——中心亮、边缘渐隐的圆形暖黄光斑(不用贴图，按贴花UV算)，
    乘 Brightness(ULampDecalComponent 写)。原来的光斑材质在已删的第三方目录里，2026-12-18 发现贴花材质是空的，
    引擎画成一块块方形的默认贴花，这里自己建。可重复跑(已存在就原地重建)。"""
    mel = unreal.MaterialEditingLibrary
    E = unreal
    folder, name = DECAL.rsplit("/", 1)
    m = eal.load_asset(DECAL) if eal.does_asset_exist(DECAL) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material, unreal.MaterialFactoryNew())
    need(m, "create " + DECAL)
    mel.delete_all_material_expressions(m)
    m.set_editor_property("material_domain", E.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", E.BlendMode.BLEND_TRANSLUCENT)
    def node(cls, x, y, **props):
        n = mel.create_material_expression(m, getattr(E, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            n.set_editor_property(k, v)
        return n
    uv = node("TextureCoordinate", -900, 0)
    center = node("Constant2Vector", -900, 120, r=0.5, g=0.5)
    dist = node("Distance", -700, 0)
    mel.connect_material_expressions(uv, "", dist, "A")
    mel.connect_material_expressions(center, "", dist, "B")
    scaled = node("Multiply", -550, 0, const_b=2.0)
    mel.connect_material_expressions(dist, "", scaled, "A")
    fall = node("OneMinus", -400, 0)
    sat = node("Saturate", -550, 120)
    mel.connect_material_expressions(scaled, "", sat, "")
    mel.connect_material_expressions(sat, "", fall, "")
    soft = node("Power", -250, 0, const_exponent=2.0)
    mel.connect_material_expressions(fall, "", soft, "Base")
    bright = node("ScalarParameter", -400, 200, parameter_name="Brightness", default_value=1.0)
    # 峰值约3尼特：路灯照亮的地面大约这么亮(发光值按尼特算，同家具的 EMISSIVE_NITS 约定)
    color = node("Constant3Vector", -400, 320, constant=unreal.LinearColor(3.0, 2.16, 1.14, 1.0))
    glow = node("Multiply", -100, 200)
    mel.connect_material_expressions(color, "", glow, "A")
    mel.connect_material_expressions(bright, "", glow, "B")
    lit = node("Multiply", 50, 100)
    mel.connect_material_expressions(glow, "", lit, "A")
    mel.connect_material_expressions(soft, "", lit, "B")
    mel.connect_material_property(lit, "", E.MaterialProperty.MP_EMISSIVE_COLOR)
    mel.connect_material_property(soft, "", E.MaterialProperty.MP_OPACITY)
    mel.layout_material_expressions(m)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    return m


def main():
    decal_material = build_decal_material()
    need(eal.does_asset_exist(TARGET), TARGET + " (it cannot be recreated by this script)")
    blueprint = need(eal.load_asset(TARGET), "load " + TARGET)
    mesh = need(eal.load_asset(MESH), "mesh " + MESH)
    slots = [str(m.get_editor_property("material_slot_name")) for m in mesh.get_editor_property("static_materials")]
    need(GLOW_SLOT in slots, "slot %s in %s" % (GLOW_SLOT, slots))
    seen = []
    for comp in components(blueprint):
        seen.append("%s:%s" % (comp.get_name(), comp.get_class().get_name()))
        if isinstance(comp, unreal.StaticMeshComponent):
            comp.set_editor_property("static_mesh", mesh)
            comp.set_editor_property("override_materials", [])
            comp.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
            comp.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
            comp.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
        elif isinstance(comp, unreal.DecalComponent):                # 远处的光斑：落在灯头正下方的地面
            comp.set_editor_property("decal_material", decal_material)
            location = comp.get_editor_property("relative_location")
            comp.set_editor_property("relative_location", unreal.Vector(HEAD.x, 0.0, location.z))
    log("components: " + ", ".join(seen))
    cdo = unreal.get_default_object(blueprint.generated_class())
    settings = cdo.get_editor_property("mesh_settings")
    settings.set_editor_property("emissive_material_slot", slots.index(GLOW_SLOT))
    settings.set_editor_property("emissive_parameter_name", "EmissiveStrength")
    cdo.set_editor_property("mesh_settings", settings)
    lights = list(cdo.get_editor_property("lights"))
    for light in lights:
        light.set_editor_property("relative_location", HEAD)
        light.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=-90.0, yaw=0.0))
    cdo.set_editor_property("lights", lights)
    errors = tools.compile_and_save(blueprint)
    need("Error" not in errors, "compile: " + errors)
    log("lights=%d glow slot=%d of %s" % (len(lights), slots.index(GLOW_SLOT), slots))
    log("done ok")


try:
    main()
except Exception:
    log("FAILED " + traceback.format_exc())
